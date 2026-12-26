// Copyright Epic Games, Inc. All Rights Reserved.

#include "OnlineIdentityUT.h"
#ifndef UT_VOICE_TEST_CAPTURE
#define UT_VOICE_TEST_CAPTURE 0
#endif
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"
#include "Misc/OutputDeviceRedirector.h"
#include "OnlineSubsystemUT.h"
#include "SocketSubsystem.h"
#include "OnlineError.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Misc/Base64.h"
#include "GenericPlatform/GenericPlatformHttp.h"

#define USER_ATTR_NULL_LOGINCOUNT TEXT("null:logincount")

bool FUserOnlineAccountUT::GetAuthAttribute(const FString& AttrName, FString& OutAttrValue) const
{
	const FString* FoundAttr = AdditionalAuthData.Find(AttrName);
	if (FoundAttr != NULL)
	{
		OutAttrValue = *FoundAttr;
		return true;
	}
	return false;
}

bool FUserOnlineAccountUT::GetUserAttribute(const FString& AttrName, FString& OutAttrValue) const
{
	const FString* FoundAttr = UserAttributes.Find(AttrName);
	if (FoundAttr != NULL)
	{
		OutAttrValue = *FoundAttr;
		return true;
	}
	return false;
}

bool FUserOnlineAccountUT::SetUserAttribute(const FString& AttrName, const FString& AttrValue)
{
	const FString* FoundAttr = UserAttributes.Find(AttrName);
	if (FoundAttr == NULL || *FoundAttr != AttrValue)
	{
		UserAttributes.Add(AttrName, AttrValue);
		return true;
	}
	return false;
}

FString FOnlineIdentityUT::GenerateRandomUserId(int32 LocalUserNum)
{
	FString HostName;
	if (!ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetHostName(HostName))
	{
		// could not get hostname, use address
		bool bCanBindAll;
		TSharedPtr<class FInternetAddr> Addr = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetLocalHostAddr(*GLog, bCanBindAll);
		HostName = Addr->ToString(false);
	}

	bool bUseStableUTId = false;
	FString UserSuffix;

	if (false)
	{
		UserSuffix = FString::Printf(TEXT("-%d"), LocalUserNum);
	}

	if (FPlatformProcess::IsFirstInstance() && !GIsEditor)
	{
		// If we're outside the editor and know this is the first instance, use the system login id
		bUseStableUTId = true;
	}

	if (bUseStableUTId)
	{
		// Use a stable id possibly with a user num suffix
		return FString::Printf(TEXT( "%s-%s%s" ), *HostName, *FPlatformMisc::GetLoginId().ToUpper(), *UserSuffix);
	}

	// If we're not the first instance (or in the editor), return truly random id
	return FString::Printf(TEXT( "%s-%s%s" ), *HostName, *FGuid::NewGuid().ToString(), *UserSuffix);
}

bool FOnlineIdentityUT::Login(int32 LocalUserNum, const FOnlineAccountCredentials& AccountCredentials)
{
	return LoginInternal(LocalUserNum, AccountCredentials, FOnLoginCompleteDelegate::CreateLambda(
		[this](int32 LocalUserNum, bool bWasSuccessful, const FUniqueNetId& UserId, const FString& ErrorStr)
		{
			TriggerOnLoginCompleteDelegates(LocalUserNum, bWasSuccessful, UserId, ErrorStr);
		}));
}

// UE5-PORT(ut4-install#14): map a failed oauth/token exchange to a short, user-facing
// error string. The raw HTTP status / response body must NEVER be returned here -- it ends
// up verbatim in the login dialog (UTLocalPlayer::GetAuth -> SUTLoginDialog::SetErrorText).
// Callers log the full technical detail separately.
static FString GetFriendlyLoginError(bool bRefreshGrant, const FHttpResponsePtr& Response, bool bConnected)
{
	if (!bConnected || !Response.IsValid())
	{
		return TEXT("Couldn't reach the login server. Check your connection and try again.");
	}

	// A rejected refresh token means the saved session is no longer valid.
	if (bRefreshGrant)
	{
		return TEXT("Your session expired - please sign in again.");
	}

	// Pull the structured error out of the master's Epic-style JSON body, if present.
	FString ErrorCode;
	int32 NumericErrorCode = 0;
	TSharedPtr<FJsonObject> Json;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
	if (FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid())
	{
		Json->TryGetStringField(TEXT("errorCode"), ErrorCode);
		Json->TryGetNumberField(TEXT("numericErrorCode"), NumericErrorCode);
	}

	const int32 HttpCode = Response->GetResponseCode();
	if (NumericErrorCode == 18031 ||
		ErrorCode.Contains(TEXT("invalid_account_credentials")) ||
		HttpCode == 400 || HttpCode == 401 || HttpCode == 403)
	{
		return TEXT("Incorrect username or password.");
	}

	return TEXT("Login failed. Please try again.");
}

bool FOnlineIdentityUT::LoginInternal(int32 LocalUserNum, const FOnlineAccountCredentials& AccountCredentials, const FOnLoginCompleteDelegate& InCompletionDelegate)
{
	if (LocalUserNum < 0 || LocalUserNum >= MAX_LOCAL_PLAYERS)
	{
		InCompletionDelegate.Execute(LocalUserNum, false, *FUniqueNetIdUT::EmptyId(), TEXT("Invalid LocalUserNum"));
		return false;
	}

	const FString Username = AccountCredentials.Id;
	const FString Password = AccountCredentials.Token;
	// UE5-PORT(remember-me): the game sends Type="refresh" with the saved refresh token
	// (passed as Token) to re-auth silently on launch; otherwise it's a password login.
	const bool bRefreshGrant = AccountCredentials.Type == TEXT("refresh");
	// Single-use exchange code from the master server (GET /account/api/oauth/exchange), as sent by
	// launchers via -AUTH_TYPE=exchangecode. The code travels in Token; Id is only the display login.
	const bool bExchangeGrant = AccountCredentials.Type == TEXT("exchangecode");
	if ((bRefreshGrant || bExchangeGrant) ? Password.IsEmpty() : (Username.IsEmpty() || Password.IsEmpty()))
	{
		InCompletionDelegate.Execute(LocalUserNum, false, *FUniqueNetIdUT::EmptyId(), TEXT("Please enter your username and password."));
		return false;
	}

	// UT4 game client credentials the master server recognizes (ClientIdentification.Game).
	const FString BasicAuth = FBase64::Encode(TEXT("1252412dc7704a9690f6ea4611bc81ee:2ca0c925b4674852bff92b26f8322434"));
	const FString Url = UTSubsystem->GetServiceBaseUrl(TEXT("account")) + TEXT("/account/api/oauth/token");
	const FString Body = bExchangeGrant
		? FString::Printf(TEXT("grant_type=exchange_code&exchange_code=%s"), *FGenericPlatformHttp::UrlEncode(Password))
		: bRefreshGrant
		? FString::Printf(TEXT("grant_type=refresh_token&refresh_token=%s"), *FGenericPlatformHttp::UrlEncode(Password))
		: FString::Printf(TEXT("grant_type=password&username=%s&password=%s"),
			*FGenericPlatformHttp::UrlEncode(Username), *FGenericPlatformHttp::UrlEncode(Password));

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("basic %s"), *BasicAuth));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/x-www-form-urlencoded"));
	Req->SetContentAsString(Body);

	UE_LOG_ONLINE_IDENTITY(Verbose, TEXT("UT login: POST %s (user=%s)"), *Url, *Username);

	Req->OnProcessRequestComplete().BindLambda(
		[this, LocalUserNum, bRefreshGrant, InCompletionDelegate](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
			{
				// Keep the full technical detail in the log only; the UI gets a short friendly message.
				UE_LOG_ONLINE_IDENTITY(Warning, TEXT("UT login failed (HTTP %d): %s"),
					Response.IsValid() ? Response->GetResponseCode() : 0,
					Response.IsValid() ? *Response->GetContentAsString() : TEXT("no response from master server"));
				InCompletionDelegate.Execute(LocalUserNum, false, *FUniqueNetIdUT::EmptyId(), GetFriendlyLoginError(bRefreshGrant, Response, bOk));
				return;
			}

			TSharedPtr<FJsonObject> Json;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
			{
				UE_LOG_ONLINE_IDENTITY(Warning, TEXT("UT login failed: malformed 200 response: %s"), *Response->GetContentAsString());
				InCompletionDelegate.Execute(LocalUserNum, false, *FUniqueNetIdUT::EmptyId(), TEXT("Login failed. Please try again."));
				return;
			}

			const FString AccountId = Json->GetStringField(TEXT("account_id"));
			const FString AccessToken = Json->GetStringField(TEXT("access_token"));
			FString DisplayName;
			Json->TryGetStringField(TEXT("displayName"), DisplayName);
			// UE5-PORT(remember-me): capture the refresh token so the game can persist it
			// (UTLocalPlayer reads GetAuthAttribute("refresh_token")) and silently re-auth next launch.
			FString RefreshToken;
			Json->TryGetStringField(TEXT("refresh_token"), RefreshToken);

			const FUniqueNetIdRef NewUserId = FUniqueNetIdUT::Create(AccountId);
			TSharedRef<FUserOnlineAccountUT> Account = MakeShareable(new FUserOnlineAccountUT(AccountId));
			Account->UserAttributes.Add(USER_ATTR_ID, AccountId);
			Account->SetUserAttribute(TEXT("access_token"), AccessToken);
			Account->SetUserAttribute(USER_ATTR_DISPLAYNAME, DisplayName.IsEmpty() ? AccountId : DisplayName);
			if (!RefreshToken.IsEmpty())
			{
				Account->AdditionalAuthData.Add(TEXT("refresh_token"), RefreshToken);
			}

			UserAccounts.Add(NewUserId, Account);
			UserIds.Add(LocalUserNum, NewUserId);

			UE_LOG_ONLINE_IDENTITY(Verbose, TEXT("UT login OK: %s (%s)"), *DisplayName, *AccountId);
			InCompletionDelegate.Execute(LocalUserNum, true, *NewUserId, FString());
		});

	Req->ProcessRequest();
	return true;
}


bool FOnlineIdentityUT::Logout(int32 LocalUserNum)
{
	FUniqueNetIdPtr UserId = GetUniquePlayerId(LocalUserNum);
	if (UserId.IsValid())
	{
		// remove cached user account
		UserAccounts.Remove(UserId.ToSharedRef());
		// remove cached user id
		UserIds.Remove(LocalUserNum);
		// not async but should call completion delegate anyway
		TriggerOnLogoutCompleteDelegates(LocalUserNum, true);

		return true;
	}
	else
	{
		UE_LOG_ONLINE_IDENTITY(Warning, TEXT("No logged in user found for LocalUserNum=%d."),
			LocalUserNum);
		TriggerOnLogoutCompleteDelegates(LocalUserNum, false);
	}
	return false;
}

bool FOnlineIdentityUT::AutoLogin(int32 LocalUserNum)
{
	FString LoginStr;
	FString PasswordStr;
	FString TypeStr;

	FParse::Value(FCommandLine::Get(), TEXT("AUTH_LOGIN="), LoginStr);
	FParse::Value(FCommandLine::Get(), TEXT("AUTH_PASSWORD="), PasswordStr);
#if UT_VOICE_TEST_CAPTURE
	// TEST ONLY (compiled out of normal builds): the one-time login code can come from a file, so it never
	// appears on a command line.
	FString CodeFile;
	if (PasswordStr.IsEmpty() && FParse::Value(FCommandLine::Get(), TEXT("AuthCodeFile="), CodeFile) && FFileHelper::LoadFileToString(PasswordStr, *CodeFile))
	{
		PasswordStr.TrimStartAndEndInline();
	}
#endif
	FParse::Value(FCommandLine::Get(), TEXT("AUTH_TYPE="), TypeStr);

	bool bEnableWarning = LoginStr.Len() > 0 || PasswordStr.Len() > 0 || TypeStr.Len() > 0;
	
	if (!LoginStr.IsEmpty())
	{
		if (!PasswordStr.IsEmpty())
		{
			if (!TypeStr.IsEmpty())
			{
				return Login(LocalUserNum, FOnlineAccountCredentials(TypeStr, LoginStr, PasswordStr));
			}
			else if (bEnableWarning)
			{
				UE_LOG_ONLINE_IDENTITY(Warning, TEXT("AutoLogin missing AUTH_TYPE=<type>."));
			}
		}
		else if (bEnableWarning)
		{
			UE_LOG_ONLINE_IDENTITY(Warning, TEXT("AutoLogin missing AUTH_PASSWORD=<password>."));
		}
	}
	else if (!true)
	{
		// Act like a console and login with empty auth
		return Login(LocalUserNum, FOnlineAccountCredentials());
	}
	else if (bEnableWarning)
	{
		UE_LOG_ONLINE_IDENTITY(Warning, TEXT("AutoLogin missing AUTH_LOGIN=<login id>."));
	}

	return false;
}

TSharedPtr<FUserOnlineAccount> FOnlineIdentityUT::GetUserAccount(const FUniqueNetId& UserId) const
{
	TSharedPtr<FUserOnlineAccount> Result;

	if (const TSharedRef<FUserOnlineAccountUT>* FoundUserAccount = UserAccounts.Find(UserId.AsShared()))
	{
		Result = *FoundUserAccount;
	}

	return Result;
}

TArray<TSharedPtr<FUserOnlineAccount> > FOnlineIdentityUT::GetAllUserAccounts() const
{
	TArray<TSharedPtr<FUserOnlineAccount> > Result;
	
	for (TUniqueNetIdMap<TSharedRef<FUserOnlineAccountUT>>::TConstIterator It(UserAccounts); It; ++It)
	{
		Result.Add(It.Value());
	}

	return Result;
}

FUniqueNetIdPtr FOnlineIdentityUT::GetUniquePlayerId(int32 LocalUserNum) const
{
	const FUniqueNetIdPtr* FoundId = UserIds.Find(LocalUserNum);
	if (FoundId != NULL)
	{
		return *FoundId;
	}
	return NULL;
}

FUniqueNetIdPtr FOnlineIdentityUT::CreateUniquePlayerId(uint8* Bytes, int32 Size)
{
	if (Bytes != NULL && Size > 0)
	{
		FString StrId = FString::ConstructFromPtrSize((TCHAR*)Bytes, Size);
		return FUniqueNetIdUT::Create(StrId);
	}
	return NULL;
}

FUniqueNetIdPtr FOnlineIdentityUT::CreateUniquePlayerId(const FString& Str)
{
	return FUniqueNetIdUT::Create(Str);
}

ELoginStatus::Type FOnlineIdentityUT::GetLoginStatus(int32 LocalUserNum) const
{
	FUniqueNetIdPtr UserId = GetUniquePlayerId(LocalUserNum);
	if (UserId.IsValid())
	{
		return GetLoginStatus(*UserId);
	}
	return ELoginStatus::NotLoggedIn;
}

ELoginStatus::Type FOnlineIdentityUT::GetLoginStatus(const FUniqueNetId& UserId) const 
{
	TSharedPtr<FUserOnlineAccount> UserAccount = GetUserAccount(UserId);
	if (UserAccount.IsValid() &&
		UserAccount->GetUserId()->IsValid())
	{
		if (false)
		{
			return ELoginStatus::UsingLocalProfile;
		}
		else if (false)
		{
			FString LoginCountString = TEXT("0");
			UserAccount->GetUserAttribute(USER_ATTR_NULL_LOGINCOUNT, LoginCountString);
			int32 LoginCount = FCString::Atoi(*LoginCountString);
			if (LoginCount < 2)
			{
				return ELoginStatus::UsingLocalProfile;
			}
		}
		return ELoginStatus::LoggedIn;
	}
	return ELoginStatus::NotLoggedIn;
}

FString FOnlineIdentityUT::GetPlayerNickname(int32 LocalUserNum) const
{
	FUniqueNetIdPtr UniqueId = GetUniquePlayerId(LocalUserNum);
	if (UniqueId.IsValid())
	{
		// UE5-PORT(identity): login already stores the account's displayName in
		// USER_ATTR_DISPLAYNAME; returning the raw account id here is what made players
		// show up in game as a UUID instead of their username.
		return GetPlayerNickname(*UniqueId);
	}

	return TEXT("UTUser");
}

FString FOnlineIdentityUT::GetPlayerNickname(const FUniqueNetId& UserId) const
{
	TSharedPtr<FUserOnlineAccount> Account = GetUserAccount(UserId);
	if (Account.IsValid())
	{
		FString Nickname;
		if (Account->GetUserAttribute(USER_ATTR_DISPLAYNAME, Nickname) && !Nickname.IsEmpty())
		{
			return Nickname;
		}
	}

	return UserId.ToString();
}

FString FOnlineIdentityUT::GetAuthToken(int32 LocalUserNum) const
{
	FUniqueNetIdPtr UserId = GetUniquePlayerId(LocalUserNum);
	if (UserId.IsValid())
	{
		TSharedPtr<FUserOnlineAccount> UserAccount = GetUserAccount(*UserId);
		if (UserAccount.IsValid())
		{
			return UserAccount->GetAccessToken();
		}
	}
	return FString();
}

void FOnlineIdentityUT::RevokeAuthToken(const FUniqueNetId& UserId, const FOnRevokeAuthTokenCompleteDelegate& Delegate)
{
	UE_LOG_ONLINE_IDENTITY(Display, TEXT("FOnlineIdentityUT::RevokeAuthToken not implemented"));
	FUniqueNetIdRef UserIdRef(UserId.AsShared());
	UTSubsystem->ExecuteNextTick([UserIdRef, Delegate]()
	{
		Delegate.ExecuteIfBound(*UserIdRef, FOnlineError(FString(TEXT("RevokeAuthToken not implemented"))));
	});
}

FOnlineIdentityUT::FOnlineIdentityUT(FOnlineSubsystemUT* InSubsystem)
	: UTSubsystem(InSubsystem)
{	
	if (false)
	{
		// autologin the 0-th player
		Login(0, FOnlineAccountCredentials(TEXT("DummyType"), TEXT("DummyUser"), TEXT("DummyId")) );
	}
}

FOnlineIdentityUT::~FOnlineIdentityUT()
{
}

void FOnlineIdentityUT::GetUserPrivilege(const FUniqueNetId& UserId, EUserPrivileges::Type Privilege, const FOnGetUserPrivilegeCompleteDelegate& Delegate, EShowPrivilegeResolveUI ShowResolveUI)
{
	if (false && Privilege == EUserPrivileges::CanPlayOnline)
	{
		Delegate.ExecuteIfBound(UserId, Privilege, (uint32)EPrivilegeResults::NetworkConnectionUnavailable);
	}
	Delegate.ExecuteIfBound(UserId, Privilege, (uint32)EPrivilegeResults::NoFailures);
}

FPlatformUserId FOnlineIdentityUT::GetPlatformUserIdFromUniqueNetId(const FUniqueNetId& UniqueNetId) const
{
	for (int i = 0; i < MAX_LOCAL_PLAYERS; ++i)
	{
		auto CurrentUniqueId = GetUniquePlayerId(i);
		if (CurrentUniqueId.IsValid() && (*CurrentUniqueId == UniqueNetId))
		{
			return GetPlatformUserIdFromLocalUserNum(i);
		}
	}

	return PLATFORMUSERID_NONE;
}

FString FOnlineIdentityUT::GetAuthType() const
{
	return TEXT("");
}
