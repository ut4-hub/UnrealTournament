// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTBoxWaterVolume.h"
#include "UnrealTournament.h"
#include "Components/BoxComponent.h"
#include "Components/BrushComponent.h"

AUTBoxWaterVolume::AUTBoxWaterVolume(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
	// Box collision replaces the (reconstruction-degenerate) brush as the ROOT so that
	// APhysicsVolume::IsOverlapInVolume() -- which tests the pawn against the root component's
	// collision -- has valid geometry and membership (GetPhysicsVolume()==this) engages.
	BoxCollision = ObjectInitializer.CreateDefaultSubobject<UBoxComponent>(this, TEXT("BoxCollision"));
	BoxExtent = FVector(100.0f, 100.0f, 100.0f);
	BoxCollision->SetBoxExtent(BoxExtent, false);
	BoxCollision->SetMobility(EComponentMobility::Movable);
	// Overlap pawns (never block -- the pawn walks/falls into the water freely) and generate the
	// overlap events UPrimitiveComponent::UpdatePhysicsVolume() iterates.
	BoxCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BoxCollision->SetCollisionObjectType(ECC_WorldDynamic);
	BoxCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	BoxCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	BoxCollision->SetGenerateOverlapEvents(true);
	BoxCollision->CanCharacterStepUpOn = ECB_No;

	// Make the box the root; reparent the inherited (unused) brush under it and disable its collision.
	SetRootComponent(BoxCollision);
	if (UBrushComponent* Brush = GetBrushComponent())
	{
		Brush->SetupAttachment(BoxCollision);
		Brush->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Brush->SetGenerateOverlapEvents(false);
	}

	// Treat the pawn as inside the moment it overlaps the box (touch == in the pool). This is both the
	// robust membership path (no dependence on brush geometry) and the correct "start sinking as soon
	// as you step into the chocolate" behavior.
	bPhysicsOnContact = true;

	// Pain defaults (converter overrides DamagePerSec; the chocolate hurts).
	bPainCausing = true;
	DamagePerSec = 2.0f;
	PainInterval = 1.0f;
}

void AUTBoxWaterVolume::ApplyBoxExtent()
{
	if (BoxCollision != NULL)
	{
		BoxCollision->SetBoxExtent(BoxExtent, true);
	}
}

void AUTBoxWaterVolume::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyBoxExtent();
}

void AUTBoxWaterVolume::BeginPlay()
{
	ApplyBoxExtent();
	// AUTPainVolume::BeginPlay starts the periodic pain timer.
	Super::BeginPlay();
}

#if WITH_EDITOR
void AUTBoxWaterVolume::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	ApplyBoxExtent();
}
#endif
