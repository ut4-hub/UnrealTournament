// UT4 UE5.9 port: presence and friend chat over XMPP (websocket).
#include "OnlineSocialUT.h"
#include "OnlineSubsystemUT.h"
#include "OnlineSubsystemUTTypes.h"
#include "OnlineIdentityUT.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "XmppModule.h"
#include "XmppConnection.h"
#include "XmppPresence.h"
#include "XmppChat.h"

DEFINE_LOG_CATEGORY_STATIC(LogUTSocial, Log, All);

namespace
{
	const int32 MaxSendLen = 256;
	const int32 MaxHistory = 50;
	const double SendWindowSeconds = 5.0;
	const int32 SendsPerWindow = 5;

	bool IsPlainId(const FString& Id)
	{
		if (Id.IsEmpty() || Id.Len() > 64) { return false; }
		for (TCHAR C : Id) { if (!FChar::IsAlnum(C)) { return false; } }
		return true;
	}

	/** wss:// only. ws:// is accepted only in builds made for tests. */
	bool ParseUrl(const FString& Url, FString& OutScheme, FString& OutHost, int32& OutPort)
	{
		FString Rest;
		if (Url.StartsWith(TEXT("wss://"))) { OutScheme = TEXT("wss://"); Rest = Url.Mid(6); OutPort = 443; }
#if UT_SOCIAL_TEST_WS
		else if (Url.StartsWith(TEXT("ws://"))) { OutScheme = TEXT("ws://"); Rest = Url.Mid(5); OutPort = 80; }
#endif
		else { return false; }
		int32 Slash;
		if (Rest.FindChar('/', Slash)) { Rest = Rest.Left(Slash); }   // the server answers on the root path only
		FString Host = Rest, PortStr;
		if (Rest.Split(TEXT(":"), &Host, &PortStr)) { OutPort = FCString::Atoi(*PortStr); }
		if (Host.IsEmpty() || OutPort <= 0 || OutPort > 65535) { return false; }
		for (TCHAR C : Host) { if (!(FChar::IsAlnum(C) || C == '.' || C == '-')) { return false; } }
		OutHost = Host;
		return true;
	}
}

FOnlineSocialUT::FOnlineSocialUT(FOnlineSubsystemUT* InSubsystem) : Subsystem(InSubsystem) {}

FOnlineSocialUT::~FOnlineSocialUT()
{
	Stop();
}

FString FOnlineSocialUT::CleanText(const FString& In, int32 MaxLen)
{
	FString Out;
	for (TCHAR C : In)
	{
		if (C == '\n' || C == '\t') { Out.AppendChar(' '); }
		else if (C >= 32 && C != 127) { Out.AppendChar(C); }
	}
	return Out.Left(MaxLen);
}

bool FOnlineSocialUT::IsConnected() const
{
	return Connection.IsValid() && Connection->GetLoginStatus() == EXmppLoginStatus::LoggedIn;
}

void FOnlineSocialUT::Start()
{
	if (bRunning) { return; }
	FUniqueNetIdPtr Id = Subsystem->GetIdentityInterface()->GetUniquePlayerId(0);
	if (!Id.IsValid() || !IsPlainId(Id->ToString())) { return; }
	MyAccountId = Id->ToString();
	bRunning = true;
	Attempt = 0;
	FetchAddress();
}

void FOnlineSocialUT::Stop()
{
	bRunning = false;
	if (ReconnectHandle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(ReconnectHandle); ReconnectHandle.Reset(); }
	DropConnection();
	History.Reset();
	Unread.Reset();
	PresenceCache.Reset();
	StateChanged.Broadcast();
}

void FOnlineSocialUT::FetchAddress()
{
	if (!bRunning || bConnecting) { return; }
	bConnecting = true;
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Subsystem->GetServiceBaseUrl(TEXT("friends")) + TEXT("/friends/api/public/xmpp"));
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(10.f);
	Req->SetHeader(TEXT("Authorization"), TEXT("bearer ") + Subsystem->GetIdentityInterface()->GetAuthToken(0));
	TWeakPtr<FOnlineSocialUT, ESPMode::ThreadSafe> Weak = AsShared();
	Req->OnProcessRequestComplete().BindLambda([Weak](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		TSharedPtr<FOnlineSocialUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		Self->bConnecting = false;
		if (!Self->bRunning) { return; }
		if (bConnected && Resp.IsValid() && Resp->GetResponseCode() == 200)
		{
			TSharedPtr<FJsonObject> Obj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Resp->GetContentAsString());
			bool bEnabled = false;
			FString Url, Domain;
			if (FJsonSerializer::Deserialize(Reader, Obj) && Obj.IsValid() && Obj->TryGetBoolField(TEXT("enabled"), bEnabled) && bEnabled
				&& Obj->TryGetStringField(TEXT("url"), Url) && Obj->TryGetStringField(TEXT("domain"), Domain) && !Domain.IsEmpty())
			{
				Self->Connect(Url, Domain);
			}
			else
			{
				UE_LOG(LogUTSocial, Log, TEXT("Presence and chat are off (the master did not offer an address)."));
			}
			return;
		}
		if (bConnected && Resp.IsValid() && Resp->GetResponseCode() == 404)
		{
			UE_LOG(LogUTSocial, Log, TEXT("Presence and chat are off (this master does not support them)."));
			return;
		}
		Self->ScheduleReconnect();
	});
	Req->ProcessRequest();
}

void FOnlineSocialUT::Connect(const FString& Url, const FString& Domain)
{
	FString Scheme, Host;
	int32 Port = 0;
	if (!ParseUrl(Url, Scheme, Host, Port))
	{
		UE_LOG(LogUTSocial, Warning, TEXT("Presence and chat are off: the offered address is not a wss:// address."));
		return;
	}
	for (TCHAR C : Domain) { if (!(FChar::IsAlnum(C) || C == '.' || C == '-')) { return; } }
	CachedUrl = Url;
	CachedDomain = Domain;
	DropConnection();

	FXmppServer Server;
	Server.ServerAddr = Scheme + Host;
	Server.ServerPort = Port;
	Server.Domain = Domain;
	Server.AppId = TEXT("UT");
	Server.Platform = FPlatformProperties::IniPlatformName();
	Server.PlatformUserId = MyAccountId;
	Server.bUseSSL = true;
	Server.bUsePlainTextAuth = true;        // the token is the password; the transport is TLS (wss)
	Server.PingInterval = 25.f;             // well below any idle limit of a proxy in front
	Server.PingTimeout = 20.f;
	Server.MaxPingRetries = 1;
	Server.bPrivateChatFriendsOnly = true;  // belt and braces: the server already refuses strangers

	Connection = FXmppModule::Get().CreateConnection(MyAccountId);
	Connection->SetServer(Server);
	LoginHandle = Connection->OnLoginComplete().AddRaw(this, &FOnlineSocialUT::OnLoginComplete);
	LoginChangedHandle = Connection->OnLoginChanged().AddRaw(this, &FOnlineSocialUT::OnLoginChanged);

	TWeakPtr<FOnlineSocialUT, ESPMode::ThreadSafe> Weak = AsShared();
	if (IXmppPresencePtr Pres = Connection->Presence())
	{
		PresenceHandle = Pres->OnReceivePresence().AddLambda([Weak](const TSharedRef<IXmppConnection>&, const FXmppUserJid& From, const TSharedRef<FXmppUserPresence>& P)
		{
			TSharedPtr<FOnlineSocialUT, ESPMode::ThreadSafe> Self = Weak.Pin();
			if (!Self.IsValid() || From.Id == Self->MyAccountId || !IsPlainId(From.Id)) { return; }
			TSharedRef<FOnlineUserPresence> Out = MakeShared<FOnlineUserPresence>();
			Out->bIsOnline = P->bIsAvailable;
			Out->Status.State = P->bIsAvailable ? EOnlinePresenceState::Online : EOnlinePresenceState::Offline;
			// status text, then optionally a unit separator and the host:port of the friend's server
			FString Text = P->StatusStr, Join;
			int32 Sep = INDEX_NONE;
			if (Text.FindChar(TCHAR(0x1f), Sep)) { Join = Text.Mid(Sep + 1).Left(80); Text = Text.Left(Sep); }
			Out->Status.StatusStr = CleanText(Text, 120);
			if (P->bIsAvailable && IsValidHostPort(Join)) { Self->JoinCache.Add(From.Id, Join); } else { Self->JoinCache.Remove(From.Id); }
			if (P->bIsAvailable) { Self->PresenceCache.Add(From.Id, Out); } else { Self->PresenceCache.Remove(From.Id); }
			Self->TriggerOnPresenceReceivedDelegates(*FUniqueNetIdUT::Create(From.Id), Out);
			Self->StateChanged.Broadcast();
		});
	}
	if (IXmppChatPtr Chat = Connection->PrivateChat())
	{
		ChatHandle = Chat->OnReceiveChat().AddLambda([Weak](const TSharedRef<IXmppConnection>&, const FXmppUserJid& From, const TSharedRef<FXmppChatMessage>& Msg)
		{
			TSharedPtr<FOnlineSocialUT, ESPMode::ThreadSafe> Self = Weak.Pin();
			if (!Self.IsValid() || From.Id == Self->MyAccountId || !IsPlainId(From.Id)) { return; }
			const FString Text = CleanText(Msg->Body, 512);
			if (Text.IsEmpty()) { return; }
			TArray<IUTSocial::FChatLine>& H = Self->History.FindOrAdd(From.Id);
			H.Add(IUTSocial::FChatLine{ false, Text });
			if (H.Num() > MaxHistory) { H.RemoveAt(0, H.Num() - MaxHistory); }
			Self->Unread.FindOrAdd(From.Id)++;
			Self->ChatReceived.Broadcast(From.Id);
		});
	}
	Connection->Login(MyAccountId, Subsystem->GetIdentityInterface()->GetAuthToken(0));
}

void FOnlineSocialUT::DropConnection()
{
	if (Connection.IsValid())
	{
		Connection->OnLoginComplete().Remove(LoginHandle);
		Connection->OnLoginChanged().Remove(LoginChangedHandle);
		if (IXmppPresencePtr Pres = Connection->Presence()) { Pres->OnReceivePresence().Remove(PresenceHandle); }
		if (IXmppChatPtr Chat = Connection->PrivateChat()) { Chat->OnReceiveChat().Remove(ChatHandle); }
		Connection->Logout();
		if (FXmppModule::IsAvailable()) { FXmppModule::Get().RemoveConnection(MyAccountId); }
		Connection.Reset();
	}
	PresenceCache.Reset();
}

void FOnlineSocialUT::ScheduleReconnect()
{
	if (!bRunning || ReconnectHandle.IsValid()) { return; }
	// 5 s, 10 s, 20 s ... up to 5 minutes, each +-30 %
	const float Base = FMath::Min(300.f, 5.f * FMath::Pow(2.f, (float)FMath::Min(Attempt, 6)));
	const float Delay = Base * FMath::FRandRange(0.7f, 1.3f);
	++Attempt;
	TWeakPtr<FOnlineSocialUT, ESPMode::ThreadSafe> Weak = AsShared();
	ReconnectHandle = FTSTicker::GetCoreTicker().AddTicker(TEXT("UTSocialReconnect"), Delay, [Weak](float)
	{
		if (TSharedPtr<FOnlineSocialUT, ESPMode::ThreadSafe> Self = Weak.Pin())
		{
			Self->ReconnectHandle.Reset();
			Self->DropConnection();
			Self->FetchAddress();   // also picks up a fresh token and a changed address
		}
		return false;
	});
}

void FOnlineSocialUT::OnLoginComplete(const FXmppUserJid& Jid, bool bOk, const FString& Error)
{
	if (bOk)
	{
		Attempt = 0;
		UE_LOG(LogUTSocial, Log, TEXT("Presence and chat connected."));
		PushOwnPresence();
		StateChanged.Broadcast();
	}
	else
	{
		UE_LOG(LogUTSocial, Log, TEXT("Presence and chat login failed; will retry."));
		ScheduleReconnect();
	}
}

void FOnlineSocialUT::OnLoginChanged(const FXmppUserJid& Jid, EXmppLoginStatus::Type State)
{
	if (State == EXmppLoginStatus::LoggedOut && bRunning)
	{
		StateChanged.Broadcast();
		ScheduleReconnect();
	}
}

void FOnlineSocialUT::PushOwnPresence()
{
	if (!IsConnected()) { return; }
	if (IXmppPresencePtr Pres = Connection->Presence())
	{
		FXmppUserPresence P;
		P.Status = EXmppPresenceStatus::Online;
		P.bIsAvailable = true;
		P.StatusStr = OwnStatus.StatusStr + (OwnJoin.IsEmpty() ? FString() : FString(TEXT("\x1f")) + OwnJoin);
		Pres->UpdatePresence(P);
	}
}

bool FOnlineSocialUT::SendChat(const FString& FriendAccountId, const FString& TextIn, FString& OutError)
{
	if (!IsConnected()) { OutError = TEXT("Chat is not connected."); return false; }
	if (!IsPlainId(FriendAccountId)) { OutError = TEXT("Invalid friend."); return false; }
	const FString Text = CleanText(TextIn, 100000).TrimStartAndEnd();
	if (Text.IsEmpty()) { return false; }
	if (Text.Len() > MaxSendLen) { OutError = FString::Printf(TEXT("Message too long (max %d characters)."), MaxSendLen); return false; }
	const double Now = FPlatformTime::Seconds();
	SendTimes.RemoveAll([Now](double T) { return Now - T > SendWindowSeconds; });
	if (SendTimes.Num() >= SendsPerWindow) { OutError = TEXT("You are sending too fast."); return false; }
	IXmppChatPtr Chat = Connection->PrivateChat();
	if (!Chat.IsValid() || !Chat->SendChat(FXmppUserJid(FriendAccountId, CachedDomain), Text)) { OutError = TEXT("Could not send."); return false; }
	SendTimes.Add(Now);
	TArray<IUTSocial::FChatLine>& H = History.FindOrAdd(FriendAccountId);
	H.Add(IUTSocial::FChatLine{ true, Text });
	if (H.Num() > MaxHistory) { H.RemoveAt(0, H.Num() - MaxHistory); }
	return true;
}

TArray<IUTSocial::FChatLine> FOnlineSocialUT::GetHistory(const FString& FriendAccountId) const
{
	const TArray<FChatLine>* H = History.Find(FriendAccountId);
	return H ? *H : TArray<FChatLine>();
}

bool FOnlineSocialUT::IsValidHostPort(const FString& In)
{
	// letters, digits, dot and hyphen for the host, then ":" and a port; nothing else (it is typed into a travel URL)
	FString Host, Port;
	if (In.Len() < 3 || In.Len() > 80 || !In.Split(TEXT(":"), &Host, &Port) || Host.IsEmpty() || Port.IsEmpty() || Port.Len() > 5 || !Port.IsNumeric()) { return false; }
	const int32 P = FCString::Atoi(*Port);
	if (P < 1 || P > 65535) { return false; }
	for (TCHAR C : Host)
	{
		if (!(FChar::IsAlnum(C) || C == '.' || C == '-')) { return false; }
	}
	return true;
}

void FOnlineSocialUT::SetOwnJoinAddress(const FString& HostPort)
{
	const FString New = IsValidHostPort(HostPort) ? HostPort : FString();
	if (New != OwnJoin) { OwnJoin = New; PushOwnPresence(); }
}

bool FOnlineSocialUT::GetFriendJoinAddress(const FString& FriendAccountId, FString& OutHostPort) const
{
	const FString* J = JoinCache.Find(FriendAccountId);
	if (!J) { return false; }
	OutHostPort = *J;
	return true;
}

bool FOnlineSocialUT::GetFriendStatus(const FString& FriendAccountId, FString& OutStatus) const
{
	const TSharedRef<FOnlineUserPresence>* P = PresenceCache.Find(FriendAccountId);
	if (!P) { return false; }
	OutStatus = (*P)->Status.StatusStr;
	return true;
}

int32 FOnlineSocialUT::GetUnread(const FString& FriendAccountId) const
{
	const int32* N = Unread.Find(FriendAccountId);
	return N ? *N : 0;
}

void FOnlineSocialUT::ClearUnread(const FString& FriendAccountId)
{
	Unread.Remove(FriendAccountId);
}

void FOnlineSocialUT::SetPresence(const FUniqueNetId& User, const FOnlineUserPresenceStatus& Status, const FOnPresenceTaskCompleteDelegate& Delegate)
{
	OwnStatus.StatusStr = CleanText(Status.StatusStr, 120);
	OwnStatus.State = Status.State;
	PushOwnPresence();   // sent when connected; kept and sent at the next login otherwise
	Delegate.ExecuteIfBound(User, true);
}

void FOnlineSocialUT::QueryPresence(const FUniqueNetId& User, const FOnPresenceTaskCompleteDelegate& Delegate)
{
	// Presence of friends arrives by itself from the chat server; nothing to ask.
	Delegate.ExecuteIfBound(User, PresenceCache.Contains(User.ToString()));
}

EOnlineCachedResult::Type FOnlineSocialUT::GetCachedPresence(const FUniqueNetId& User, TSharedPtr<FOnlineUserPresence>& OutPresence)
{
	if (User.ToString() == MyAccountId)
	{
		TSharedRef<FOnlineUserPresence> Mine = MakeShared<FOnlineUserPresence>();
		Mine->bIsOnline = true;
		Mine->Status = OwnStatus;
		if (Mine->Status.State == EOnlinePresenceState::Offline) { Mine->Status.State = EOnlinePresenceState::Online; }
		OutPresence = Mine;
		return EOnlineCachedResult::Success;
	}
	if (const TSharedRef<FOnlineUserPresence>* Found = PresenceCache.Find(User.ToString()))
	{
		OutPresence = *Found;
		return EOnlineCachedResult::Success;
	}
	return EOnlineCachedResult::NotFound;
}

EOnlineCachedResult::Type FOnlineSocialUT::GetCachedPresenceForApp(const FUniqueNetId& LocalUserId, const FUniqueNetId& User, const FString& AppId, TSharedPtr<FOnlineUserPresence>& OutPresence)
{
	return GetCachedPresence(User, OutPresence);
}
