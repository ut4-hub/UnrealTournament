// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "Runtime/Engine/Classes/Engine/DemoNetDriver.h"
#include "UTDemoRecSpectator.h"

#include "UTDemoNetDriver.generated.h"

UCLASS(CustomConstructor)
class UNREALTOURNAMENT_API UUTDemoNetDriver : public UDemoNetDriver
{
	GENERATED_BODY()
public:
	virtual void ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject) override
	{
		if (IsServer() && ClientConnections.Num() > 0 && Cast<AUTDemoRecSpectator>(Actor) != NULL)
		{
			InternalProcessRemoteFunction(Actor, SubObject, ClientConnections[0], Function, Parameters, OutParms, Stack, true);
		}
		else
		{
			Super::ProcessRemoteFunction(Actor, Function, Parameters, OutParms, Stack, SubObject);
		}
	}

	/** UE5-PORT: UDemoNetDriver::bIsLocalReplay was removed from the engine ("LocalReplay"
	 * no longer appears anywhere in Engine). UT was both the only writer (UTGameInstance,
	 * UTKillcamPlayback) and the only reader, so the flag lives on the UT subclass now. */
	bool bIsLocalReplay = false;

	// UE5-PORT-DEFERRED(replay-checkpoint): 4.15 overrode ShouldSaveCheckpoint() to defer
	// checkpoint saves while the local player is alive and mid-action (hitch avoidance).
	// 5.8 moved the policy into non-virtual FReplayHelper::ShouldSaveCheckpoint
	// (ReplayHelper.h:102, DemoNetDriver.cpp:1776) with no delegate; engine cadence
	// (demo.CheckpointUploadDelayInSeconds) applies. See docs/PORT-DEBT.md.

	// WriteGameSpecificDemoHeader and ProcessGameSpecificDemoHeader were removed in 4.27
	void WriteGameSpecificDemoHeader(TArray<FString>& GameSpecificData);
	bool ProcessGameSpecificDemoHeader(const TArray<FString>& GameSpecificData, FString& Error);
};