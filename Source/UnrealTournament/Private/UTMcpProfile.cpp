// Copyright (c) UT4 UE5.8 port. Clean-room implementation.
//
// See UTMcpProfile.h for the clean-room / IP-provenance note. This file
// implements the profile fetch/parse against UT4MasterServer's ProfileController
// REST responses; nothing here is derived from OpenMCP/OpenMCPServer source.

#include "UTMcpProfile.h"
#include "UnrealTournament.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/ConfigCacheIni.h"
#include "CoreGlobals.h"

FString UUTMcpProfile::GetStat(const FString& StatName) const
{
	const FString* Found = StatAttributes.Find(StatName);
	return Found ? *Found : FString();
}

void UUTMcpProfileManager::Init(UWorld* InWorld, const IOnlineIdentityPtr& InIdentity, int32 InLocalUserNum, const FString& InAccountId, const FString& InDisplayName)
{
	World = InWorld;
	Identity = InIdentity;
	LocalUserNum = InLocalUserNum;
	AccountId = InAccountId;
	DisplayName = InDisplayName;
}

FString UUTMcpProfileManager::GetIdentityAccessToken(const IOnlineIdentityPtr& Identity, int32 LocalUserNum)
{
	// The OnlineSubsystemUT identity stores the real bearer token as a user
	// attribute (its FUserOnlineAccount::GetAccessToken() is a stub); read it the
	// same way the Session shim does.
	if (!Identity.IsValid())
	{
		return FString();
	}
	FUniqueNetIdPtr NetId = Identity->GetUniquePlayerId(LocalUserNum);
	if (!NetId.IsValid())
	{
		return FString();
	}
	TSharedPtr<FUserOnlineAccount> Account = Identity->GetUserAccount(*NetId);
	if (!Account.IsValid())
	{
		return FString();
	}
	FString Token;
	Account->GetUserAttribute(TEXT("access_token"), Token);
	return Token;
}

FString UUTMcpProfileManager::GetAccessToken() const
{
	return GetIdentityAccessToken(Identity, LocalUserNum);
}

FString UUTMcpProfileManager::ResolveServiceBaseUrl(const FString& ServiceName)
{
	// A user-entered master server (login dialog, persisted per-user) wins.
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

	// Map service short-name -> config section (same as the shim).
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
		return TEXT("http://127.0.0.1:5000");
	}
	return FString::Printf(TEXT("%s://%s"), *Protocol, *Domain);
}

void UUTMcpProfileManager::QueryProfile(const FString& ClientKind, const FOnUTProfileQueried& OnComplete)
{
	const FString Token = GetAccessToken();
	if (AccountId.IsEmpty() || Token.IsEmpty())
	{
		UE_LOG(UT, Warning, TEXT("UT Profile: QueryProfile skipped (missing account id or access token)"));
		if (OnComplete) { OnComplete(false, Profile); }
		return;
	}

	// POST ut/api/game/v2/profile/{accountId}/{clientKind}/QueryProfile?profileId=profile0&rvn=-1
	// Body is an empty JSON object; auth is the identity's bearer access_token.
	const FString Url = ResolveServiceBaseUrl(TEXT("ut"))
		+ FString::Printf(TEXT("/ut/api/game/v2/profile/%s/%s/QueryProfile?profileId=profile0&rvn=-1"), *AccountId, *ClientKind);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *Token));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Req->SetContentAsString(TEXT("{}"));

	UE_LOG(UT, Verbose, TEXT("UT Profile: POST %s"), *Url);

	TWeakObjectPtr<UUTMcpProfileManager> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda(
		[WeakThis, OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			UUTMcpProfileManager* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
			{
				const FString Err = Response.IsValid() ? Response->GetContentAsString() : TEXT("no response");
				UE_LOG(UT, Warning, TEXT("UT Profile: QueryProfile HTTP failed: %s"), *Err);
				if (OnComplete) { OnComplete(false, Self->Profile); }
				return;
			}

			TSharedPtr<FJsonObject> Root;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
			{
				UE_LOG(UT, Warning, TEXT("UT Profile: QueryProfile response was not valid JSON"));
				if (OnComplete) { OnComplete(false, Self->Profile); }
				return;
			}

			// Locate the fullProfileUpdate change entry's "profile" object.
			const TArray<TSharedPtr<FJsonValue>>* Changes = nullptr;
			TSharedPtr<FJsonObject> ProfileObj;
			if (Root->TryGetArrayField(TEXT("profileChanges"), Changes) && Changes)
			{
				for (const TSharedPtr<FJsonValue>& ChangeVal : *Changes)
				{
					const TSharedPtr<FJsonObject> ChangeObj = ChangeVal->AsObject();
					if (!ChangeObj.IsValid())
					{
						continue;
					}
					FString ChangeType;
					ChangeObj->TryGetStringField(TEXT("changeType"), ChangeType);
					if (ChangeType == TEXT("fullProfileUpdate"))
					{
						ProfileObj = ChangeObj->GetObjectField(TEXT("profile"));
						break;
					}
				}
			}

			if (!ProfileObj.IsValid())
			{
				UE_LOG(UT, Warning, TEXT("UT Profile: no fullProfileUpdate in QueryProfile response"));
				if (OnComplete) { OnComplete(false, Self->Profile); }
				return;
			}

			if (Self->Profile == nullptr)
			{
				Self->Profile = NewObject<UUTMcpProfile>(Self);
			}
			UUTMcpProfile* P = Self->Profile;
			P->StatAttributes.Reset();
			P->ItemTemplateIds.Reset();

			ProfileObj->TryGetNumberField(TEXT("rvn"), P->ProfileRevision);

			// stats.attributes
			const TSharedPtr<FJsonObject>* StatsObj = nullptr;
			if (ProfileObj->TryGetObjectField(TEXT("stats"), StatsObj) && StatsObj)
			{
				const TSharedPtr<FJsonObject>* AttrObj = nullptr;
				if ((*StatsObj)->TryGetObjectField(TEXT("attributes"), AttrObj) && AttrObj)
				{
					const TSharedPtr<FJsonObject>& Attrs = *AttrObj;
					Attrs->TryGetNumberField(TEXT("Level"), P->Level);
					Attrs->TryGetNumberField(TEXT("XP"), P->XP);
					Attrs->TryGetNumberField(TEXT("GoldStars"), P->GoldStars);
					Attrs->TryGetNumberField(TEXT("BlueStars"), P->BlueStars);
					Attrs->TryGetStringField(TEXT("CountryFlag"), P->CountryFlag);
					Attrs->TryGetStringField(TEXT("Avatar"), P->Avatar);

					// Capture every attribute stringified for generic GetStat().
					for (const auto& Pair : Attrs->Values)
					{
						if (!Pair.Value.IsValid())
						{
							continue;
						}
						FString AsString;
						switch (Pair.Value->Type)
						{
						case EJson::String: AsString = Pair.Value->AsString(); break;
						case EJson::Number: AsString = FString::SanitizeFloat(Pair.Value->AsNumber()); break;
						case EJson::Boolean: AsString = Pair.Value->AsBool() ? TEXT("true") : TEXT("false"); break;
						default: break; // objects/arrays (login_rewards, boosts, ...) left out of the flat map
						}
						P->StatAttributes.Add(FString(*Pair.Key), AsString);
					}
				}
			}

			// items: object keyed by item guid -> { templateId, attributes, quantity }
			const TSharedPtr<FJsonObject>* ItemsObj = nullptr;
			if (ProfileObj->TryGetObjectField(TEXT("items"), ItemsObj) && ItemsObj)
			{
				for (const auto& Pair : (*ItemsObj)->Values)
				{
					const TSharedPtr<FJsonObject> ItemObj = Pair.Value.IsValid() ? Pair.Value->AsObject() : nullptr;
					if (!ItemObj.IsValid())
					{
						continue;
					}
					FString TemplateId;
					if (ItemObj->TryGetStringField(TEXT("templateId"), TemplateId) && !TemplateId.IsEmpty())
					{
						P->ItemTemplateIds.Add(TemplateId);
					}
				}
			}

			P->bValid = true;
			UE_LOG(UT, Log, TEXT("UT Profile: parsed rvn=%d level=%d xp=%d flag=%s avatar=%s items=%d"),
				P->ProfileRevision, P->Level, P->XP, *P->CountryFlag, *P->Avatar, P->ItemTemplateIds.Num());

			if (OnComplete) { OnComplete(true, P); }
		});

	Req->ProcessRequest();
}
