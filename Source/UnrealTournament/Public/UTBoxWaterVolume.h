// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#pragma once

#include "UTPainVolume.h"
#include "UTBoxWaterVolume.generated.h"

/**
 * A water/pain PhysicsVolume whose collision is a UBoxComponent (the ROOT), used to reconstruct
 * community-map pool volumes (e.g. FR-ChocolateFactory's chocolate).
 *
 * Why native + box: reconstructed brush-based AVolumes have degenerate brush geometry, so
 * APhysicsVolume::IsOverlapInVolume() -- which tests the pawn against the ROOT component's collision
 * (GetSquaredDistanceToCollision) -- fails, and the pawn is never registered as inside. Result: no
 * GetPhysicsVolume()==this, so no sink/swim/sound/pain (the confirmed "user doesn't sink" bug). A
 * UBoxComponent root gives a valid, converter-settable region; with bPhysicsOnContact=true the pawn
 * is treated as inside the moment its capsule overlaps the box, so sinking fires reliably on contact.
 *
 * Inherits AUTPainVolume (bWaterVolume=true -> swim + water entry/exit sound; pain via DamagePerSec).
 * Converter sets: BoxExtent + DamagePerSec (and optionally DamageType / bPainCausing / the water props).
 */
UCLASS()
class UNREALTOURNAMENT_API AUTBoxWaterVolume : public AUTPainVolume
{
	GENERATED_UCLASS_BODY()

public:
	/** Box collision = the volume ROOT and the region the pawn must overlap to be "in" the volume. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BoxWaterVolume")
	UBoxComponent* BoxCollision;

	/** Half-size of the water box; converter sets this to the pool's half-extent (world units). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BoxWaterVolume")
	FVector BoxExtent;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(struct FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	/** Push BoxExtent onto the box component. */
	void ApplyBoxExtent();
};
