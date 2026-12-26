#include "OnlineSubsystemUT.h"
#include "OnlineIdentityUT.h"
#include "OnlineSessionUT.h"
#include "OnlineVoiceUT.h"
#include "OnlineFriendsUT.h"
#include "OnlineUserUT.h"
#include "OnlineSocialUT.h"
#include "OnlineSubsystem.h"
#include "Misc/ConfigCacheIni.h"
#include "CoreGlobals.h"

bool FOnlineSubsystemUT::Init()
{
	IdentityInterface = MakeShared<FOnlineIdentityUT, ESPMode::ThreadSafe>(this);
	SessionInterface = MakeShared<FOnlineSessionUT, ESPMode::ThreadSafe>(this);
	VoiceInterface = MakeShared<FOnlineVoiceUT, ESPMode::ThreadSafe>(this);
	if (!IsDedicated())
	{
		UserInterface = MakeShared<FOnlineUserUT, ESPMode::ThreadSafe>(this);
		FriendsInterface = MakeShared<FOnlineFriendsUT, ESPMode::ThreadSafe>(this, UserInterface.ToSharedRef());
		// The list is read after login and re-read periodically; it is dropped on logout.
		SocialInterface = MakeShared<FOnlineSocialUT, ESPMode::ThreadSafe>(this);
		TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> WeakFriends = FriendsInterface;
		TWeakPtr<FOnlineSocialUT, ESPMode::ThreadSafe> WeakSocial = SocialInterface;
		LoginHandle = IdentityInterface->AddOnLoginCompleteDelegate_Handle(0, FOnLoginCompleteDelegate::CreateLambda(
			[WeakFriends, WeakSocial](int32, bool bOk, const FUniqueNetId&, const FString&)
			{
				if (bOk)
				{
					if (auto F = WeakFriends.Pin()) { F->StartPolling(); F->ReadFriendsList(0, TEXT("default")); }
					if (auto S = WeakSocial.Pin()) { S->Start(); }
				}
			}));
		LogoutHandle = IdentityInterface->AddOnLogoutCompleteDelegate_Handle(0, FOnLogoutCompleteDelegate::CreateLambda(
			[WeakFriends, WeakSocial](int32, bool)
			{
				if (auto F = WeakFriends.Pin()) { F->StopPolling(); F->ClearAll(); }
				if (auto S = WeakSocial.Pin()) { S->Stop(); }
			}));
	}
	UE_LOG_ONLINE(Warning, TEXT("OnlineSubsystemUT initialized (master server: %s)"), *GetServiceBaseUrl(TEXT("account")));
	return true;
}

bool FOnlineSubsystemUT::Shutdown()
{
	if (VoiceInterface.IsValid() && bVoiceInterfaceInitialized)
	{
		VoiceInterface->Shutdown();
	}
	VoiceInterface.Reset();
	bVoiceInterfaceInitialized = false;
	if (FriendsInterface.IsValid()) { FriendsInterface->StopPolling(); }
	if (SocialInterface.IsValid()) { SocialInterface->Stop(); }
	if (IdentityInterface.IsValid())
	{
		IdentityInterface->ClearOnLoginCompleteDelegate_Handle(0, LoginHandle);
		IdentityInterface->ClearOnLogoutCompleteDelegate_Handle(0, LogoutHandle);
	}
	SocialInterface.Reset();
	FriendsInterface.Reset();
	UserInterface.Reset();
	IdentityInterface.Reset();
	SessionInterface.Reset();
	return FOnlineSubsystemImpl::Shutdown();
}

bool FOnlineSubsystemUT::Tick(float DeltaTime)
{
	if (VoiceInterface.IsValid() && bVoiceInterfaceInitialized)
	{
		VoiceInterface->Tick(DeltaTime);
	}
	return FOnlineSubsystemImpl::Tick(DeltaTime);
}

FString FOnlineSubsystemUT::GetAppId() const
{
	return TEXT("UnrealTournament");
}

bool FOnlineSubsystemUT::IsEnabled() const
{
	return true;
}

FText FOnlineSubsystemUT::GetOnlineServiceName() const
{
	return NSLOCTEXT("OnlineSubsystemUT", "OnlineServiceName", "UT Master Server");
}

IOnlineIdentityPtr FOnlineSubsystemUT::GetIdentityInterface() const
{
	return IdentityInterface;
}

IOnlineSessionPtr FOnlineSubsystemUT::GetSessionInterface() const { return SessionInterface; }
IOnlineFriendsPtr FOnlineSubsystemUT::GetFriendsInterface() const { return FriendsInterface; }
IOnlinePartyPtr FOnlineSubsystemUT::GetPartyInterface() const { return nullptr; }
IOnlineGroupsPtr FOnlineSubsystemUT::GetGroupsInterface() const { return nullptr; }
IOnlineSharedCloudPtr FOnlineSubsystemUT::GetSharedCloudInterface() const { return nullptr; }
IOnlineUserCloudPtr FOnlineSubsystemUT::GetUserCloudInterface() const { return nullptr; }
IOnlineEntitlementsPtr FOnlineSubsystemUT::GetEntitlementsInterface() const { return nullptr; }
IOnlineLeaderboardsPtr FOnlineSubsystemUT::GetLeaderboardsInterface() const { return nullptr; }
IOnlineVoicePtr FOnlineSubsystemUT::GetVoiceInterface() const
{
	// Same lifecycle as OnlineSubsystemNull: Init() on first use (needs Session + Identity to exist).
	if (VoiceInterface.IsValid() && !bVoiceInterfaceInitialized)
	{
		bVoiceInterfaceInitialized = true;
		if (!VoiceInterface->Init())
		{
			VoiceInterface.Reset();
		}
	}
	return VoiceInterface;
}
IOnlineExternalUIPtr FOnlineSubsystemUT::GetExternalUIInterface() const { return nullptr; }
IOnlineTimePtr FOnlineSubsystemUT::GetTimeInterface() const { return nullptr; }
IOnlineTitleFilePtr FOnlineSubsystemUT::GetTitleFileInterface() const { return nullptr; }
IOnlineStoreV2Ptr FOnlineSubsystemUT::GetStoreV2Interface() const { return nullptr; }
IOnlinePurchasePtr FOnlineSubsystemUT::GetPurchaseInterface() const { return nullptr; }
IOnlineEventsPtr FOnlineSubsystemUT::GetEventsInterface() const { return nullptr; }
IOnlineAchievementsPtr FOnlineSubsystemUT::GetAchievementsInterface() const { return nullptr; }
IOnlineSharingPtr FOnlineSubsystemUT::GetSharingInterface() const { return nullptr; }
IOnlineUserPtr FOnlineSubsystemUT::GetUserInterface() const { return UserInterface; }
IOnlineMessagePtr FOnlineSubsystemUT::GetMessageInterface() const { return nullptr; }
IOnlinePresencePtr FOnlineSubsystemUT::GetPresenceInterface() const { return SocialInterface; }
IOnlineChatPtr FOnlineSubsystemUT::GetChatInterface() const { return nullptr; }
IOnlineStatsPtr FOnlineSubsystemUT::GetStatsInterface() const { return nullptr; }
IOnlineTurnBasedPtr FOnlineSubsystemUT::GetTurnBasedInterface() const { return nullptr; }
IOnlineTournamentPtr FOnlineSubsystemUT::GetTournamentInterface() const { return nullptr; }

FString FOnlineSubsystemUT::GetServiceBaseUrl(const FString& ServiceName) const
{
	// A user-entered master server (set from the login dialog, persisted in the
	// per-user GameUserSettings.ini) takes precedence over everything else.
	FString Override;
	if (GConfig->GetString(TEXT("OnlineSubsystemUT"), TEXT("MasterServerOverride"), Override, GGameUserSettingsIni))
	{
		Override.TrimStartAndEndInline();
		if (!Override.IsEmpty())
		{
			if (!Override.Contains(TEXT("://")))
			{
				Override = TEXT("http://") + Override;
			}
			while (Override.EndsWith(TEXT("/")))
			{
				Override.LeftChopInline(1);
			}
			return Override;
		}
	}

	// Read the [OnlineSubsystemMcp.*ServiceMcp] sections that UT4's shipped
	// DefaultEngine.ini and the UT4MasterServer Files/Engine.ini template define.
	// Map service short-name -> config section.
	FString Section;
	if (ServiceName == TEXT("account"))       Section = TEXT("OnlineSubsystemMcp.AccountServiceMcp");
	else if (ServiceName == TEXT("ut"))       Section = TEXT("OnlineSubsystemMcp.GameServiceMcp");
	else if (ServiceName == TEXT("friends"))  Section = TEXT("OnlineSubsystemMcp.OnlineFriendsMcp");
	else                                      Section = TEXT("OnlineSubsystemMcp.BaseServiceMcp");

	FString Domain, Protocol = TEXT("https");
	GConfig->GetString(*Section, TEXT("Domain"), Domain, GEngineIni);
	GConfig->GetString(*Section, TEXT("Protocol"), Protocol, GEngineIni);
	if (Domain.IsEmpty())
	{
		// Release default master server (override via MasterServerOverride in
		// GameUserSettings.ini / the login screen, or [OnlineSubsystemMcp.*] Domain in Engine.ini).
		return TEXT("https://ut4.pick.haus");
	}
	return FString::Printf(TEXT("%s://%s"), *Protocol, *Domain);
}

TSharedPtr<IUTSocial, ESPMode::ThreadSafe> IUTSocial::Get()
{
	IOnlineSubsystem* Sub = IOnlineSubsystem::Get(UT_SUBSYSTEM);
	return Sub ? static_cast<FOnlineSubsystemUT*>(Sub)->GetSocial() : nullptr;
}
