// UT4 UE5.9 port: IOnlineUser for the UT master server.
#include "OnlineUserUT.h"
#include "OnlineSubsystemUT.h"
#include "OnlineIdentityUT.h"
#include "HttpModule.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace
{
	/** Names are shown in the UI as plain text; strip control characters and cap the length. */
	FString SanitizeName(const FString& In)
	{
		FString Out;
		for (TCHAR C : In)
		{
			if (C >= 32 && C != 127) { Out.AppendChar(C); }
		}
		return Out.Left(64);
	}
}

bool FOnlineUserUT::QueryUserInfo(int32 LocalUserNum, const TArray<FUniqueNetIdRef>& UserIds)
{
	TArray<FString> Ids;
	for (const FUniqueNetIdRef& Id : UserIds) { Ids.Add(Id->ToString()); }
	TWeakPtr<FOnlineUserUT, ESPMode::ThreadSafe> Weak = AsShared();
	TArray<FUniqueNetIdRef> Copy = UserIds;
	EnsureNames(LocalUserNum, Ids, [Weak, LocalUserNum, Copy](bool bOk)
	{
		if (TSharedPtr<FOnlineUserUT, ESPMode::ThreadSafe> Self = Weak.Pin())
		{
			Self->TriggerOnQueryUserInfoCompleteDelegates(LocalUserNum, bOk, Copy, bOk ? FString() : TEXT("name lookup failed"));
		}
	});
	return true;
}

bool FOnlineUserUT::GetAllUserInfo(int32 LocalUserNum, TArray<TSharedRef<FOnlineUser>>& OutUsers)
{
	for (const TPair<FString, TSharedRef<FOnlineUserInfoUT>>& Pair : Users) { OutUsers.Add(Pair.Value); }
	return true;
}

TSharedPtr<FOnlineUser> FOnlineUserUT::GetUserInfo(int32 LocalUserNum, const FUniqueNetId& UserId)
{
	const TSharedRef<FOnlineUserInfoUT>* Found = Users.Find(UserId.ToString());
	return Found ? TSharedPtr<FOnlineUser>(*Found) : nullptr;
}

FString FOnlineUserUT::GetCachedName(const FUniqueNetId& UserId) const
{
	const TSharedRef<FOnlineUserInfoUT>* Found = Users.Find(UserId.ToString());
	return Found ? (*Found)->Name : FString();
}

void FOnlineUserUT::EnsureNames(int32 LocalUserNum, const TArray<FString>& IdStrings, TFunction<void(bool)> Done)
{
	TArray<FString> Missing;
	for (const FString& Id : IdStrings)
	{
		if (!Id.IsEmpty() && !Users.Contains(Id)) { Missing.AddUnique(Id); }
	}
	if (Missing.Num() == 0)
	{
		Done(true);
		return;
	}
	if (Missing.Num() > 100) { Missing.SetNum(100); } // the master's per-call limit; the next refresh gets the rest

	FString Url = Subsystem->GetServiceBaseUrl(TEXT("account")) + TEXT("/account/api/public/account?");
	for (int32 i = 0; i < Missing.Num(); ++i)
	{
		Url += (i ? TEXT("&accountId=") : TEXT("accountId=")) + FGenericPlatformHttp::UrlEncode(Missing[i]);
	}

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(15.f);
	Req->SetHeader(TEXT("Authorization"), TEXT("bearer ") + Subsystem->GetIdentityInterface()->GetAuthToken(LocalUserNum));
	TWeakPtr<FOnlineUserUT, ESPMode::ThreadSafe> Weak = AsShared();
	Req->OnProcessRequestComplete().BindLambda([Weak, Done](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		TSharedPtr<FOnlineUserUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		bool bOk = false;
		if (bConnected && Resp.IsValid() && Resp->GetResponseCode() == 200)
		{
			TArray<TSharedPtr<FJsonValue>> Arr;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Resp->GetContentAsString());
			if (FJsonSerializer::Deserialize(Reader, Arr))
			{
				for (const TSharedPtr<FJsonValue>& V : Arr)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					FString Id, Name;
					if (V->TryGetObject(Obj) && (*Obj)->TryGetStringField(TEXT("id"), Id) && (*Obj)->TryGetStringField(TEXT("displayName"), Name))
					{
						Self->Users.Add(Id, MakeShared<FOnlineUserInfoUT>(FUniqueNetIdUT::Create(Id), SanitizeName(Name)));
					}
				}
				bOk = true;
			}
		}
		Done(bOk);
	});
	Req->ProcessRequest();
}

bool FOnlineUserUT::QueryUserIdMapping(const FUniqueNetId& UserId, const FString& DisplayNameOrEmail, const FOnQueryUserMappingComplete& Delegate)
{
	const FString Name = DisplayNameOrEmail.TrimStartAndEnd();
	if (Name.IsEmpty() || Name.Len() > 64) { return false; }
	const int32 LocalUserNum = 0;
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Subsystem->GetServiceBaseUrl(TEXT("account")) + TEXT("/account/api/public/account/displayName/") + FGenericPlatformHttp::UrlEncode(Name));
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(15.f);
	Req->SetHeader(TEXT("Authorization"), TEXT("bearer ") + Subsystem->GetIdentityInterface()->GetAuthToken(LocalUserNum));
	TWeakPtr<FOnlineUserUT, ESPMode::ThreadSafe> Weak = AsShared();
	FUniqueNetIdRef Requester = UserId.AsShared();
	Req->OnProcessRequestComplete().BindLambda([Weak, Delegate, Requester, Name](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		TSharedPtr<FOnlineUserUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		FUniqueNetIdRef Found = FUniqueNetIdUT::Create(TEXT(""));
		FString Error = TEXT("not found");
		bool bOk = false;
		if (bConnected && Resp.IsValid() && Resp->GetResponseCode() == 200)
		{
			TSharedPtr<FJsonObject> Obj;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Resp->GetContentAsString());
			FString Id, DisplayName;
			if (FJsonSerializer::Deserialize(Reader, Obj) && Obj.IsValid() && Obj->TryGetStringField(TEXT("id"), Id) && Obj->TryGetStringField(TEXT("displayName"), DisplayName))
			{
				Found = FUniqueNetIdUT::Create(Id);
				Self->Users.Add(Id, MakeShared<FOnlineUserInfoUT>(Found, SanitizeName(DisplayName)));
				bOk = true;
				Error.Empty();
			}
		}
		else if (!bConnected)
		{
			Error = TEXT("master server unreachable");
		}
		Delegate.ExecuteIfBound(bOk, *Requester, Name, *Found, Error);
	});
	Req->ProcessRequest();
	return true;
}

bool FOnlineUserUT::QueryExternalIdMappings(const FUniqueNetId& UserId, const FExternalIdQueryOptions& QueryOptions, const TArray<FString>& ExternalIds, const FOnQueryExternalIdMappingsComplete& Delegate)
{
	Delegate.ExecuteIfBound(false, UserId, QueryOptions, ExternalIds, TEXT("not supported"));
	return false;
}
