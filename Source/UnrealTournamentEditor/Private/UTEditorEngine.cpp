// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#include "UTEditorEngine.h"
#include "UnrealTournamentEditor.h"

void UUTEditorEngine::InitializeObjectReferences()
{
	Super::InitializeObjectReferences();
	// StringAssetReferenceLoaded, UAssetObjectProperty, and UArrayProperty/UStructProperty
	// were removed in 4.25+. The asset reference cooking system handles this automatically now.
}