// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "SUTLoginDialog.h"
#include "UnrealTournament.h"
#include "UTLocalPlayer.h"
#include "SUTMessageBoxDialog.h"
#include "../SUTStyle.h"
#include "Engine/UserInterfaceSettings.h"

#if !UE_SERVER

#include "SUTStyle.h"
#include "SlateBasics.h"
#include "SlateExtras.h"

const float MIN_LOGIN_VIEW_TIME=0.75f;

void SUTLoginDialog::Construct(const FArguments& InArgs)
{
	PlayerOwner = InArgs._PlayerOwner;

	bShowPassword = false;

	LoginStartTime = PlayerOwner->GetWorld()->GetRealTimeSeconds();
	HideDelayTime = 0.0f;

	checkSlow(PlayerOwner != NULL);
	FVector2D ViewportSize;
	PlayerOwner->ViewportClient->GetViewportSize(ViewportSize);

	FString UserID = InArgs._UserIDText;
	if (UserID.IsEmpty())
	{
		// Attempt to lookup the current user id.
		UserID = PlayerOwner->GetAccountName();
	}

	OnDialogResult = InArgs._OnDialogResult;

	// Build the Login Server dropdown options: built-in presets + remembered
	// custom servers + "Custom..." (which just moves focus to the edit box so
	// the user can type any server they like).
	RebuildServerOptions();

	// Default selection: the persisted override if set, otherwise the shipped
	// default (the public timiimit master server).  NOTE: this only affects the
	// login UI; FOnlineSubsystemUT::GetServiceBaseUrl keeps its own fallback.
	FString ConfiguredServerUrl;
	{
		FString Value;
		if (GConfig->GetString(TEXT("OnlineSubsystemUT"), TEXT("MasterServerOverride"), Value, GGameUserSettingsIni))
		{
			ConfiguredServerUrl = NormalizeMasterServerUrl(Value);
		}
		if (ConfiguredServerUrl.IsEmpty())
		{
			ConfiguredServerUrl = GetDefaultMasterServerUrl();
		}
	}
	int32 InitialPresetIndex = FindServerPresetIndex(ConfiguredServerUrl);
	if (InitialPresetIndex == INDEX_NONE)
	{
		InitialPresetIndex = ServerPresetLabels.Num() - 1; // Custom...
	}

	FVector2D DesignedRez(1920,1080);
	FVector2D DesignedSize(500, 800);
	FVector2D Pos = (DesignedRez * 0.5f) - (DesignedSize * 0.5f);
	ChildSlot
	.VAlign(VAlign_Fill)
	.HAlign(HAlign_Fill)
	[
		SAssignNew(Canvas, SCanvas)

		// We use a Canvas Slot to position and size the dialog.  
		+ SCanvas::Slot()
		.Position(Pos)
		.Size(DesignedSize)
		.VAlign(VAlign_Top)
		.HAlign(HAlign_Left)
		[
			// This is our primary overlay.  It controls all of the various elements of the dialog.  This is not
			// the content overlay.  This comes below.
			SNew(SOverlay)

			// this is the background image
			+ SOverlay::Slot()
			.VAlign(VAlign_Fill)
			.HAlign(HAlign_Fill)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(48)
					[
						SNew(SCanvas)
					]
				]
				+SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(DesignedSize.Y - 48)
					[
						SNew(SImage)
						.Image(SUTStyle::Get().GetBrush("UT.Login.Dialog.Background"))
					]
				]

			]

			// This will define a vertical box that holds the various components of the dialog box.
			+ SOverlay::Slot()
			.VAlign(VAlign_Fill)
			.HAlign(HAlign_Center)
			[
				SNew(SHorizontalBox)
				+SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.WidthOverride(110)
						.HeightOverride(126)
						[
							SNew(SImage)
							.Image(SUTStyle::Get().GetBrush("UT.Login.EpicLogo"))
						]
					]
				]
			]

			+SOverlay::Slot()
			.VAlign(VAlign_Fill)
			.HAlign(HAlign_Center)
			[
				SAssignNew(InfoBox,SVerticalBox)
				.Visibility(this, &SUTLoginDialog::GetInfoVis)
				+ SVerticalBox::Slot()
				.Padding(10.0f,150.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("Login","TeaserText","Enter the Field of Battle!"))
					.TextStyle(SUTStyle::Get(), "UT.Login.TextStyle")
				]

				// User Name

				+SVerticalBox::Slot()
				.Padding(10.0f, 28.0f,10.0f,0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(425.0f)
						.HeightOverride(80.0)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()
							.VAlign(VAlign_Fill)
							[
								SNew(SImage)
								.Image(SUTStyle::Get().GetBrush("UT.Login.Editbox.Background"))
							]
							+ SOverlay::Slot()
							.VAlign(VAlign_Bottom)
							[
								SNew(SVerticalBox)
								+SVerticalBox::Slot()
								.Padding(10.0f,0.0f,10.0f,0.0f)
								.AutoHeight()
								[
									SAssignNew(UserEditBox, SEditableTextBox)
									.MinDesiredWidth(425)
									.Text(FText::FromString(UserID))
									.SelectAllTextWhenFocused(true)
									.Style(SUTStyle::Get(), "UT.Login.Editbox")
								]
							]
							+ SOverlay::Slot()
							.VAlign(VAlign_Top)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot()
								.Padding(10.0f, 0.0f, 10.0f, 0.0f)
								.AutoHeight()
								[
									SNew(STextBlock)
									.Text(NSLOCTEXT("Login", "EmailUsername", "Email / Username"))
									.TextStyle(SUTStyle::Get(), "UT.Login.Label.TextStyle")
								]
							]
						]
					]
				]

				// Error Message
				+SVerticalBox::Slot()
				.Padding(10.0f, 0.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.HAlign(HAlign_Center)
					.Padding(10.0f,0.0f,10.f,0.0f)
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(DesignedSize.X * 0.9)
						[
							SAssignNew(ErrorText, SRichTextBlock)
							.TextStyle(SUTStyle::Get(), "UT.Login.Error.TextStyle")
							.Justification(ETextJustify::Center)
							.DecoratorStyleSet( &SUTStyle::Get() )
							.AutoWrapText( true )
							.WrapTextAt(DesignedSize.X * 0.7)
							.Text(FText::GetEmpty())
						]
					]
				]

				// Password

				+SVerticalBox::Slot()
				.Padding(10.0f, 24.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(425.0f)
						.HeightOverride(80.0)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()
							.VAlign(VAlign_Fill)
							[
								SNew(SImage)
								.Image(SUTStyle::Get().GetBrush("UT.Login.Editbox.Background"))
							]
							+ SOverlay::Slot()
							.VAlign(VAlign_Bottom)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot()
								.Padding(10.0f, 0.0f, 10.0f, 0.0f)
								.AutoHeight()
								[
									SAssignNew(PassEditBox, SEditableTextBox)
									.IsPassword(this, &SUTLoginDialog::IsPasswordMasked)
									.OnTextCommitted(this, &SUTLoginDialog::OnTextCommited)
									.SelectAllTextWhenFocused(true)
									.MinDesiredWidth(425)
									.Style(SUTStyle::Get(), "UT.Login.Editbox")
								]
							]
							+ SOverlay::Slot()
							.VAlign(VAlign_Top)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot()
								.Padding(10.0f, 0.0f, 10.0f, 0.0f)
								.AutoHeight()
								[
									SNew(STextBlock)
									.Text(NSLOCTEXT("Login", "Password", "Password"))
									.TextStyle(SUTStyle::Get(), "UT.Login.Label.TextStyle")
								]
							]

							// show/hide password "eye" toggle
							+ SOverlay::Slot()
							.VAlign(VAlign_Top)
							.HAlign(HAlign_Right)
							[
								SNew(SButton)
								.ButtonStyle(SUTStyle::Get(), "UT.Login.EmptyButton")
								.OnClicked(this, &SUTLoginDialog::OnTogglePasswordVisibility)
								.ContentPadding(FMargin(10.0f, 0.0f, 10.0f, 0.0f))
								[
									SNew(STextBlock)
									.Text(this, &SUTLoginDialog::GetPasswordToggleText)
									.TextStyle(SUTStyle::Get(), "UT.Login.EmptyButton.TextStyle")
								]
							]
						]
					]
				]


				// Password Recovery

				+SVerticalBox::Slot()
				.Padding(10.0f, 0.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SVerticalBox)
						+SVerticalBox::Slot()
						.HAlign(HAlign_Right)
						[
							SNew(SButton)
							.ButtonStyle(SUTStyle::Get(), "UT.Login.EmptyButton")
							.OnClicked(this, &SUTLoginDialog::OnForgotPasswordClick)
							.ContentPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f))
							[
								SNew(STextBlock)
								.Text(NSLOCTEXT("Login", "PasswordRecovery", "Forgot Your Password?"))
								.TextStyle(SUTStyle::Get(), "UT.Login.EmptyButton.TextStyle")
							]
						]
					]
				]

				// Login Server

				+SVerticalBox::Slot()
				.Padding(10.0f, 12.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(425.0f)
						.HeightOverride(80.0)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()
							.VAlign(VAlign_Fill)
							[
								SNew(SImage)
								.Image(SUTStyle::Get().GetBrush("UT.Login.Editbox.Background"))
							]
							+ SOverlay::Slot()
							.VAlign(VAlign_Bottom)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot()
								.Padding(10.0f, 0.0f, 10.0f, 0.0f)
								.AutoHeight()
								[
									SAssignNew(ServerEditBox, SEditableTextBox)
									.Text(FText::FromString(ConfiguredServerUrl))
									.OnTextCommitted(this, &SUTLoginDialog::OnTextCommited)
									.SelectAllTextWhenFocused(true)
									.MinDesiredWidth(425)
									.Style(SUTStyle::Get(), "UT.Login.Editbox")
								]
							]
							+ SOverlay::Slot()
							.VAlign(VAlign_Top)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot()
								.Padding(10.0f, 0.0f, 10.0f, 0.0f)
								.AutoHeight()
								[
									SNew(STextBlock)
									.Text(NSLOCTEXT("Login", "LoginServer", "Login Server"))
									.TextStyle(SUTStyle::Get(), "UT.Login.Label.TextStyle")
								]
							]

							// dropdown of known master servers; picking one fills the
							// edit box below, "Custom..." leaves it editable as-is
							+ SOverlay::Slot()
							.VAlign(VAlign_Top)
							.HAlign(HAlign_Right)
							[
								SAssignNew(ServerComboBox, SComboBox<TSharedPtr<FString>>)
								.ComboBoxStyle(SUTStyle::Get(), "UT.ComboBox")
								.OptionsSource(&ServerPresetLabels)
								.InitiallySelectedItem(ServerPresetLabels[InitialPresetIndex])
								.OnGenerateWidget(this, &SUTLoginDialog::GenerateServerPresetWidget)
								.OnSelectionChanged(this, &SUTLoginDialog::OnServerPresetSelected)
								.Content()
								[
									SNew(STextBlock)
									.Text(this, &SUTLoginDialog::GetServerComboLabel)
									.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Small")
									.ColorAndOpacity(FLinearColor::Black)
								]
							]
						]
					]
				]

				// Sign Button

				+SVerticalBox::Slot()
				.Padding(10.0f, 20.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(390.0f)
						.HeightOverride(56.0)
						[
							SNew(SButton)
							.ButtonStyle(SUTStyle::Get(), "UT.Login.Button")
							.OnClicked(this, &SUTLoginDialog::OnSignInClick)
							.ContentPadding(FMargin(25.0, 0.0, 25.0, 5.0))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot()
								.VAlign(VAlign_Center)
								.HAlign(HAlign_Center)
								[
									SNew(STextBlock)
									.Text(NSLOCTEXT("Login", "LoginButtonText", "Sign In"))
									.TextStyle(SUTStyle::Get(), "UT.Login.Button.TextStyle")
								]
							]
						]
					]
				]

				+SVerticalBox::Slot()
				.AutoHeight()
				.Padding(10.0f, 16.0f, 10.0f, 0.0f)
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						//.ButtonStyle(SUTStyle::Get(), "UT.Login.EmptyButton")
						.ButtonStyle(SUTStyle::Get(), "UT.Login.Button")
						.OnClicked(this, &SUTLoginDialog::OnCloseClick)
						.ContentPadding(FMargin(10.0f, 0.0f, 10.0f, 0.0f))
						[
							SNew(STextBlock)
							.Text(NSLOCTEXT("Login", "PlayOffline", "Play Offline"))
							.TextStyle(SUTStyle::Get(), "UT.Login.Offline.TextStyle")
						]
					]
				]
			]
			+SOverlay::Slot()
			.VAlign(VAlign_Fill)
			.HAlign(HAlign_Center)
			[
				SAssignNew(LoadingBox,SVerticalBox)
				.Visibility(this, &SUTLoginDialog::GetLoadingVis)
				+ SVerticalBox::Slot()
				.Padding(10.0f,150.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("Login","TeaserText","Enter the Field of Battle!"))
					.TextStyle(SUTStyle::Get(), "UT.Login.TextStyle")
				]
				+ SVerticalBox::Slot()
				.Padding(10.0f,150.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(this, &SUTLoginDialog::GetLoginPhaseMessage)
					.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Medium.Link")
				]
				+ SVerticalBox::Slot()
				.Padding(10.0f,150.0f, 10.0f, 0.0f)
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SThrobber)
				]

			]
		]
	];

}
void SUTLoginDialog::SetInitialFocus()
{
	if (UserEditBox->GetText().IsEmpty())
	{
		FSlateApplication::Get().SetKeyboardFocus(UserEditBox, EFocusCause::SetDirectly);
	}
	else
	{
		FSlateApplication::Get().SetKeyboardFocus(PassEditBox, EFocusCause::SetDirectly);
	}

}


FString SUTLoginDialog::GetEpicID()
{
	return UserEditBox->GetText().ToString();
}

FString SUTLoginDialog::GetPassword()
{
	return PassEditBox->GetText().ToString();
}


FReply SUTLoginDialog::OnNewAccountClick()
{
	FString Error;
	FPlatformProcess::LaunchURL(TEXT("https://forums.unrealtournament.com/download.php?return=http://www.unrealtournament.com"), NULL, &Error);
	if (Error.Len() > 0)
	{
		PlayerOwner->MessageBox(NSLOCTEXT("SUTMenuBase", "HTTPBrowserError", "Error Launching Browser"), FText::FromString(Error));
	}
	return FReply::Handled(); 
}

FReply SUTLoginDialog::OnForgotPasswordClick()
{
	// Accounts are owned by the UT4MasterServer, so send the user to its web
	// frontend for account management / password recovery.  Keep the setting in
	// sync with whatever the user typed in the Login Server box.
	SaveMasterServerSetting();

	FString BaseUrl = GetConfiguredMasterServerUrl();

	// The master server REST API and its web frontend are separate containers.
	// By convention the API listens on :5000 and the web frontend on :5001;
	// otherwise (e.g. a reverse-proxied public instance) the web frontend is
	// served from the same base URL.
	FString WebUrl = BaseUrl;
	if (WebUrl.EndsWith(TEXT(":5000")))
	{
		WebUrl = WebUrl.LeftChop(5) + TEXT(":5001");
	}
	WebUrl += TEXT("/");

	UE_LOG(UT, Warning, TEXT("Opening master server account page: %s"), *WebUrl);

	FString Error;
	FPlatformProcess::LaunchURL(*WebUrl, NULL, &Error);
	if (Error.Len() > 0)
	{
		PlayerOwner->MessageBox(NSLOCTEXT("SUTMenuBase", "HTTPBrowserError", "Error Launching Browser"),FText::FromString(Error) );
	}
	return FReply::Handled();
}

FReply SUTLoginDialog::OnTogglePasswordVisibility()
{
	bShowPassword = !bShowPassword;
	return FReply::Handled();
}

bool SUTLoginDialog::IsPasswordMasked() const
{
	return !bShowPassword;
}

FText SUTLoginDialog::GetPasswordToggleText() const
{
	return bShowPassword
		? NSLOCTEXT("Login", "HidePassword", "Hide")
		: NSLOCTEXT("Login", "ShowPassword", "Show");
}

FString SUTLoginDialog::NormalizeMasterServerUrl(const FString& InUrl)
{
	FString Url = InUrl.TrimStartAndEnd();
	if (Url.IsEmpty())
	{
		return Url;
	}
	if (!Url.Contains(TEXT("://")))
	{
		Url = TEXT("http://") + Url;
	}
	while (Url.EndsWith(TEXT("/")))
	{
		Url.LeftChopInline(1);
	}
	return Url;
}

FString SUTLoginDialog::GetConfiguredMasterServerUrl()
{
	// 1) The user's persisted override (what the Login Server box writes).
	FString Value;
	if (GConfig->GetString(TEXT("OnlineSubsystemUT"), TEXT("MasterServerOverride"), Value, GGameUserSettingsIni))
	{
		Value = NormalizeMasterServerUrl(Value);
		if (!Value.IsEmpty())
		{
			return Value;
		}
	}

	// 2) The shipped Mcp config (mirrors FOnlineSubsystemUT::GetServiceBaseUrl).
	FString Domain, Protocol = TEXT("https");
	GConfig->GetString(TEXT("OnlineSubsystemMcp.AccountServiceMcp"), TEXT("Domain"), Domain, GEngineIni);
	GConfig->GetString(TEXT("OnlineSubsystemMcp.AccountServiceMcp"), TEXT("Protocol"), Protocol, GEngineIni);
	if (Domain.IsEmpty())
	{
		// 3) Same fallback as the online subsystem.
		return GetDefaultMasterServerUrl();
	}
	return FString::Printf(TEXT("%s://%s"), *Protocol, *Domain);
}

void SUTLoginDialog::SaveMasterServerSetting()
{
	if (!ServerEditBox.IsValid())
	{
		return;
	}

	FString Entered = NormalizeMasterServerUrl(ServerEditBox->GetText().ToString());
	if (Entered.IsEmpty())
	{
		// Clearing the field removes the override so the shipped config applies again.
		GConfig->RemoveKey(TEXT("OnlineSubsystemUT"), TEXT("MasterServerOverride"), GGameUserSettingsIni);
	}
	else
	{
		GConfig->SetString(TEXT("OnlineSubsystemUT"), TEXT("MasterServerOverride"), *Entered, GGameUserSettingsIni);
	}
	GConfig->Flush(false, GGameUserSettingsIni);

	// Reflect the normalized value back into the box.
	ServerEditBox->SetText(FText::FromString(Entered));

	// Remember custom servers so they show up in the dropdown next time.
	if (!Entered.IsEmpty())
	{
		AddServerToHistory(Entered);
	}
}

FString SUTLoginDialog::GetDefaultMasterServerUrl()
{
	// Release default: the UT4 hub master server. Self-hosters / other masters are
	// chosen via the Login Server box (MasterServerOverride in GameUserSettings.ini).
	return TEXT("https://ut4.pick.haus");
}

void SUTLoginDialog::RebuildServerOptions()
{
	static const int32 MaxServerHistory = 8;

	ServerPresetLabels.Empty();
	ServerPresetUrls.Empty();

	// Built-in master servers.
	ServerPresetLabels.Add(MakeShareable(new FString(TEXT("UT4 Hub"))));
	ServerPresetUrls.Add(GetDefaultMasterServerUrl());
	ServerPresetLabels.Add(MakeShareable(new FString(TEXT("timiimit"))));
	ServerPresetUrls.Add(TEXT("https://ut4.timiimit.com"));
	ServerPresetLabels.Add(MakeShareable(new FString(TEXT("Local"))));
	ServerPresetUrls.Add(TEXT("http://127.0.0.1:5000"));

	// Remembered custom servers, most recent first.  FindServerPresetIndex
	// searches the growing arrays, so this also dedupes against the built-ins
	// and against earlier (more recent) history entries.
	TArray<FString> History;
	GConfig->GetArray(TEXT("OnlineSubsystemUT"), TEXT("MasterServerHistory"), History, GGameUserSettingsIni);
	int32 NumAdded = 0;
	for (const FString& RawEntry : History)
	{
		if (NumAdded >= MaxServerHistory)
		{
			break;
		}
		FString Entry = NormalizeMasterServerUrl(RawEntry);
		if (Entry.IsEmpty() || FindServerPresetIndex(Entry) != INDEX_NONE)
		{
			continue;
		}
		FString Label = Entry;
		Label.RemoveFromStart(TEXT("http://"));
		Label.RemoveFromStart(TEXT("https://"));
		ServerPresetLabels.Add(MakeShareable(new FString(Label)));
		ServerPresetUrls.Add(Entry);
		NumAdded++;
	}

	// Always last: lets the user type a brand-new server into the edit box.
	ServerPresetLabels.Add(MakeShareable(new FString(TEXT("Custom..."))));
	ServerPresetUrls.Add(FString());

	if (ServerComboBox.IsValid())
	{
		ServerComboBox->RefreshOptions();
	}
}

void SUTLoginDialog::AddServerToHistory(const FString& InUrl)
{
	static const int32 MaxServerHistory = 8;

	FString Url = NormalizeMasterServerUrl(InUrl);
	if (Url.IsEmpty() ||
		Url.Equals(GetDefaultMasterServerUrl(), ESearchCase::IgnoreCase) ||
		Url.Equals(TEXT("https://ut4.timiimit.com"), ESearchCase::IgnoreCase) ||
		Url.Equals(TEXT("http://127.0.0.1:5000"), ESearchCase::IgnoreCase))
	{
		// The built-in presets are always in the dropdown - only remember custom servers.
		return;
	}

	TArray<FString> History;
	GConfig->GetArray(TEXT("OnlineSubsystemUT"), TEXT("MasterServerHistory"), History, GGameUserSettingsIni);

	// Most recent first, deduped case-insensitively, capped.
	TArray<FString> NewHistory;
	NewHistory.Add(Url);
	for (const FString& RawEntry : History)
	{
		if (NewHistory.Num() >= MaxServerHistory)
		{
			break;
		}
		FString Entry = NormalizeMasterServerUrl(RawEntry);
		if (!Entry.IsEmpty() &&
			!NewHistory.ContainsByPredicate([&Entry](const FString& Existing) { return Existing.Equals(Entry, ESearchCase::IgnoreCase); }))
		{
			NewHistory.Add(Entry);
		}
	}

	GConfig->SetArray(TEXT("OnlineSubsystemUT"), TEXT("MasterServerHistory"), NewHistory, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);

	// Reflect the new entry in the open dropdown right away.
	RebuildServerOptions();
}

int32 SUTLoginDialog::FindServerPresetIndex(const FString& InUrl) const
{
	FString Normalized = NormalizeMasterServerUrl(InUrl);
	for (int32 i = 0; i < ServerPresetUrls.Num(); i++)
	{
		if (!ServerPresetUrls[i].IsEmpty() && ServerPresetUrls[i].Equals(Normalized, ESearchCase::IgnoreCase))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

FText SUTLoginDialog::GetServerComboLabel() const
{
	if (ServerEditBox.IsValid())
	{
		int32 Index = FindServerPresetIndex(ServerEditBox->GetText().ToString());
		if (Index != INDEX_NONE)
		{
			return FText::FromString(*ServerPresetLabels[Index]);
		}
	}
	return FText::FromString(*ServerPresetLabels.Last());
}

TSharedRef<SWidget> SUTLoginDialog::GenerateServerPresetWidget(TSharedPtr<FString> InItem)
{
	// The two built-in presets come first and "Custom..." is always last -
	// anything in between is a removable history entry.
	static const int32 NumBuiltInServerPresets = 2;
	const int32 Index = ServerPresetLabels.Find(InItem);
	const bool bIsHistoryEntry = (Index >= NumBuiltInServerPresets) && (Index != INDEX_NONE) && !ServerPresetUrls[Index].IsEmpty();

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(*InItem.Get()))
			.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Small")
			.ColorAndOpacity(FLinearColor::Black)
		];

	if (bIsHistoryEntry)
	{
		// small "x" that deletes this entry from the saved history without selecting it
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(12.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonStyle(SUTStyle::Get(), "UT.Login.EmptyButton")
			.ContentPadding(FMargin(4.0f, 0.0f))
			.OnClicked(this, &SUTLoginDialog::OnRemoveServerFromHistory, ServerPresetUrls[Index])
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("x")))
				.TextStyle(SUTStyle::Get(), "UT.Font.NormalText.Small")
				.ColorAndOpacity(FLinearColor(0.35f, 0.0f, 0.0f))
			]
		];
	}

	// White rows with dark text so the dropdown matches the white login panel.
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor::White)
		.Padding(FMargin(8.0f, 5.0f))
		[
			Row
		];
}

FReply SUTLoginDialog::OnRemoveServerFromHistory(FString Url)
{
	const FString Normalized = NormalizeMasterServerUrl(Url);

	TArray<FString> History;
	GConfig->GetArray(TEXT("OnlineSubsystemUT"), TEXT("MasterServerHistory"), History, GGameUserSettingsIni);
	History.RemoveAll([this, &Normalized](const FString& Entry)
	{
		return NormalizeMasterServerUrl(Entry).Equals(Normalized, ESearchCase::IgnoreCase);
	});
	GConfig->SetArray(TEXT("OnlineSubsystemUT"), TEXT("MasterServerHistory"), History, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);

	// Update the open dropdown in place.
	RebuildServerOptions();
	return FReply::Handled();
}

void SUTLoginDialog::OnServerPresetSelected(TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo)
{
	if (!NewSelection.IsValid() || !ServerEditBox.IsValid())
	{
		return;
	}

	int32 Index = ServerPresetLabels.Find(NewSelection);
	if (Index != INDEX_NONE && !ServerPresetUrls[Index].IsEmpty())
	{
		// Preset: replace the edit box contents outright and persist so the
		// next login request resolves against it.
		ServerEditBox->SetText(FText::FromString(ServerPresetUrls[Index]));
		SaveMasterServerSetting();
	}
	else if (SelectInfo != ESelectInfo::Direct)
	{
		// Custom...: keep whatever is in the box and let the user edit it.
		FSlateApplication::Get().SetKeyboardFocus(ServerEditBox, EFocusCause::SetDirectly);
	}
}

FReply SUTLoginDialog::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		OnCloseClick();
	}

	return FReply::Unhandled();
}


FReply SUTLoginDialog::OnCloseClick()
{
	PlayerOwner->ClearPendingLoginUserName();
	PlayerOwner->bPlayingOffline = true;
	PlayerOwner->LoginPhase = ELoginPhase::Offline;
	PlayerOwner->CloseAuth();
	
	return FReply::Handled();
}


void SUTLoginDialog::OnTextCommited(const FText& NewText, ETextCommit::Type CommitType)
{
	if (CommitType == ETextCommit::OnEnter)
	{
		OnSignInClick();
	}
} 

FReply SUTLoginDialog::OnSignInClick()
{
	// Persist the master server choice BEFORE the login request fires so
	// FOnlineSubsystemUT::GetServiceBaseUrl resolves against it.
	SaveMasterServerSetting();

	if ( GetEpicID() != TEXT("") && GetPassword() != TEXT("") )
	{
		PlayerOwner->AttemptLogin();
	}

	return FReply::Handled();
}


FReply SUTLoginDialog::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Tab)
	{
		if ( UserEditBox->HasKeyboardFocus() )
		{
			FSlateApplication::Get().SetKeyboardFocus(PassEditBox, EFocusCause::SetDirectly);
		}
		else if ( PassEditBox->HasKeyboardFocus() )
		{
			FSlateApplication::Get().SetKeyboardFocus(ServerEditBox, EFocusCause::SetDirectly);
		}
		else
		{
			FSlateApplication::Get().SetKeyboardFocus(UserEditBox, EFocusCause::SetDirectly);
		}
	}
	return FReply::Handled();


}

EVisibility SUTLoginDialog::GetInfoVis() const
{
	return (PlayerOwner.IsValid() && PlayerOwner->LoginPhase == ELoginPhase::InDialog) ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SUTLoginDialog::GetLoadingVis() const
{
	return (PlayerOwner.IsValid() && PlayerOwner->LoginPhase == ELoginPhase::InDialog ) ? EVisibility::Collapsed : EVisibility::Visible;
}


void SUTLoginDialog::SetErrorText(FText NewErrorText)
{
	// Parse out the error text.

	FString ErrorAsString = NewErrorText.ToString();
	int32 ErrorCodePos = INDEX_NONE;
	if ( ErrorAsString.FindLastChar(TEXT('='),ErrorCodePos) )
	{
		ErrorAsString.RemoveAt(0,ErrorCodePos+1);
		ErrorAsString = ErrorAsString.TrimStartAndEnd();
		if ( ErrorAsString == TEXT("18031") )
		{
			NewErrorText = NSLOCTEXT("SUTLoginDialog","BadCredentials","The Username or Password you have entered was not found.");
		}
	}

	ErrorText->SetText(NewErrorText);
}

void SUTLoginDialog::BeginLogin()
{
	bIsLoggingIn = true;
	LoginStartTime = PlayerOwner->GetWorld()->GetRealTimeSeconds();
}

void SUTLoginDialog::Tick( const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime )
{
	// Failsafe
	if (PlayerOwner->LoginPhase == ELoginPhase::Offline || PlayerOwner->LoginPhase == ELoginPhase::LoggedIn)
	{
		UE_LOG(UT,Log,TEXT("Login Required the failsafe! %i"), int32(PlayerOwner->LoginPhase));
		EndLogin(true);
	}
	else if (bRequestingClose)
	{
		HideDelayTime -= InDeltaTime;
		if (HideDelayTime <= 0.0f)
		{
			PlayerOwner->CloseAuth();
		}
	}
}

void SUTLoginDialog::EndLogin(bool bClose)
{
	if (bClose)
	{
		float LogoutTime = PlayerOwner->GetWorld()->GetRealTimeSeconds();
		if (LogoutTime - LoginStartTime < MIN_LOGIN_VIEW_TIME)
		{
			bRequestingClose = true;
			HideDelayTime = MIN_LOGIN_VIEW_TIME - (LogoutTime - LoginStartTime);
		}
		else
		{
			PlayerOwner->CloseAuth();
		}
	}
	else
	{
		bIsLoggingIn = false;
	}
}

FText SUTLoginDialog::GetLoginPhaseMessage() const
{
	if (PlayerOwner.IsValid())
	{
		if (PlayerOwner->LoginPhase == ELoginPhase::NotLoggedIn)
		{
			return NSLOCTEXT("Login","LoadingNotLoggedIn",".. Awaiting Authentication .. ");
		}
		else if (PlayerOwner->LoginPhase == ELoginPhase::Offline)
		{
			return NSLOCTEXT("Login","LoadingOffline",".. Offline .. ");
		}
		else if (PlayerOwner->LoginPhase == ELoginPhase::Auth)
		{
			return NSLOCTEXT("Login","LoadingAuth",".. Looking up Account .. ");
		}
		else if (PlayerOwner->LoginPhase == ELoginPhase::GettingProfile)
		{
			return NSLOCTEXT("Login","LoadingProifile",".. Loading Settings .. ");
		}
		else if (PlayerOwner->LoginPhase == ELoginPhase::GettingProgression)
		{
			return NSLOCTEXT("Login","LoadingProgression",".. Loading Progression .. ");
		}
		else if (PlayerOwner->LoginPhase == ELoginPhase::GettingMMR)
		{
			return NSLOCTEXT("Login","LoadingMMR",".. Loading MMR .. ");
		}
		else if (PlayerOwner->LoginPhase == ELoginPhase::GettingTitleUpdate)
		{
			return NSLOCTEXT("Login","LoadingMMR",".. Receiving Title Update .. ");
		}
		else if (PlayerOwner->LoginPhase == ELoginPhase::LoggedIn)
		{
			return NSLOCTEXT("Login","LoadingLoggedIn",".. Finalizing .. ");
		}
	}

	return NSLOCTEXT("Login","Loading",".. Contact Epic .. ");
}



#endif