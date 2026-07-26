// Copyright (c) UT4 UE5.8 port. Clean-room implementation.
//
// Clean-room UT4MasterServer online-account services for the from-source UE5.8
// port (Phases 2-4): entitlements, friends (REST list + blocklist), and
// ratings/MMR. Each is a from-scratch client written against the JSON shapes
// UT4MasterServer's controllers actually return
// (EntitlementController / FriendsController / RatingsController). NO source
// from OpenMCP or OpenMCPServer (unlicensed Epic-proprietary recreations) was
// copied or consulted as code -- those were behavioral references only.
// See docs/MCP-FEATURES-SCOPE.md (Phases 2/3/4).
//
// Auth (the identity's access_token) and the [OnlineSubsystemMcp.*ServiceMcp]
// base-URL INI contract are reused from UUTMcpProfileManager, so no new plumbing
// is introduced. Realtime/XMPP presence is deliberately NOT attempted here
// (that is the deferred high-risk Phase 5); this is REST list data only.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "UTMcpOnlineServices.generated.h"

/** One entry from the master's friends list (REST, no presence). */
USTRUCT()
struct FUTMcpFriend
{
	GENERATED_BODY()

	UPROPERTY() FString AccountId;
	/** "ACCEPTED" or "PENDING". */
	UPROPERTY() FString Status;
	/** "INBOUND" or "OUTBOUND". */
	UPROPERTY() FString Direction;
	UPROPERTY() bool bFavourite = false;

	bool IsAccepted() const { return Status == TEXT("ACCEPTED"); }
};

/** One rating-type MMR entry from the master's ratings service. */
USTRUCT()
struct FUTMcpRating
{
	GENERATED_BODY()

	UPROPERTY() FString RatingType;
	UPROPERTY() int32 Rating = 1500;
	UPROPERTY() int32 NumGamesPlayed = 0;
};

/**
 * Clean-room fetcher for the account-scoped online services the master already
 * serves over REST: entitlements (Phase 2), friends + blocklist (Phase 3), and
 * ratings/MMR (Phase 4). Populates simple UPROPERTY-backed models the game/UI
 * can read. Reuses UUTMcpProfileManager's token + base-URL helpers.
 */
UCLASS()
class UNREALTOURNAMENT_API UUTMcpOnlineServices : public UObject
{
	GENERATED_BODY()

public:
	/** Fired when a query completes (bSuccess=false on HTTP/parse error). */
	typedef TFunction<void(bool /*bSuccess*/)> FOnQueryComplete;

	void Init(UWorld* InWorld, const IOnlineIdentityPtr& InIdentity, int32 InLocalUserNum, const FString& InAccountId);

	// --- Phase 2: entitlements (ownership / unlocks) ---
	/** GET entitlement/api/account/{id}/entitlements -> catalogItemId list. */
	void QueryEntitlements(const FOnQueryComplete& OnComplete);
	const TArray<FString>& GetEntitlementCatalogIds() const { return EntitlementCatalogIds; }
	/** True if the account owns the given catalog item id (the field the game checks). */
	bool OwnsEntitlement(const FString& CatalogItemId) const { return EntitlementCatalogIds.Contains(CatalogItemId); }

	// --- Phase 3: friends (REST list only; no XMPP presence) ---
	/** GET friends/api/public/friends/{id} then blocklist/{id}. */
	void QueryFriends(const FOnQueryComplete& OnComplete);
	const TArray<FUTMcpFriend>& GetFriends() const { return Friends; }
	const TArray<FString>& GetBlockedAccountIds() const { return BlockedIds; }
	int32 GetNumAcceptedFriends() const;
	bool IsFriend(const FString& OtherAccountId) const;
	bool IsBlocked(const FString& OtherAccountId) const { return BlockedIds.Contains(OtherAccountId); }

	// --- Phase 4: ratings / MMR ---
	/** POST ut/api/game/v2/ratings/account/{id}/mmrbulk with the given rating types. */
	void QueryRatings(const TArray<FString>& RatingTypes, const FOnQueryComplete& OnComplete);
	const TArray<FUTMcpRating>& GetRatings() const { return Ratings; }
	/** Rating for a type, or the default 1500 if not fetched. */
	int32 GetRating(const FString& RatingType) const;
	int32 GetNumGamesPlayed(const FString& RatingType) const;

	/** The standard competitive rating types the client queries at login. */
	static TArray<FString> GetDefaultRatingTypes();

private:
	UPROPERTY() TArray<FString> EntitlementCatalogIds;
	UPROPERTY() TArray<FUTMcpFriend> Friends;
	UPROPERTY() TArray<FString> BlockedIds;
	UPROPERTY() TArray<FUTMcpRating> Ratings;

	TWeakObjectPtr<UWorld> World;
	IOnlineIdentityPtr Identity;
	int32 LocalUserNum = 0;
	FString AccountId;

	FString Token() const;
	/** GET friends/api/public/blocklist/{id}; called after the friends list resolves. */
	void QueryBlocklist(const FOnQueryComplete& OnComplete);
};
