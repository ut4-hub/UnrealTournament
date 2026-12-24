// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "SUTReportLogDialog.h"
#include "UnrealTournament.h"
#include "UTLocalPlayer.h"
#include "UTLogUploader.h"
#include "../SUWindowsStyle.h"
#include "../SUTStyle.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"

#if !UE_SERVER

// Defensive caps on user-entered fields.
static const int32 MAX_REPORT_PLAYER_LEN = 256;
static const int32 MAX_REPORT_NOTE_LEN = 16384;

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

	if (!FUTLogUploader::FindLiveLogFile(LogFilePath, LogFileSize))
	{
		return false;
	}

	LogBytesToUpload = FMath::Min<int64>(LogFileSize, FUTLogUploader::MaxUploadLogBytes);
	return true;
}

FReply SUTReportLogDialog::OnSendClicked()
{
	// Ignore clicks while a request is in flight or after a successful send.
	if (UploadState == REPORTLOG_Uploading || UploadState == REPORTLOG_Done)
	{
		return FReply::Handled();
	}

	// Make sure the tail of the log is on disk so the refreshed summary sizes are accurate.
	if (GLog != nullptr)
	{
		GLog->Flush();
	}

	FindLogFile();

	const FString PlayerText = NameEditBox.IsValid() ? NameEditBox->GetText().ToString().Left(MAX_REPORT_PLAYER_LEN) : FString();
	FString NoteText = NoteEditBox.IsValid() ? NoteEditBox->GetText().ToString().Left(MAX_REPORT_NOTE_LEN) : FString();

	// If the player is currently in a map, append their world position + view
	// rotation to the note so a "stuck in the map" report is pinpointable
	// server-side (the raw client log carries no location).  No-op in the menus
	// / when there is no pawn or camera to read.
	{
		UWorld* GameWorld = nullptr;
		if (GEngine != nullptr)
		{
			for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			{
				if ((Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE) && Ctx.World() != nullptr)
				{
					GameWorld = Ctx.World();
					break;
				}
			}
		}
		if (GameWorld != nullptr)
		{
			if (APlayerController* PC = GameWorld->GetFirstPlayerController())
			{
				FVector Loc;
				bool bHaveLoc = false;
				if (APawn* P = PC->GetPawn())
				{
					Loc = P->GetActorLocation();
					bHaveLoc = true;
				}
				else if (PC->PlayerCameraManager != nullptr)
				{
					Loc = PC->PlayerCameraManager->GetCameraLocation();
					bHaveLoc = true;
				}
				if (bHaveLoc)
				{
					const FRotator Rot = PC->GetControlRotation();
					const FString PosText = FString::Printf(
						TEXT(" [MAP=%s POS=%.0f,%.0f,%.0f ROT=%.0f,%.0f]"),
						*GameWorld->GetMapName(), Loc.X, Loc.Y, Loc.Z, Rot.Pitch, Rot.Yaw);
					NoteText = (NoteText + PosText).Left(MAX_REPORT_NOTE_LEN);
					UE_LOG(UT, Log, TEXT("BugReport position%s"), *PosText);
				}
			}
		}
	}

	// CreateSP so an in-flight request can't call back into a destroyed dialog.
	UploadRequest = FUTLogUploader::StartUpload(LogFilePath, PlayerText, NoteText,
		FUTLogUploadCompleteDelegate::CreateSP(this, &SUTReportLogDialog::UploadComplete));

	if (!UploadRequest.IsValid())
	{
		UploadState = REPORTLOG_Failed;
		UploadErrorText = NSLOCTEXT("SUTReportLogDialog", "RequestStartFailed", "Failed to start the upload.  Please check your connection and try again.");
		return FReply::Handled();
	}

	// BindSP so a late progress callback into a destroyed dialog is impossible.
	UploadRequest->OnRequestProgress64().BindSP(this, &SUTReportLogDialog::UploadRequestProgress);

	UploadTotalBytes = (uint64)UploadRequest->GetContent().Num();
	UploadSentBytes = 0;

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

void SUTReportLogDialog::UploadComplete(bool bSucceeded, const FString& InReportId, int32 ResponseCode)
{
	UploadRequest.Reset();

	if (bSucceeded && !InReportId.IsEmpty())
	{
		ReportId = InReportId;
		UploadState = REPORTLOG_Done;
		if (SendButton.IsValid())
		{
			SendButton->SetVisibility(EVisibility::Collapsed);
		}
		return;
	}

	if (ResponseCode == 200 || ResponseCode == 201)
	{
		UploadErrorText = NSLOCTEXT("SUTReportLogDialog", "NoReportId", "The report was uploaded but the server did not return a report id.  Please try again.");
	}
	else if (ResponseCode > 0)
	{
		UploadErrorText = FText::Format(NSLOCTEXT("SUTReportLogDialog", "UploadFailedCode", "The upload failed (server returned {0}).  Please try again."), FText::AsNumber(ResponseCode));
	}
	else
	{
		UploadErrorText = NSLOCTEXT("SUTReportLogDialog", "UploadFailedNoResponse", "The upload failed.  Please check your connection and try again.");
	}
	UploadState = REPORTLOG_Failed;

	// Allow a retry after a failure.
	if (SendButton.IsValid())
	{
		SendButton->SetEnabled(true);
	}
}

FText SUTReportLogDialog::GetSummaryText() const
{
	const FString Destination = FUTLogUploader::GetReportLogBaseUrl();
	if (LogFilePath.IsEmpty())
	{
		return FText::Format(NSLOCTEXT("SUTReportLogDialog", "SummaryNoLog", "Will send: your description and system info to {0}.  (No game log was found.)"), FText::FromString(Destination));
	}

	if (LogFileSize > FUTLogUploader::MaxUploadLogBytes)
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
	// CreateSP so a late callback into a destroyed dialog is impossible either way.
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
