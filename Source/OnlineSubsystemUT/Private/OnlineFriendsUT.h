// UT4 UE5.9 port: IOnlineFriends against the UT master server's friends API.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/OnlineFriendsInterface.h"
#include "Interfaces/OnlinePresenceInterface.h"
#include "OnlineError.h"
#include "OnlineSubsystemUTTypes.h"

class FOnlineSubsystemUT;
class FOnlineUserUT;

class FOnlineFriendUT : public FOnlineFriend
{
public:
	FOnlineFriendUT(FUniqueNetIdRef InId, const FString& InName, EInviteStatus::Type InStatus)
		: Id(InId), Name(InName), Status(InStatus) {}

	virtual FUniqueNetIdRef GetUserId() const override { return Id; }
	virtual FString GetRealName() const override { return Name; }
	virtual FString GetDisplayName(const FString& Platform = FString()) const override { return Name; }
	virtual bool GetUserAttribute(const FString& AttrName, FString& OutAttrValue) const override { return false; }
	virtual EInviteStatus::Type GetInviteStatus() const override { return Status; }
	virtual const FOnlineUserPresence& GetPresence() const override { return Presence; }

	FUniqueNetIdRef Id;
	FString Name;
	EInviteStatus::Type Status;
	FOnlineUserPresence Presence;
};

class FOnlineBlockedPlayerUT : public FOnlineBlockedPlayer
{
public:
	FOnlineBlockedPlayerUT(FUniqueNetIdRef InId, const FString& InName) : Id(InId), Name(InName) {}
	virtual FUniqueNetIdRef GetUserId() const override { return Id; }
	virtual FString GetRealName() const override { return Name; }
	virtual FString GetDisplayName(const FString& Platform = FString()) const override { return Name; }
	virtual bool GetUserAttribute(const FString& AttrName, FString& OutAttrValue) const override { return false; }
	FUniqueNetIdRef Id;
	FString Name;
};

/**
 * Friends list over REST: GET/POST/DELETE friends/api/public/friends/{me}[/{other}] and
 * blocklist/{me}[/{other}]. The master is the only source of truth: every change is a call to it
 * followed by a re-read, and the list is re-read periodically to see invites and removals.
 * One local user (index 0).
 */
class FOnlineFriendsUT : public IOnlineFriends, public TSharedFromThis<FOnlineFriendsUT, ESPMode::ThreadSafe>
{
public:
	FOnlineFriendsUT(FOnlineSubsystemUT* InSubsystem, TSharedRef<FOnlineUserUT, ESPMode::ThreadSafe> InUsers);
	virtual ~FOnlineFriendsUT();

	/** Start/stop the periodic re-read (called on login/logout). */
	void StartPolling();
	void StopPolling();
	/** Forget everything (logout). */
	void ClearAll() { Friends.Reset(); Blocked.Reset(); bReadInFlight = false; }

	// IOnlineFriends
	virtual bool ReadFriendsList(int32 LocalUserNum, const FString& ListName, const FOnReadFriendsListComplete& Delegate = FOnReadFriendsListComplete()) override;
	virtual bool DeleteFriendsList(int32 LocalUserNum, const FString& ListName, const FOnDeleteFriendsListComplete& Delegate = FOnDeleteFriendsListComplete()) override;
	virtual bool SendInvite(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FOnSendInviteComplete& Delegate = FOnSendInviteComplete()) override;
	virtual bool AcceptInvite(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FOnAcceptInviteComplete& Delegate = FOnAcceptInviteComplete()) override;
	virtual bool RejectInvite(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName) override;
	virtual void SetFriendAlias(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FString& Alias, const FOnSetFriendAliasComplete& Delegate = FOnSetFriendAliasComplete()) override;
	virtual void DeleteFriendAlias(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FOnDeleteFriendAliasComplete& Delegate = FOnDeleteFriendAliasComplete()) override;
	virtual bool DeleteFriend(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName) override;
	virtual bool GetFriendsList(int32 LocalUserNum, const FString& ListName, TArray<TSharedRef<FOnlineFriend>>& OutFriends) override;
	virtual TSharedPtr<FOnlineFriend> GetFriend(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName) override;
	virtual bool IsFriend(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName) override;
	virtual bool QueryRecentPlayers(const FUniqueNetId& UserId, const FString& Namespace) override { return false; }
	virtual bool GetRecentPlayers(const FUniqueNetId& UserId, const FString& Namespace, TArray<TSharedRef<FOnlineRecentPlayer>>& OutRecentPlayers) override { return false; }
	virtual void DumpRecentPlayers() const override {}
	virtual bool BlockPlayer(int32 LocalUserNum, const FUniqueNetId& PlayerId) override;
	virtual bool UnblockPlayer(int32 LocalUserNum, const FUniqueNetId& PlayerId) override;
	virtual bool QueryBlockedPlayers(const FUniqueNetId& UserId) override;
	virtual bool GetBlockedPlayers(const FUniqueNetId& UserId, TArray<TSharedRef<FOnlineBlockedPlayer>>& OutBlockedPlayers) override;
	virtual void DumpBlockedPlayers() const override {}

private:
	/** Issue an authenticated request to the master's friends service; Done(bOk, ResponseBody). */
	void Call(const TCHAR* Verb, const FString& Path, TFunction<void(bool, const FString&)> Done);
	void ReadBlocked(TFunction<void(bool)> Done);
	void Changed();

	FOnlineSubsystemUT* Subsystem;
	TSharedRef<FOnlineUserUT, ESPMode::ThreadSafe> Users;
	TArray<TSharedRef<FOnlineFriendUT>> Friends;
	TArray<TSharedRef<FOnlineBlockedPlayerUT>> Blocked;
	FTSTicker::FDelegateHandle PollHandle;
	bool bReadInFlight = false;
};
