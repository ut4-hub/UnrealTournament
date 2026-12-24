// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#include "UTOnlineGameSearchBase.h"
#include "UnrealTournament.h"
#include "OnlineSessionSettings.h"

FUTOnlineGameSearchBase::FUTOnlineGameSearchBase(bool bSearchForLANGames)
{
	bIsLanQuery = bSearchForLANGames;
}
