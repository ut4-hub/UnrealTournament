// UT4 UE5.9 port: what the game UI needs from presence and friend chat (implemented in OnlineSubsystemUT).
#pragma once

#include "CoreMinimal.h"

class ONLINESUBSYSTEMUT_API IUTSocial
{
public:
	virtual ~IUTSocial() = default;

	/** The social connection of the running online subsystem, or null (dedicated server, not available). */
	static TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Get();

	/** "host:port" for the join address, or "" when it is not something safe to put into a travel URL. */
	static FString MakeJoinAddress(const FString& Host, int32 Port)
	{
		if (Host.IsEmpty() || Host.Len() > 70 || Port < 1 || Port > 65535) { return FString(); }
		for (TCHAR C : Host)
		{
			if (!(FChar::IsAlnum(C) || C == '.' || C == '-')) { return FString(); }
		}
		return FString::Printf(TEXT("%s:%d"), *Host, Port);
	}

	/** Presence text as sent on the wire: status, then optionally a unit separator and the join address. */
	static FString JoinStatusAndAddress(const FString& Status, const FString& Address)
	{
		return Address.IsEmpty() ? Status : Status + FString(TEXT("\x1f")) + Address;
	}
	static void SplitStatusAndAddress(const FString& Wire, FString& OutStatus, FString& OutAddress)
	{
		int32 Sep = INDEX_NONE;
		if (Wire.FindChar(TCHAR(0x1f), Sep)) { OutStatus = Wire.Left(Sep); OutAddress = Wire.Mid(Sep + 1).Left(80); }
		else { OutStatus = Wire; OutAddress.Empty(); }
	}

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
