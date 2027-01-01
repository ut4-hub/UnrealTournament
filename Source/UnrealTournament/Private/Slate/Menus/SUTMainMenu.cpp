// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "SUTMainMenu.h"
#include "UnrealTournament.h"
#include "UTLocalPlayer.h"
#include "SlateBasics.h"
#include "Slate/SlateGameResources.h"
#include "../SUWindowsStyle.h"
#include "../Base/SUTDialogBase.h"
#include "../Dialogs/SUTSystemSettingsDialog.h"
#include "../Dialogs/SUTPlayerSettingsDialog.h"
#include "../Dialogs/SUTControlSettingsDialog.h"
#include "../Dialogs/SUTInputBoxDialog.h"
#include "../Dialogs/SUTMessageBoxDialog.h"
#include "../Dialogs/SUTGameSetupDialog.h"
#include "../Dialogs/SUTReportLogDialog.h"
#include "../Widgets/SUTScaleBox.h"
#include "../Dialogs/SUTDifficultyLevel.h"
#include "UTGameEngine.h"
#include "../Panels/SUTServerBrowserPanel.h"
#include "../Panels/SUTReplayBrowserPanel.h"
#include "../Panels/SUTStatsViewerPanel.h"
#include "../Panels/SUTCreditsPanel.h"
#include "../Panels/SUTChallengePanel.h"
#include "../Panels/SUTHomePanel.h"
#include "../Panels/SUTFragCenterPanel.h"
#include "UTEpicDefaultRulesets.h"
#include "UTReplicatedGameRuleset.h"
#include "UTAnalytics.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "../Panels/SUTUMGPanel.h"

#if !UE_SERVER

#include "Blueprint/UserWidget.h"
#include "AnalyticsEventAttribute.h"
#include "Interfaces/IAnalyticsProvider.h"

void SUTMainMenu::CreateDesktop()
{
	bNeedToShowGamePanel = false;
	SUTMenuBase::CreateDesktop();
}

SUTMainMenu::~SUTMainMenu()
{
	HomePanel.Reset();
}

TSharedRef<SWidget> SUTMainMenu::BuildBackground()
{
	return SNew(SOverlay)
	+SOverlay::Slot()
	.VAlign(VAlign_Fill)
	.HAlign(HAlign_Fill)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.VAlign(VAlign_Fill)
		.HAlign(HAlign_Fill)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.HAlign(HAlign_Fill)
			[
				SNew(SUTScaleBox)
				.bMaintainAspectRatio(false)
				[
					SNew(SImage)
					.Image(SUTStyle::Get().GetBrush("UT.HomePanel.Background"))
				]
			]
		]
	];
}

FReply SUTMainMenu::OnFragCenterClick()
{
	ShowFragCenter();
	return FReply::Handled();
}

void SUTMainMenu::DeactivatePanel(TSharedPtr<class SUTPanelBase> PanelToDeactivate)
{
	if (FragCenterPanel.IsValid()) FragCenterPanel.Reset();
	if (WebPanel.IsValid()) WebPanel.Reset();

	SUTMenuBase::DeactivatePanel(PanelToDeactivate);
}

void SUTMainMenu::ShowFragCenter()
{
	if (!FragCenterPanel.IsValid())
	{
		SAssignNew(FragCenterPanel, SUTFragCenterPanel, PlayerOwner)
			.ViewportSize(FVector2D(1920, 1020))
			.AllowScaling(true)
			.ShowControls(false);

		if (FragCenterPanel.IsValid())
		{
			FragCenterPanel->Browse(TEXT("http://www.unrealtournament.com/fragcenter"));
			ActivatePanel(FragCenterPanel);
		}
	}
}

void SUTMainMenu::SetInitialPanel()
{
	SAssignNew(HomePanel, SUTHomePanel, PlayerOwner);

	if (HomePanel.IsValid())
	{
		ActivatePanel(HomePanel);
	}
}

/****************************** [ Build Sub Menus ] *****************************************/

void SUTMainMenu::BuildLeftMenuBar()
{
	if (LeftMenuBar.IsValid())
	{
		LeftMenuBar->AddSlot()
		.Padding(50.0f, 0.0f, 0.0f, 0.0f)
		.AutoWidth()
		[
			AddPlayNow()
		];

		LeftMenuBar->AddSlot()
		.Padding(40.0f,0.0f,0.0f,0.0f)
		.AutoWidth()
		[
			BuildTutorialSubMenu()
		];
		
		LeftMenuBar->AddSlot()
		.Padding(40.0f,0.0f,0.0f,0.0f)
		.AutoWidth()
		[
			BuildWatchSubMenu()
		];
	}
}

void SUTMainMenu::BuildRightMenuBar()
{
	SUTMenuBase::BuildRightMenuBar();

	// "Report a Bug" lives in the right-aligned utility bar: a 4th left-bar item overflows
	// off-screen in windowed mode, while the right bar only holds a handful of icons.
	// BuildDefaultRightMenuBar() calls this first, so the button lands left of them.
	if (RightMenuBar.IsValid())
	{
		RightMenuBar->AddSlot()
		.Padding(0.0f, 0.0f, 20.0f, 0.0f)
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SUTButton)
			.ButtonStyle(SUTStyle::Get(), "UT.Button.MenuBar")
			.OnClicked(this, &SUTMainMenu::OnReportBugClick)
			.ContentPadding(FMargin(10.0f, 0.0f, 10.0f, 0.0f))
			.ToolTipText(NSLOCTEXT("SUTMenuBase", "MenuBar_ReportBug_Tooltip", "Report a problem and upload your game log to help track it down."))
			[
				SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("SUTMenuBase", "MenuBar_ReportBugShort", "REPORT BUG"))
					.TextStyle(SUTStyle::Get(), "UT.Font.MenuBarText")
				]
			]
		];
	}
}

TSharedRef<SWidget> SUTMainMenu::BuildWatchSubMenu()
{
	TSharedPtr<SUTComboButton> DropDownButton = NULL;
		SNew(SBox)
	.HeightOverride(56)
	[
		SAssignNew(DropDownButton, SUTComboButton)
		.HasDownArrow(false)
		.Text(NSLOCTEXT("SUTMenuBase", "MenuBar_REPLAYS", "WATCH"))
		.TextStyle(SUTStyle::Get(), "UT.Font.MenuBarText")
		.ContentPadding(FMargin(35.0,0.0,35.0,0.0))
		.ContentHAlign(HAlign_Left)
	];

//	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_Watch_FragCenter", "Frag Center"), FOnClicked::CreateSP(this, &SUTMainMenu::OnFragCenterClick));
//	DropDownButton->AddSpacer();
	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_Replays_YourReplays", "Your Replays"), FOnClicked::CreateSP(this, &SUTMainMenu::OnYourReplaysClick));
	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_Replays_RecentReplays", "Recent Replays"), FOnClicked::CreateSP(this, &SUTMainMenu::OnRecentReplaysClick));
	DropDownButton->AddSpacer();
	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_Replays_LiveGames", "Live Games"), FOnClicked::CreateSP(this, &SUTMainMenu::OnLiveGameReplaysClick), true);

	return DropDownButton.ToSharedRef();
}

TSharedRef<SWidget> SUTMainMenu::BuildTutorialSubMenu()
{
	TSharedPtr<SUTComboButton> DropDownButton = NULL;
	SNew(SBox)
	.HeightOverride(56)
	[
		SAssignNew(DropDownButton, SUTComboButton)
		.HasDownArrow(false)
		.Text(NSLOCTEXT("SUTMenuBase", "MenuBar_TUTORIAL", "LEARN"))
		.TextStyle(SUTStyle::Get(), "UT.Font.MenuBarText")
		.ContentPadding(FMargin(35.0,0.0,35.0,0.0))
		.ContentHAlign(HAlign_Left)
	];

	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_Tutorial_LeanHoToPlay", "Basic Training"), FOnClicked::CreateSP(this, &SUTMainMenu::OnBootCampClick));
	// itpick: "Training Videos" hidden per request — the community video links don't load under the current
	// backend. Code kept below for easy restore.
	//DropDownButton->AddSpacer();
	//DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_Tutorial_Community", "Training Videos"), FOnClicked::CreateSP(this, &SUTMainMenu::OnCommunityClick), true);

	return DropDownButton.ToSharedRef();

}


TSharedRef<SWidget> SUTMainMenu::AddPlayNow()
{
	TSharedPtr<SUTComboButton> DropDownButton = NULL;

	SNew(SBox)
	.HeightOverride(56)
	[
		SAssignNew(DropDownButton, SUTComboButton)
		.HasDownArrow(false)
		.Text(NSLOCTEXT("SUTMenuBase", "MenuBar_QuickMatch", "PLAY"))
		.TextStyle(SUTStyle::Get(), "UT.Font.MenuBarText")
		.ContentPadding(FMargin(35.0,0.0,35.0,0.0))
		.ContentHAlign(HAlign_Left)
	];

	BuildQuickPlaySubMenu(DropDownButton);

	DropDownButton->AddSpacer();

	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_ChallengesGame", "Single Player Challenges"), FOnClicked::CreateSP(this, &SUTMainMenu::OnShowGamePanel));
	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_CreateGame", "Custom Single Player Match"), FOnClicked::CreateSP(this, &SUTMainMenu::OnShowCustomGamePanel));
	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_StartLANGame", "Start LAN Match"), FOnClicked::CreateSP(this, &SUTMainMenu::OnShowCustomGamePanel));

	DropDownButton->AddSpacer();
	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_DownloadMaps", "Download All Maps"), FOnClicked::CreateSP(this, &SUTMainMenu::OnDownloadMapsClick));

	DropDownButton->AddSpacer();
	DropDownButton->AddSubMenuItem(NSLOCTEXT("SUTMenuBase", "MenuBar_QuickMatch_FindGame", "Join a Hub                "), FOnClicked::CreateSP(this, &SUTMenuBase::OnShowServerBrowserPanel),true);
	
	return DropDownButton.ToSharedRef();
}

FReply SUTMainMenu::OnCloseClicked()
{

	for (int32 i=0; i<AvailableGameRulesets.Num();i++)
	{
		AvailableGameRulesets[i]->SlateBadge.Reset();
	}


	PlayerOwner->HideMenu();
	ConsoleCommand(TEXT("quit"));
	return FReply::Handled();
}



FReply SUTMainMenu::OnShowGamePanel()
{
	ShowGamePanel();
	return FReply::Handled();
}

FReply SUTMainMenu::OnShowCustomGamePanel()
{
	ShowCustomGamePanel();
	return FReply::Handled();
}


void SUTMainMenu::ShowGamePanel()
{
	bool bIsInParty = false;
	UPartyContext* PartyContext = Cast<UPartyContext>(UBlueprintContextLibrary::GetContext(PlayerOwner->GetWorld(), UPartyContext::StaticClass()));
	if (PartyContext)
	{
		bIsInParty = PartyContext->GetPartySize() > 1;
	}

	if (bIsInParty)
	{
		PlayerOwner->ShowToast(NSLOCTEXT("SUTMenuBase", "ShowGamePanelNotLeader", "You may not do challenges while in a party"));
		return;
	}

	if ( !ChallengePanel.IsValid() )
	{
		SAssignNew(ChallengePanel, SUTChallengePanel, PlayerOwner);
	}

	ActivatePanel(ChallengePanel);
}

void SUTMainMenu::ShowCustomGamePanel()
{
	bool bIsInParty = false;
	UPartyContext* PartyContext = Cast<UPartyContext>(UBlueprintContextLibrary::GetContext(PlayerOwner->GetWorld(), UPartyContext::StaticClass()));
	if (PartyContext)
	{
		bIsInParty = PartyContext->GetPartySize() > 1;
	}

	if (bIsInParty)
	{
		PlayerOwner->ShowToast(NSLOCTEXT("SUTMenuBase", "ShowCustomGamePanelNotLeader", "You may not do custom matches while in a party"));
		return;
	}

	if (TickCountDown <= 0)
	{
		PlayerOwner->ShowContentLoadingMessage();
		bNeedToShowGamePanel = true;
		TickCountDown = 3;
	}
}

void SUTMainMenu::OpenDelayedMenu()
{
	SUTMenuBase::OpenDelayedMenu();
	if (bNeedToShowGamePanel)
	{
		bNeedToShowGamePanel = false;
		AvailableGameRulesets.Empty();

		// Grab all of the available map assets.
		TArray<FAssetData> MapAssets;
		GetAllAssetData(UWorld::StaticClass(), MapAssets, false);

		UUTGameInstance* UTGameInstance = Cast<UUTGameInstance>(PlayerOwner->GetGameInstance());
		if (UTGameInstance)
		{
			for (int32 i=0; i < UTGameInstance->GameRulesets.Num(); i++)
			{
				UE_LOG(UT,Verbose,TEXT("Loading Rule %s"), *UTGameInstance->GameRulesets[i].UniqueTag)
				if (!UTGameInstance->GameRulesets[i].bHideFromUI)
				{
					bool bExistsAlready = false;
					for (int32 j=0; j < AvailableGameRulesets.Num(); j++)
					{
						if ( AvailableGameRulesets[j]->Data.UniqueTag.Equals(UTGameInstance->GameRulesets[i].UniqueTag, ESearchCase::IgnoreCase) || AvailableGameRulesets[j]->Data.Title.ToLower() == UTGameInstance->GameRulesets[i].Title.ToLower() )
						{
							bExistsAlready = true;
							break;
						}
					}

					if ( !bExistsAlready )
					{
						FActorSpawnParameters Params;
						Params.Owner = PlayerOwner->GetWorld()->GetGameState();
						AUTReplicatedGameRuleset* NewReplicatedRuleset = PlayerOwner->GetWorld()->SpawnActor<AUTReplicatedGameRuleset>(Params);
						if (NewReplicatedRuleset)
						{
							// Build out the map info
							NewReplicatedRuleset->SetRules(UTGameInstance->GameRulesets[i], MapAssets);

							// If this ruleset doesn't have any maps, then don't use it
							if (NewReplicatedRuleset->MapList.Num() > 0)
							{
								AvailableGameRulesets.Add(NewReplicatedRuleset);
							}
							else
							{
								UE_LOG(UT,Warning,TEXT("Detected a ruleset [%s] that has no maps"), *UTGameInstance->GameRulesets[i].UniqueTag);
								NewReplicatedRuleset->Destroy();
							}
						}
					}
					else
					{
						UE_LOG(UT,Verbose,TEXT("Rule already exists."));
					}
				}
			}
		}	
		for (int32 i=0; i < AvailableGameRulesets.Num(); i++)
		{
			AvailableGameRulesets[i]->BuildSlateBadge();
		}

		if (AvailableGameRulesets.Num() > 0)
		{
			SAssignNew(CreateGameDialog, SUTGameSetupDialog)
			.PlayerOwner(PlayerOwner)
			.GameRuleSets(AvailableGameRulesets)
			.DialogSize(FVector2D(1920,1080))
#if PLATFORM_WINDOWS
			.ButtonMask(UTDIALOG_BUTTON_PLAY | UTDIALOG_BUTTON_LAN | UTDIALOG_BUTTON_CANCEL);
#else
			.ButtonMask(UTDIALOG_BUTTON_PLAY | UTDIALOG_BUTTON_CANCEL);
#endif

			if ( CreateGameDialog.IsValid() )
			{
				PlayerOwner->OpenDialog(CreateGameDialog.ToSharedRef(), 100);
			}
	
		}
	}
	PlayerOwner->HideContentLoadingMessage();
}

FReply SUTMainMenu::OnPlayQuickMatch(int32 PlaylistId)
{
	QuickPlay(PlaylistId);
	return FReply::Handled();
}


void SUTMainMenu::QuickPlay(int32 PlaylistId)
{
	if (!PlayerOwner->IsPartyLeader())
	{
		PlayerOwner->ShowToast(NSLOCTEXT("SUTMenuBase", "QuickPlayNotLeader", "Only the party leader may start Quick Play"));
		return;
	}

	if (!PlayerOwner->IsLoggedIn())
	{
		PlayerOwner->GetAuth();
		return;
	}

	PlayerOwner->StartQuickMatch(PlaylistId);
}


FReply SUTMainMenu::OnBootCampClick()
{
	OpenTutorialMenu();
	return FReply::Handled();
}

FReply SUTMainMenu::OnDownloadMapsClick()
{
	if (PlayerOwner.IsValid())
	{
		PlayerOwner->DownloadAllBaseMaps();
	}
	return FReply::Handled();
}

void SUTMainMenu::OpenTutorialMenu()
{
	bool bIsInParty = false;
	UPartyContext* PartyContext = Cast<UPartyContext>(UBlueprintContextLibrary::GetContext(PlayerOwner->GetWorld(), UPartyContext::StaticClass()));
	if (PartyContext)
	{
		bIsInParty = PartyContext->GetPartySize() > 1;
	}

	if (bIsInParty)
	{
		PlayerOwner->ShowToast(NSLOCTEXT("SUTMenuBase", "TutorialNotLeader", "You may not enter tutorials while in a party"));
		return;
	}

	if (!TutorialPanel.IsValid())
	{
		SAssignNew(TutorialPanel,SUTUMGPanel,PlayerOwner).UMGClass(TEXT("/Game/RestrictedAssets/Tutorials/Blueprints/TutMainMenuWidget.TutMainMenuWidget_C"));
	}

	if (TutorialPanel.IsValid() && ActivePanel != TutorialPanel)
	{
		ActivatePanel(TutorialPanel);
	}
}


FReply SUTMainMenu::OnYourReplaysClick()
{
	if (!PlayerOwner->IsLoggedIn())
	{
		PlayerOwner->LoginOnline( TEXT( "" ), TEXT( "" ) );
		return FReply::Handled();
	}

	TSharedPtr<class SUTReplayBrowserPanel> ReplayBrowser = PlayerOwner->GetReplayBrowser();
	if (ReplayBrowser.IsValid())
	{
		ReplayBrowser->bLiveOnly = false;
		ReplayBrowser->bShowReplaysFromAllUsers = false;
		ReplayBrowser->MetaString = TEXT("");

		if (ReplayBrowser == ActivePanel)
		{
			FUniqueNetIdRepl PreferredId = PlayerOwner->GetPreferredUniqueNetId();
			ReplayBrowser->BuildReplayList(PreferredId.IsValid() ? PreferredId->ToString() : FString());
		}
		else
		{
			ActivatePanel(ReplayBrowser);
		}
	}

	return FReply::Handled();
}

FReply SUTMainMenu::OnRecentReplaysClick()
{
	RecentReplays();
	return FReply::Handled();
}

void SUTMainMenu::RecentReplays()
{
	if (!PlayerOwner->IsLoggedIn())
	{
		PlayerOwner->LoginOnline( TEXT( "" ), TEXT( "" ) );
		return;
	}

	TSharedPtr<class SUTReplayBrowserPanel> ReplayBrowser = PlayerOwner->GetReplayBrowser();
	if (ReplayBrowser.IsValid())
	{
		ReplayBrowser->bLiveOnly = false;
		ReplayBrowser->bShowReplaysFromAllUsers = true;
		ReplayBrowser->MetaString = TEXT("");

		if (ReplayBrowser == ActivePanel)
		{
			ReplayBrowser->BuildReplayList(TEXT(""));
		}
		else
		{
			ActivatePanel(ReplayBrowser);
		}
	}
}

FReply SUTMainMenu::OnLiveGameReplaysClick()
{
	ShowLiveGameReplays();

	return FReply::Handled();
}

void SUTMainMenu::ShowLiveGameReplays()
{
	if (!PlayerOwner->IsLoggedIn())
	{
		PlayerOwner->LoginOnline( TEXT( "" ), TEXT( "" ) );
		return;
	}

	TSharedPtr<class SUTReplayBrowserPanel> ReplayBrowser = PlayerOwner->GetReplayBrowser();
	if (ReplayBrowser.IsValid())
	{
		ReplayBrowser->bLiveOnly = true;
		ReplayBrowser->bShowReplaysFromAllUsers = true;
		ReplayBrowser->MetaString = TEXT("");

		if (ReplayBrowser == ActivePanel)
		{
			ReplayBrowser->BuildReplayList(TEXT(""));
		}
		else
		{
			ActivatePanel(ReplayBrowser);
		}
	}
}

FReply SUTMainMenu::OnCommunityClick()
{
	ShowCommunity();
	return FReply::Handled();
}

FReply SUTMainMenu::OnReportBugClick()
{
	if (PlayerOwner.IsValid())
	{
		PlayerOwner->OpenDialog(SNew(SUTReportLogDialog).PlayerOwner(PlayerOwner));
	}
	return FReply::Handled();
}

void SUTMainMenu::ShowCommunity()
{
	if ( !WebPanel.IsValid() )
	{
		TSharedPtr<SUTWebBrowserPanel> NewWebPanel;

		// Create the Web panel
		SAssignNew(NewWebPanel, SUTWebBrowserPanel, PlayerOwner);
		if (NewWebPanel.IsValid())
		{
			if (ActivePanel.IsValid() && ActivePanel != NewWebPanel)
			{
				ActivatePanel(NewWebPanel);
			}
			NewWebPanel->Browse(CommunityVideoURL);
			WebPanel = NewWebPanel;
		}
	}
}

bool SUTMainMenu::ShouldShowBrowserIcon()
{
	return (PlayerOwner.IsValid() && PlayerOwner->bShowBrowserIconOnMainMenu);
}

FReply SUTMainMenu::OnShowServerBrowserPanel()
{
	return SUTMenuBase::OnShowServerBrowserPanel();

}

void SUTMainMenu::OnMenuOpened(const FString& Parameters)
{
	SUTMenuBase::OnMenuOpened(Parameters);
	if (Parameters.Equals(TEXT("showchallenge"), ESearchCase::IgnoreCase))
	{
		ShowGamePanel();
	}
	if (Parameters.Equals(TEXT("showbrowser"), ESearchCase::IgnoreCase))
	{
		OnShowServerBrowser();
	}

	MaybeAskCrashReportConsent();
}

void SUTMainMenu::MaybeAskCrashReportConsent()
{
	if (!PlayerOwner.IsValid() || GEngine == nullptr)
	{
		return;
	}

	// Only ever ask once; the choice remains changeable in System Settings afterwards.
	UUTGameUserSettings* Settings = Cast<UUTGameUserSettings>(GEngine->GetGameUserSettings());
	if (Settings == nullptr || Settings->GetCrashReportConsentAsked())
	{
		return;
	}

	PlayerOwner->ShowMessage(
		NSLOCTEXT("SUTMainMenu", "CrashReportConsentTitle", "Help Improve Unreal Tournament"),
		NSLOCTEXT("SUTMainMenu", "CrashReportConsentMsg", "UT can automatically send crash logs anonymously to help fix bugs.  Only the game log and basic system info are sent.\n\nEnable automatic crash reporting?  (You can change this later under System Settings.)"),
		UTDIALOG_BUTTON_YES + UTDIALOG_BUTTON_NO,
		FDialogResultDelegate::CreateSP(this, &SUTMainMenu::CrashReportConsentResult));
}

void SUTMainMenu::CrashReportConsentResult(TSharedPtr<SCompoundWidget> Widget, uint16 ButtonID)
{
	if (GEngine == nullptr)
	{
		return;
	}

	UUTGameUserSettings* Settings = Cast<UUTGameUserSettings>(GEngine->GetGameUserSettings());
	if (Settings != nullptr)
	{
		Settings->SetAutoReportCrashes(ButtonID == UTDIALOG_BUTTON_YES);
		Settings->SetCrashReportConsentAsked(true);
		Settings->SaveConfig();
	}
}

void SUTMainMenu::BuildQuickPlaySubMenu(TSharedPtr<SUTComboButton> Button)
{
	UUTGameInstance* UTGameInstance = Cast<UUTGameInstance>(PlayerOwner->GetGameInstance());
	if (UTGameInstance && UTGameInstance->GetPlaylistManager())
	{
		TArray<FPlaylistItem*> QuickPlayPlaylist;
		UTGameInstance->GetPlaylistManager()->GetPlaylist(false, QuickPlayPlaylist);
		for (int32 i=0; i < QuickPlayPlaylist.Num(); i++)
		{
			FPlaylistItem* Item = QuickPlayPlaylist[i];
			if (!Item->bHideInUI)
			{
				FUTGameRuleset* Ruleset = UTGameInstance->GetPlaylistManager()->GetRuleset(Item->PlaylistId);
				Button->AddSubMenuItem( FText::Format( NSLOCTEXT("SUTMenuBase", "QuickPlay_Format", "QuickPlay - {0}"), FText::FromString(Ruleset->Title)), FOnClicked::CreateSP(this, &SUTMainMenu::OnPlayQuickMatch,	Item->PlaylistId));
			}
		}
	}				
}

#endif