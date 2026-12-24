// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTNavBakeCommandlet.h"
#include "UnrealTournament.h"
#include "UTRecastNavMesh.h"

#if UE_EDITOR
#include "EngineUtils.h"
#include "UnrealEd.h"
#include "FileHelpers.h"
#include "UObject/SavePackage.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "AI/NavigationSystemBase.h"
#include "StaticMeshCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogUTNavBake, Log, All);

UUTNavBakeCommandlet::UUTNavBakeCommandlet(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
}

int32 UUTNavBakeCommandlet::Main(const FString& Params)
{
#if UE_EDITOR
	TArray<FString> Tokens;
	TArray<FString> Switches;
	TMap<FString, FString> SwitchParams;
	ParseCommandLine(*Params, Tokens, Switches, SwitchParams);

	// -MAP=Name1+Name2+... (short map names, matched by filename)
	TArray<FString> RequestedMaps;
	{
		FString MapList;
		if (FParse::Value(*Params, TEXT("MAP="), MapList, false))
		{
			// stop at whitespace (FParse::Value with bShouldStopOnSeparator=false returns the rest of the line)
			int32 SpaceIdx = INDEX_NONE;
			if (MapList.FindChar(TEXT(' '), SpaceIdx))
			{
				MapList.LeftInline(SpaceIdx);
			}
			MapList.ParseIntoArray(RequestedMaps, TEXT("+"), true);
		}
	}
	if (RequestedMaps.Num() == 0)
	{
		UE_LOG(LogUTNavBake, Error, TEXT("No maps specified. Use -MAP=Name1+Name2"));
		return 1;
	}

	TArray<FString> Maps;
	TArray<FString> AllPackageFilenames;
	FEditorFileUtils::FindAllPackageFiles(AllPackageFilenames);
	for (const FString& Filename : AllPackageFilenames)
	{
		if (FPaths::GetExtension(Filename, true) == FPackageName::GetMapPackageExtension())
		{
			const FString BaseName = FPaths::GetBaseFilename(Filename);
			if (RequestedMaps.Contains(BaseName))
			{
				Maps.Add(Filename);
			}
		}
	}
	UE_LOG(LogUTNavBake, Display, TEXT("Found %d of %d requested maps"), Maps.Num(), RequestedMaps.Num());
	if (Maps.Num() == 0)
	{
		return 1;
	}

	int32 NumFailed = 0;
	for (const FString& MapName : Maps)
	{
		UWorld* World = GWorld;
		// clean up any previous world
		if (World != NULL)
		{
			World->CleanupWorld();
			World->RemoveFromRoot();
		}

		UE_LOG(LogUTNavBake, Display, TEXT("Loading %s..."), *MapName);
		UPackage* Package = LoadPackage(NULL, *MapName, LOAD_None);
		World = (Package != NULL) ? UWorld::FindWorldInPackage(Package) : NULL;
		if (World == NULL)
		{
			UE_LOG(LogUTNavBake, Error, TEXT("Failed to load world from %s"), *MapName);
			NumFailed++;
			continue;
		}

		GWorld = World;
		World->WorldType = EWorldType::Editor;
		World->AddToRoot();
		World->InitWorld(UWorld::InitializationValues().AllowAudioPlayback(false));
		World->GetWorldSettings()->PostEditChange();
		World->UpdateWorldComponents(true, false);

		// make sure static meshes have compiled so nav generation sees final collision
		FStaticMeshCompilingManager::Get().FinishAllCompilation();

		// remove stale nav data actors that are not UTRecastNavMesh (left by bakes done with the
		// broken/legacy navigation agent config - they don't match the UT agent and just bloat the map)
		for (TActorIterator<ANavigationData> It(World); It; ++It)
		{
			if (Cast<AUTRecastNavMesh>(*It) == NULL)
			{
				UE_LOG(LogUTNavBake, Display, TEXT("Removing stale nav data %s (%s)"), *It->GetName(), *It->GetClass()->GetPathName());
				World->DestroyActor(*It);
			}
		}

		// initialize the navigation system in editor mode and do a full synchronous build
		FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::EditorMode);
		UE_LOG(LogUTNavBake, Display, TEXT("Building navigation for %s..."), *MapName);
		FNavigationSystem::Build(*World);

		// tile build is done, now build the UT path node network + special links (normally driven by
		// AUTRecastNavMesh::Tick, which never runs in a commandlet)
		AUTRecastNavMesh* UTNavData = NULL;
		for (TActorIterator<AUTRecastNavMesh> It(World); It; ++It)
		{
			UTNavData = *It;
			break;
		}
		if (UTNavData == NULL)
		{
			UE_LOG(LogUTNavBake, Error, TEXT("No UTRecastNavMesh in %s after nav build! Check [/Script/NavigationSystem.NavigationSystemV1] SupportedAgents config."), *MapName);
			NumFailed++;
		}
		else
		{
			UTNavData->BuildNodeNetwork();
			UTNavData->BuildSpecialLinks(MAX_int32);
			UE_LOG(LogUTNavBake, Display, TEXT("%s: built %d UT path nodes"), *MapName, UTNavData->GetAllNodes().Num());
			if (UTNavData->GetAllNodes().Num() == 0)
			{
				UE_LOG(LogUTNavBake, Error, TEXT("%s: node network build produced 0 nodes"), *MapName);
				NumFailed++;
			}

			Package->MarkPackageDirty();
			GEngine->PerformGarbageCollectionAndCleanupActors();

			UE_LOG(LogUTNavBake, Display, TEXT("Saving %s..."), *MapName);
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_NoFlags;
			SaveArgs.Error = GWarn;
			if (!GEditor->SavePackage(Package, World, *MapName, SaveArgs))
			{
				UE_LOG(LogUTNavBake, Error, TEXT("Failed to save %s"), *MapName);
				NumFailed++;
			}
		}

		World->CleanupWorld();
		World->RemoveFromRoot();
		World = GWorld = NULL;
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}

	// UEditorEngine::FinishDestroy() expects GWorld to exist
	if (GWorld)
	{
		GWorld->DestroyWorld(false);
	}
	GWorld = UWorld::CreateWorld(EWorldType::Editor, false);

	UE_LOG(LogUTNavBake, Display, TEXT("UTNavBake done, %d failures"), NumFailed);
	return (NumFailed == 0) ? 0 : 1;
#else
	return 0;
#endif
}
