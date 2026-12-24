// Compatibility stub for UE4 4.15 Party API -> 4.27
// UParty was removed in 4.20+ and replaced with USocialManager
#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"
#include "UObject/Object.h"
#include "PartyGameState.h"
#include "OnlineSubsystem.h"
#include "Interfaces/OnlinePartyInterface.h"
#include "Party.generated.h"

// Forward declarations
class UPartyGameState;
class UPartyMemberState;

// Stub namespace for UPartyDelegates - must be before FPendingPartyJoin
namespace UPartyDelegates
{
	DECLARE_DELEGATE_ThreeParams(FOnJoinUPartyComplete, const FUniqueNetId& /*LocalUserId*/, const EJoinPartyCompletionResult /*Result*/, int32 /*DenialReason*/);
	DECLARE_DELEGATE_ThreeParams(FOnLeaveUPartyComplete, const FUniqueNetId& /*LocalUserId*/, const FOnlinePartyId& /*PartyId*/, const ELeavePartyCompletionResult /*Result*/);
	DECLARE_DELEGATE_TwoParams(FOnCreateUPartyComplete, const FUniqueNetId& /*LocalUserId*/, const ECreatePartyCompletionResult /*Result*/);
}

// Stub for FPartyDetails
struct FPartyDetails
{
	TSharedPtr<const IOnlinePartyJoinInfo> PartyJoinInfo;

	FPartyDetails() {}
	FPartyDetails(const TSharedRef<const IOnlinePartyJoinInfo>& InJoinInfo)
		: PartyJoinInfo(InJoinInfo) {}
	FPartyDetails(const TSharedRef<const IOnlinePartyJoinInfo>& InJoinInfo, bool bUnused)
		: PartyJoinInfo(InJoinInfo) {}
	FPartyDetails(const TSharedPtr<const IOnlinePartyJoinInfo>& InJoinInfo, bool bUnused)
		: PartyJoinInfo(InJoinInfo) {}
	FPartyDetails(const TSharedRef<IOnlinePartyJoinInfo>& InJoinInfo, bool bUnused)
		: PartyJoinInfo(InJoinInfo) {}
	bool IsValid() const { return PartyJoinInfo.IsValid(); }
	TSharedPtr<const FOnlinePartyId> GetPartyId() const { return nullptr; }
};

// Stub for FPendingPartyJoin
struct FPendingPartyJoin
{
	TSharedPtr<const FUniqueNetId> LocalUserId;
	TSharedPtr<const FPartyDetails> PartyDetails;
	UPartyDelegates::FOnJoinUPartyComplete Delegate;

	FPendingPartyJoin() {}
	FPendingPartyJoin(TSharedRef<const FUniqueNetId> InLocalUserId, TSharedRef<const FPartyDetails> InPartyDetails, const UPartyDelegates::FOnJoinUPartyComplete& InDelegate)
		: LocalUserId(InLocalUserId), PartyDetails(InPartyDetails), Delegate(InDelegate)
	{}

	bool IsValid() const { return LocalUserId.IsValid(); }
};

// Party event delegates - signatures match what UT4 handler functions expect
DECLARE_MULTICAST_DELEGATE_OneParam(FOnUPartyJoined, UPartyGameState*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnUPartyLeft, UPartyGameState*, EMemberExitedReason);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnUPartyMemberJoined, UPartyGameState*, const FUniqueNetIdRepl&);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnUPartyMemberLeaving, UPartyGameState*, const FUniqueNetIdRepl&, EMemberExitedReason);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnUPartyMemberLeft, UPartyGameState*, const FUniqueNetIdRepl&, EMemberExitedReason);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnUPartyMemberPromoted, UPartyGameState*, const FUniqueNetIdRepl&);

// Stub class for UParty
UCLASS(Abstract)
class UNREALTOURNAMENT_API UParty : public UObject
{
	GENERATED_BODY()

public:
	// Party class registry
	TMap<FOnlinePartyTypeId, TSubclassOf<UPartyGameState>> PartyClasses;

	// Pending party join state
	TSharedPtr<FPendingPartyJoin> PendingPartyJoin;

	// Party event delegates
	FOnUPartyJoined OnPartyJoinedDelegate;
	FOnUPartyLeft OnPartyLeftDelegate;
	FOnUPartyMemberJoined OnPartyMemberJoinedDelegate;
	FOnUPartyMemberLeaving OnPartyMemberLeavingDelegate;
	FOnUPartyMemberLeft OnPartyMemberLeftDelegate;
	FOnUPartyMemberPromoted OnPartyMemberPromotedDelegate;

	// Accessor functions matching UT4's expected API
	FOnUPartyJoined& OnPartyJoined() { return OnPartyJoinedDelegate; }
	FOnUPartyLeft& OnPartyLeft() { return OnPartyLeftDelegate; }
	FOnUPartyMemberJoined& OnPartyMemberJoined() { return OnPartyMemberJoinedDelegate; }
	FOnUPartyMemberLeaving& OnPartyMemberLeaving() { return OnPartyMemberLeavingDelegate; }
	FOnUPartyMemberLeft& OnPartyMemberLeft() { return OnPartyMemberLeftDelegate; }
	FOnUPartyMemberPromoted& OnPartyMemberPromoted() { return OnPartyMemberPromotedDelegate; }

	virtual void Init() {}
	virtual void OnShutdown() {}

	virtual void UpdatePersistentPartyLeader(const FUniqueNetIdRepl& NewPartyLeader) {}
	virtual void GetDefaultPersistentPartySettings(EPartyType& PartyType, bool& bLeaderFriendsOnly, bool& bLeaderInvitesOnly, bool& bAllowInvites)
	{
		PartyType = EPartyType::Public;
		bLeaderFriendsOnly = false;
		bLeaderInvitesOnly = false;
		bAllowInvites = true;
	}
	virtual void HandlePendingJoin() {}

	UPartyGameState* GetPersistentParty() const { return nullptr; }
	TSharedPtr<const FOnlinePartyId> GetPersistentPartyId() const { return nullptr; }

	void CreatePersistentParty(const FUniqueNetId& LocalUserId, const UPartyDelegates::FOnCreateUPartyComplete& CompletionDelegate = UPartyDelegates::FOnCreateUPartyComplete()) {}
	void LeavePersistentParty(const FUniqueNetId& LocalUserId, const UPartyDelegates::FOnLeaveUPartyComplete& CompletionDelegate = UPartyDelegates::FOnLeaveUPartyComplete()) {}
	void JoinPersistentParty(const FUniqueNetId& LocalUserId, const FPartyDetails& PartyDetails, const UPartyDelegates::FOnJoinUPartyComplete& Delegate) {}
	void LeaveAndRestorePersistentParty() {}
	void RestorePersistentPartyState() {}
	void OnLeavePartyForNewJoin(const FUniqueNetId& LocalUserId, const FOnlinePartyId& PartyId, const ELeavePartyCompletionResult Result, TSharedRef<FPendingPartyJoin> InPendingPartyJoin) {}

	void AddPendingJoin(TSharedRef<const FUniqueNetId> InLocalUserId, TSharedRef<const FPartyDetails> InPartyDetails, const UPartyDelegates::FOnJoinUPartyComplete& InDelegate)
	{
		PendingPartyJoin = MakeShareable(new FPendingPartyJoin(InLocalUserId, InPartyDetails, InDelegate));
	}
};
