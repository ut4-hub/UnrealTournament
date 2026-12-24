// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#pragma once
#include "Commandlets/Commandlet.h"
#include "UTNavBakeCommandlet.generated.h"

/** Bakes UT navigation (UTRecastNavMesh tiles + UT path node network + special links) into map packages.
 * Usage: -run=UTNavBake -MAP=DM-Outpost23+DM-Chill+...
 * Also removes stale non-UT RecastNavMesh actors left behind by earlier bakes done without the UT
 * navigation agent config (see PORT-DEBT.md "dedicated-server-bots-passive").
 */
UCLASS()
class UUTNavBakeCommandlet : public UCommandlet
{
	GENERATED_UCLASS_BODY()

	// Begin UCommandlet Interface
	virtual int32 Main(const FString& Params) override;
	// End UCommandlet Interface
};
