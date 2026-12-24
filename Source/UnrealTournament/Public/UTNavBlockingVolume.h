// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "NavigationSystem.h"
#include "NavigationOctree.h"
#include "AI/Navigation/NavRelevantInterface.h"

#include "AI/Navigation/NavigationElement.h"

#include "UTNavBlockingVolume.generated.h"

UCLASS(CustomConstructor)
class UNREALTOURNAMENT_API AUTNavBlockingVolume : public AVolume, public INavRelevantInterface // can't sublcass ABlockingVolume either...
{
	GENERATED_UCLASS_BODY()

	/** whether this volume should also be blocking for purposes of special move reachability tests (jump, swim, translocator, etc)
	 * if false, only blocking for purposes of navmesh generation
	 */
	UPROPERTY(EditAnywhere)
	bool bBlockSpecialMoveTests;

	AUTNavBlockingVolume(const FObjectInitializer& ObjectInitializer)
	//: Super(ObjectInitializer.SetDefaultSubobjectClass<UUTNavBlockingBrushComponent>("BrushComponent0"))
	: Super(ObjectInitializer)
	{
		GetBrushComponent()->SetCanEverAffectNavigation(true);
		GetBrushComponent()->SetCollisionProfileName(FName(TEXT("InvisibleWall")));
		GetBrushComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision); // should match default for bBlockSpecialMoveTests
		GetBrushComponent()->SetCustomNavigableGeometry(EHasCustomNavigableGeometry::EvenIfNotCollidable);
		// NOTE: this relies on no nav building during gameplay
		GetBrushComponent()->bIsEditorOnly = true;
		bNotForClientOrServer = true;
	}

#if WITH_EDITOR
	virtual void PostEditChangeChainProperty(struct FPropertyChangedChainEvent& PropertyChangedEvent) override
	{
		Super::PostEditChangeChainProperty(PropertyChangedEvent);

		GetBrushComponent()->SetCollisionEnabled(bBlockSpecialMoveTests ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
#endif

	virtual void PostLoad() override
	{
		Super::PostLoad();

		if (GetBrushComponent() != NULL) // may be null in game, various versions have not fully respected bNotForClientOrServer on the actor
		{
			GetBrushComponent()->SetCollisionEnabled(bBlockSpecialMoveTests ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
		}
	}

	virtual void GetNavigationData(struct FNavigationRelevantData& Data) const override
	{
		// force BrushComponent to be exported for navmesh if we have no collision (because bBlockSpecialMoveTests is false)
		if (!bBlockSpecialMoveTests)
		{
			UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			if (NavSys != NULL && NavSys->GetNavOctree() != NULL && NavSys->GetNavOctree()->GeometryExportDelegate.IsBound()
				&& GetBrushComponent() != nullptr)
			{
				GetBrushComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				// 5.8: ComponentExportDelegate became FGeometryExportDelegate(const FNavigationElement&, ...) (NavigationOctree.h:144)
				NavSys->GetNavOctree()->GeometryExportDelegate.Execute(*FNavigationElement::CreateFromNavRelevantInterface(*GetBrushComponent()), Data);
				GetBrushComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
		}
	}

	virtual FBox GetNavigationBounds() const override
	{
		// UE5: the nav system queries this during PostRegisterAllComponents, which
		// runs before PreInitializeComponents destroys this volume in game worlds.
		// The brush component can be absent in a cooked build at that point.
		const UBrushComponent* const BrushComp = GetBrushComponent();
		return BrushComp != nullptr ? BrushComp->Bounds.GetBox() : FBox(ForceInit);
	}

	// it would've been nice to have a component that just does the right thing but unfortunately UBrushComponent can't be subclassed by modules
	virtual void PreInitializeComponents() override
	{
		// should not be in game
		if (GetWorld()->IsGameWorld())
		{
			GetWorld()->DestroyActor(this, true);
		}
		else
		{
			Super::PreInitializeComponents();
		}
	}
};