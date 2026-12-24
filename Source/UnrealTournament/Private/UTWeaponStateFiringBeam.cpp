// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTWeaponStateFiringBeam.h"
#include "UnrealTournament.h"
#include "UTWeaponState.h"
#include "UTWeaponStateFiring.h"
#include "Animation/AnimInstance.h"

UUTWeaponStateFiringBeam::UUTWeaponStateFiringBeam(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
	MinDamage = 5;
}

void UUTWeaponStateFiringBeam::FireShot()
{
	// consume ammo but don't fire from here
	GetOuterAUTWeapon()->PlayFiringEffects();
	GetOuterAUTWeapon()->ConsumeAmmo(GetOuterAUTWeapon()->GetCurrentFireMode());
	if (GetUTOwner() != NULL)
	{
		GetUTOwner()->InventoryEvent(InventoryEventName::FiredWeapon);
	}
}

void UUTWeaponStateFiringBeam::EndState()
{
	Accumulator = 0.0f;
	Super::EndState();
}

void UUTWeaponStateFiringBeam::Tick(float DeltaTime)
{
	HandleDelayedShot();
	if (!GetOuterAUTWeapon()->FireShotOverride() && GetOuterAUTWeapon()->InstantHitInfo.IsValidIndex(GetOuterAUTWeapon()->GetCurrentFireMode()))
	{
		const FInstantHitDamageInfo& DamageInfo = GetOuterAUTWeapon()->InstantHitInfo[GetOuterAUTWeapon()->GetCurrentFireMode()];
		FHitResult Hit;
		GetOuterAUTWeapon()->FireInstantHit(false, &Hit);
		if (Hit.GetActor() != NULL && Hit.GetActor()->CanBeDamaged())
		{
			Accumulator += float(DamageInfo.Damage) / GetOuterAUTWeapon()->GetRefireTime(GetOuterAUTWeapon()->GetCurrentFireMode()) * DeltaTime;
			if (Accumulator >= MinDamage)
			{
				int32 AppliedDamage = FMath::TruncToInt(Accumulator);
				Accumulator -= AppliedDamage;
				FVector FireDir = (Hit.Location - Hit.TraceStart).GetSafeNormal();
				Hit.GetActor()->TakeDamage(AppliedDamage, FUTPointDamageEvent(AppliedDamage, Hit, FireDir, DamageInfo.DamageType, FireDir * (GetOuterAUTWeapon()->GetImpartedMomentumMag(Hit.GetActor()) * float(AppliedDamage) / float(DamageInfo.Damage))), GetOuterAUTWeapon()->GetUTOwner()->Controller, GetOuterAUTWeapon());
			}
		}
		// beams show a clientside beam target
		if (GetOuterAUTWeapon()->GetLocalRole() < ROLE_Authority && GetOuterAUTWeapon()->GetUTOwner() != NULL) // might have lost owner due to TakeDamage() call above!
		{
			GetOuterAUTWeapon()->GetUTOwner()->SetFlashLocation(Hit.Location, GetOuterAUTWeapon()->GetCurrentFireMode());
		}
	}
}