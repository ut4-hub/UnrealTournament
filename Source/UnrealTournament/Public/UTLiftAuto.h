// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UTLift.h"
#include "UTLiftAuto.generated.h"

/**
 * Self-driving lift. A native, timeline-free AUTLift subclass used to reconstruct community-map
 * elevators whose original Blueprint (Timeline-driven) graphs do not survive cook round-tripping.
 *
 * The converter spawns one of these (EditorActorSubsystem.spawn_actor_from_class on
 * /Script/UnrealTournament.UTLiftAuto), assigns PlatformMesh->StaticMesh, positions the actor at the
 * lift's resting (bottom) position, and sets LiftEndOffset (world-space travel to the top).
 *
 * Movement is driven natively every tick via the inherited AUTLift::MoveLiftTo(), so the base class'
 * encroachment + based-character carry machinery engages and a pawn STANDING on the platform rides it
 * smoothly to the top (MoveLiftTo sweeps with MOVECOMP_IgnoreBases, so based pawns never block the run).
 */
UCLASS()
class UNREALTOURNAMENT_API AUTLiftAuto : public AUTLift
{
	GENERATED_UCLASS_BODY()

public:
	/** Platform mesh (root component) and the EncroachComponent used for player-carry. Converter sets its StaticMesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LiftAuto")
	UStaticMeshComponent* PlatformMesh;

	/** World-space offset from the placed (bottom) position to the top of the lift's run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LiftAuto")
	FVector LiftEndOffset;

	/** Seconds to travel one way (bottom->top and top->bottom). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LiftAuto")
	float MoveTime;

	/** true: rise when a pawn is on/near the platform, then auto-return after ReturnDelay. false: continuous ping-pong. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LiftAuto")
	bool bTriggeredByTouch;

	/** Seconds to dwell at the top before returning (triggered mode only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LiftAuto")
	float ReturnDelay;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

protected:
	/** Resting (bottom) world location of the platform, captured at BeginPlay. Interpolation origin. */
	UPROPERTY()
	FVector HomeLocation;

	/** Normalized progress along the run: 0 = bottom, 1 = top. */
	UPROPERTY()
	float MoveAlpha;

	/** Current travel direction: +1 rising, -1 lowering, 0 idle at an end. */
	UPROPERTY()
	int32 MoveDir;

	/** Countdown before the auto-return (triggered mode dwell at the top). */
	UPROPERTY()
	float ReturnTimer;

	/** True once HomeLocation has been captured (guards against a not-yet-initialized mesh). */
	UPROPERTY()
	bool bHomeCaptured;

	/** Authority-side test: is any pawn standing on / just above the platform? Drives the touch trigger. */
	virtual bool IsPawnOnPlatform() const;
};
