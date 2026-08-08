// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTLiftAuto.h"
#include "UnrealTournament.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"

AUTLiftAuto::AUTLiftAuto(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
	// Platform mesh is the root and the encroachment/carry component (wired in BeginPlay). The
	// converter assigns its StaticMesh after spawning; it must be Movable to sweep and to base pawns.
	PlatformMesh = ObjectInitializer.CreateDefaultSubobject<UStaticMeshComponent>(this, TEXT("PlatformMesh"));
	RootComponent = PlatformMesh;
	PlatformMesh->SetMobility(EComponentMobility::Movable);
	PlatformMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PlatformMesh->SetCollisionObjectType(ECC_WorldDynamic);
	PlatformMesh->SetCollisionResponseToAllChannels(ECR_Block);
	PlatformMesh->SetGenerateOverlapEvents(true);
	PlatformMesh->CanCharacterStepUpOn = ECB_Yes;

	// Sensible defaults: a bare placed actor with just a mesh + LiftEndOffset works out of the box.
	LiftEndOffset = FVector(0.0f, 0.0f, 256.0f);
	MoveTime = 2.0f;
	bTriggeredByTouch = true;
	ReturnDelay = 1.5f;

	HomeLocation = FVector::ZeroVector;
	MoveAlpha = 0.0f;
	MoveDir = 0;
	ReturnTimer = 0.0f;
	bHomeCaptured = false;

	// Root moves each tick; mirror it to clients (SP is inert, coop rides the replicated movement).
	SetReplicatingMovement(true);
}

void AUTLiftAuto::BeginPlay()
{
	Super::BeginPlay();

	if (PlatformMesh != NULL)
	{
		PlatformMesh->SetMobility(EComponentMobility::Movable);
		// Base class routes overlap-crush + player-carry through the EncroachComponent.
		SetEncroachComponent(PlatformMesh);
		HomeLocation = PlatformMesh->GetComponentLocation();
		bHomeCaptured = true;
	}

	MoveAlpha = 0.0f;
	MoveDir = 0;
	ReturnTimer = 0.0f;
}

bool AUTLiftAuto::IsPawnOnPlatform() const
{
	if (PlatformMesh == NULL || GetWorld() == NULL)
	{
		return false;
	}

	// A thin slab covering the platform's XY footprint, sitting just above its top surface, catches a
	// pawn standing on (or stepping onto) the platform. Queried against pawn objects, so it does not
	// depend on the platform's own collision responses.
	const FBoxSphereBounds PlatBounds = PlatformMesh->Bounds;
	const FVector Extent(FMath::Max(PlatBounds.BoxExtent.X, 8.0f),
	                     FMath::Max(PlatBounds.BoxExtent.Y, 8.0f),
	                     60.0f);
	const FVector Center = PlatBounds.Origin + FVector(0.0f, 0.0f, PlatBounds.BoxExtent.Z + Extent.Z);

	FCollisionObjectQueryParams ObjParams(ECC_Pawn);
	FCollisionQueryParams QueryParams(FName(TEXT("UTLiftAutoTrigger")), false, this);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, ObjParams, FCollisionShape::MakeBox(Extent), QueryParams);

	for (const FOverlapResult& Result : Overlaps)
	{
		if (Cast<APawn>(Result.GetActor()) != NULL)
		{
			return true;
		}
	}
	return false;
}

void AUTLiftAuto::Tick(float DeltaTime)
{
	// Drive the platform on authority only; clients receive the movement via replicated actor movement.
	if (HasAuthority() && bHomeCaptured && EncroachComponent != NULL && MoveTime > 0.0f && DeltaTime > 0.0f)
	{
		if (bTriggeredByTouch)
		{
			if (MoveDir == 0)
			{
				if (MoveAlpha <= 0.0f)
				{
					// Idle at the bottom: rise when a pawn is on the platform.
					if (IsPawnOnPlatform())
					{
						MoveDir = 1;
					}
				}
				else if (MoveAlpha >= 1.0f)
				{
					// Idle at the top: dwell, then return.
					ReturnTimer -= DeltaTime;
					if (ReturnTimer <= 0.0f)
					{
						MoveDir = -1;
					}
				}
			}
		}
		else if (MoveDir == 0)
		{
			// Ping-pong: never idle.
			MoveDir = 1;
		}

		if (MoveDir != 0)
		{
			MoveAlpha += float(MoveDir) * (DeltaTime / MoveTime);

			if (MoveAlpha >= 1.0f)
			{
				MoveAlpha = 1.0f;
				if (bTriggeredByTouch)
				{
					MoveDir = 0;
					ReturnTimer = ReturnDelay;   // begin the dwell at the top
				}
				else
				{
					MoveDir = -1;                // ping-pong reverse
				}
			}
			else if (MoveAlpha <= 0.0f)
			{
				MoveAlpha = 0.0f;
				MoveDir = bTriggeredByTouch ? 0 : 1;   // idle at bottom (triggered) or reverse (ping-pong)
			}

			// Smoothstep easing (3a^2 - 2a^3) for a natural accelerate/decelerate ride.
			const float S = MoveAlpha * MoveAlpha * (3.0f - 2.0f * MoveAlpha);
			const FVector TargetLocation = HomeLocation + LiftEndOffset * S;
			// MoveLiftTo sweeps the mesh with MOVECOMP_IgnoreBases, so a pawn based on the platform is
			// carried (not blocked) all the way to the top -- fixing the "stuck / not carried" bug.
			MoveLiftTo(TargetLocation, EncroachComponent->GetComponentRotation());
		}
	}

	// Base tick derives LiftVelocity from the move just applied (feeds based-movement carry on clients).
	Super::Tick(DeltaTime);
}
