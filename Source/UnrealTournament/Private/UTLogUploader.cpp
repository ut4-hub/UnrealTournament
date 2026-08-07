// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTLogUploader.h"
#include "UnrealTournament.h"
#include "Misc/NetworkVersion.h"
#include "Misc/FileHelper.h"
#include "Runtime/JsonUtilities/Public/JsonUtilities.h"
#include "RHI.h"

// Only the tail of the log matters for diagnosing a problem; cap the upload so a
// multi-hundred-MB log from a long session can't be shipped whole.
const int64 FUTLogUploader::MaxUploadLogBytes = 2 * 1024 * 1024;

FString FUTLogUploader::GetReportLogBaseUrl()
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

bool FUTLogUploader::FindLiveLogFile(FString& OutLogFilePath, int64& OutLogFileSize)
{
	OutLogFilePath.Empty();
	OutLogFileSize = 0;

	const FString LogDir = FPaths::ProjectLogDir();

	// Prefer the active log (normally <ProjectName>.log == UnrealTournament.log) ...
	const FString PreferredPath = LogDir / (FString(FApp::GetProjectName()) + TEXT(".log"));
	const int64 PreferredSize = IFileManager::Get().FileSize(*PreferredPath);
	if (PreferredSize >= 0)
	{
		OutLogFilePath = PreferredPath;
		OutLogFileSize = PreferredSize;
		return true;
	}

	// ... otherwise fall back to the newest *.log in the log directory (secondary
	// instances log to UnrealTournament_2.log etc).
	TArray<FString> LogFiles;
	IFileManager::Get().FindFiles(LogFiles, *(LogDir / TEXT("*.log")), true, false);

	FDateTime NewestTime = FDateTime::MinValue();
	for (int32 i = 0; i < LogFiles.Num(); i++)
	{
		const FString CandidatePath = LogDir / LogFiles[i];
		const FDateTime CandidateTime = IFileManager::Get().GetTimeStamp(*CandidatePath);
		if (OutLogFilePath.IsEmpty() || CandidateTime > NewestTime)
		{
			const int64 CandidateSize = IFileManager::Get().FileSize(*CandidatePath);
			if (CandidateSize >= 0)
			{
				OutLogFilePath = CandidatePath;
				OutLogFileSize = CandidateSize;
				NewestTime = CandidateTime;
			}
		}
	}

	return !OutLogFilePath.IsEmpty();
}

bool FUTLogUploader::FindPreviousSessionLogFile(FString& OutLogFilePath)
{
	OutLogFilePath.Empty();

	// At startup the engine rotates the previous run's log aside as
	// <ProjectName>-backup-<timestamp>.log; the newest of those is the previous session.
	const FString LogDir = FPaths::ProjectLogDir();
	TArray<FString> BackupFiles;
	IFileManager::Get().FindFiles(BackupFiles, *(LogDir / (FString(FApp::GetProjectName()) + TEXT("-backup-*.log"))), true, false);

	FDateTime NewestTime = FDateTime::MinValue();
	for (int32 i = 0; i < BackupFiles.Num(); i++)
	{
		const FString CandidatePath = LogDir / BackupFiles[i];
		const FDateTime CandidateTime = IFileManager::Get().GetTimeStamp(*CandidatePath);
		if (OutLogFilePath.IsEmpty() || CandidateTime > NewestTime)
		{
			if (IFileManager::Get().FileSize(*CandidatePath) >= 0)
			{
				OutLogFilePath = CandidatePath;
				NewestTime = CandidateTime;
			}
		}
	}

	return !OutLogFilePath.IsEmpty();
}

/** Minimal XML-entity decode for the escaped text the engine writes into CrashContext.runtime-xml. */
static FString DecodeCrashXmlEntities(const FString& In)
{
	FString Out = In;
	Out.ReplaceInline(TEXT("&#x0D;"), TEXT(""), ESearchCase::IgnoreCase);
	Out.ReplaceInline(TEXT("&#xD;"), TEXT(""), ESearchCase::IgnoreCase);
	Out.ReplaceInline(TEXT("&#x0A;"), TEXT("\n"), ESearchCase::IgnoreCase);
	Out.ReplaceInline(TEXT("&#xA;"), TEXT("\n"), ESearchCase::IgnoreCase);
	Out.ReplaceInline(TEXT("&#10;"), TEXT("\n"), ESearchCase::IgnoreCase);
	Out.ReplaceInline(TEXT("&#13;"), TEXT(""), ESearchCase::IgnoreCase);
	Out.ReplaceInline(TEXT("&quot;"), TEXT("\""), ESearchCase::CaseSensitive);
	Out.ReplaceInline(TEXT("&apos;"), TEXT("'"), ESearchCase::CaseSensitive);
	Out.ReplaceInline(TEXT("&lt;"), TEXT("<"), ESearchCase::CaseSensitive);
	Out.ReplaceInline(TEXT("&gt;"), TEXT(">"), ESearchCase::CaseSensitive);
	// Ampersand last so the replacements above aren't corrupted.
	Out.ReplaceInline(TEXT("&amp;"), TEXT("&"), ESearchCase::CaseSensitive);
	return Out;
}

/** Returns the (decoded) inner text of the first <Tag>...</Tag> element in Xml, or empty. */
static FString ExtractCrashXmlElement(const FString& Xml, const TCHAR* Tag)
{
	const FString Open = FString::Printf(TEXT("<%s>"), Tag);
	const FString Close = FString::Printf(TEXT("</%s>"), Tag);
	int32 Start = Xml.Find(Open, ESearchCase::CaseSensitive);
	if (Start == INDEX_NONE)
	{
		return FString();
	}
	Start += Open.Len();
	const int32 End = Xml.Find(Close, ESearchCase::CaseSensitive, ESearchDir::FromStart, Start);
	if (End == INDEX_NONE || End < Start)
	{
		return FString();
	}
	return DecodeCrashXmlEntities(Xml.Mid(Start, End - Start).TrimStartAndEnd());
}

bool FUTLogUploader::FindPreviousSessionCrashContext(FString& OutCrashText)
{
	OutCrashText.Empty();

	// The engine writes crash artifacts to Saved/Crashes/<CrashGUID>/ (folder name starts with
	// CrashReport-* for fatals or EnsureReport-* for handled ensures), each containing a
	// CrashContext.runtime-xml.  Find the newest such folder's xml.
	const FString CrashesDir = FPaths::ProjectSavedDir() / TEXT("Crashes");
	const TCHAR* const CrashContextFileName = TEXT("CrashContext.runtime-xml");

	TArray<FString> CrashFolders;
	IFileManager::Get().FindFiles(CrashFolders, *(CrashesDir / TEXT("*")), false, true);

	FString NewestXmlPath;
	FDateTime NewestTime = FDateTime::MinValue();
	for (const FString& Folder : CrashFolders)
	{
		const FString XmlPath = CrashesDir / Folder / CrashContextFileName;
		if (IFileManager::Get().FileExists(*XmlPath))
		{
			const FDateTime XmlTime = IFileManager::Get().GetTimeStamp(*XmlPath);
			if (NewestXmlPath.IsEmpty() || XmlTime > NewestTime)
			{
				NewestXmlPath = XmlPath;
				NewestTime = XmlTime;
			}
		}
	}

	if (NewestXmlPath.IsEmpty())
	{
		return false;
	}

	FString Xml;
	if (!FFileHelper::LoadFileToString(Xml, *NewestXmlPath))
	{
		UE_LOG(UT, Warning, TEXT("CrashReport: found crash context %s but could not read it"), *NewestXmlPath);
		return false;
	}

	const FString ErrorMessage = ExtractCrashXmlElement(Xml, TEXT("ErrorMessage"));
	const FString CallStack = ExtractCrashXmlElement(Xml, TEXT("CallStack"));
	const FString CrashType = ExtractCrashXmlElement(Xml, TEXT("CrashType"));

	if (CallStack.IsEmpty() && ErrorMessage.IsEmpty())
	{
		// Nothing useful in the xml (unsymbolicated / empty) -- don't bother.
		return false;
	}

	FString Text;
	Text += TEXT("===== Crash Context (from ") + FPaths::GetCleanFilename(FPaths::GetPath(NewestXmlPath)) + TEXT(") =====\n");
	if (!CrashType.IsEmpty())
	{
		Text += TEXT("CrashType: ") + CrashType + TEXT("\n");
	}
	if (!ErrorMessage.IsEmpty())
	{
		Text += TEXT("ErrorMessage: ") + ErrorMessage + TEXT("\n");
	}
	if (!CallStack.IsEmpty())
	{
		Text += TEXT("Callstack:\n") + CallStack + TEXT("\n");
	}
	Text += TEXT("========================================\n");

	OutCrashText = Text;
	return true;
}

/** Reads (at most the last MaxUploadLogBytes of) the given log file.  Returns false on failure. */
static bool ReadLogTail(const FString& LogFilePath, TArray<uint8>& OutBytes)
{
	OutBytes.Empty();

	if (LogFilePath.IsEmpty())
	{
		return false;
	}

	// The engine may still have this file open for writing, so we must allow shared write access.
	FArchive* Reader = IFileManager::Get().CreateFileReader(*LogFilePath, FILEREAD_AllowWrite | FILEREAD_Silent);
	if (Reader == nullptr)
	{
		UE_LOG(UT, Warning, TEXT("ReportLog: failed to open log file %s"), *LogFilePath);
		return false;
	}

	const int64 TotalSize = Reader->TotalSize();
	const int64 BytesToRead = FMath::Min<int64>(TotalSize, FUTLogUploader::MaxUploadLogBytes);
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

/** Builds the system-info header prepended to the uploaded log. */
static FString BuildSystemInfoHeader(const FString& PlayerText, const FString& NoteText, const FString& LogFilePath, int64 LogFileSize, int64 LogBytesToUpload)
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
	Header += FString::Printf(TEXT("LogFile: %s\n"), LogFilePath.IsEmpty() ? TEXT("(none)") : *FPaths::GetCleanFilename(LogFilePath));
	Header += FString::Printf(TEXT("LogBytesSent: %lld of %lld\n"), FMath::Max<int64>(0, LogBytesToUpload), FMath::Max<int64>(0, LogFileSize));
	Header += TEXT("=========================\n");
	return Header;
}

/** Shared handler for the async HTTP completion: parses the JSON reportId and forwards the result. */
static void LogUploadRequestComplete(FHttpRequestPtr HttpRequest, FHttpResponsePtr HttpResponse, bool bConnectedOk, FUTLogUploadCompleteDelegate OnComplete)
{
	FString ReportId;
	int32 ResponseCode = 0;

	if (HttpResponse.IsValid())
	{
		ResponseCode = HttpResponse->GetResponseCode();
	}

	if (bConnectedOk && HttpResponse.IsValid() && (ResponseCode == 200 || ResponseCode == 201))
	{
		TSharedPtr<FJsonObject> ResponseJson;
		TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(HttpResponse->GetContentAsString());
		if (FJsonSerializer::Deserialize(JsonReader, ResponseJson) && ResponseJson.IsValid())
		{
			if (!ResponseJson->TryGetStringField(TEXT("reportId"), ReportId))
			{
				// tolerate a couple of likely alternate spellings so a server-side rename
				// doesn't leave players without an id
				if (!ResponseJson->TryGetStringField(TEXT("reportID"), ReportId))
				{
					ResponseJson->TryGetStringField(TEXT("id"), ReportId);
				}
			}
		}

		if (!ReportId.IsEmpty())
		{
			UE_LOG(UT, Log, TEXT("ReportLog: upload succeeded, report id %s"), *ReportId);
			OnComplete.ExecuteIfBound(true, ReportId, ResponseCode);
			return;
		}

		UE_LOG(UT, Warning, TEXT("ReportLog: upload succeeded but no reportId in response: %s"), *HttpResponse->GetContentAsString().Left(256));
	}
	else if (HttpResponse.IsValid())
	{
		UE_LOG(UT, Warning, TEXT("ReportLog: upload failed (%d): %s"), ResponseCode, *HttpResponse->GetContentAsString().Left(256));
	}
	else
	{
		UE_LOG(UT, Warning, TEXT("ReportLog: upload failed, no response"));
	}

	OnComplete.ExecuteIfBound(false, FString(), ResponseCode);
}

FHttpRequestPtr FUTLogUploader::StartUpload(const FString& LogFilePath, const FString& PlayerText, const FString& NoteText, const FUTLogUploadCompleteDelegate& OnComplete, const FString& ExtraLeadingText)
{
	// Make sure the tail of a live log is actually on disk before we read it (harmless
	// when uploading a previous session's backup log).
	if (GLog != nullptr)
	{
		GLog->Flush();
	}

	const int64 LogFileSize = LogFilePath.IsEmpty() ? -1 : IFileManager::Get().FileSize(*LogFilePath);
	const int64 LogBytesToUpload = (LogFileSize > 0) ? FMath::Min<int64>(LogFileSize, MaxUploadLogBytes) : 0;

	// Robustness over completeness: a missing/unreadable log still produces a report --
	// the system-info header and the note are useful on their own.
	TArray<uint8> LogBytes;
	if (!ReadLogTail(LogFilePath, LogBytes))
	{
		LogBytes.Empty();
	}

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
	AppendUtf8(BuildSystemInfoHeader(PlayerText, NoteText, LogFilePath, LogFileSize, LogBytesToUpload));
	// Prepend the crash callstack (if any) so triage sees the fault without digging -- the log tail
	// below is the running log, which on a hard crash contains no callstack.
	if (!ExtraLeadingText.IsEmpty())
	{
		AppendUtf8(ExtraLeadingText);
		AppendUtf8(TEXT("\n"));
	}
	Body.Append(LogBytes);
	AppendUtf8(FString::Printf(TEXT("\r\n--%s--\r\n"), *Boundary));

	const FString RequestUrl = GetReportLogBaseUrl() + TEXT("/ut/api/logs");

	FHttpRequestPtr UploadRequest = FHttpModule::Get().CreateRequest();
	UploadRequest->SetVerb(TEXT("POST"));
	UploadRequest->SetURL(RequestUrl);
	// The lambda only captures the caller's completion delegate by value; callers bind that
	// weakly (CreateSP/CreateUObject) so a late callback into a destroyed owner is impossible.
	UploadRequest->OnProcessRequestComplete().BindLambda([OnComplete](FHttpRequestPtr HttpRequest, FHttpResponsePtr HttpResponse, bool bConnectedOk)
	{
		LogUploadRequestComplete(HttpRequest, HttpResponse, bConnectedOk, OnComplete);
	});
	UploadRequest->SetHeader(TEXT("Content-Type"), FString::Printf(TEXT("multipart/form-data; boundary=%s"), *Boundary));
	UploadRequest->SetContent(Body);

	if (!UploadRequest->ProcessRequest())
	{
		UE_LOG(UT, Warning, TEXT("ReportLog: failed to start upload to %s"), *RequestUrl);
		return FHttpRequestPtr();
	}

	UE_LOG(UT, Log, TEXT("ReportLog: uploading %d bytes to %s"), Body.Num(), *RequestUrl);
	return UploadRequest;
}
