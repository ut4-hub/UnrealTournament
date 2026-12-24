// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#include "UTPowerupSelectorUserWidget.h"
#include "UnrealTournament.h"


UUTPowerupSelectorUserWidget::UUTPowerupSelectorUserWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// bCanEverTick removed in 4.27; UUserWidget uses TickFrequency instead
}

void UUTPowerupSelectorUserWidget::SetPlayerPowerup()
{
	UUTLocalPlayer* UTLP = Cast<UUTLocalPlayer>(GetOwningLocalPlayer());
	if (UTLP)
	{
		AUTPlayerController* UTPC = Cast<AUTPlayerController>(UTLP->PlayerController);
		if (UTPC && UTPC->UTPlayerState)
		{
			UTPC->UTPlayerState->ServerSetBoostItem(SelectedPowerupIndex);
		}
	}
}

FString UUTPowerupSelectorUserWidget::GetBuyMenuKeyName()
{
	FText returnValue = FText::GetEmpty();

	UInputSettings* InputSettings = UInputSettings::StaticClass()->GetDefaultObject<UInputSettings>();
	if (InputSettings)
	{
		const TArray<FInputActionKeyMapping>& Actions = InputSettings->GetActionMappings();
		for (int32 inputIndex = 0; inputIndex < Actions.Num(); ++inputIndex)
		{
			const FInputActionKeyMapping& Action = Actions[inputIndex];
			if (Action.ActionName == "ShowBuyMenu")
			{
				returnValue = Action.Key.GetDisplayName();
				break;
			}
		}
	}

	return returnValue.ToString();
}