// a simple generic input box that has a single text field, OK/Cancel buttons, and supports a filtering delegate
// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "SlateBasics.h"
#include "Widgets/Input/SComboBox.h"
#include "../Base/SUTDialogBase.h"

#if !UE_SERVER

class UNREALTOURNAMENT_API SUTLoginDialog : public SCompoundWidget
{
	SLATE_BEGIN_ARGS(SUTLoginDialog)
	{}
	SLATE_ARGUMENT(TWeakObjectPtr<class UUTLocalPlayer>, PlayerOwner)			
	SLATE_EVENT(FDialogResultDelegate, OnDialogResult)							

	SLATE_ARGUMENT(FString, UserIDText)
	SLATE_END_ARGS()

	/** needed for every widget */
	void Construct(const FArguments& InArgs);

	FString GetEpicID();
	FString GetPassword();
	void SetInitialFocus();

	void SetErrorText(FText NewErrorText);


protected:

	// The Dialog Result delegate
	FDialogResultDelegate OnDialogResult;

	/** Holds a reference to the SCanvas widget that makes up the dialog */
	TSharedPtr<SCanvas> Canvas;

	/** Holds a reference to the SOverlay that defines the content for this dialog */
	TSharedPtr<SOverlay> WindowContent;

	TSharedPtr<class SEditableTextBox> UserEditBox;
	TSharedPtr<class SEditableTextBox> PassEditBox;
	TSharedPtr<class SEditableTextBox> ServerEditBox;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> ServerComboBox;
	TSharedPtr<SRichTextBlock> ErrorText;

	/** Options shown in the Login Server dropdown: built-in presets, then remembered
	 *  custom servers (history), then "Custom...".  Labels/Urls are parallel arrays;
	 *  the final "Custom..." entry has an empty URL. */
	TArray<TSharedPtr<FString>> ServerPresetLabels;
	TArray<FString> ServerPresetUrls;

	/** The master server the client points at out of the box (no persisted override). */
	static FString GetDefaultMasterServerUrl();
	/** Rebuild the dropdown option arrays from the built-in presets + persisted history. */
	void RebuildServerOptions();
	/** Remember a custom master server (normalized, deduped, most recent first, capped). */
	void AddServerToHistory(const FString& InUrl);
	/** Remove a remembered custom master server (the per-row "x" button in the dropdown). */
	FReply OnRemoveServerFromHistory(FString Url);

	/** Index into the option arrays whose URL matches InUrl (after normalization), or INDEX_NONE. */
	int32 FindServerPresetIndex(const FString& InUrl) const;
	/** Label shown on the closed dropdown: the matching preset name, or "Custom..." */
	FText GetServerComboLabel() const;
	TSharedRef<SWidget> GenerateServerPresetWidget(TSharedPtr<FString> InItem);
	void OnServerPresetSelected(TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo);

	/** true while the password should be shown as plain text (eye toggle) */
	bool bShowPassword;

	FText GetLoginPhaseMessage() const;

	FReply OnNewAccountClick();
	FReply OnForgotPasswordClick();
	FReply OnCloseClick();
	FReply OnSignInClick();

	FReply OnTogglePasswordVisibility();
	bool IsPasswordMasked() const;
	FText GetPasswordToggleText() const;

	/** Resolve the master server URL the game is currently configured to use (override, then Mcp config, then fallback). */
	static FString GetConfiguredMasterServerUrl();
	/** Trim, add protocol if missing, strip trailing slashes. Returns empty for empty/whitespace input. */
	static FString NormalizeMasterServerUrl(const FString& InUrl);
	/** Persist the server edit box contents so GetServiceBaseUrl picks it up (empty clears the override). */
	void SaveMasterServerSetting();

	void OnTextCommited(const FText& NewText, ETextCommit::Type CommitType);

	FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent);
	virtual void Tick( const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime );

public:
	void BeginLogin();
	void EndLogin(bool bSuccessful);

private:
	TWeakObjectPtr<class UUTLocalPlayer> PlayerOwner;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyboardEvent) override;

	TSharedPtr<SVerticalBox> InfoBox;
	TSharedPtr<SVerticalBox> LoadingBox;
	EVisibility GetInfoVis() const;
	EVisibility GetLoadingVis() const;

	float LoginStartTime;
	float HideDelayTime;
	bool bRequestingClose;

	bool bIsLoggingIn;
};

#endif