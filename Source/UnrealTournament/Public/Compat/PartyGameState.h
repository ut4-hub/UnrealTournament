// Compatibility stub for UE4 4.15 Party API -> 4.27
// UPartyGameState was removed in 4.20+ and replaced with USocialParty
#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"
#include "UObject/Object.h"
#include "OnlineSubsystem.h"
#include "OnlineSessionSettings.h"
#include "Party/PartyTypes.h"
#include "Interfaces/OnlinePartyInterface.h"
#include "PartyGameState.generated.h"

// Forward declarations
class UPartyMemberState;

// EJoinPartyDenialReason - not defined in the engine party system
UENUM()
enum class EJoinPartyDenialReason : uint8
{
	NoReason = 0,
	JoinAttemptAborted,
	Busy,
	OssUnavailable,
	PartyFull,
	GameFull,
	NotPartyLeader,
	PartyPrivate,
	JoinerCrossplayRestriction,
	MemberCrossplayRestriction,
	GameModeRestriction,
	Banned,
	NotLoggedIn,
	CheckingForRejoin,
	CustomReason0,
};

// Stub struct for FPartyState
USTRUCT()
struct FPartyState
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY()
	EPartyType PartyType;

	UPROPERTY()
	bool bLeaderFriendsOnly;

	UPROPERTY()
	bool bLeaderInvitesOnly;

	FPartyState()
		: PartyType(EPartyType::Public)
		, bLeaderFriendsOnly(false)
		, bLeaderInvitesOnly(false)
	{
	}

	virtual void Reset()
	{
		PartyType = EPartyType::Public;
		bLeaderFriendsOnly = false;
		bLeaderInvitesOnly = false;
	}

	virtual ~FPartyState() {}
};

// Stub delegate type
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPartyMemberPropertyChanged, const FString&);

// Stub class for UPartyGameState
UCLASS(Abstract)
class UNREALTOURNAMENT_API UPartyGameState : public UObject
{
	GENERATED_BODY()

public:
	virtual void RegisterFrontendDelegates() {}
	virtual void UnregisterFrontendDelegates() {}
	virtual void ComparePartyData(const FPartyState& OldPartyData, const FPartyState& NewPartyData) {}
	virtual bool IsInJoinableGameState() const { return false; }
	virtual EApprovalAction ProcessJoinRequest(const FUniqueNetId& RecipientId, const FUniqueNetId& SenderId, EJoinPartyDenialReason& DenialReason)
	{
		DenialReason = EJoinPartyDenialReason::NoReason;
		return EApprovalAction::Approve;
	}

	// Stub methods needed by UT4
	TSharedPtr<const FUniqueNetId> GetPartyLeader() const { return nullptr; }
	UPartyMemberState* GetPartyMember(const FUniqueNetIdRepl& MemberId) const { return nullptr; }
	bool IsLocalPartyLeader() const { return true; }
	int32 GetPartySize() const { return 1; }
	TSharedPtr<const FOnlinePartyId> GetPartyId() const { return nullptr; }
	FOnlinePartyTypeId GetPartyTypeId() const { return FOnlinePartyTypeId(0); }
	TArray<UPartyMemberState*> GetAllPartyMembers() const { return TArray<UPartyMemberState*>(); }
	void GetAllPartyMembers(TArray<UPartyMemberState*>& OutMembers) const { OutMembers.Reset(); }
	void PromoteMember(const TSharedPtr<const FUniqueNetId>& MemberId) {}
	void PromoteMember(const FUniqueNetIdRepl& MemberId) {}
	void KickMember(const TSharedPtr<const FUniqueNetId>& MemberId) {}
	void KickMember(const FUniqueNetIdRepl& MemberId) {}
	void SetAcceptingMembers(bool bAccepting, EJoinPartyDenialReason DenialReason = EJoinPartyDenialReason::NoReason) {}
	void UpdateAcceptingMembers() {}
	void UpdatePartyData(const FUniqueNetIdRepl& UserId) {}
	EPartyType GetPartyType() const { return EPartyType::Public; }
	void SetPartyType(EPartyType InType, bool bLeaderFriendsOnly = false, bool bLeaderInvitesOnly = false) {}
	bool IsLeaderFriendsOnly() const { return false; }
	bool IsLeaderInvitesOnly() const { return false; }

	// Owner tracking
	FUniqueNetIdRepl OwningUserId;

	// Session/beacon state needed by UT4
	FOnlineSessionSearchResult CurrentSession;
	class APartyBeaconClient* ReservationBeaconClient = nullptr;
	TSubclassOf<class APartyBeaconClient> ReservationBeaconClientClass;
	TSubclassOf<UPartyMemberState> PartyMemberStateClass;

	void ConnectToReservationBeacon() {}
	void InitPartyState(void* InPartyState) {}

	template <typename T>
	T* GetPartyMember(const FUniqueNetIdRepl& MemberId) const { return nullptr; }
};
