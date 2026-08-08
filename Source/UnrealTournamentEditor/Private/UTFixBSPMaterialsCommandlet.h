// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "Commandlets/Commandlet.h"

#include "UTFixBSPMaterialsCommandlet.generated.h"

/**
 * Assigns a real material to BSP surfaces that have no material assigned
 * (they render with the engine default WorldGridMaterial "grid" otherwise).
 *
 * Usage:
 *   -run=UTFixBSPMaterials -Map=/Game/RestrictedAssets/Maps/WIP/FR-Loh
 *       -Material=/Game/Path/To/Mat.Mat [-Apply]
 *
 * Without -Apply it only logs what it would change (dry run).
 */
UCLASS()
class UUTFixBSPMaterialsCommandlet : public UCommandlet
{
	GENERATED_UCLASS_BODY()

public:

	// Begin UCommandlet Interface
	virtual int32 Main(const FString& Params) override;
	// End UCommandlet Interface
};
