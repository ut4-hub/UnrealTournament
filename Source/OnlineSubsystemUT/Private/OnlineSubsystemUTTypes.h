// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "OnlineSubsystemTypes.h"
#include "IPAddress.h"
#include "OnlineSubsystemPackage.h"

class FOnlineSubsystemUT;

// from OnlineSubsystemTypes.h
//
// UE5-PORT(online): this must be the UT subsystem name, not NULL_SUBSYSTEM.
// FOnlineSubsystemUT registers itself as FName("UT"), but every id it minted was stamped
// "NULL:", so AGameModeBase::PreLogin rejected every connection with
// "incompatible_unique_net_id" -- IsCompatibleUniqueNetId compares the id type against the
// server default subsystem. The effect was subtle: the server browser and the query beacon
// both worked (neither validates the id type), so a hub was visible and pingable but could
// never actually be joined.
#ifndef UT_SUBSYSTEM
#define UT_SUBSYSTEM FName(TEXT("UT"))
#endif
TEMP_UNIQUENETIDSTRING_SUBCLASS(FUniqueNetIdUT, UT_SUBSYSTEM);

/** 
 * Implementation of session information
 */
class FOnlineSessionInfoUT : public FOnlineSessionInfo
{
	/** Hidden on purpose */
	FOnlineSessionInfoUT(const FOnlineSessionInfoUT& Src) = delete;
	FOnlineSessionInfoUT& operator=(const FOnlineSessionInfoUT& Src) = delete;

PACKAGE_SCOPE:

	/** Constructor */
	FOnlineSessionInfoUT();

	/** 
	 * Initialize a UT session info with the address of this machine
	 * and an id for the session
	 */
	void Init(const FOnlineSubsystemUT& Subsystem);

	/** The ip & port that the host is listening on (valid for LAN/GameServer) */
	TSharedPtr<class FInternetAddr> HostAddr;
	/** Unique Id for this session */
	FUniqueNetIdUTRef SessionId;

public:

	virtual ~FOnlineSessionInfoUT() = default;

 	bool operator==(const FOnlineSessionInfoUT& Other) const
 	{
 		return false;
 	}

	virtual const uint8* GetBytes() const override
	{
		return NULL;
	}

	virtual int32 GetSize() const override
	{
		return sizeof(uint64) + sizeof(TSharedPtr<class FInternetAddr>);
	}

	virtual bool IsValid() const override
	{
		// LAN case
		return HostAddr.IsValid() && HostAddr->IsValid();
	}

	virtual FString ToString() const override
	{
		return SessionId->ToString();
	}

	virtual FString ToDebugString() const override
	{
		return FString::Printf(TEXT("HostIP: %s SessionId: %s"), 
			HostAddr.IsValid() ? *HostAddr->ToString(true) : TEXT("INVALID"), 
			*SessionId->ToDebugString());
	}

	virtual const FUniqueNetId& GetSessionId() const override
	{
		return *SessionId;
	}
};
