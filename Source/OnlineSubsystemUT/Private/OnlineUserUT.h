// UT4 UE5.9 port: IOnlineUser for the UT master server (display names, lookup by name).
#pragma once

#include "CoreMinimal.h"
#include "Interfaces/OnlineUserInterface.h"
#include "OnlineSubsystemUTTypes.h"

class FOnlineSubsystemUT;

/** A user as the master knows it: id and display name. */
class FOnlineUserInfoUT : public FOnlineUser
{
public:
	FOnlineUserInfoUT(FUniqueNetIdRef InId, const FString& InName) : Id(InId), Name(InName) {}

	virtual FUniqueNetIdRef GetUserId() const override { return Id; }
	virtual FString GetRealName() const override { return Name; }
	virtual FString GetDisplayName(const FString& Platform = FString()) const override { return Name; }
	virtual bool GetUserAttribute(const FString& AttrName, FString& OutAttrValue) const override { return false; }

	FUniqueNetIdRef Id;
	FString Name;
};

/**
 * Display-name cache and lookups against GET account/api/public/account?accountId=... (any id) and
 * GET account/api/public/account/displayName/{name}.
 */
class FOnlineUserUT : public IOnlineUser, public TSharedFromThis<FOnlineUserUT, ESPMode::ThreadSafe>
{
public:
	explicit FOnlineUserUT(FOnlineSubsystemUT* InSubsystem) : Subsystem(InSubsystem) {}

	// IOnlineUser
	virtual bool QueryUserInfo(int32 LocalUserNum, const TArray<FUniqueNetIdRef>& UserIds) override;
	virtual bool GetAllUserInfo(int32 LocalUserNum, TArray<TSharedRef<FOnlineUser>>& OutUsers) override;
	virtual TSharedPtr<FOnlineUser> GetUserInfo(int32 LocalUserNum, const FUniqueNetId& UserId) override;
	virtual bool QueryUserIdMapping(const FUniqueNetId& UserId, const FString& DisplayNameOrEmail, const FOnQueryUserMappingComplete& Delegate = FOnQueryUserMappingComplete()) override;
	virtual bool QueryExternalIdMappings(const FUniqueNetId& UserId, const FExternalIdQueryOptions& QueryOptions, const TArray<FString>& ExternalIds, const FOnQueryExternalIdMappingsComplete& Delegate = FOnQueryExternalIdMappingsComplete()) override;
	virtual void GetExternalIdMappings(const FExternalIdQueryOptions& QueryOptions, const TArray<FString>& ExternalIds, TArray<FUniqueNetIdPtr>& OutIds) override {}
	virtual FUniqueNetIdPtr GetExternalIdMapping(const FExternalIdQueryOptions& QueryOptions, const FString& ExternalId) override { return nullptr; }

	/** Display name if cached, else empty. */
	FString GetCachedName(const FUniqueNetId& UserId) const;

	/** Fetch names for ids not cached yet (batches of 100), then call Done (also on failure). */
	void EnsureNames(int32 LocalUserNum, const TArray<FString>& IdStrings, TFunction<void(bool /*bOk*/)> Done);

private:
	FOnlineSubsystemUT* Subsystem;
	TMap<FString, TSharedRef<FOnlineUserInfoUT>> Users;
};
