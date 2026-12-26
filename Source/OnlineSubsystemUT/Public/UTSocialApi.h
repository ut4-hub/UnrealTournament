// UT4 UE5.9 port: what the game UI needs from presence and friend chat (implemented in OnlineSubsystemUT).
#pragma once

#include "CoreMinimal.h"

class ONLINESUBSYSTEMUT_API IUTSocial
{
public:
	virtual ~IUTSocial() = default;

	/** The social connection of the running online subsystem, or null (dedicated server, not available). */
	static TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Get();

	struct FChatLine
	{
		bool bFromMe = false;
		FString Text;
	};

	virtual bool IsConnected() const = 0;
	/** Plain-text private message to a friend (account id). Returns false and an error text if it was not sent. */
	virtual bool SendChat(const FString& FriendAccountId, const FString& Text, FString& OutError) = 0;
	virtual TArray<FChatLine> GetHistory(const FString& FriendAccountId) const = 0;
	virtual int32 GetUnread(const FString& FriendAccountId) const = 0;
	virtual void ClearUnread(const FString& FriendAccountId) = 0;
	/** Presence text of an online friend ("" if offline or unknown). */
	virtual bool GetFriendStatus(const FString& FriendAccountId, FString& OutStatus) const = 0;

	/** Own join address (host:port of the game server the player is on, "" = none); shared with friends only. */
	virtual void SetOwnJoinAddress(const FString& HostPort) = 0;
	/** The address a friend announced, validated (host:port, nothing else). */
	virtual bool GetFriendJoinAddress(const FString& FriendAccountId, FString& OutHostPort) const = 0;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnChatReceived, const FString& /*FriendAccountId*/);
	virtual FOnChatReceived& OnChatReceived() = 0;
	DECLARE_MULTICAST_DELEGATE(FOnSocialStateChanged);
	virtual FOnSocialStateChanged& OnSocialStateChanged() = 0;
};
