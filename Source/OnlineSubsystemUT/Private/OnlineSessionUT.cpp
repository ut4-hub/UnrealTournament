// Copyright Epic Games, Inc. All Rights Reserved.

#include "OnlineSessionUT.h"

#include "UObject/CoreNet.h"
#include "Online/OnlineBase.h"
#include "Interfaces/OnlineIdentityInterface.h"

#include "NboSerializerUT.h"
#include "OnlineAsyncTaskManager.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUT.h"
#include "OnlineIdentityUT.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#if WITH_ENGINE
#include "OnlineSubsystemUtils.h"
#endif //WITH_ENGINE
#include "SocketSubsystem.h"
#include "Online/OnlineSessionNames.h"


/**
 * The UDP port our query beacon (AOnlineBeaconHost) listens on, as configured in
 * DefaultEngine.ini. Used both when registering ourselves with the master server and,
 * client-side, as the assumed beacon port for peers whose session record predates the
 * master server carrying a beaconPort field.
 */
/**
 * The address this server should be advertised under, from
 * [OnlineSubsystemUT] ServerAddressOverride in DefaultEngine.ini (empty = let the master
 * server decide).
 *
 * UT4MasterServer always overwrites the submitted serverAddress with the source IP of the
 * registration request (MatchmakingController.CreateGameServer). When the game server and
 * the master server share a host, that source IP is the docker bridge gateway (172.x), so
 * every client in the browser is handed an address it cannot reach. The master server does
 * honour a trusted proxy header though -- appsettings.json sets
 * ProxyClientIPHeader=X-Forwarded-For -- so a server that knows its own reachable address
 * can state it without any master-server change.
 */
static FString GetServerAddressOverride()
{
	FString Address;
	GConfig->GetString(TEXT("OnlineSubsystemUT"), TEXT("ServerAddressOverride"), Address, GEngineIni);
	return Address.TrimStartAndEnd();
}

static int32 GetConfiguredBeaconPort()
{
	int32 BeaconPort = 7787;
	GConfig->GetInt(TEXT("/Script/OnlineSubsystemUtils.OnlineBeaconHost"), TEXT("ListenPort"), BeaconPort, GEngineIni);
	return BeaconPort > 0 ? BeaconPort : 7787;
}


FOnlineSessionInfoUT::FOnlineSessionInfoUT() :
	HostAddr(NULL),
	SessionId(FUniqueNetIdUT::EmptyId())
{
}

void FOnlineSessionInfoUT::Init(const FOnlineSubsystemUT& Subsystem)
{
	// Read the IP from the system
	bool bCanBindAll;
	HostAddr = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetLocalHostAddr(*GLog, bCanBindAll);

	// The below is a workaround for systems that set hostname to a distinct address from 127.0.0.1 on a loopback interface.
	// See e.g. https://www.debian.org/doc/manuals/debian-reference/ch05.en.html#_the_hostname_resolution
	// and http://serverfault.com/questions/363095/why-does-my-hostname-appear-with-the-address-127-0-1-1-rather-than-127-0-0-1-in
	// Since we bind to 0.0.0.0, we won't answer on 127.0.1.1, so we need to advertise ourselves as 127.0.0.1 for any other loopback address we may have.
	uint32 HostIp = 0;
	HostAddr->GetIp(HostIp); // will return in host order
	// if this address is on loopback interface, advertise it as 127.0.0.1
	if ((HostIp & 0xff000000) == 0x7f000000)
	{
		HostAddr->SetIp(0x7f000001);	// 127.0.0.1
	}

	// Now set the port that was configured
#if WITH_ENGINE
	// jntodo: can we put anything here if we don't have engine code?
	HostAddr->SetPort(GetPortFromNetDriver(Subsystem.GetInstanceName()));
#endif //WITH_ENGINE

	FGuid OwnerGuid;
	FPlatformMisc::CreateGuid(OwnerGuid);
	SessionId = FUniqueNetIdUT::Create(OwnerGuid.ToString());
}

/**
 *	Async task for ending a UT online session
 */
class FOnlineAsyncTaskUTEndSession : public FOnlineAsyncTaskBasic<FOnlineSubsystemUT>
{
private:
	/** Name of session ending */
	FName SessionName;

public:
	FOnlineAsyncTaskUTEndSession(class FOnlineSubsystemUT* InSubsystem, FName InSessionName) :
		FOnlineAsyncTaskBasic(InSubsystem),
		SessionName(InSessionName)
	{
	}

	~FOnlineAsyncTaskUTEndSession()
	{
	}

	/**
	 *	Get a human readable description of task
	 */
	virtual FString ToString() const override
	{
		return FString::Printf(TEXT("FOnlineAsyncTaskUTEndSession bWasSuccessful: %d SessionName: %s"), WasSuccessful(), *SessionName.ToString());
	}

	/**
	 * Give the async task time to do its work
	 * Can only be called on the async task manager thread
	 */
	virtual void Tick() override
	{
		bIsComplete = true;
		bWasSuccessful = true;
	}

	/**
	 * Give the async task a chance to marshal its data back to the game thread
	 * Can only be called on the game thread by the async task manager
	 */
	virtual void Finalize() override
	{
		IOnlineSessionPtr SessionInt = Subsystem->GetSessionInterface();
		FNamedOnlineSession* Session = SessionInt->GetNamedSession(SessionName);
		if (Session)
		{
			Session->SessionState = EOnlineSessionState::Ended;
		}
	}

	/**
	 *	Async task is given a chance to trigger it's delegates
	 */
	virtual void TriggerDelegates() override
	{
		IOnlineSessionPtr SessionInt = Subsystem->GetSessionInterface();
		if (SessionInt.IsValid())
		{
			SessionInt->TriggerOnEndSessionCompleteDelegates(SessionName, bWasSuccessful);
		}
	}
};

/**
 *	Async task for destroying a UT online session
 */
class FOnlineAsyncTaskUTDestroySession : public FOnlineAsyncTaskBasic<FOnlineSubsystemUT>
{
private:
	/** Name of session ending */
	FName SessionName;

public:
	FOnlineAsyncTaskUTDestroySession(class FOnlineSubsystemUT* InSubsystem, FName InSessionName) :
		FOnlineAsyncTaskBasic(InSubsystem),
		SessionName(InSessionName)
	{
	}

	~FOnlineAsyncTaskUTDestroySession()
	{
	}

	/**
	 *	Get a human readable description of task
	 */
	virtual FString ToString() const override
	{
		return FString::Printf(TEXT("FOnlineAsyncTaskUTDestroySession bWasSuccessful: %d SessionName: %s"), WasSuccessful(), *SessionName.ToString());
	}

	/**
	 * Give the async task time to do its work
	 * Can only be called on the async task manager thread
	 */
	virtual void Tick() override
	{
		bIsComplete = true;
		bWasSuccessful = true;
	}

	/**
	 * Give the async task a chance to marshal its data back to the game thread
	 * Can only be called on the game thread by the async task manager
	 */
	virtual void Finalize() override
	{
		IOnlineSessionPtr SessionInt = Subsystem->GetSessionInterface();
		if (SessionInt.IsValid())
		{
			FNamedOnlineSession* Session = SessionInt->GetNamedSession(SessionName);
			if (Session)
			{
				SessionInt->RemoveNamedSession(SessionName);
			}
		}
	}

	/**
	 *	Async task is given a chance to trigger it's delegates
	 */
	virtual void TriggerDelegates() override
	{
		IOnlineSessionPtr SessionInt = Subsystem->GetSessionInterface();
		if (SessionInt.IsValid())
		{
			SessionInt->TriggerOnDestroySessionCompleteDelegates(SessionName, bWasSuccessful);
		}
	}
};

bool FOnlineSessionUT::CreateSession(int32 HostingPlayerNum, FName SessionName, const FOnlineSessionSettings& NewSessionSettings)
{
	uint32 Result = ONLINE_FAIL;

	// Check for an existing session
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session == NULL)
	{
		// Create a new session and deep copy the game settings
		Session = AddNamedSession(SessionName, NewSessionSettings);
		check(Session);
		Session->bHosting = true;
		Session->SessionState = EOnlineSessionState::Creating;
		Session->NumOpenPrivateConnections = NewSessionSettings.NumPrivateConnections;
		Session->NumOpenPublicConnections = NewSessionSettings.NumPublicConnections;	// always start with full public connections, local player will register later

		Session->HostingPlayerNum = HostingPlayerNum;

		check(UTSubsystem);
		IOnlineIdentityPtr Identity = UTSubsystem->GetIdentityInterface();
		if (Identity.IsValid())
		{
			Session->OwningUserId = Identity->GetUniquePlayerId(HostingPlayerNum);
			Session->OwningUserName = Identity->GetPlayerNickname(HostingPlayerNum);
		}

		// if did not get a valid one, use just something
		if (!Session->OwningUserId.IsValid())
		{
			Session->OwningUserId = FUniqueNetIdUT::Create(FString::Printf(TEXT("%d"), HostingPlayerNum));
			Session->OwningUserName = FString(TEXT("UTUser"));
		}

		// Setup the host session info
		FOnlineSessionInfoUT* NewSessionInfo = new FOnlineSessionInfoUT();
		NewSessionInfo->Init(*UTSubsystem);
		Session->SessionInfo = MakeShareable(NewSessionInfo);

		Result = UpdateLANStatus();

		if (Result != ONLINE_IO_PENDING)
		{
			// Set the game state as pending (not started)
			Session->SessionState = EOnlineSessionState::Pending;

			if (Result != ONLINE_SUCCESS)
			{
				// Clean up the session info so we don't get into a confused state
				RemoveNamedSession(SessionName);
			}
			else
			{
				RegisterLocalPlayers(Session);
			}
		}
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Cannot create session '%s': session already exists."), *SessionName.ToString());
	}

	if (Result != ONLINE_IO_PENDING)
	{
		if (Result == ONLINE_SUCCESS || Result == ONLINE_IO_PENDING)
	{
		RegisterServerWithMaster(SessionName, NewSessionSettings);
	}
	TriggerOnCreateSessionCompleteDelegates(SessionName, (Result == ONLINE_SUCCESS));
	}
	
	return Result == ONLINE_IO_PENDING || Result == ONLINE_SUCCESS;
}

bool FOnlineSessionUT::CreateSession(const FUniqueNetId& HostingPlayerId, FName SessionName, const FOnlineSessionSettings& NewSessionSettings)
{
	// todo: use proper	HostingPlayerId
	return CreateSession(0, SessionName, NewSessionSettings);
}

bool FOnlineSessionUT::NeedsToAdvertise()
{
	UE::TScopeLock ScopeLock(SessionLock);

	bool bResult = false;
	for (int32 SessionIdx=0; SessionIdx < Sessions.Num(); SessionIdx++)
	{
		FNamedOnlineSession& Session = Sessions[SessionIdx];
		if (NeedsToAdvertise(Session))
		{
			bResult = true;
			break;
		}
	}

	return bResult;
}

bool FOnlineSessionUT::NeedsToAdvertise( FNamedOnlineSession& Session )
{
	// In UT, we have to imitate missing online service functionality, so we advertise:
	// a) LAN match with open public connections (same as usually)
	// b) Not started public LAN session (same as usually)
	// d) Joinable presence-enabled session that would be advertised with in an online service
	// (all of that only if we're server)
	return Session.SessionSettings.bShouldAdvertise && IsHost(Session) &&
		(
			(
			  Session.SessionSettings.bIsLANMatch && 			  
			  (Session.SessionState != EOnlineSessionState::InProgress || (Session.SessionSettings.bAllowJoinInProgress && Session.NumOpenPublicConnections > 0))
			) 
			||
			(
				Session.SessionSettings.bAllowJoinViaPresence || Session.SessionSettings.bAllowJoinViaPresenceFriendsOnly
			)
		);		
}

bool FOnlineSessionUT::IsSessionJoinable(const FNamedOnlineSession& Session) const
{
	const FOnlineSessionSettings& Settings = Session.SessionSettings;

	// LAN beacons are implicitly advertised.
	const bool bIsAdvertised = Settings.bShouldAdvertise || Settings.bIsLANMatch;
	const bool bIsMatchInProgress = Session.SessionState == EOnlineSessionState::InProgress;

	const bool bJoinableFromProgress = (!bIsMatchInProgress || Settings.bAllowJoinInProgress);

	const bool bAreSpacesAvailable = Session.NumOpenPublicConnections > 0;

	// LAN matches don't care about private connections / invites.
	// LAN matches don't care about presence information.
	return bIsAdvertised && bJoinableFromProgress && bAreSpacesAvailable;
}


uint32 FOnlineSessionUT::UpdateLANStatus()
{
	uint32 Result = ONLINE_SUCCESS;

	if ( NeedsToAdvertise() )
	{
		// set up LAN session
		if (LANSessionManager.GetBeaconState() == ELanBeaconState::NotUsingLanBeacon)
		{
			FOnValidQueryPacketDelegate QueryPacketDelegate = FOnValidQueryPacketDelegate::CreateRaw(this, &FOnlineSessionUT::OnValidQueryPacketReceived);
			if (!LANSessionManager.Host(QueryPacketDelegate))
			{
				Result = ONLINE_FAIL;

				LANSessionManager.StopLANSession();
			}
		}
	}
	else
	{
		if (LANSessionManager.GetBeaconState() != ELanBeaconState::Searching)
		{
			// Tear down the LAN beacon
			LANSessionManager.StopLANSession();
		}
	}

	return Result;
}

bool FOnlineSessionUT::StartSession(FName SessionName)
{
	uint32 Result = ONLINE_FAIL;
	// Grab the session information by name
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session)
	{
		// Can't start a match multiple times
		if (Session->SessionState == EOnlineSessionState::Pending ||
			Session->SessionState == EOnlineSessionState::Ended)
		{
			// If this lan match has join in progress disabled, shut down the beacon
			Result = UpdateLANStatus();
			Session->SessionState = EOnlineSessionState::InProgress;
		}
		else
		{
			UE_LOG_ONLINE_SESSION(Warning,	TEXT("Can't start an online session (%s) in state %s"),
				*SessionName.ToString(),
				EOnlineSessionState::ToString(Session->SessionState));
		}
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Can't start an online game for session (%s) that hasn't been created"), *SessionName.ToString());
	}

	if (Result != ONLINE_IO_PENDING)
	{
		// Just trigger the delegate
		TriggerOnStartSessionCompleteDelegates(SessionName, (Result == ONLINE_SUCCESS) ? true : false);
	}

	return Result == ONLINE_SUCCESS || Result == ONLINE_IO_PENDING;
}

bool FOnlineSessionUT::UpdateSession(FName SessionName, FOnlineSessionSettings& UpdatedSessionSettings, bool bShouldRefreshOnlineData)
{
	bool bWasSuccessful = true;

	// Grab the session information by name
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session)
	{
		// @TODO ONLINE update LAN settings
		Session->SessionSettings = UpdatedSessionSettings;
		TriggerOnUpdateSessionCompleteDelegates(SessionName, bWasSuccessful);
	}

	return bWasSuccessful;
}

bool FOnlineSessionUT::EndSession(FName SessionName)
{
	uint32 Result = ONLINE_FAIL;

	// Grab the session information by name
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session)
	{
		// Can't end a match that isn't in progress
		if (Session->SessionState == EOnlineSessionState::InProgress)
		{
			Session->SessionState = EOnlineSessionState::Ended;

			// If the session should be advertised and the lan beacon was destroyed, recreate
			Result = UpdateLANStatus();
		}
		else
		{
			UE_LOG_ONLINE_SESSION(Warning, TEXT("Can't end session (%s) in state %s"),
				*SessionName.ToString(),
				EOnlineSessionState::ToString(Session->SessionState));
		}
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Can't end an online game for session (%s) that hasn't been created"),
			*SessionName.ToString());
	}

	if (Result != ONLINE_IO_PENDING)
	{
		if (Session)
		{
			Session->SessionState = EOnlineSessionState::Ended;
		}

		TriggerOnEndSessionCompleteDelegates(SessionName, (Result == ONLINE_SUCCESS) ? true : false);
	}

	return Result == ONLINE_SUCCESS || Result == ONLINE_IO_PENDING;
}

bool FOnlineSessionUT::DestroySession(FName SessionName, const FOnDestroySessionCompleteDelegate& CompletionDelegate)
{
	uint32 Result = ONLINE_FAIL;
	// Find the session in question
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session)
	{
		// The session info is no longer needed
		RemoveNamedSession(Session->SessionName);

		Result = UpdateLANStatus();
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Can't destroy a null online session (%s)"), *SessionName.ToString());
	}

#if WITH_ENGINE
	if (GetNumSessions() == 0)
	{
		IOnlineVoicePtr VoiceInt = UTSubsystem->GetVoiceInterface();
		if (VoiceInt.IsValid())
		{
			if (!UTSubsystem->IsDedicated())
			{
				// Stop local talkers
				VoiceInt->UnregisterLocalTalkers();
			}

			// Stop remote voice 
			VoiceInt->RemoveAllRemoteTalkers();
		}
	}
#endif //WITH_ENGINE

	if (Result != ONLINE_IO_PENDING)
	{
		CompletionDelegate.ExecuteIfBound(SessionName, (Result == ONLINE_SUCCESS) ? true : false);
		TriggerOnDestroySessionCompleteDelegates(SessionName, (Result == ONLINE_SUCCESS) ? true : false);
	}

	return Result == ONLINE_SUCCESS || Result == ONLINE_IO_PENDING;
}

bool FOnlineSessionUT::IsPlayerInSession(FName SessionName, const FUniqueNetId& UniqueId)
{
	return IsPlayerInSessionImpl(this, SessionName, UniqueId);
}

bool FOnlineSessionUT::StartMatchmaking(const TArray< FUniqueNetIdRef >& LocalPlayers, FName SessionName, const FOnlineSessionSettings& NewSessionSettings, TSharedRef<FOnlineSessionSearch>& SearchSettings)
{
	UE_LOG_ONLINE_SESSION(Warning, TEXT("StartMatchmaking is not supported on this platform. Use FindSessions or FindSessionById."));
	TriggerOnMatchmakingCompleteDelegates(SessionName, false);
	return false;
}

bool FOnlineSessionUT::CancelMatchmaking(int32 SearchingPlayerNum, FName SessionName)
{
	UE_LOG_ONLINE_SESSION(Warning, TEXT("CancelMatchmaking is not supported on this platform. Use CancelFindSessions."));
	TriggerOnCancelMatchmakingCompleteDelegates(SessionName, false);
	return false;
}

bool FOnlineSessionUT::CancelMatchmaking(const FUniqueNetId& SearchingPlayerId, FName SessionName)
{
	UE_LOG_ONLINE_SESSION(Warning, TEXT("CancelMatchmaking is not supported on this platform. Use CancelFindSessions."));
	TriggerOnCancelMatchmakingCompleteDelegates(SessionName, false);
	return false;
}

FString FOnlineSessionUT::GetAccessToken() const
{
	// Pull the bearer token cached by the identity interface at login.
	if (UTSubsystem)
	{
		IOnlineIdentityPtr Identity = UTSubsystem->GetIdentityInterface();
		if (Identity.IsValid())
		{
			FUniqueNetIdPtr UserId = Identity->GetUniquePlayerId(0);
			if (UserId.IsValid())
			{
				TSharedPtr<FUserOnlineAccount> Account = Identity->GetUserAccount(*UserId);
				if (Account.IsValid())
				{
					FString Token;
					Account->GetUserAttribute(TEXT("access_token"), Token);
					return Token;
				}
			}
		}
	}
	return FString();
}

bool FOnlineSessionUT::FindSessions(int32 SearchingPlayerNum, const TSharedRef<FOnlineSessionSearch>& SearchSettings)
{
	if (CurrentSessionSearch.IsValid() || SearchSettings->SearchState == EOnlineAsyncTaskState::InProgress)
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Ignoring game search request while one is pending"));
		return true;
	}

	SearchSettings->SearchResults.Empty();
	CurrentSessionSearch = SearchSettings;
	SessionSearchStartInSeconds = FPlatformTime::Seconds();
	SearchSettings->SearchState = EOnlineAsyncTaskState::InProgress;

	const FString Url = UTSubsystem->GetServiceBaseUrl(TEXT("ut")) + TEXT("/ut/api/matchmaking/session/matchMakingRequest");
	const FString Token = GetAccessToken();
	UE_LOG_ONLINE_SESSION(Warning, TEXT("UT FindSessions: GET %s"), *Url);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("GET"));
	if (!Token.IsEmpty())
	{
		Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *Token));
	}
	Req->OnProcessRequestComplete().BindLambda(
		[this](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			if (!CurrentSessionSearch.IsValid())
			{
				return;
			}
			const bool bHttpOk = bOk && Response.IsValid() && Response->GetResponseCode() == 200;
			if (bHttpOk)
			{
				TArray<TSharedPtr<FJsonValue>> Servers;
				TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
				if (FJsonSerializer::Deserialize(Reader, Servers))
				{
					for (const TSharedPtr<FJsonValue>& V : Servers)
					{
						const TSharedPtr<FJsonObject>* Obj;
						if (!V->TryGetObject(Obj)) { continue; }
						FOnlineSessionSearchResult Result;
						FString ServerAddr; (*Obj)->TryGetStringField(TEXT("serverAddress"), ServerAddr);
						int32 ServerPort = 7777; (*Obj)->TryGetNumberField(TEXT("serverPort"), ServerPort);
						FString ServerName; (*Obj)->TryGetStringField(TEXT("serverName"), ServerName);
						int32 MaxPlayers = 0; (*Obj)->TryGetNumberField(TEXT("maxPublicPlayers"), MaxPlayers);
						Result.Session.SessionSettings.NumPublicConnections = MaxPlayers;
						Result.Session.SessionSettings.Set(FName(TEXT("UT_SERVERNAME")), ServerName, EOnlineDataAdvertisementType::ViaOnlineService);
						Result.Session.SessionSettings.Set(FName(TEXT("UT_SERVERADDR")), ServerAddr, EOnlineDataAdvertisementType::ViaOnlineService);
						Result.Session.SessionSettings.Set(FName(TEXT("UT_SERVERPORT")), ServerPort, EOnlineDataAdvertisementType::ViaOnlineService);

						// UE5-PORT(ports): advertise the query beacon port. Without this the engine
						// falls back to DEFAULT_BEACON_PORT (15000) in OnlineSubsystem.cpp, so every
						// server-browser beacon ping went to a port nothing listens on. Prefer what
						// the master server reports; otherwise assume the peer runs our configured
						// default (the value we ourselves register with).
						int32 BeaconPort = 0;
						(*Obj)->TryGetNumberField(TEXT("beaconPort"), BeaconPort);

						// UE5-PORT(browser): read back what we registered in "attributes". Without
						// GAMEMODE the browser cannot tell a hub from a plain server: it compares
						// FServerData::GameModePath (sourced from SETTING_GAMEMODE) against
						// LOBBY_GAME_PATH in SUTServerBrowserPanel, so an unset value meant a hub
						// silently landed in the Servers list and the Hubs tab was always empty.
						const TSharedPtr<FJsonObject>* Attributes = nullptr;
						if ((*Obj)->TryGetObjectField(TEXT("attributes"), Attributes) && Attributes != nullptr)
						{
							FString GameModePath;
							if ((*Attributes)->TryGetStringField(TEXT("GAMEMODE_s"), GameModePath) && !GameModePath.IsEmpty())
							{
								Result.Session.SessionSettings.Set(SETTING_GAMEMODE, GameModePath, EOnlineDataAdvertisementType::ViaOnlineService);
							}

							// UE5-PORT(browser): SUTServerBrowserPanel::FoundServer drops any result
							// whose SETTING_SERVERVERSION does not equal the local network version --
							// it never even reaches the ping list, so it can appear in neither the
							// Hubs nor the Servers tab. We never published or read it, so every entry
							// was silently discarded.
							FString ServerVersion;
							if ((*Attributes)->TryGetStringField(TEXT("UT_SERVERVERSION_s"), ServerVersion) && !ServerVersion.IsEmpty())
							{
								Result.Session.SessionSettings.Set(FName(TEXT("UT_SERVERVERSION")), ServerVersion, EOnlineDataAdvertisementType::ViaOnlineService);
							}

							// UE5-PORT(join): needed so a GUID join can tell instances apart.
							FString AttrInstanceGuid;
							if ((*Attributes)->TryGetStringField(TEXT("UT_SERVERINSTANCEGUID_s"), AttrInstanceGuid) && !AttrInstanceGuid.IsEmpty())
							{
								Result.Session.SessionSettings.Set(FName(TEXT("UT_SERVERINSTANCEGUID")), AttrInstanceGuid, EOnlineDataAdvertisementType::ViaOnlineService);
							}

							// The browser reads SETTING_SERVERNAME (not our UT_SERVERNAME key) plus
							// map/player counts for the list columns.
							FString AttrMapName;
							if ((*Attributes)->TryGetStringField(TEXT("UT_SERVERMAP_s"), AttrMapName) && !AttrMapName.IsEmpty())
							{
								Result.Session.SessionSettings.Set(SETTING_MAPNAME, AttrMapName, EOnlineDataAdvertisementType::ViaOnlineService);
							}
							{
								int32 PlayersOnline = 0;
								(*Attributes)->TryGetNumberField(TEXT("UT_PLAYERONLINE_i"), PlayersOnline);
								Result.Session.SessionSettings.Set(FName(TEXT("UT_PLAYERONLINE")), PlayersOnline, EOnlineDataAdvertisementType::ViaOnlineService);
							}

							FString AttrServerName;
							if ((*Attributes)->TryGetStringField(TEXT("UT_SERVERNAME_s"), AttrServerName) && !AttrServerName.IsEmpty())
							{
								Result.Session.SessionSettings.Set(FName(TEXT("UT_SERVERNAME")), AttrServerName, EOnlineDataAdvertisementType::ViaOnlineService);
							}

							// The master server drops unknown top-level fields, so the beacon port
							// survives only in attributes.
							if (BeaconPort <= 0)
							{
								(*Attributes)->TryGetNumberField(TEXT("BEACONPORT_i"), BeaconPort);
							}
						}

						if (BeaconPort <= 0)
						{
							BeaconPort = GetConfiguredBeaconPort();
						}
						Result.Session.SessionSettings.Set(SETTING_BEACONPORT, BeaconPort, EOnlineDataAdvertisementType::ViaOnlineService);

						Result.PingInMs = (int32)((FPlatformTime::Seconds() - SessionSearchStartInSeconds) * 1000);

						// Populate host address so JoinSession/GetResolvedConnectString can travel.
						FOnlineSessionInfoUT* NewInfo = new FOnlineSessionInfoUT();
						if (ISocketSubsystem* SocketSub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
						{
							TSharedRef<FInternetAddr> Addr = SocketSub->CreateInternetAddr();
							bool bAddrValid = false;
							Addr->SetIp(*ServerAddr, bAddrValid);
							if (!bAddrValid)
							{
								// Fallback so session info is ALWAYS valid — otherwise
								// GetResolvedConnectString fails and SUTHomePanel/browser
								// deref a null session info and assert.
								Addr->SetIp(0x7f000001); // 127.0.0.1
							}
							Addr->SetPort(ServerPort > 0 ? ServerPort : 7777);
							NewInfo->HostAddr = Addr; // always set a valid HostAddr
						}
						Result.Session.SessionInfo = MakeShareable(NewInfo);

						// UE5-PORT(join): honour the GUID filter the caller asked for. This used to add
						// every registered server regardless of QuerySettings, so a GUID join took the
						// first result -- the hub -- rather than the instance it actually wanted.
						bool bGuidMatches = true;
						FString WantedGuid;
						if (CurrentSessionSearch->QuerySettings.Get(FName(TEXT("UT_SERVERINSTANCEGUID")), WantedGuid) && !WantedGuid.IsEmpty())
						{
							FString ThisGuid;
							Result.Session.SessionSettings.Get(FName(TEXT("UT_SERVERINSTANCEGUID")), ThisGuid);
							bGuidMatches = ThisGuid.Equals(WantedGuid, ESearchCase::IgnoreCase);
							UE_LOG_ONLINE_SESSION(Warning, TEXT("UT FindSessions: GUID filter want=%s got=%s match=%d"), *WantedGuid, *ThisGuid, bGuidMatches ? 1 : 0);
						}
						if (bGuidMatches)
						{
							CurrentSessionSearch->SearchResults.Add(Result);
						}
					}
				}
				UE_LOG_ONLINE_SESSION(Warning, TEXT("UT FindSessions: %d servers"), CurrentSessionSearch->SearchResults.Num());
				CurrentSessionSearch->SearchState = EOnlineAsyncTaskState::Done;
				TriggerOnFindSessionsCompleteDelegates(true);
			}
			else
			{
				UE_LOG_ONLINE_SESSION(Warning, TEXT("UT FindSessions failed: HTTP %d"), Response.IsValid() ? Response->GetResponseCode() : 0);
				CurrentSessionSearch->SearchState = EOnlineAsyncTaskState::Failed;
				TriggerOnFindSessionsCompleteDelegates(false);
			}
			CurrentSessionSearch = nullptr;
		});
	Req->ProcessRequest();
	return true;
}

bool FOnlineSessionUT::FindSessions(const FUniqueNetId& SearchingPlayerId, const TSharedRef<FOnlineSessionSearch>& SearchSettings)
{
	// This function doesn't use the SearchingPlayerNum parameter, so passing in anything is fine.
	return FindSessions(0, SearchSettings);
}

bool FOnlineSessionUT::FindSessionById(const FUniqueNetId& SearchingUserId, const FUniqueNetId& SessionId, const FUniqueNetId& FriendId, const FOnSingleSessionResultCompleteDelegate& CompletionDelegates)
{
	FOnlineSessionSearchResult EmptyResult;
	CompletionDelegates.ExecuteIfBound(0, false, EmptyResult);
	return true;
}

uint32 FOnlineSessionUT::FindLANSession()
{
	uint32 Return = ONLINE_IO_PENDING;

	// Recreate the unique identifier for this client
	GenerateNonce((uint8*)&LANSessionManager.LanNonce, 8);

	FOnValidResponsePacketDelegate ResponseDelegate = FOnValidResponsePacketDelegate::CreateRaw(this, &FOnlineSessionUT::OnValidResponsePacketReceived);
	FOnSearchingTimeoutDelegate TimeoutDelegate = FOnSearchingTimeoutDelegate::CreateRaw(this, &FOnlineSessionUT::OnLANSearchTimeout);

	FNboSerializeToBufferUT Packet(LAN_BEACON_MAX_PACKET_SIZE);
	LANSessionManager.CreateClientQueryPacket(Packet, LANSessionManager.LanNonce);
	if (LANSessionManager.Search(Packet, ResponseDelegate, TimeoutDelegate) == false)
	{
		Return = ONLINE_FAIL;

		FinalizeLANSearch();

		CurrentSessionSearch->SearchState = EOnlineAsyncTaskState::Failed;
		
		// Just trigger the delegate as having failed
		TriggerOnFindSessionsCompleteDelegates(false);
	}
	return Return;
}

bool FOnlineSessionUT::CancelFindSessions()
{
	uint32 Return = ONLINE_FAIL;
	if (CurrentSessionSearch.IsValid() && CurrentSessionSearch->SearchState == EOnlineAsyncTaskState::InProgress)
	{
		// Make sure it's the right type
		Return = ONLINE_SUCCESS;

		FinalizeLANSearch();

		CurrentSessionSearch->SearchState = EOnlineAsyncTaskState::Failed;
		CurrentSessionSearch = NULL;
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Can't cancel a search that isn't in progress"));
	}

	if (Return != ONLINE_IO_PENDING)
	{
		TriggerOnCancelFindSessionsCompleteDelegates(true);
	}

	return Return == ONLINE_SUCCESS || Return == ONLINE_IO_PENDING;
}

bool FOnlineSessionUT::JoinSession(int32 PlayerNum, FName SessionName, const FOnlineSessionSearchResult& DesiredSession)
{
	uint32 Return = ONLINE_FAIL;
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	// Don't join a session if already in one or hosting one
	if (Session == NULL)
	{
		// Create a named session from the search result data
		Session = AddNamedSession(SessionName, DesiredSession.Session);
		Session->HostingPlayerNum = PlayerNum;

		// Create Internet or LAN match
		FOnlineSessionInfoUT* NewSessionInfo = new FOnlineSessionInfoUT();
		Session->SessionInfo = MakeShareable(NewSessionInfo);

		Return = JoinLANSession(PlayerNum, Session, &DesiredSession.Session);

		// turn off advertising on Join, to avoid clients advertising it over LAN
		Session->SessionSettings.bShouldAdvertise = false;

		if (Return != ONLINE_IO_PENDING)
		{
			if (Return != ONLINE_SUCCESS)
			{
				// Clean up the session info so we don't get into a confused state
				RemoveNamedSession(SessionName);
			}
			else
			{
				RegisterLocalPlayers(Session);
			}
		}
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Session (%s) already exists, can't join twice"), *SessionName.ToString());
	}

	if (Return != ONLINE_IO_PENDING)
	{
		// Just trigger the delegate as having failed
		TriggerOnJoinSessionCompleteDelegates(SessionName, Return == ONLINE_SUCCESS ? EOnJoinSessionCompleteResult::Success : EOnJoinSessionCompleteResult::UnknownError);
	}

	return Return == ONLINE_SUCCESS || Return == ONLINE_IO_PENDING;
}

bool FOnlineSessionUT::JoinSession(const FUniqueNetId& PlayerId, FName SessionName, const FOnlineSessionSearchResult& DesiredSession)
{
	// Assuming player 0 should be OK here
	return JoinSession(0, SessionName, DesiredSession);
}

bool FOnlineSessionUT::FindFriendSession(int32 LocalUserNum, const FUniqueNetId& Friend)
{
	// this function has to exist due to interface definition, but it does not have a meaningful implementation in UT subsystem
	TArray<FOnlineSessionSearchResult> EmptySearchResult;
	TriggerOnFindFriendSessionCompleteDelegates(LocalUserNum, false, EmptySearchResult);
	return false;
};

bool FOnlineSessionUT::FindFriendSession(const FUniqueNetId& LocalUserId, const FUniqueNetId& Friend)
{
	// this function has to exist due to interface definition, but it does not have a meaningful implementation in UT subsystem
	TArray<FOnlineSessionSearchResult> EmptySearchResult;
	TriggerOnFindFriendSessionCompleteDelegates(0, false, EmptySearchResult);
	return false;
}

bool FOnlineSessionUT::FindFriendSession(const FUniqueNetId& LocalUserId, const TArray<FUniqueNetIdRef>& FriendList)
{
	// this function has to exist due to interface definition, but it does not have a meaningful implementation in UT subsystem
	TArray<FOnlineSessionSearchResult> EmptySearchResult;
	TriggerOnFindFriendSessionCompleteDelegates(0, false, EmptySearchResult);
	return false;
}

bool FOnlineSessionUT::SendSessionInviteToFriend(int32 LocalUserNum, FName SessionName, const FUniqueNetId& Friend)
{
	// this function has to exist due to interface definition, but it does not have a meaningful implementation in UT subsystem
	return false;
};

bool FOnlineSessionUT::SendSessionInviteToFriend(const FUniqueNetId& LocalUserId, FName SessionName, const FUniqueNetId& Friend)
{
	// this function has to exist due to interface definition, but it does not have a meaningful implementation in UT subsystem
	return false;
}

bool FOnlineSessionUT::SendSessionInviteToFriends(int32 LocalUserNum, FName SessionName, const TArray< FUniqueNetIdRef >& Friends)
{
	// this function has to exist due to interface definition, but it does not have a meaningful implementation in UT subsystem
	return false;
};

bool FOnlineSessionUT::SendSessionInviteToFriends(const FUniqueNetId& LocalUserId, FName SessionName, const TArray< FUniqueNetIdRef >& Friends)
{
	// this function has to exist due to interface definition, but it does not have a meaningful implementation in UT subsystem
	return false;
}

uint32 FOnlineSessionUT::JoinLANSession(int32 PlayerNum, FNamedOnlineSession* Session, const FOnlineSession* SearchSession)
{
	check(Session != nullptr);

	uint32 Result = ONLINE_FAIL;
	Session->SessionState = EOnlineSessionState::Pending;

	if (Session->SessionInfo.IsValid() && SearchSession != nullptr && SearchSession->SessionInfo.IsValid())
	{
		// Copy the session info over
		const FOnlineSessionInfoUT* SearchSessionInfo = (const FOnlineSessionInfoUT*)SearchSession->SessionInfo.Get();
		FOnlineSessionInfoUT* SessionInfo = (FOnlineSessionInfoUT*)Session->SessionInfo.Get();
		SessionInfo->SessionId = SearchSessionInfo->SessionId;

		SessionInfo->HostAddr = SearchSessionInfo->HostAddr->Clone();
		Result = ONLINE_SUCCESS;
	}

	return Result;
}

bool FOnlineSessionUT::PingSearchResults(const FOnlineSessionSearchResult& SearchResult)
{
	return false;
}

/** Get a resolved connection string from a session info */
static bool GetConnectStringFromSessionInfo(TSharedPtr<FOnlineSessionInfoUT>& SessionInfo, FString& ConnectInfo, int32 PortOverride=0)
{
	bool bSuccess = false;
	if (SessionInfo.IsValid())
	{
		if (SessionInfo->HostAddr.IsValid() && SessionInfo->HostAddr->IsValid())
		{
			if (PortOverride != 0)
			{
				ConnectInfo = FString::Printf(TEXT("%s:%d"), *SessionInfo->HostAddr->ToString(false), PortOverride);
			}
			else
			{
				ConnectInfo = FString::Printf(TEXT("%s"), *SessionInfo->HostAddr->ToString(true));
			}

			bSuccess = true;
		}
	}

	return bSuccess;
}

bool FOnlineSessionUT::GetResolvedConnectString(FName SessionName, FString& ConnectInfo, FName PortType)
{
	bool bSuccess = false;
	// Find the session
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session != NULL)
	{
		TSharedPtr<FOnlineSessionInfoUT> SessionInfo = StaticCastSharedPtr<FOnlineSessionInfoUT>(Session->SessionInfo);
		if (PortType == NAME_BeaconPort)
		{
			int32 BeaconListenPort = GetBeaconPortFromSessionSettings(Session->SessionSettings);
			bSuccess = GetConnectStringFromSessionInfo(SessionInfo, ConnectInfo, BeaconListenPort);
		}
		else if (PortType == NAME_GamePort)
		{
			bSuccess = GetConnectStringFromSessionInfo(SessionInfo, ConnectInfo);
		}

		if (!bSuccess)
		{
			UE_LOG_ONLINE_SESSION(Warning, TEXT("Invalid session info for session %s in GetResolvedConnectString()"), *SessionName.ToString());
		}
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning,
			TEXT("Unknown session name (%s) specified to GetResolvedConnectString()"),
			*SessionName.ToString());
	}

	return bSuccess;
}

bool FOnlineSessionUT::GetResolvedConnectString(const FOnlineSessionSearchResult& SearchResult, FName PortType, FString& ConnectInfo)
{
	bool bSuccess = false;
	if (SearchResult.Session.SessionInfo.IsValid())
	{
		TSharedPtr<FOnlineSessionInfoUT> SessionInfo = StaticCastSharedPtr<FOnlineSessionInfoUT>(SearchResult.Session.SessionInfo);

		if (PortType == NAME_BeaconPort)
		{
			int32 BeaconListenPort = GetBeaconPortFromSessionSettings(SearchResult.Session.SessionSettings);
			bSuccess = GetConnectStringFromSessionInfo(SessionInfo, ConnectInfo, BeaconListenPort);

		}
		else if (PortType == NAME_GamePort)
		{
			bSuccess = GetConnectStringFromSessionInfo(SessionInfo, ConnectInfo);
		}
	}
	
	if (!bSuccess || ConnectInfo.IsEmpty())
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Invalid session info in search result to GetResolvedConnectString()"));
	}

	return bSuccess;
}

FOnlineSessionSettings* FOnlineSessionUT::GetSessionSettings(FName SessionName) 
{
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session)
	{
		return &Session->SessionSettings;
	}
	return NULL;
}

void FOnlineSessionUT::RegisterLocalPlayers(FNamedOnlineSession* Session)
{
#if WITH_ENGINE
	if (!UTSubsystem->IsDedicated())
	{
		IOnlineVoicePtr VoiceInt = UTSubsystem->GetVoiceInterface();
		if (VoiceInt.IsValid())
		{
			for (int32 Index = 0; Index < MAX_LOCAL_PLAYERS; Index++)
			{
				// Register the local player as a local talker
				VoiceInt->RegisterLocalTalker(Index);
			}
		}
	}
#endif //WITH_ENGINE
}

void FOnlineSessionUT::RegisterVoice(const FUniqueNetId& PlayerId)
{
#if WITH_ENGINE
	IOnlineVoicePtr VoiceInt = UTSubsystem->GetVoiceInterface();
	if (VoiceInt.IsValid())
	{
		if (!UTSubsystem->IsLocalPlayer(PlayerId))
		{
			VoiceInt->RegisterRemoteTalker(PlayerId);
		}
		else
		{
			// This is a local player. In case their PlayerState came last during replication, reprocess muting
			VoiceInt->ProcessMuteChangeNotification();
		}
	}
#endif //WITH_ENGINE
}

void FOnlineSessionUT::UnregisterVoice(const FUniqueNetId& PlayerId)
{
#if WITH_ENGINE
	IOnlineVoicePtr VoiceInt = UTSubsystem->GetVoiceInterface();
	if (VoiceInt.IsValid())
	{
		if (!UTSubsystem->IsLocalPlayer(PlayerId))
		{
			if (VoiceInt.IsValid())
			{
				VoiceInt->UnregisterRemoteTalker(PlayerId);
			}
		}
	}
#endif //WITH_ENGINE
}

bool FOnlineSessionUT::RegisterPlayer(FName SessionName, const FUniqueNetId& PlayerId, bool bWasInvited)
{
	TArray< FUniqueNetIdRef > Players;
	Players.Add(PlayerId.AsShared());
	return RegisterPlayers(SessionName, Players, bWasInvited);
}

bool FOnlineSessionUT::RegisterPlayers(FName SessionName, const TArray< FUniqueNetIdRef >& Players, bool bWasInvited)
{
	bool bSuccess = false;
	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session)
	{
		bSuccess = true;

		for (int32 PlayerIdx=0; PlayerIdx<Players.Num(); PlayerIdx++)
		{
			const FUniqueNetIdRef& PlayerId = Players[PlayerIdx];

			FUniqueNetIdMatcher PlayerMatch(*PlayerId);
			if (Session->RegisteredPlayers.IndexOfByPredicate(PlayerMatch) == INDEX_NONE)
			{
				Session->RegisteredPlayers.Add(PlayerId);
				RegisterVoice(*PlayerId);

				// update number of open connections
				if (Session->NumOpenPublicConnections > 0)
				{
					Session->NumOpenPublicConnections--;
				}
				else if (Session->NumOpenPrivateConnections > 0)
				{
					Session->NumOpenPrivateConnections--;
				}
			}
			else
			{
				RegisterVoice(*PlayerId);
				UE_LOG_ONLINE_SESSION(Log, TEXT("Player %s already registered in session %s"), *PlayerId->ToDebugString(), *SessionName.ToString());
			}			
		}
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("No game present to join for session (%s)"), *SessionName.ToString());
	}

	TriggerOnRegisterPlayersCompleteDelegates(SessionName, Players, bSuccess);
	return bSuccess;
}

bool FOnlineSessionUT::UnregisterPlayer(FName SessionName, const FUniqueNetId& PlayerId)
{
	TArray< FUniqueNetIdRef > Players;
	Players.Add(PlayerId.AsShared());
	return UnregisterPlayers(SessionName, Players);
}

bool FOnlineSessionUT::UnregisterPlayers(FName SessionName, const TArray< FUniqueNetIdRef >& Players)
{
	bool bSuccess = true;

	FNamedOnlineSession* Session = GetNamedSession(SessionName);
	if (Session)
	{
		for (int32 PlayerIdx=0; PlayerIdx < Players.Num(); PlayerIdx++)
		{
			const FUniqueNetIdRef& PlayerId = Players[PlayerIdx];

			FUniqueNetIdMatcher PlayerMatch(*PlayerId);
			int32 RegistrantIndex = Session->RegisteredPlayers.IndexOfByPredicate(PlayerMatch);
			if (RegistrantIndex != INDEX_NONE)
			{
				Session->RegisteredPlayers.RemoveAtSwap(RegistrantIndex);
				UnregisterVoice(*PlayerId);

				// update number of open connections
				if (Session->NumOpenPublicConnections < Session->SessionSettings.NumPublicConnections)
				{
					Session->NumOpenPublicConnections++;
				}
				else if (Session->NumOpenPrivateConnections < Session->SessionSettings.NumPrivateConnections)
				{
					Session->NumOpenPrivateConnections++;
				}
			}
			else
			{
				UE_LOG_ONLINE_SESSION(Warning, TEXT("Player %s is not part of session (%s)"), *PlayerId->ToDebugString(), *SessionName.ToString());
			}
		}
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("No game present to leave for session (%s)"), *SessionName.ToString());
		bSuccess = false;
	}

	TriggerOnUnregisterPlayersCompleteDelegates(SessionName, Players, bSuccess);
	return bSuccess;
}

void FOnlineSessionUT::Tick(float DeltaTime)
{
	SCOPE_CYCLE_COUNTER(STAT_Session_Interface);
	TickLanTasks(DeltaTime);
}

void FOnlineSessionUT::TickLanTasks(float DeltaTime)
{
	LANSessionManager.Tick(DeltaTime);
}

void FOnlineSessionUT::AppendSessionToPacket(FNboSerializeToBufferUT& Packet, FOnlineSession* Session)
{
	/** Owner of the session */
	((FNboSerializeToBuffer&) Packet) << Session->OwningUserId->ToString()
		<< Session->OwningUserName
		<< Session->NumOpenPrivateConnections
		<< Session->NumOpenPublicConnections;

	// Try to get the actual port the netdriver is using
	SetPortFromNetDriver(*UTSubsystem, Session->SessionInfo);

	// Write host info (host addr, session id, and key)
	Packet << *StaticCastSharedPtr<FOnlineSessionInfoUT>(Session->SessionInfo);

	// Now append per game settings
	AppendSessionSettingsToPacket(Packet, &Session->SessionSettings);
}

void FOnlineSessionUT::AppendSessionSettingsToPacket(FNboSerializeToBufferUT& Packet, FOnlineSessionSettings* SessionSettings)
{
#if DEBUG_LAN_BEACON
	UE_LOG_ONLINE_SESSION(Verbose, TEXT("Sending session settings to client"));
#endif 

	// Members of the session settings class
	((FNboSerializeToBuffer&)Packet) << SessionSettings->NumPublicConnections
		<< SessionSettings->NumPrivateConnections
		<< (uint8)SessionSettings->bShouldAdvertise
		<< (uint8)SessionSettings->bIsLANMatch
		<< (uint8)SessionSettings->bIsDedicated
		<< (uint8)SessionSettings->bUsesStats
		<< (uint8)SessionSettings->bAllowJoinInProgress
		<< (uint8)SessionSettings->bAllowInvites
		<< (uint8)SessionSettings->bUsesPresence
		<< (uint8)SessionSettings->bAllowJoinViaPresence
		<< (uint8)SessionSettings->bAllowJoinViaPresenceFriendsOnly
		<< (uint8)SessionSettings->bAntiCheatProtected
	    << SessionSettings->BuildUniqueId;

	// First count number of advertised keys
	int32 NumAdvertisedProperties = 0;
	for (FSessionSettings::TConstIterator It(SessionSettings->Settings); It; ++It)
	{	
		const FOnlineSessionSetting& Setting = It.Value();
		if (Setting.AdvertisementType >= EOnlineDataAdvertisementType::ViaOnlineService)
		{
			NumAdvertisedProperties++;
		}
	}

	// Add count of advertised keys and the data
	((FNboSerializeToBuffer&)Packet) << (int32)NumAdvertisedProperties;
	for (FSessionSettings::TConstIterator It(SessionSettings->Settings); It; ++It)
	{
		const FOnlineSessionSetting& Setting = It.Value();
		if (Setting.AdvertisementType >= EOnlineDataAdvertisementType::ViaOnlineService)
		{
			((FNboSerializeToBuffer&)Packet) << It.Key();
			Packet << Setting;
#if DEBUG_LAN_BEACON
			UE_LOG_ONLINE_SESSION(Verbose, TEXT("%s"), *Setting.ToString());
#endif
		}
	}
}

void FOnlineSessionUT::OnValidQueryPacketReceived(uint8* PacketData, int32 PacketLength, uint64 ClientNonce)
{
	// Iterate through all registered sessions and respond for each one that can be joinable
	UE::TScopeLock ScopeLock(SessionLock);
	for (int32 SessionIndex = 0; SessionIndex < Sessions.Num(); SessionIndex++)
	{
		FNamedOnlineSession* Session = &Sessions[SessionIndex];

		// Don't respond to query if the session is not a joinable LAN match.
		if (Session && IsSessionJoinable(*Session))
		{
			FNboSerializeToBufferUT Packet(LAN_BEACON_MAX_PACKET_SIZE);
			// Create the basic header before appending additional information
			LANSessionManager.CreateHostResponsePacket(Packet, ClientNonce);

			// Add all the session details
			AppendSessionToPacket(Packet, Session);

			// Broadcast this response so the client can see us
			if (!Packet.HasOverflow())
			{
				LANSessionManager.BroadcastPacket(Packet, Packet.GetByteCount());
			}
			else
			{
				UE_LOG_ONLINE_SESSION(Warning, TEXT("LAN broadcast packet overflow, cannot broadcast on LAN"));
			}
		}
	}
}

void FOnlineSessionUT::ReadSessionFromPacket(FNboSerializeFromBufferUT& Packet, FOnlineSession* Session)
{
#if DEBUG_LAN_BEACON
	UE_LOG_ONLINE_SESSION(Verbose, TEXT("Reading session information from server"));
#endif

	/** Owner of the session */
	FUniqueNetIdUTRef OwningUserId = FUniqueNetIdUT::Create();
	Packet >> const_cast<FUniqueNetIdUT&>(*OwningUserId)
		>> Session->OwningUserName
		>> Session->NumOpenPrivateConnections
		>> Session->NumOpenPublicConnections;

	Session->OwningUserId = OwningUserId;

	// Allocate and read the connection data
	FOnlineSessionInfoUT* UTSessionInfo = new FOnlineSessionInfoUT();
	UTSessionInfo->HostAddr = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
	Packet >> *UTSessionInfo;
	Session->SessionInfo = MakeShareable(UTSessionInfo); 

	// Read any per object data using the server object
	ReadSettingsFromPacket(Packet, Session->SessionSettings);
}

void FOnlineSessionUT::ReadSettingsFromPacket(FNboSerializeFromBufferUT& Packet, FOnlineSessionSettings& SessionSettings)
{
#if DEBUG_LAN_BEACON
	UE_LOG_ONLINE_SESSION(Verbose, TEXT("Reading game settings from server"));
#endif

	// Clear out any old settings
	SessionSettings.Settings.Empty();

	// Members of the session settings class
	Packet >> SessionSettings.NumPublicConnections
		>> SessionSettings.NumPrivateConnections;
	uint8 Read = 0;
	// Read all the bools as bytes
	Packet >> Read;
	SessionSettings.bShouldAdvertise = !!Read;
	Packet >> Read;
	SessionSettings.bIsLANMatch = !!Read;
	Packet >> Read;
	SessionSettings.bIsDedicated = !!Read;
	Packet >> Read;
	SessionSettings.bUsesStats = !!Read;
	Packet >> Read;
	SessionSettings.bAllowJoinInProgress = !!Read;
	Packet >> Read;
	SessionSettings.bAllowInvites = !!Read;
	Packet >> Read;
	SessionSettings.bUsesPresence = !!Read;
	Packet >> Read;
	SessionSettings.bAllowJoinViaPresence = !!Read;
	Packet >> Read;
	SessionSettings.bAllowJoinViaPresenceFriendsOnly = !!Read;
	Packet >> Read;
	SessionSettings.bAntiCheatProtected = !!Read;

	// BuildId
	Packet >> SessionSettings.BuildUniqueId;

	// Now read the contexts and properties from the settings class
	int32 NumAdvertisedProperties = 0;
	// First, read the number of advertised properties involved, so we can presize the array
	Packet >> NumAdvertisedProperties;
	if (Packet.HasOverflow() == false)
	{
		FName Key;
		// Now read each context individually
		for (int32 Index = 0;
			Index < NumAdvertisedProperties && Packet.HasOverflow() == false;
			Index++)
		{
			FOnlineSessionSetting Setting;
			Packet >> Key;
			Packet >> Setting;
			SessionSettings.Set(Key, Setting);

#if DEBUG_LAN_BEACON
			UE_LOG_ONLINE_SESSION(Verbose, TEXT("%s"), *Setting->ToString());
#endif
		}
	}
	
	// If there was an overflow, treat the string settings/properties as broken
	if (Packet.HasOverflow())
	{
		SessionSettings.Settings.Empty();
		UE_LOG_ONLINE_SESSION(Verbose, TEXT("Packet overflow detected in ReadGameSettingsFromPacket()"));
	}
}

void FOnlineSessionUT::OnValidResponsePacketReceived(uint8* PacketData, int32 PacketLength)
{
	if (CurrentSessionSearch.IsValid())
	{
		FOnlineSessionSearchResult SearchResult;

		// this is not a correct ping, but better than nothing
		SearchResult.PingInMs = static_cast<int32>((FPlatformTime::Seconds() - SessionSearchStartInSeconds) * 1000);

		// Prepare to read data from the packet
		FNboSerializeFromBufferUT Packet(PacketData, PacketLength);

		ReadSessionFromPacket(Packet, &SearchResult.Session);

		const int32 BuildUniqueId = GetBuildUniqueId();

		if (SearchResult.Session.SessionSettings.BuildUniqueId == BuildUniqueId)
		{
			// Deduplicate by SessionId so that retried queries don't produce duplicate search results, while still allowing 
			// multiple different sessions from the same host to appear 
			const FString& NewSessionId = SearchResult.Session.GetSessionIdStr();
			bool bAlreadyInResults = false;
			for (const FOnlineSessionSearchResult& Existing : CurrentSessionSearch->SearchResults)
			{
				if (Existing.Session.GetSessionIdStr() == NewSessionId)
				{
					bAlreadyInResults = true;
					break;
				}
			}

			if (!bAlreadyInResults)
			{
				CurrentSessionSearch->SearchResults.Emplace(MoveTemp(SearchResult));
			}
		}
		else
		{
			UE_LOG_ONLINE_SESSION(Verbose, TEXT("Rejecting search result [%s]: mismatched build id. Local: %d - Session: %d"),
				*SearchResult.Session.GetSessionIdStr(),
				BuildUniqueId,
				SearchResult.Session.SessionSettings.BuildUniqueId);
		}
		// NOTE: we don't notify until the timeout happens
	}
	else
	{
		UE_LOG_ONLINE_SESSION(Warning, TEXT("Failed to create new online game settings object"));
	}
}

uint32 FOnlineSessionUT::FinalizeLANSearch()
{
	if (LANSessionManager.GetBeaconState() == ELanBeaconState::Searching)
	{
		LANSessionManager.StopLANSession();
	}

	return UpdateLANStatus();
}

void FOnlineSessionUT::OnLANSearchTimeout()
{
	FinalizeLANSearch();

	if (CurrentSessionSearch.IsValid())
	{
		if (CurrentSessionSearch->SearchResults.Num() > 0)
		{
			// Allow game code to sort the servers
			CurrentSessionSearch->SortSearchResults();
		}
		CurrentSessionSearch->SearchState = EOnlineAsyncTaskState::Done;

		CurrentSessionSearch = NULL;
	}

	// Trigger the delegate as complete
	TriggerOnFindSessionsCompleteDelegates(true);
}

int32 FOnlineSessionUT::GetNumSessions()
{
	UE::TScopeLock ScopeLock(SessionLock);
	return Sessions.Num();
}

void FOnlineSessionUT::DumpSessionState()
{
	UE::TScopeLock ScopeLock(SessionLock);

	for (int32 SessionIdx=0; SessionIdx < Sessions.Num(); SessionIdx++)
	{
		DumpNamedSession(&Sessions[SessionIdx]);
	}
}

void FOnlineSessionUT::RegisterLocalPlayer(const FUniqueNetId& PlayerId, FName SessionName, const FOnRegisterLocalPlayerCompleteDelegate& Delegate)
{
	Delegate.ExecuteIfBound(PlayerId, EOnJoinSessionCompleteResult::Success);
}

void FOnlineSessionUT::UnregisterLocalPlayer(const FUniqueNetId& PlayerId, FName SessionName, const FOnUnregisterLocalPlayerCompleteDelegate& Delegate)
{
	Delegate.ExecuteIfBound(PlayerId, true);
}

void FOnlineSessionUT::SetPortFromNetDriver(const FOnlineSubsystemUT& Subsystem, const TSharedPtr<FOnlineSessionInfo>& SessionInfo)
{
#if WITH_ENGINE
	auto NetDriverPort = GetPortFromNetDriver(Subsystem.GetInstanceName());
	auto SessionInfoUT = StaticCastSharedPtr<FOnlineSessionInfoUT>(SessionInfo);
	if (SessionInfoUT.IsValid() && SessionInfoUT->HostAddr.IsValid())
	{
		SessionInfoUT->HostAddr->SetPort(NetDriverPort);
	}
#endif //WITH_ENGINE
}

void FOnlineSessionUT::StopServerHeartbeat()
{
	if (HeartbeatTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(HeartbeatTickerHandle);
		HeartbeatTickerHandle.Reset();
	}
	HeartbeatSessionId.Empty();
	HeartbeatToken.Empty();
	HeartbeatUtBase.Empty();
}

void FOnlineSessionUT::StartServerHeartbeat(const FString& InUtBase, const FString& InSessionId, const FString& InToken)
{
	StopServerHeartbeat();

	HeartbeatUtBase = InUtBase;
	HeartbeatSessionId = InSessionId;
	HeartbeatToken = InToken;

	// The master server considers a game server stale after 1 minute. Beat at 25s so a
	// single dropped request does not take us out of the browser.
	const float HeartbeatPeriodSeconds = 25.0f;

	HeartbeatTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([this](float) -> bool
		{
			if (HeartbeatSessionId.IsEmpty())
			{
				return false; // unregister the ticker
			}

			TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
			Req->SetURL(FString::Printf(TEXT("%s/ut/api/matchmaking/session/%s/heartbeat"), *HeartbeatUtBase, *HeartbeatSessionId));
			Req->SetVerb(TEXT("POST"));
			Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *HeartbeatToken));
			Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
			Req->SetContentAsString(TEXT("{}"));
			Req->OnProcessRequestComplete().BindLambda(
				[this](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
				{
					const int32 Code = (bOk && Resp.IsValid()) ? Resp->GetResponseCode() : 0;
					if (Code == 200 || Code == 204)
					{
						return;
					}

					UE_LOG_ONLINE_SESSION(Warning, TEXT("UT Heartbeat: HTTP %d for session %s"), Code, *HeartbeatSessionId);

					// 401/403 -> our bearer expired. 404 -> the master server already reaped us.
					// Either way the cure is the same: register again from scratch, which mints a
					// fresh token and session id and restarts this ticker.
					if ((Code == 401 || Code == 403 || Code == 404) && !bHeartbeatReregisterInFlight)
					{
						bHeartbeatReregisterInFlight = true;
						UE_LOG_ONLINE_SESSION(Warning, TEXT("UT Heartbeat: re-registering with master server"));

						const FName SessionNameToRestore = HeartbeatSessionName;
						StopServerHeartbeat();

						if (FNamedOnlineSession* NamedSession = GetNamedSession(SessionNameToRestore))
						{
							RegisterServerWithMaster(SessionNameToRestore, NamedSession->SessionSettings);
						}
						bHeartbeatReregisterInFlight = false;
					}
				});
			Req->ProcessRequest();
			return true; // keep ticking
		}),
		HeartbeatPeriodSeconds);

	UE_LOG_ONLINE_SESSION(Warning, TEXT("UT Heartbeat: started for session %s every %.0fs"), *HeartbeatSessionId, HeartbeatPeriodSeconds);
}

bool FOnlineSessionUT::IsHost(const FNamedOnlineSession& Session) const
{
	if (UTSubsystem->IsDedicated())
	{
		return true;
	}

	IOnlineIdentityPtr IdentityInt = UTSubsystem->GetIdentityInterface(); 
	if (!IdentityInt.IsValid())
	{
		return false;
	}

	FUniqueNetIdPtr UserId = IdentityInt->GetUniquePlayerId(Session.HostingPlayerNum);
	return (UserId.IsValid() && (*UserId == *Session.OwningUserId));
}

FUniqueNetIdPtr FOnlineSessionUT::CreateSessionIdFromString(const FString& SessionIdStr)
{
	FUniqueNetIdPtr SessionId;
	if (!SessionIdStr.IsEmpty())
	{
		SessionId = FUniqueNetIdUT::Create(SessionIdStr);
	}
	return SessionId;
}


void FOnlineSessionUT::RegisterServerWithMaster(FName SessionName, const FOnlineSessionSettings& Settings)
{
	if (UTSubsystem == nullptr)
	{
		return;
	}

	// Remembered so a heartbeat that comes back 404 (master server reaped us) can
	// re-register the same session rather than leaving the server invisible.
	HeartbeatSessionName = SessionName;

	// Pull what UTOnlineGameSettings advertised (fall back to sensible defaults).
	FString ServerName;
	if (!Settings.Get(FName(TEXT("UT_SERVERNAME")), ServerName) || ServerName.IsEmpty())
	{
		// Version-neutral default. A host/hub can name itself with [OnlineSubsystemUT] ServerName= (Engine.ini or -ini:).
		ServerName = TEXT("UT4 Server");
		FString ConfiguredName;
		if (GConfig && GConfig->GetString(TEXT("OnlineSubsystemUT"), TEXT("ServerName"), ConfiguredName, GEngineIni) && !ConfiguredName.IsEmpty())
		{
			ServerName = ConfiguredName;
		}
	}
	FString GameMode;
	if (!Settings.Get(FName(TEXT("UT_GAMEMODE")), GameMode) || GameMode.IsEmpty())
	{
		Settings.Get(FName(TEXT("GAMEMODE")), GameMode);
	}
	if (GameMode.IsEmpty())
	{
		GameMode = TEXT("/Script/UnrealTournament.UTDMGameMode");
	}
	const int32 MaxPlayers = Settings.NumPublicConnections > 0 ? Settings.NumPublicConnections : 32;
	const int32 Port = (int32)GetPortFromNetDriver(UTSubsystem->GetInstanceName());
	// UE5-PORT(ports): publish our query beacon port so clients stop assuming 15000.
	const int32 BeaconPort = GetConfiguredBeaconPort();
	// UE5-PORT(browser): the server browser discards any entry whose SETTING_SERVERVERSION
	// does not match the client local network version, before it is even pinged. Publish
	// ours so clients on the same build can see us at all.
	const FString NetVersion = FString::FromInt(FNetworkVersion::GetLocalNetworkVersion());
	FString MapName;
	if (!Settings.Get(FName(TEXT("UT_SERVERMAP")), MapName) || MapName.IsEmpty())
	{
		MapName = TEXT("UT-Entry");
	}
	// UE5-PORT(join): AUTBasePlayerController::AttemptGUIDJoin searches for the instance by
	// SETTING_SERVERINSTANCEGUID. We never published it, so no search result could ever
	// match; the client fell through to the hub's own session and travelled straight back
	// into the lobby instead of into the match it had just launched.
	FString InstanceGuid;
	Settings.Get(FName(TEXT("UT_SERVERINSTANCEGUID")), InstanceGuid);

	// UE5-PORT(ports): the address clients should actually dial, if we have to state it.
	const FString AddressOverride = GetServerAddressOverride();

	// Step 1: authenticate as the dedicated-server client (client_credentials).
	const FString AccountBase = UTSubsystem->GetServiceBaseUrl(TEXT("account"));
	const FString UtBase = UTSubsystem->GetServiceBaseUrl(TEXT("ut"));
	const FString ServerBasic = FBase64::Encode(TEXT("6ff43e743edc4d1dbac3594877b4bed9:54619d6f84d443e195200b54ab649a53"));

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> AuthReq = FHttpModule::Get().CreateRequest();
	AuthReq->SetURL(AccountBase + TEXT("/account/api/oauth/token"));
	AuthReq->SetVerb(TEXT("POST"));
	AuthReq->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("basic %s"), *ServerBasic));
	AuthReq->SetHeader(TEXT("Content-Type"), TEXT("application/x-www-form-urlencoded"));
	AuthReq->SetContentAsString(TEXT("grant_type=client_credentials"));

	UE_LOG_ONLINE_SESSION(Warning, TEXT("UT RegisterServer: auth (client_credentials) name='%s' port=%d max=%d"), *ServerName, Port, MaxPlayers);

	AuthReq->OnProcessRequestComplete().BindLambda(
		// 'this' is captured so the nested POST handler can kick off the heartbeat. The
		// session interface is owned by the subsystem and outlives these requests on a
		// dedicated server, which is the only place this path runs.
		[this, UtBase, ServerName, GameMode, MaxPlayers, Port, BeaconPort, AddressOverride, NetVersion, MapName, InstanceGuid](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
			{
				UE_LOG_ONLINE_SESSION(Warning, TEXT("UT RegisterServer: auth failed HTTP %d"), Response.IsValid() ? Response->GetResponseCode() : 0);
				return;
			}
			TSharedPtr<FJsonObject> Json;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
			{
				return;
			}
			const FString Token = Json->GetStringField(TEXT("access_token"));

			// Step 2: POST the game server. serverAddress is set by the master from our IP.
			// beaconPort is also mirrored into attributes as BEACONPORT_i so a master server
			// that passes attributes through verbatim carries it even before it learns the
			// top-level field.
			const FString Body = FString::Printf(
				TEXT("{\"serverName\":\"%s\",\"serverPort\":%d,\"beaconPort\":%d,\"maxPublicPlayers\":%d,\"attributes\":{\"UT_SERVERNAME_s\":\"%s\",\"GAMEMODE_s\":\"%s\",\"UT_GAMEINSTANCE_i\":0,\"BEACONPORT_i\":%d,\"UT_SERVERVERSION_s\":\"%s\",\"UT_SERVERMAP_s\":\"%s\",\"UT_SERVERINSTANCEGUID_s\":\"%s\",\"UT_PLAYERONLINE_i\":0}}"),
				*ServerName, Port, BeaconPort, MaxPlayers, *ServerName, *GameMode, BeaconPort,
				*NetVersion, *MapName, *InstanceGuid);

			TSharedRef<IHttpRequest, ESPMode::ThreadSafe> PostReq = FHttpModule::Get().CreateRequest();
			PostReq->SetURL(UtBase + TEXT("/ut/api/matchmaking/session"));
			PostReq->SetVerb(TEXT("POST"));
			PostReq->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *Token));
			PostReq->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
			if (!AddressOverride.IsEmpty())
			{
				// The master server derives serverAddress from the request source IP, which is
				// the docker bridge gateway when it shares a host with us. State the address
				// clients can actually reach via the proxy header it already trusts.
				PostReq->SetHeader(TEXT("X-Forwarded-For"), AddressOverride);
				UE_LOG_ONLINE_SESSION(Warning, TEXT("UT RegisterServer: advertising serverAddress %s"), *AddressOverride);
			}
			PostReq->SetContentAsString(Body);
			PostReq->OnProcessRequestComplete().BindLambda(
				[this, UtBase, Token](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk2)
				{
					if (bOk2 && Resp.IsValid() && Resp->GetResponseCode() == 200)
					{
						// Pull the session id out so we can heartbeat it. Without a heartbeat the
						// master server drops us after StaleAfter (1 minute) and we disappear from
						// the server browser despite having registered successfully.
						FString SessionId;
						TSharedPtr<FJsonObject> RespJson;
						TSharedRef<TJsonReader<>> RespReader = TJsonReaderFactory<>::Create(Resp->GetContentAsString());
						if (FJsonSerializer::Deserialize(RespReader, RespJson) && RespJson.IsValid())
						{
							RespJson->TryGetStringField(TEXT("id"), SessionId);
						}

						if (SessionId.IsEmpty())
						{
							UE_LOG_ONLINE_SESSION(Warning, TEXT("UT RegisterServer: registered OK but no session id in response; cannot heartbeat, server will go stale in ~1 min. Body: %s"),
								*Resp->GetContentAsString().Left(300));
						}
						else
						{
							UE_LOG_ONLINE_SESSION(Warning, TEXT("UT RegisterServer: registered with master server OK (session %s)"), *SessionId);
							StartServerHeartbeat(UtBase, SessionId, Token);
						}
					}
					else
					{
						UE_LOG_ONLINE_SESSION(Warning, TEXT("UT RegisterServer: POST failed HTTP %d: %s"),
							Resp.IsValid() ? Resp->GetResponseCode() : 0, Resp.IsValid() ? *Resp->GetContentAsString().Left(200) : TEXT("no response"));
					}
				});
			PostReq->ProcessRequest();
		});
	AuthReq->ProcessRequest();
}
