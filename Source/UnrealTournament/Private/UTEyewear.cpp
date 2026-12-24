// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTEyewear.h"
#include "UnrealTournament.h"


AUTEyewear::AUTEyewear(const class FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
}

void AUTEyewear::OnWearerDeath_Implementation(TSubclassOf<UDamageType> DamageType)
{
	DetachFromActor(FDetachmentTransformRules(EDetachmentRule::KeepWorld, true));
	SetBodiesToSimulatePhysics();
}