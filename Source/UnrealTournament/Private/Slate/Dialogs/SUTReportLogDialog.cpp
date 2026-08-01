// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "SUTReportLogDialog.h"
#include "UnrealTournament.h"
#include "UTLocalPlayer.h"
#include "../SUWindowsStyle.h"
#include "../SUTStyle.h"
#include "Misc/NetworkVersion.h"
#include "Runtime/JsonUtilities/Public/JsonUtilities.h"

#if !UE_SERVER

#include "RHI.h"

// Only the tail of the log matters for diagnosing a problem; cap the upload so a
// multi-hundred-MB log from a long session can't be shipped whole.
static const int64 MAX_UPLOAD_LOG_BYTES = 2 * 1024 * 1024;

// Defensive caps on user-entered fields.
static const int32 MAX_REPORT_PLAYER_LEN = 256;
static const int32 MAX_REPORT_NOTE_LEN = 16384;

/**
 *	Resolves the base URL of the server that receives bug reports.  Mirrors the resolution
 *	order FOnlineSubsystemUT::GetServiceBaseUrl() uses for the master server so reports go
 *	to the backend the player is actually connected to, with a [UTLogReport] override on top:
 *		1. [UTLogReport] ServerURL in Game.ini (explicit override for this feature)
 *		2. [OnlineSubsystemUT] MasterServerOverride in GameUserSettings.ini (user-entered master server)
 *		3. [OnlineSubsystemMcp.GameServiceMcp] Domain/Protocol in Engine.ini (shipped master server config)
 *		4. hardcoded default
 **/
static FString GetReportLogBaseUrl()
{
	auto NormalizeUrl = [](FString Url)
	{
		Url.TrimStartAndEndInline();
		if (!Url.IsEmpty() && !Url.Contains(TEXT("://")))
		{
			Url = TEXT("http://") + Url;
		}
		while (Url.EndsWith(TEXT("/")))
		{
			Url.LeftChopInline(1);
		}
		return Url;
	};

	if (GConfig != nullptr)
	{
		FString Override;
		if (GConfig->GetString(TEXT("UTLogReport"), TEXT("ServerURL"), Override, GGameIni))
		{
			Override = NormalizeUrl(Override);
			if (!Override.IsEmpty())
			{
				return Override;
			}
		}

		if (GConfig->GetString(TEXT("OnlineSubsystemUT"), TEXT("MasterServerOverride"), Override, GGameUserSettingsIni))
		{
			Override = NormalizeUrl(Override);
			if (!Override.IsEmpty())
			{
				return Override;
			}
		}

		FString Domain;
		FString Protocol = TEXT("https");
		GConfig->GetString(TEXT("OnlineSubsystemMcp.GameServiceMcp"), TEXT("Domain"), Domain, GEngineIni);
		GConfig->GetString(TEXT("OnlineSubsystemMcp.GameServiceMcp"), TEXT("Protocol"), Protocol, GEngineIni);
		Domain.TrimStartAndEndInline();
		if (!Domain.IsEmpty())
		{
			return NormalizeUrl(FString::Printf(TEXT("%s://%s"), *Protocol, *Domain));
		}
	}

	return TEXT("https://ut4.pick.haus");
}

void SUTReportLogDialog::Construct(const FArguments& InArgs)
{
	// Initialize state before the base Construct runs -- it calls BuildCustomButtonBar().
	UploadState = REPORTLOG_Editing;
	LogFileSize = 0;
	LogBytesToUpload = 0;
	UploadTotalBytes = 0;
	UploadSentBytes = 0;
	ReportId.Empty();
	UploadErrorText = FText::GetEmpty();

	SUTDialogBase::Construct(SUTDialogBase::FArguments()
							.PlayerOwner(InArgs._PlayerOwner)
							.DialogTitle(InArgs._DialogTitle)
							.DialogSize(InArgs._DialogSize)
							.bDialogSizeIsRelative(InArgs._bDialogSizeIsRelative)
							.DialogPosition(InArgs._DialogPosition)
							.DialogAnchorPoint(InArgs._DialogAnchorPoint)
							.ContentPadding(InArgs._ContentPadding)
							.ButtonMask(InArgs._ButtonMask)
							.IsScrollable(false)
							.bShadow(true)
							.OnDialogResult(InArgs._OnDialogResult)
						);

	// Find the log up front so the summary can show what will be sent.
	FindLogFile();

	FString DefaultName;
	if (PlayerOwner.IsValid())
	{
		DefaultName = PlayerOwner->GetNickname();
	}

	if (DialogContent.IsValid())
	{
		DialogContent->AddSlot()
		[
			SNew(SVerticalBox)
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,10.0f,10.0f,15.0f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("SUTReportLogDialog", "Instructions", "Describe the problem you ran into.  Your description and the tail of your game log will be uploaded to help track it down."))
				.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Medium")
				.AutoWrapText(true)
			]
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,0.0f,10.0f,5.0f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("SUTReportLogDialog", "NameLabel", "Your name / contact (optional):"))
				.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Small")
			]
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,0.0f,10.0f,15.0f)
			[
				SAssignNew(NameEditBox, SEditableTextBox)
				.Style(SUTStyle::Get(), "UT.EditBox.Boxed")
				.MinDesiredWidth(500.0f)
				.Padding(FMargin(5.0f, 8.0f, 5.0f, 8.0f))
				.Text(FText::FromString(DefaultName))
			]
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,0.0f,10.0f,5.0f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("SUTReportLogDialog", "NoteLabel", "Describe the problem:"))
				.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Small")
			]
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,0.0f,10.0f,15.0f)
			[
				SNew(SBox).HeightOverride(220)
				[
					SAssignNew(NoteEditBox, SMultiLineEditableTextBox)
					.Style(SUTStyle::Get(), "UT.EditBox.Boxed")
					.AutoWrapText(true)
				]
			]
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,0.0f,10.0f,15.0f)
			[
				SNew(STextBlock)
				.Text(this, &SUTReportLogDialog::GetSummaryText)
				.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Small.Gray")
				.AutoWrapText(true)
			]
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,0.0f,10.0f,5.0f)
			[
				SNew(STextBlock)
				.Text(this, &SUTReportLogDialog::GetStatusText)
				.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Medium")
				.AutoWrapText(true)
			]
			+SVerticalBox::Slot().AutoHeight().Padding(10.0f,5.0f,10.0f,5.0f).HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(this, &SUTReportLogDialog::GetReportIdText)
				.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Huge.Bold")
				.Visibility(this, &SUTReportLogDialog::GetReportIdVisibility)
			]
		];
	}
}

TSharedRef<class SWidget> SUTReportLogDialog::BuildCustomButtonBar()
{
	return SAssignNew(SendButton, SButton)
		.HAlign(HAlign_Center)
		.ButtonStyle(SUWindowsStyle::Get(), "UT.BottomMenu.Button")
		.ContentPadding(FMargin(5.0f, 5.0f, 5.0f, 5.0f))
		.Text(NSLOCTEXT("SUTReportLogDialog", "SendButton", "SEND"))
		.TextStyle(SUWindowsStyle::Get(), "UT.TopMenu.Button.SmallTextStyle")
		.OnClicked(this, &SUTReportLogDialog::OnSendClicked);
}

bool SUTReportLogDialog::FindLogFile()
{
	LogFilePath.Empty();
	LogFileSize = 0;
	LogBytesToUpload = 0;

	const FString LogDir = FPaths::ProjectLogDir();

	// Prefer the active log (normally <ProjectName>.log == UnrealTournament.log) ...
	const FString PreferredPath = LogDir / (FString(FApp::GetProjectName()) + TEXT(".log"));
	int64 PreferredSize = IFileManager::Get().FileSize(*PreferredPath);
	if (PreferredSize >= 0)
	{
		LogFilePath = PreferredPath;
		LogFileSize = PreferredSize;
	}
	else
	{
		// ... otherwise fall back to the newest *.log in the log directory (secondary
		// instances log to UnrealTournament_2.log etc).
		TArray<FString> LogFiles;
		IFileManager::Get().FindFiles(LogFiles, *(LogDir / TEXT("*.log")), true, false);

		FDateTime NewestTime = FDateTime::MinValue();
		for (int32 i = 0; i < LogFiles.Num(); i++)
		{
			const FString CandidatePath = LogDir / LogFiles[i];
			const FDateTime CandidateTime = IFileManager::Get().GetTimeStamp(*CandidatePath);
			if (LogFilePath.IsEmpty() || CandidateTime > NewestTime)
			{
				const int64 CandidateSize = IFileManager::Get().FileSize(*CandidatePath);
				if (CandidateSize >= 0)
				{
					LogFilePath = CandidatePath;
					LogFileSize = CandidateSize;
					NewestTime = CandidateTime;
				}
			}
		}
	}

	if (LogFilePath.IsEmpty())
	{
		return false;
	}

	LogBytesToUpload = FMath::Min<int64>(LogFileSize, MAX_UPLOAD_LOG_BYTES);
	return true;
}

bool SUTReportLogDialog::ReadLogTail(TArray<uint8>& OutBytes) const
{
	OutBytes.Empty();

	if (LogFilePath.IsEmpty())
	{
		return false;
	}

	// The engine still has this file open for writing, so we must allow shared write access.
	FArchive* Reader = IFileManager::Get().CreateFileReader(*LogFilePath, FILEREAD_AllowWrite | FILEREAD_Silent);
	if (Reader == nullptr)
	{
		UE_LOG(UT, Warning, TEXT("ReportLog: failed to open log file %s"), *LogFilePath);
		return false;
	}

	const int64 TotalSize = Reader->TotalSize();
	const int64 BytesToRead = FMath::Min<int64>(TotalSize, MAX_UPLOAD_LOG_BYTES);
	if (BytesToRead > 0)
	{
		Reader->Seek(TotalSize - BytesToRead);
		OutBytes.AddUninitialized(BytesToRead);
		Reader->Serialize(OutBytes.GetData(), BytesToRead);
	}

	const bool bReadOk = !Reader->IsError();
	Reader->Close();
	delete Reader;

	if (!bReadOk)
	{
		UE_LOG(UT, Warning, TEXT("ReportLog: error reading log file %s"), *LogFilePath);
		OutBytes.Empty();
	}
	return bReadOk;
}

FString SUTReportLogDialog::BuildSystemInfoHeader(const FString& PlayerText, const FString& NoteText) const
{
	FString OSMajor;
	FString OSMinor;
	FPlatformMisc::GetOSVersions(OSMajor, OSMinor);

	const FPlatformMemoryStats MemoryStats = FPlatformMemory::GetStats();

	FString GPUName = GRHIAdapterName;
	if (GPUName.IsEmpty())
	{
		GPUName = TEXT("Unknown");
	}

	FString Header;
	Header += TEXT("===== UT Bug Report =====\n");
	Header += FString::Printf(TEXT("ReportTimeUTC: %s\n"), *FDateTime::UtcNow().ToString());
	Header += FString::Printf(TEXT("Player: %s\n"), *PlayerText);
	Header += FString::Printf(TEXT("Note: %s\n"), *NoteText);
	Header += FString::Printf(TEXT("EngineVersion: %s\n"), *FEngineVersion::Current().ToString());
	Header += FString::Printf(TEXT("EngineChangelist: %u\n"), FEngineVersion::Current().GetChangelist());
	Header += FString::Printf(TEXT("NetworkVersion: %u\n"), FNetworkVersion::GetLocalNetworkVersion());
	Header += FString::Printf(TEXT("Platform: %s\n"), ANSI_TO_TCHAR(FPlatformProperties::PlatformName()));
	Header += FString::Printf(TEXT("OS: %s %s\n"), *OSMajor, *OSMinor);
	Header += FString::Printf(TEXT("CPU: %s (%d cores)\n"), *FPlatformMisc::GetCPUBrand(), FPlatformMisc::NumberOfCores());
	Header += FString::Printf(TEXT("GPU: %s\n"), *GPUName);
	Header += FString::Printf(TEXT("PhysicalRAMGB: %.1f\n"), (float)MemoryStats.TotalPhysicalGB);
	Header += FString::Printf(TEXT("LogFile: %s\n"), *FPaths::GetCleanFilename(LogFilePath));
	Header += FString::Printf(TEXT("LogBytesSent: %lld of %lld\n"), LogBytesToUpload, LogFileSize);
	Header += TEXT("=========================\n");
	return Header;
}

FReply SUTReportLogDialog::OnSendClicked()
{
	// Ignore clicks while a request is in flight or after a successful send.
	if (UploadState == REPORTLOG_Uploading || UploadState == REPORTLOG_Done)
	{
		return FReply::Handled();
	}

	// Make sure the tail of the log is actually on disk before we read it.
	if (GLog != nullptr)
	{
		GLog->Flush();
	}

	FindLogFile();

	TArray<uint8> LogBytes;
	if (!ReadLogTail(LogBytes))
	{
		// Robustness over completeness: still send the report -- the system-info header and
		// the player's note are useful on their own.
		LogBytes.Empty();
	}

	const FString PlayerText = NameEditBox.IsValid() ? NameEditBox->GetText().ToString().Left(MAX_REPORT_PLAYER_LEN) : FString();
	const FString NoteText = NoteEditBox.IsValid() ? NoteEditBox->GetText().ToString().Left(MAX_REPORT_NOTE_LEN) : FString();

	const FString Boundary = FString::Printf(TEXT("----UTBugReport%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));

	TArray<uint8> Body;
	Body.Reserve(LogBytes.Num() + NoteText.Len() + 4096);
	auto AppendUtf8 = [&Body](const FString& Text)
	{
		FTCHARToUTF8 Utf8(*Text);
		Body.Append((const uint8*)Utf8.Get(), Utf8.Length());
	};

	AppendUtf8(FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"player\"\r\n\r\n"), *Boundary));
	AppendUtf8(PlayerText);
	AppendUtf8(FString::Printf(TEXT("\r\n--%s\r\nContent-Disposition: form-data; name=\"note\"\r\n\r\n"), *Boundary));
	AppendUtf8(NoteText);
	AppendUtf8(FString::Printf(TEXT("\r\n--%s\r\nContent-Disposition: form-data; name=\"log\"; filename=\"UnrealTournament.log\"\r\nContent-Type: text/plain\r\n\r\n"), *Boundary));
	AppendUtf8(BuildSystemInfoHeader(PlayerText, NoteText));
	Body.Append(LogBytes);
	AppendUtf8(FString::Printf(TEXT("\r\n--%s--\r\n"), *Boundary));

	const FString RequestUrl = GetReportLogBaseUrl() + TEXT("/ut/api/logs");

	UploadRequest = FHttpModule::Get().CreateRequest();
	UploadRequest->SetVerb(TEXT("POST"));
	UploadRequest->SetURL(RequestUrl);
	// BindSP so an in-flight request can't call back into a destroyed dialog
	UploadRequest->OnProcessRequestComplete().BindSP(this, &SUTReportLogDialog::UploadRequestComplete);
	UploadRequest->OnRequestProgress64().BindSP(this, &SUTReportLogDialog::UploadRequestProgress);
	UploadRequest->SetHeader(TEXT("Content-Type"), FString::Printf(TEXT("multipart/form-data; boundary=%s"), *Boundary));
	UploadRequest->SetContent(Body);

	UploadTotalBytes = (uint64)Body.Num();
	UploadSentBytes = 0;

	if (!UploadRequest->ProcessRequest())
	{
		UploadRequest.Reset();
		UploadState = REPORTLOG_Failed;
		UploadErrorText = NSLOCTEXT("SUTReportLogDialog", "RequestStartFailed", "Failed to start the upload.  Please check your connection and try again.");
		return FReply::Handled();
	}

	UE_LOG(UT, Log, TEXT("ReportLog: uploading %d bytes to %s"), Body.Num(), *RequestUrl);

	UploadState = REPORTLOG_Uploading;
	if (SendButton.IsValid())
	{
		SendButton->SetEnabled(false);
	}
	return FReply::Handled();
}

void SUTReportLogDialog::UploadRequestProgress(FHttpRequestPtr InHttpRequest, uint64 NumBytesSent, uint64 NumBytesRecv)
{
	UploadSentBytes = NumBytesSent;
}

void SUTReportLogDialog::UploadRequestComplete(FHttpRequestPtr HttpRequest, FHttpResponsePtr HttpResponse, bool bSucceeded)
{
	UploadRequest.Reset();

	if (bSucceeded && HttpResponse.IsValid() && (HttpResponse->GetResponseCode() == 200 || HttpResponse->GetResponseCode() == 201))
	{
		FString NewReportId;
		TSharedPtr<FJsonObject> ResponseJson;
		TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(HttpResponse->GetContentAsString());
		if (FJsonSerializer::Deserialize(JsonReader, ResponseJson) && ResponseJson.IsValid())
		{
			if (!ResponseJson->TryGetStringField(TEXT("reportId"), NewReportId))
			{
				// tolerate a couple of likely alternate spellings so a server-side rename
				// doesn't leave players without an id
				if (!ResponseJson->TryGetStringField(TEXT("reportID"), NewReportId))
				{
					ResponseJson->TryGetStringField(TEXT("id"), NewReportId);
				}
			}
		}

		if (!NewReportId.IsEmpty())
		{
			ReportId = NewReportId;
			UploadState = REPORTLOG_Done;
			UE_LOG(UT, Log, TEXT("ReportLog: upload succeeded, report id %s"), *ReportId);
			if (SendButton.IsValid())
			{
				SendButton->SetVisibility(EVisibility::Collapsed);
			}
			return;
		}

		UE_LOG(UT, Warning, TEXT("ReportLog: upload succeeded but no reportId in response: %s"), *HttpResponse->GetContentAsString().Left(256));
		UploadState = REPORTLOG_Failed;
		UploadErrorText = NSLOCTEXT("SUTReportLogDialog", "NoReportId", "The report was uploaded but the server did not return a report id.  Please try again.");
	}
	else
	{
		if (HttpResponse.IsValid())
		{
			UE_LOG(UT, Warning, TEXT("ReportLog: upload failed (%d): %s"), HttpResponse->GetResponseCode(), *HttpResponse->GetContentAsString().Left(256));
			UploadErrorText = FText::Format(NSLOCTEXT("SUTReportLogDialog", "UploadFailedCode", "The upload failed (server returned {0}).  Please try again."), FText::AsNumber(HttpResponse->GetResponseCode()));
		}
		else
		{
			UE_LOG(UT, Warning, TEXT("ReportLog: upload failed, no response"));
			UploadErrorText = NSLOCTEXT("SUTReportLogDialog", "UploadFailedNoResponse", "The upload failed.  Please check your connection and try again.");
		}
		UploadState = REPORTLOG_Failed;
	}

	// Allow a retry after a failure.
	if (SendButton.IsValid())
	{
		SendButton->SetEnabled(true);
	}
}

FText SUTReportLogDialog::GetSummaryText() const
{
	const FString Destination = GetReportLogBaseUrl();
	if (LogFilePath.IsEmpty())
	{
		return FText::Format(NSLOCTEXT("SUTReportLogDialog", "SummaryNoLog", "Will send: your description and system info to {0}.  (No game log was found.)"), FText::FromString(Destination));
	}

	if (LogFileSize > MAX_UPLOAD_LOG_BYTES)
	{
		return FText::Format(NSLOCTEXT("SUTReportLogDialog", "SummaryTruncated", "Will send: your description, system info and the last {0} KB of {1} ({2} KB total) to {3}."),
			FText::AsNumber((int32)(LogBytesToUpload / 1024)),
			FText::FromString(FPaths::GetCleanFilename(LogFilePath)),
			FText::AsNumber((int32)(LogFileSize / 1024)),
			FText::FromString(Destination));
	}

	return FText::Format(NSLOCTEXT("SUTReportLogDialog", "Summary", "Will send: your description, system info and {0} ({1} KB) to {2}."),
		FText::FromString(FPaths::GetCleanFilename(LogFilePath)),
		FText::AsNumber((int32)FMath::Max<int64>(1, LogFileSize / 1024)),
		FText::FromString(Destination));
}

FText SUTReportLogDialog::GetStatusText() const
{
	switch (UploadState)
	{
		case REPORTLOG_Uploading:
			if (UploadTotalBytes > 0)
			{
				return FText::Format(NSLOCTEXT("SUTReportLogDialog", "UploadingPct", "Uploading... {0}%"), FText::AsNumber((int32)((UploadSentBytes * 100) / UploadTotalBytes)));
			}
			return NSLOCTEXT("SUTReportLogDialog", "Uploading", "Uploading...");
		case REPORTLOG_Done:
			return NSLOCTEXT("SUTReportLogDialog", "UploadDone", "Report sent.  Please quote this Report ID when asking for help:");
		case REPORTLOG_Failed:
			return UploadErrorText;
		default:
			return FText::GetEmpty();
	}
}

FText SUTReportLogDialog::GetReportIdText() const
{
	return FText::FromString(ReportId);
}

EVisibility SUTReportLogDialog::GetReportIdVisibility() const
{
	return (UploadState == REPORTLOG_Done && !ReportId.IsEmpty()) ? EVisibility::Visible : EVisibility::Collapsed;
}

TSharedPtr<SWidget> SUTReportLogDialog::GetBestWidgetToFocus()
{
	return NoteEditBox;
}

FReply SUTReportLogDialog::OnButtonClick(uint16 ButtonID)
{
	// Abort any in-flight upload before closing; the completion delegate is bound with
	// BindSP so a late callback into a destroyed dialog is impossible either way.
	if (UploadRequest.IsValid())
	{
		UploadRequest->CancelRequest();
		UploadRequest.Reset();
	}

	OnDialogResult.ExecuteIfBound(SharedThis(this), ButtonID);
	if (PlayerOwner.IsValid())
	{
		PlayerOwner->CloseDialog(SharedThis(this));
	}
	return FReply::Handled();
}

#endif
