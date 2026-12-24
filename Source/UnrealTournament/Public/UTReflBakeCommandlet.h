// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#pragma once
#include "Commandlets/Commandlet.h"
#include "UTReflBakeCommandlet.generated.h"

/** Rebuilds reflection captures for map packages and saves the resulting map build data.
 * Usage: -run=UTReflBake -MAP=UT-Entry+DM-Outpost23+... (requires -AllowCommandletRendering -RenderOffscreen)
 * Exists because UE5's ResavePackages commandlet only calls GEditor->BuildReflectionCaptures()
 * from inside its -buildlighting block, so -buildreflectioncaptures alone does nothing.
 */
UCLASS()
class UUTReflBakeCommandlet : public UCommandlet
{
	GENERATED_UCLASS_BODY()

	// Begin UCommandlet Interface
	virtual int32 Main(const FString& Params) override;
	// End UCommandlet Interface
};
