// Compatibility stub for UE4 4.15 Party API -> 4.27
// UPartyMemberState was removed in 4.20+ and replaced with UPartyMember
#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"
#include "UObject/Object.h"
#include "PartyMemberState.generated.h"

// Stub struct for FPartyMemberRepState
USTRUCT()
struct FPartyMemberRepState
{
	GENERATED_USTRUCT_BODY()

	virtual void Reset() {}
	virtual ~FPartyMemberRepState() {}
};

// Stub class for UPartyMemberState
UCLASS(Abstract)
class UNREALTOURNAMENT_API UPartyMemberState : public UObject
{
	GENERATED_BODY()

public:
	// Display name property needed by UT4
	UPROPERTY()
	FText DisplayName;

	// Member unique id
	FUniqueNetIdRepl UniqueId;
	const FUniqueNetIdRepl& GetUniqueId() const { return UniqueId; }

	virtual void ComparePartyMemberData(const FPartyMemberRepState& OldPartyMemberState) {}
	virtual void Reset() {}
};

// Stub for InitPartyMemberState - was a function in old Party module
template<typename T>
inline void InitPartyMemberState(T* /*MemberState*/) {}

