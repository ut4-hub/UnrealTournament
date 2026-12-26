#pragma once

#include "CoreMinimal.h"
#include "OnlineSubsystemImpl.h"

class FOnlineIdentityUT;
class FOnlineSessionUT;
class FOnlineVoiceUT;
typedef TSharedPtr<class FOnlineSessionUT, ESPMode::ThreadSafe> FOnlineSessionUTPtr;
typedef TSharedPtr<class FOnlineIdentityUT, ESPMode::ThreadSafe> FOnlineIdentityUTPtr;

/**
 * Minimal OnlineSubsystem for UT4 against a UT4MasterServer instance.
 * Currently provides Identity (login vs the master server's oauth endpoints).
 * Session/matchmaking to follow.
 */
class FOnlineSubsystemUT : public FOnlineSubsystemImpl
{
public:
	explicit FOnlineSubsystemUT(FName InInstanceName)
		: FOnlineSubsystemImpl(FName(TEXT("UT")), InInstanceName)
	{
	}

	virtual ~FOnlineSubsystemUT() = default;

	// IOnlineSubsystem
	virtual bool Init() override;
	virtual bool Shutdown() override;
	virtual bool Tick(float DeltaTime) override;
	virtual FString GetAppId() const override;
	virtual bool IsEnabled() const override;
	virtual FText GetOnlineServiceName() const override;

	virtual IOnlineIdentityPtr GetIdentityInterface() const override;
	virtual IOnlineSessionPtr GetSessionInterface() const override;
	virtual IOnlineFriendsPtr GetFriendsInterface() const override;
	virtual IOnlinePartyPtr GetPartyInterface() const override;
	virtual IOnlineGroupsPtr GetGroupsInterface() const override;
	virtual IOnlineSharedCloudPtr GetSharedCloudInterface() const override;
	virtual IOnlineUserCloudPtr GetUserCloudInterface() const override;
	virtual IOnlineEntitlementsPtr GetEntitlementsInterface() const override;
	virtual IOnlineLeaderboardsPtr GetLeaderboardsInterface() const override;
	virtual IOnlineVoicePtr GetVoiceInterface() const override;
	virtual IOnlineExternalUIPtr GetExternalUIInterface() const override;
	virtual IOnlineTimePtr GetTimeInterface() const override;
	virtual IOnlineTitleFilePtr GetTitleFileInterface() const override;
	virtual IOnlineStoreV2Ptr GetStoreV2Interface() const override;
	virtual IOnlinePurchasePtr GetPurchaseInterface() const override;
	virtual IOnlineEventsPtr GetEventsInterface() const override;
	virtual IOnlineAchievementsPtr GetAchievementsInterface() const override;
	virtual IOnlineSharingPtr GetSharingInterface() const override;
	virtual IOnlineUserPtr GetUserInterface() const override;
	virtual IOnlineMessagePtr GetMessageInterface() const override;
	virtual IOnlinePresencePtr GetPresenceInterface() const override;
	virtual IOnlineChatPtr GetChatInterface() const override;
	virtual IOnlineStatsPtr GetStatsInterface() const override;
	virtual IOnlineTurnBasedPtr GetTurnBasedInterface() const override;
	virtual IOnlineTournamentPtr GetTournamentInterface() const override;

	// The master server base URL for a given service (account/ut/friends/...),
	// read from the [OnlineSubsystemMcp.*ServiceMcp] config sections so UT4's
	// shipped configs and the UT4MasterServer Files/Engine.ini template both work.
	FString GetServiceBaseUrl(const FString& ServiceName) const;

	/** Presence and friend chat over XMPP (null on dedicated servers). */
	TSharedPtr<class FOnlineSocialUT, ESPMode::ThreadSafe> GetSocial() const { return SocialInterface; }

private:
	FOnlineIdentityUTPtr IdentityInterface;
	FOnlineSessionUTPtr SessionInterface;

	// Friends and display names over the master's REST API (see OnlineFriendsUT.h).
	TSharedPtr<class FOnlineUserUT, ESPMode::ThreadSafe> UserInterface;
	TSharedPtr<class FOnlineFriendsUT, ESPMode::ThreadSafe> FriendsInterface;
	TSharedPtr<class FOnlineSocialUT, ESPMode::ThreadSafe> SocialInterface;
	FDelegateHandle LoginHandle, LogoutHandle;

	// Engine voice (see OnlineVoiceUT.h). Initialised lazily on first GetVoiceInterface().
	mutable TSharedPtr<FOnlineVoiceUT, ESPMode::ThreadSafe> VoiceInterface;
	mutable bool bVoiceInterfaceInitialized = false;
};

typedef TSharedPtr<FOnlineSubsystemUT, ESPMode::ThreadSafe> FOnlineSubsystemUTPtr;
