// Copyright (c) UT4 UE5.8 port. Clean-room implementation.
//
// See UTMcpOnlineServices.h for the clean-room / IP-provenance note. This file
// implements the entitlements/friends/ratings fetches against UT4MasterServer's
// REST responses; nothing here is derived from OpenMCP/OpenMCPServer source.

#include "UTMcpOnlineServices.h"
#include "UTMcpProfile.h"   // ResolveServiceBaseUrl + GetIdentityAccessToken
#include "UnrealTournament.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

void UUTMcpOnlineServices::Init(UWorld* InWorld, const IOnlineIdentityPtr& InIdentity, int32 InLocalUserNum, const FString& InAccountId)
{
	World = InWorld;
	Identity = InIdentity;
	LocalUserNum = InLocalUserNum;
	AccountId = InAccountId;
}

FString UUTMcpOnlineServices::Token() const
{
	return UUTMcpProfileManager::GetIdentityAccessToken(Identity, LocalUserNum);
}

TArray<FString> UUTMcpOnlineServices::GetDefaultRatingTypes()
{
	// The non-ranked competitive rating types the master's RatingsController
	// accepts (Rating.AllowedRatingTypes). DMSkillRating is duel/DM.
	return {
		TEXT("DMSkillRating"),
		TEXT("TDMSkillRating"),
		TEXT("CTFSkillRating"),
		TEXT("ShowdownSkillRating"),
		TEXT("FlagRunSkillRating"),
	};
}

// ---------------------------------------------------------------------------
// Phase 2: entitlements
// ---------------------------------------------------------------------------
void UUTMcpOnlineServices::QueryEntitlements(const FOnQueryComplete& OnComplete)
{
	if (AccountId.IsEmpty())
	{
		if (OnComplete) { OnComplete(false); }
		return;
	}

	// GET entitlement/api/account/{id}/entitlements  (base service = entitlement/BaseServiceMcp)
	const FString Url = UUTMcpProfileManager::ResolveServiceBaseUrl(TEXT("base"))
		+ FString::Printf(TEXT("/entitlement/api/account/%s/entitlements"), *AccountId);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("GET"));
	Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *Token()));

	UE_LOG(UT, Verbose, TEXT("UT Entitlements: GET %s"), *Url);

	TWeakObjectPtr<UUTMcpOnlineServices> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda(
		[WeakThis, OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			UUTMcpOnlineServices* Self = WeakThis.Get();
			if (!Self) { return; }

			if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
			{
				UE_LOG(UT, Warning, TEXT("UT Entitlements: HTTP failed (%d)"), Response.IsValid() ? Response->GetResponseCode() : 0);
				if (OnComplete) { OnComplete(false); }
				return;
			}

			// Response is a bare JSON array of entitlement objects.
			TArray<TSharedPtr<FJsonValue>> Arr;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (!FJsonSerializer::Deserialize(Reader, Arr))
			{
				UE_LOG(UT, Warning, TEXT("UT Entitlements: response was not a JSON array"));
				if (OnComplete) { OnComplete(false); }
				return;
			}

			Self->EntitlementCatalogIds.Reset();
			for (const TSharedPtr<FJsonValue>& Val : Arr)
			{
				const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
				if (!Obj.IsValid()) { continue; }
				// The game checks catalogItemId; that is the ownership key.
				FString CatalogId;
				if (Obj->TryGetStringField(TEXT("catalogItemId"), CatalogId) && !CatalogId.IsEmpty())
				{
					Self->EntitlementCatalogIds.Add(CatalogId);
				}
			}

			UE_LOG(UT, Log, TEXT("UT Entitlements: parsed %d entitlements"), Self->EntitlementCatalogIds.Num());
			if (OnComplete) { OnComplete(true); }
		});

	Req->ProcessRequest();
}

// ---------------------------------------------------------------------------
// Phase 3: friends + blocklist (REST list only)
// ---------------------------------------------------------------------------
int32 UUTMcpOnlineServices::GetNumAcceptedFriends() const
{
	int32 Count = 0;
	for (const FUTMcpFriend& F : Friends)
	{
		if (F.IsAccepted()) { ++Count; }
	}
	return Count;
}

bool UUTMcpOnlineServices::IsFriend(const FString& OtherAccountId) const
{
	for (const FUTMcpFriend& F : Friends)
	{
		if (F.AccountId == OtherAccountId && F.IsAccepted()) { return true; }
	}
	return false;
}

void UUTMcpOnlineServices::QueryFriends(const FOnQueryComplete& OnComplete)
{
	if (AccountId.IsEmpty() || Token().IsEmpty())
	{
		if (OnComplete) { OnComplete(false); }
		return;
	}

	// GET friends/api/public/friends/{id}?includePending=true  (friends service)
	const FString Url = UUTMcpProfileManager::ResolveServiceBaseUrl(TEXT("friends"))
		+ FString::Printf(TEXT("/friends/api/public/friends/%s?includePending=true"), *AccountId);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("GET"));
	Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *Token()));

	UE_LOG(UT, Verbose, TEXT("UT Friends: GET %s"), *Url);

	TWeakObjectPtr<UUTMcpOnlineServices> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda(
		[WeakThis, OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			UUTMcpOnlineServices* Self = WeakThis.Get();
			if (!Self) { return; }

			if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
			{
				UE_LOG(UT, Warning, TEXT("UT Friends: HTTP failed (%d)"), Response.IsValid() ? Response->GetResponseCode() : 0);
				if (OnComplete) { OnComplete(false); }
				return;
			}

			TArray<TSharedPtr<FJsonValue>> Arr;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (!FJsonSerializer::Deserialize(Reader, Arr))
			{
				UE_LOG(UT, Warning, TEXT("UT Friends: response was not a JSON array"));
				if (OnComplete) { OnComplete(false); }
				return;
			}

			Self->Friends.Reset();
			for (const TSharedPtr<FJsonValue>& Val : Arr)
			{
				const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
				if (!Obj.IsValid()) { continue; }
				FUTMcpFriend F;
				Obj->TryGetStringField(TEXT("accountId"), F.AccountId);
				Obj->TryGetStringField(TEXT("status"), F.Status);
				Obj->TryGetStringField(TEXT("direction"), F.Direction);
				Obj->TryGetBoolField(TEXT("favourite"), F.bFavourite);
				if (!F.AccountId.IsEmpty())
				{
					Self->Friends.Add(F);
				}
			}

			UE_LOG(UT, Log, TEXT("UT Friends: parsed %d friends (%d accepted)"), Self->Friends.Num(), Self->GetNumAcceptedFriends());

			// Chain the blocklist fetch, then fire the caller's completion.
			Self->QueryBlocklist(OnComplete);
		});

	Req->ProcessRequest();
}

void UUTMcpOnlineServices::QueryBlocklist(const FOnQueryComplete& OnComplete)
{
	// GET friends/api/public/blocklist/{id} -> bare array of account-id strings.
	const FString Url = UUTMcpProfileManager::ResolveServiceBaseUrl(TEXT("friends"))
		+ FString::Printf(TEXT("/friends/api/public/blocklist/%s"), *AccountId);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("GET"));
	Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *Token()));

	TWeakObjectPtr<UUTMcpOnlineServices> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda(
		[WeakThis, OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			UUTMcpOnlineServices* Self = WeakThis.Get();
			if (!Self) { return; }

			if (bOk && Response.IsValid() && Response->GetResponseCode() == 200)
			{
				TArray<TSharedPtr<FJsonValue>> Arr;
				TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
				if (FJsonSerializer::Deserialize(Reader, Arr))
				{
					Self->BlockedIds.Reset();
					for (const TSharedPtr<FJsonValue>& Val : Arr)
					{
						FString Id;
						if (Val.IsValid() && Val->TryGetString(Id) && !Id.IsEmpty())
						{
							Self->BlockedIds.Add(Id);
						}
					}
				}
			}
			else
			{
				UE_LOG(UT, Warning, TEXT("UT Friends: blocklist HTTP failed (%d)"), Response.IsValid() ? Response->GetResponseCode() : 0);
			}

			UE_LOG(UT, Log, TEXT("UT Friends: %d blocked"), Self->BlockedIds.Num());
			// Blocklist failure is non-fatal; the friends list itself is the payload.
			if (OnComplete) { OnComplete(true); }
		});

	Req->ProcessRequest();
}

// ---------------------------------------------------------------------------
// Phase 4: ratings / MMR
// ---------------------------------------------------------------------------
int32 UUTMcpOnlineServices::GetRating(const FString& RatingType) const
{
	for (const FUTMcpRating& R : Ratings)
	{
		if (R.RatingType == RatingType) { return R.Rating; }
	}
	return 1500; // master default (Rating.DefaultRating)
}

int32 UUTMcpOnlineServices::GetNumGamesPlayed(const FString& RatingType) const
{
	for (const FUTMcpRating& R : Ratings)
	{
		if (R.RatingType == RatingType) { return R.NumGamesPlayed; }
	}
	return 0;
}

void UUTMcpOnlineServices::QueryRatings(const TArray<FString>& RatingTypes, const FOnQueryComplete& OnComplete)
{
	if (AccountId.IsEmpty() || Token().IsEmpty() || RatingTypes.Num() == 0)
	{
		if (OnComplete) { OnComplete(false); }
		return;
	}

	// POST ut/api/game/v2/ratings/account/{id}/mmrbulk  body {"ratingTypes":[...]}
	const FString Url = UUTMcpProfileManager::ResolveServiceBaseUrl(TEXT("ut"))
		+ FString::Printf(TEXT("/ut/api/game/v2/ratings/account/%s/mmrbulk"), *AccountId);

	// Build the request body by hand (small, explicit; avoids a struct+serializer).
	FString TypesJson;
	for (int32 i = 0; i < RatingTypes.Num(); ++i)
	{
		TypesJson += FString::Printf(TEXT("%s\"%s\""), (i == 0 ? TEXT("") : TEXT(",")), *RatingTypes[i]);
	}
	const FString Body = FString::Printf(TEXT("{\"ratingTypes\":[%s]}"), *TypesJson);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url);
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("bearer %s"), *Token()));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Req->SetContentAsString(Body);

	UE_LOG(UT, Verbose, TEXT("UT Ratings: POST %s %s"), *Url, *Body);

	TWeakObjectPtr<UUTMcpOnlineServices> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda(
		[WeakThis, OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			UUTMcpOnlineServices* Self = WeakThis.Get();
			if (!Self) { return; }

			if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
			{
				UE_LOG(UT, Warning, TEXT("UT Ratings: HTTP failed (%d)"), Response.IsValid() ? Response->GetResponseCode() : 0);
				if (OnComplete) { OnComplete(false); }
				return;
			}

			// Response object: { ratingTypes:[...], ratings:[...], numGamesPlayed:[...] } (parallel arrays).
			TSharedPtr<FJsonObject> Root;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
			{
				UE_LOG(UT, Warning, TEXT("UT Ratings: response was not valid JSON"));
				if (OnComplete) { OnComplete(false); }
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Types = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Vals = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Games = nullptr;
			Root->TryGetArrayField(TEXT("ratingTypes"), Types);
			Root->TryGetArrayField(TEXT("ratings"), Vals);
			Root->TryGetArrayField(TEXT("numGamesPlayed"), Games);

			Self->Ratings.Reset();
			if (Types)
			{
				for (int32 i = 0; i < Types->Num(); ++i)
				{
					FUTMcpRating R;
					R.RatingType = (*Types)[i]->AsString();
					if (Vals && i < Vals->Num()) { R.Rating = (int32)(*Vals)[i]->AsNumber(); }
					if (Games && i < Games->Num()) { R.NumGamesPlayed = (int32)(*Games)[i]->AsNumber(); }
					Self->Ratings.Add(R);
				}
			}

			UE_LOG(UT, Log, TEXT("UT Ratings: parsed %d rating types"), Self->Ratings.Num());
			if (OnComplete) { OnComplete(true); }
		});

	Req->ProcessRequest();
}
