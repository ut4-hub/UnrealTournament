// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"

/**
 *	Completion callback for FUTLogUploader::StartUpload().
 *		bSucceeded   - true when the server accepted the report (HTTP 200/201) AND returned a report id.
 *		ReportId     - the server-assigned report id (empty on failure, or when the server returned none).
 *		ResponseCode - the HTTP response code (0 when no response was received at all).
 *
 *	NOTE: bind this weakly (CreateSP for Slate widgets, CreateUObject/CreateWeakLambda for UObjects) so an
 *	in-flight upload can never call back into a destroyed owner.  A plain CreateLambda capturing nothing
 *	dangerous (e.g. just logging) is fine for fire-and-forget callers.
 **/
DECLARE_DELEGATE_ThreeParams(FUTLogUploadCompleteDelegate, bool /*bSucceeded*/, const FString& /*ReportId*/, int32 /*ResponseCode*/);

/**
 *	Headless "upload a game log to the bug-report backend" utility.  Builds the same
 *	multipart/form-data POST to {Base}/ut/api/logs that the "Report a Bug" dialog
 *	(SUTReportLogDialog) sends: fields `player` and `note` plus a `log` file part consisting of
 *	a system-info header followed by (at most the last MaxUploadLogBytes of) the given log file.
 *
 *	Usable with no UI at all -- e.g. auto-reporting the previous session's log after a crash.
 **/
class UNREALTOURNAMENT_API FUTLogUploader
{
public:
	/** Only the tail of the log matters for diagnosing a problem; uploads are capped at this many bytes. */
	static const int64 MaxUploadLogBytes;

	/**
	 *	Resolves the base URL of the server that receives bug reports.  Mirrors the resolution
	 *	order FOnlineSubsystemUT::GetServiceBaseUrl() uses for the master server so reports go
	 *	to the backend the player is actually connected to, with a [UTLogReport] override on top:
	 *		1. [UTLogReport] ServerURL in Game.ini (explicit override for this feature)
	 *		2. [OnlineSubsystemUT] MasterServerOverride in GameUserSettings.ini (user-entered master server)
	 *		3. [OnlineSubsystemMcp.GameServiceMcp] Domain/Protocol in Engine.ini (shipped master server config)
	 *		4. hardcoded default
	 **/
	static FString GetReportLogBaseUrl();

	/**
	 *	Finds the log file the running session is writing (normally Saved/Logs/UnrealTournament.log,
	 *	falling back to the newest *.log for secondary instances).  Returns false if none was found.
	 **/
	static bool FindLiveLogFile(FString& OutLogFilePath, int64& OutLogFileSize);

	/**
	 *	Finds the PREVIOUS session's log: the newest <ProjectName>-backup-*.log the engine created in
	 *	Saved/Logs when it rotated the old log at startup.  Returns false if none was found.
	 **/
	static bool FindPreviousSessionLogFile(FString& OutLogFilePath);

	/**
	 *	Finds the most recent engine crash-report folder (Saved/Crashes/{Crash,Ensure}Report-*) and
	 *	extracts a human-readable diagnostic block from its CrashContext.runtime-xml: the error/assertion
	 *	message and the symbolicated <CallStack>.  This is the callstack the engine writes to a SEPARATE
	 *	file on a hard crash -- it never reaches UnrealTournament.log, so the uploaded log tail alone has
	 *	no callstack.  Returns false (and leaves OutCrashText empty) when no crash folder / callstack is
	 *	found.  Safe to call with no crash present.
	 **/
	static bool FindPreviousSessionCrashContext(FString& OutCrashText);

	/**
	 *	Starts an async upload of the given log file (plus optional player/note fields).  Flushes GLog
	 *	first so a live log's tail is on disk.  A missing/unreadable log is tolerated -- the report is
	 *	still sent with just the system-info header (robustness over completeness).
	 *
	 *	ExtraLeadingText, when non-empty, is written into the uploaded `log` part immediately after the
	 *	system-info header and before the log tail -- used to prepend the crash callstack so a single
	 *	`cat` of the stored report shows the fault up front.
	 *
	 *	Returns the in-flight request (so callers can CancelRequest() or bind a progress delegate), or
	 *	an invalid pointer if the request could not even be started.  The HTTP manager keeps the request
	 *	alive until it completes, so fire-and-forget callers may ignore the return value.
	 **/
	static FHttpRequestPtr StartUpload(const FString& LogFilePath, const FString& PlayerText, const FString& NoteText, const FUTLogUploadCompleteDelegate& OnComplete, const FString& ExtraLeadingText = FString());
};
