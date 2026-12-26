// UT4 UE5.9 port: presence and friend chat over XMPP (websocket), the "social" connection.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/OnlinePresenceInterface.h"
#include "UTSocialApi.h"
#include "XmppConnection.h"

class FOnlineSubsystemUT;

/**
 * One XMPP connection per logged-in player:
 *  - the master says where to connect (GET friends/api/public/xmpp): the complete wss address, no host name in the
 *    client; no address = quietly off
 *  - login is JID = account id, password = the player's access token (the chat server checks it against the master)
 *  - everything is asynchronous with time limits; a dead chat server never delays login, joining or a frame
 *  - reconnect with growing, randomised pauses; XMPP ping every 25 s keeps the connection below any idle limit
 *  - friendship is decided by the master (it fills the chat server's rosters); this class never adds contacts
 *  - nothing is logged about chat text or tokens
 */
class FOnlineSocialUT : public IOnlinePresence, public IUTSocial, public TSharedFromThis<FOnlineSocialUT, ESPMode::ThreadSafe>
{
public:
	explicit FOnlineSocialUT(FOnlineSubsystemUT* InSubsystem);
	virtual ~FOnlineSocialUT();

	void Start();   // after login
	void Stop();    // on logout / shutdown

	// IUTSocial
	virtual bool IsConnected() const override;
	virtual bool SendChat(const FString& FriendAccountId, const FString& Text, FString& OutError) override;
	virtual TArray<FChatLine> GetHistory(const FString& FriendAccountId) const override;
	virtual int32 GetUnread(const FString& FriendAccountId) const override;
	virtual void ClearUnread(const FString& FriendAccountId) override;
	virtual void SetOwnJoinAddress(const FString& HostPort) override;
	virtual bool GetFriendJoinAddress(const FString& FriendAccountId, FString& OutHostPort) const override;
	static bool IsValidHostPort(const FString& In);
	virtual bool GetFriendStatus(const FString& FriendAccountId, FString& OutStatus) const override;
	virtual FOnChatReceived& OnChatReceived() override { return ChatReceived; }
	virtual FOnSocialStateChanged& OnSocialStateChanged() override { return StateChanged; }

	// IOnlinePresence
	virtual void SetPresence(const FUniqueNetId& User, const FOnlineUserPresenceStatus& Status, const FOnPresenceTaskCompleteDelegate& Delegate = FOnPresenceTaskCompleteDelegate()) override;
	virtual void QueryPresence(const FUniqueNetId& User, const FOnPresenceTaskCompleteDelegate& Delegate = FOnPresenceTaskCompleteDelegate()) override;
	virtual EOnlineCachedResult::Type GetCachedPresence(const FUniqueNetId& User, TSharedPtr<FOnlineUserPresence>& OutPresence) override;
	virtual EOnlineCachedResult::Type GetCachedPresenceForApp(const FUniqueNetId& LocalUserId, const FUniqueNetId& User, const FString& AppId, TSharedPtr<FOnlineUserPresence>& OutPresence) override;

private:
	void FetchAddress();
	void Connect(const FString& Url, const FString& Domain);
	void ScheduleReconnect();
	void OnLoginComplete(const FXmppUserJid& Jid, bool bOk, const FString& Error);
	void OnLoginChanged(const FXmppUserJid& Jid, EXmppLoginStatus::Type State);
	void DropConnection();
	void PushOwnPresence();
	static FString CleanText(const FString& In, int32 MaxLen);

	FOnlineSubsystemUT* Subsystem;
	TSharedPtr<IXmppConnection> Connection;
	FString CachedUrl, CachedDomain, MyAccountId;
	bool bRunning = false;
	bool bConnecting = false;
	int32 Attempt = 0;
	FTSTicker::FDelegateHandle ReconnectHandle;
	FDelegateHandle LoginHandle, LoginChangedHandle, PresenceHandle, ChatHandle;

	FOnlineUserPresenceStatus OwnStatus;
	TMap<FString, TSharedRef<FOnlineUserPresence>> PresenceCache;
	TMap<FString, TArray<IUTSocial::FChatLine>> History;
	TMap<FString, FString> JoinCache;
	FString OwnJoin;
	TMap<FString, int32> Unread;
	TArray<double> SendTimes;   // for the send rate limit
	IUTSocial::FOnChatReceived ChatReceived;
	IUTSocial::FOnSocialStateChanged StateChanged;
};
