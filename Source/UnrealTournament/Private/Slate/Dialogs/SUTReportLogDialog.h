// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "SlateBasics.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "../Base/SUTDialogBase.h"

#if !UE_SERVER

/**
 *	"Report a Bug" dialog.  Lets the player describe a problem, then uploads the tail of the
 *	current UnrealTournament.log (with a system-info header prepended) to the master server
 *	via the shared FUTLogUploader.  On success the server's report id is shown so the player
 *	can quote it when asking for help.
 **/
class UNREALTOURNAMENT_API SUTReportLogDialog : public SUTDialogBase
{
public:
	SLATE_BEGIN_ARGS(SUTReportLogDialog)
	: _DialogTitle(NSLOCTEXT("SUTReportLogDialog","Title","REPORT A BUG"))
	, _DialogSize(FVector2D(1200, 900))
	, _bDialogSizeIsRelative(false)
	, _DialogPosition(FVector2D(0.5f,0.5f))
	, _DialogAnchorPoint(FVector2D(0.5f,0.5f))
	, _ContentPadding(FVector2D(10.0f, 5.0f))
	, _ButtonMask(UTDIALOG_BUTTON_CANCEL)
	{}
	SLATE_ARGUMENT(TWeakObjectPtr<class UUTLocalPlayer>, PlayerOwner)
	SLATE_ARGUMENT(FText, DialogTitle)
	SLATE_ARGUMENT(FVector2D, DialogSize)
	SLATE_ARGUMENT(bool, bDialogSizeIsRelative)
	SLATE_ARGUMENT(FVector2D, DialogPosition)
	SLATE_ARGUMENT(FVector2D, DialogAnchorPoint)
	SLATE_ARGUMENT(FVector2D, ContentPadding)
	SLATE_ARGUMENT(uint16, ButtonMask)
	SLATE_EVENT(FDialogResultDelegate, OnDialogResult)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual TSharedPtr<SWidget> GetBestWidgetToFocus() override;

protected:

	// Simple state machine for the dialog.
	enum EReportLogUploadState
	{
		REPORTLOG_Editing,
		REPORTLOG_Uploading,
		REPORTLOG_Done,
		REPORTLOG_Failed,
	};

	EReportLogUploadState UploadState;

	/** Optional "your name / contact" line. */
	TSharedPtr<SEditableTextBox> NameEditBox;

	/** "Describe the problem" text. */
	TSharedPtr<SMultiLineEditableTextBox> NoteEditBox;

	/** The SEND button (lives in the custom button bar, left of CANCEL). */
	TSharedPtr<SButton> SendButton;

	/** The in-flight upload request.  Held so CANCEL can abort it. */
	FHttpRequestPtr UploadRequest;

	/** Log file that will be / was uploaded. */
	FString LogFilePath;
	int64 LogFileSize;
	int64 LogBytesToUpload;

	/** Total size of the multipart body and how much has been sent (for progress display). */
	uint64 UploadTotalBytes;
	uint64 UploadSentBytes;

	/** Report id returned by the server on success. */
	FString ReportId;

	/** Error text shown when the upload fails. */
	FText UploadErrorText;

	virtual TSharedRef<class SWidget> BuildCustomButtonBar() override;
	virtual FReply OnButtonClick(uint16 ButtonID) override;

	FReply OnSendClicked();

	/** FUTLogUploader completion (bound weakly via CreateSP). */
	void UploadComplete(bool bSucceeded, const FString& InReportId, int32 ResponseCode);
	void UploadRequestProgress(FHttpRequestPtr InHttpRequest, uint64 NumBytesSent, uint64 NumBytesRecv);

	/** Finds the log file to send (via FUTLogUploader) and caches its path/size.  Returns true if one was found. */
	bool FindLogFile();

	FText GetSummaryText() const;
	FText GetStatusText() const;
	FText GetReportIdText() const;
	EVisibility GetReportIdVisibility() const;
};

#endif
