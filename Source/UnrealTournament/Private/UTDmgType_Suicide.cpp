// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#include "UTDmgType_Suicide.h"
#include "UnrealTournament.h"

UUTDmgType_Suicide::UUTDmgType_Suicide(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
	ConsoleDeathMessage = NSLOCTEXT("UTDeathMessages", "DeathMessage_Suicide", "{Player2Name} suicided.");
	MaleSuicideMessage = ConsoleDeathMessage;
	FemaleSuicideMessage = ConsoleDeathMessage;
}

