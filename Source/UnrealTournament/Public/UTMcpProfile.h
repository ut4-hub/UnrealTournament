// Copyright (c) UT4 UE5.8 port. Clean-room implementation.
//
// Clean-room UT4MasterServer MCP profile client for the from-source UE5.8 port.
//
// This reimplements ONLY the open-source game's own profile API contract against
// the master server's documented REST surface
// (POST ut/api/game/v2/profile/{accountId}/{clientKind}/QueryProfile). It is a
// from-scratch implementation written against the JSON shapes emitted by
// UT4MasterServer's ProfileController. NO source from OpenMCP or OpenMCPServer
// (unlicensed Epic-proprietary recreations) was copied or consulted as code;
// those were treated strictly as behavioral references. See
// docs/MCP-FEATURES-SCOPE.md (Phase 1) for the rationale.
//
// It reuses the OnlineSubsystemUT shim's auth (the access_token stored on the
// logged-in FUserOnlineAccount) and the same [OnlineSubsystemMcp.*ServiceMcp]
// base-URL INI contract the shim resolves, so no new plumbing is introduced.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "UTMcpProfile.generated.h"

/**
 * Parsed, server-authoritative MCP profile: level / XP / cosmetics / country
 * flag / avatar / stars. Populated by UUTMcpProfileManager from a QueryProfile
 * response's fullProfileUpdate. This is the clean-room analogue of the game's
 * WITH_PROFILE UUtMcpProfile, exposing the small accessor surface the game reads.
 */
UCLASS()
class UNREALTOURNAMENT_API UUTMcpProfile : public UObject
{
	GENERATED_BODY()

public:
	// stats.attributes (profile_v2) fields the game cares about.
	UPROPERTY() int32 Level = 0;
	UPROPERTY() int32 XP = 0;
	UPROPERTY() int32 GoldStars = 0;
	UPROPERTY() int32 BlueStars = 0;
	UPROPERTY() FString CountryFlag;
	UPROPERTY() FString Avatar;

	/** Owned (level-unlocked) cosmetic item template ids, e.g. "Item.BeanieBlack". */
	UPROPERTY() TArray<FString> ItemTemplateIds;

	/** Server revision (rvn) of the profile this object was parsed from. */
	UPROPERTY() int32 ProfileRevision = 0;

	/** True once a QueryProfile fullProfileUpdate has been successfully parsed. */
	UPROPERTY() bool bValid = false;

	// --- accessor surface consumed by the game (mirrors UUtMcpProfile shape) ---
	int32 GetLevel() const { return Level; }
	int32 GetXP() const { return XP; }
	int32 GetGoldStars() const { return GoldStars; }
	int32 GetBlueStars() const { return BlueStars; }
	FString GetCountryFlag() const { return CountryFlag; }
	FString GetAvatar() const { return Avatar; }
	const TArray<FString>& GetItemTemplateIds() const { return ItemTemplateIds; }

	/** True if this profile owns the given "Item.<Name>" template id. */
	bool OwnsItem(const FString& TemplateId) const { return ItemTemplateIds.Contains(TemplateId); }

	/** Generic stat lookup by attribute name (returns the raw JSON value as a
	 *  string; empty if the attribute was absent). */
	FString GetStat(const FString& StatName) const;

private:
	friend class UUTMcpProfileManager;
	/** All stats.attributes values captured verbatim (stringified) for GetStat. */
	TMap<FString, FString> StatAttributes;
};

/**
 * Fetches and parses a player's MCP profile from the master via an authenticated
 * REST call, reusing the OnlineSubsystemUT identity's access_token. Clean-room
 * analogue of the game's WITH_PROFILE UUtMcpProfileManager (thin subset:
 * Init / QueryProfile / RefreshActiveProfile / GetProfile).
 */
UCLASS()
class UNREALTOURNAMENT_API UUTMcpProfileManager : public UObject
{
	GENERATED_BODY()

public:
	/** Fired when a QueryProfile completes. bSuccess=false on HTTP/parse error;
	 *  Profile is the cached UUTMcpProfile (may be partially/invalid on failure). */
	typedef TFunction<void(bool /*bSuccess*/, UUTMcpProfile* /*Profile*/)> FOnUTProfileQueried;

	/** Bind this manager to the logged-in identity so it can pull the bearer token. */
	void Init(UWorld* InWorld, const IOnlineIdentityPtr& InIdentity, int32 InLocalUserNum, const FString& InAccountId, const FString& InDisplayName);

	/**
	 * POST QueryProfile for this account as the given clientKind ("client" or
	 * "dedicated_server"), parse the fullProfileUpdate, cache it, and fire OnComplete.
	 */
	void QueryProfile(const FString& ClientKind, const FOnUTProfileQueried& OnComplete);

	/** Alias matching the game's RefreshActiveProfile(EUtMcpProfile::Profile) call site. */
	void RefreshActiveProfile(const FOnUTProfileQueried& OnComplete) { QueryProfile(TEXT("client"), OnComplete); }

	UUTMcpProfile* GetProfile() const { return Profile; }
	const FString& GetAccountId() const { return AccountId; }

	/**
	 * Resolve the master base URL for a service short-name ("account"/"ut"/...),
	 * mirroring the OnlineSubsystemUT shim's resolver: a MasterServerOverride from
	 * the login dialog wins, else the [OnlineSubsystemMcp.*ServiceMcp] Domain/Protocol
	 * from the engine ini, else the local master fallback. Kept in sync with the
	 * shim's GetServiceBaseUrl by reading the same INI contract.
	 */
	static FString ResolveServiceBaseUrl(const FString& ServiceName);

	/** Read the current access_token for a local user from the OnlineSubsystemUT
	 *  identity (stored as a user attribute; the account's GetAccessToken() is a
	 *  stub). Shared by the other clean-room online-service fetchers. */
	static FString GetIdentityAccessToken(const IOnlineIdentityPtr& Identity, int32 LocalUserNum);

private:
	UPROPERTY() UUTMcpProfile* Profile = nullptr;

	TWeakObjectPtr<UWorld> World;
	IOnlineIdentityPtr Identity;
	int32 LocalUserNum = 0;
	FString AccountId;
	FString DisplayName;

	/** Read the current access_token for our local user from the identity. */
	FString GetAccessToken() const;
};
