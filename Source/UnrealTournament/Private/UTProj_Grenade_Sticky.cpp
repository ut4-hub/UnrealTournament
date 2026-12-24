// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTProj_Grenade_Sticky.h"
#include "UnrealTournament.h"
#include "UTWeap_GrenadeLauncher.h"
#include "UTLift.h"
#include "UTTeamDeco.h"
#include "Engine/DamageEvents.h"

AUTProj_Grenade_Sticky::AUTProj_Grenade_Sticky(const class FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	LifeTime = 20.0f;
	LifeTimeAfterArmed = 5.0f;
	MinimumLifeTime = 0.2f;
	bAlwaysShootable = true;
	CollisionComp->SetCollisionProfileName(TEXT("ProjectileShootable"));
	bReplicateUTMovement = true;
}

void AUTProj_Grenade_Sticky::BeginPlay()
{
	Super::BeginPlay();

	if (GetLocalRole() == ROLE_Authority && !bFakeClientProjectile)
	{
		AUTCharacter* UTCharacter = Cast<AUTCharacter>(GetInstigator());
		if (UTCharacter)
		{ 
			GrenadeLauncherOwner = Cast<AUTWeap_GrenadeLauncher>(UTCharacter->GetWeapon());
			if (GrenadeLauncherOwner)
			{
				GrenadeLauncherOwner->RegisterStickyGrenade(this);
			}
		}

		GetWorldTimerManager().SetTimer(FLifeTimeHandle, this, &ThisClass::ExplodeDueToTimeout, LifeTime, false);
		GetWorldTimerManager().SetTimer(FArmedHandle, this, &ThisClass::ArmGrenade, MinimumLifeTime, false);
	}

	TArray<UPointLightComponent*> LightComponents;
	GetComponents<UPointLightComponent>(LightComponents);
	BlinkingLight = (LightComponents.Num() > 0) ? LightComponents[0] : nullptr;
}

void AUTProj_Grenade_Sticky::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// blink point light
	if (BlinkingLight)
	{
		BlinkingLight->SetIntensity(2000.f*FMath::Abs(FMath::Sin(13.f*DeltaTime)));
	}
}

void AUTProj_Grenade_Sticky::ArmGrenade()
{
	if (!bArmed)
	{
		GetWorldTimerManager().SetTimer(FLifeTimeHandle, this, &ThisClass::ExplodeDueToTimeout, LifeTimeAfterArmed, false);
	}
	bArmed = true;
	InitialVisualOffset = FinalVisualOffset;
}

void AUTProj_Grenade_Sticky::ShutDown()
{
	Super::ShutDown();

	if (GetLocalRole() == ROLE_Authority)
	{
		GetWorldTimerManager().ClearTimer(FLifeTimeHandle);

		if (GrenadeLauncherOwner)
		{
			GrenadeLauncherOwner->UnregisterStickyGrenade(this);
		}
	}

	if (SavedFakeProjectile)
	{
		SavedFakeProjectile->ShutDown();
	}
}

void AUTProj_Grenade_Sticky::Destroyed()
{
	Super::Destroyed();

	if (GetLocalRole() == ROLE_Authority)
	{
		GetWorldTimerManager().ClearTimer(FLifeTimeHandle);

		if (GrenadeLauncherOwner)
		{
			GrenadeLauncherOwner->UnregisterStickyGrenade(this);
		}
	}
}

void AUTProj_Grenade_Sticky::ExplodeDueToTimeout()
{
	ArmGrenade();
	Explode(GetActorLocation(), FVector(0, 0, 0), nullptr);
}

void AUTProj_Grenade_Sticky::Explode_Implementation(const FVector& HitLocation, const FVector& HitNormal, UPrimitiveComponent* HitComp)
{
	if (bArmed || GetLocalRole() != ROLE_Authority || GetTearOff())
	{
		// If we still have a fake projectile, AUTProjectile::Explode may skip it
		SavedFakeProjectile = MyFakeProjectile;
		MyFakeProjectile = nullptr;
		Super::Explode_Implementation(HitLocation, HitNormal, HitComp);
		MyFakeProjectile = SavedFakeProjectile;
	}
}

uint8 AUTProj_Grenade_Sticky::GetInstigatorTeamNum()
{
	AController* Controller = GetInstigatorController();
	
	const IUTTeamInterface* TeamInterfaceController = Cast<IUTTeamInterface>(Controller);
	if (TeamInterfaceController != NULL)
	{
		return TeamInterfaceController->GetTeamNum();
	}

	APawn* Pawn = GetInstigator();
	const IUTTeamInterface* TeamInterfacePawn = Cast<IUTTeamInterface>(Pawn);
	if (TeamInterfacePawn != NULL)
	{
		return TeamInterfacePawn->GetTeamNum();
	}

	return 0;
}

float AUTProj_Grenade_Sticky::TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser)
{
	float NewDamageAmount = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);

	if (NewDamageAmount > 0.0f && !bExploded)
	{
		if (bArmed && (EventInstigator != GetInstigatorController()))
		{
			AUTGameState* GS = GetWorld()->GetGameState<AUTGameState>();
			if (!GS || !GS->OnSameTeam(InstigatorController, EventInstigator))
			{
				PlayDamagedDetonationEffects();
				InstigatorController = EventInstigator;
				Explode(GetActorLocation(), FVector(0, 0, 1), nullptr);
			}
		}
	}

	return NewDamageAmount;
}

void AUTProj_Grenade_Sticky::OnStop(const FHitResult& Hit)
{
	Super::OnStop(Hit);

	ArmGrenade();

	PlayIdleEffects();

	CollisionComp->SetCollisionObjectType(COLLISION_PROJECTILE_SHOOTABLE);

	if (IsValid(Hit.GetActor()))
	{
		AUTLift* Lift = Cast<AUTLift>(Hit.GetActor());
		if (Lift && Lift->GetEncroachComponent())
		{
			AttachToComponent(Lift->GetEncroachComponent(), FAttachmentTransformRules::KeepWorldTransform);
		}
		else 
		{
			AttachToComponent(Hit.GetActor()->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
		}
	}
}

void AUTProj_Grenade_Sticky::ProcessHit_Implementation(AActor* OtherActor, UPrimitiveComponent* OtherComp, const FVector& HitLocation, const FVector& HitNormal)
{
	// If we're hitting a team wall, just ignore it
	AUTTeamDeco* TeamDeco = Cast<AUTTeamDeco>(OtherActor);
	if (TeamDeco)
	{
		if (!TeamDeco->bBlockTeamProjectiles && TeamDeco->GetTeamNum() == GetInstigatorTeamNum())
		{
			return;
		}
	}
	
	AUTCharacter* UTChar = Cast<AUTCharacter>(OtherActor);
	if (UTChar)
	{
		int32 InstTeamNum = GetInstigatorTeamNum();
		if (InstTeamNum != 255)
		{
			if (GetInstigatorTeamNum() == UTChar->GetTeamNum())
			{
				// If we hit a teammate that isn't ourselves, just ignore it
				return;
			}
		}
		else if (InstigatorController == UTChar->Controller)
		{
			// If we hit ourselves in DM, just ignore it
			return;
		}
	}

	// Ignore projectile hits
	AUTProjectile* UTProj = Cast<AUTProjectile>(OtherActor);
	if (UTProj)
	{
		return;
	}

	// Ignore volume hits
	AVolume* Volume = Cast<AVolume>(OtherActor);
	if (Volume)
	{
		return;
	}

	ProjectileMovement->Velocity = FVector::ZeroVector;

	ArmGrenade();

	if (UTChar != nullptr || TeamDeco != nullptr)
	{
		Super::ProcessHit_Implementation(OtherActor, OtherComp, HitLocation, HitNormal);
	}

	if (!bExploded)
	{
		PlayIdleEffects();
		SetActorLocation(HitLocation + 5.f*HitNormal);
	}
}