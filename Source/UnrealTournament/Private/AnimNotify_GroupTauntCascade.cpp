// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#include "AnimNotify_GroupTauntCascade.h"
#include "UnrealTournament.h"

void UAnimNotify_GroupTauntCascade::Notify(class USkeletalMeshComponent* MeshComp, class UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	// Don't call super to avoid call back in to blueprints
	if (MeshComp)
	{
		AUTCharacter* UTChar = Cast<AUTCharacter>(MeshComp->GetOwner());
		if (UTChar)
		{
			UTChar->CascadeGroupTaunt();
		}
	}
}