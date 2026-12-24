// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTReflBakeCommandlet.h"
#include "UnrealTournament.h"

#if UE_EDITOR
#include "EngineUtils.h"
#include "UnrealEd.h"
#include "FileHelpers.h"
#include "UObject/SavePackage.h"
#include "StaticMeshCompiler.h"
#include "Engine/MapBuildDataRegistry.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogUTReflBake, Log, All);

UUTReflBakeCommandlet::UUTReflBakeCommandlet(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
}

int32 UUTReflBakeCommandlet::Main(const FString& Params)
{
#if UE_EDITOR
	// -MAP=Name1+Name2+... (short map names, matched by filename)
	TArray<FString> RequestedMaps;
	{
		FString MapList;
		if (FParse::Value(*Params, TEXT("MAP="), MapList, false))
		{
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
		UE_LOG(LogUTReflBake, Error, TEXT("No maps specified. Use -MAP=Name1+Name2"));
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
	UE_LOG(LogUTReflBake, Display, TEXT("Found %d of %d requested maps"), Maps.Num(), RequestedMaps.Num());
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

		UE_LOG(LogUTReflBake, Display, TEXT("Loading %s..."), *MapName);
		UPackage* Package = LoadPackage(NULL, *MapName, LOAD_None);
		World = (Package != NULL) ? UWorld::FindWorldInPackage(Package) : NULL;
		if (World == NULL)
		{
			UE_LOG(LogUTReflBake, Error, TEXT("Failed to load world from %s"), *MapName);
			NumFailed++;
			continue;
		}

		GWorld = World;
		World->WorldType = EWorldType::Editor;
		World->AddToRoot();
		World->InitWorld(UWorld::InitializationValues().AllowAudioPlayback(false));
		World->GetWorldSettings()->PostEditChange();
		World->UpdateWorldComponents(true, false);

		// make sure static meshes have compiled so captures see final geometry
		FStaticMeshCompilingManager::Get().FinishAllCompilation();

		if (World->Scene == NULL)
		{
			UE_LOG(LogUTReflBake, Error, TEXT("%s: no scene (is -AllowCommandletRendering set?)"), *MapName);
			NumFailed++;
			continue;
		}

		UE_LOG(LogUTReflBake, Display, TEXT("Building reflection captures for %s..."), *MapName);
		GEditor->BuildReflectionCaptures(World);

		// Collect the packages the build dirtied: the map itself plus any map build data packages.
		TArray<UPackage*> PackagesToSave;
		if (Package->IsDirty())
		{
			PackagesToSave.AddUnique(Package);
		}
		for (ULevel* Level : World->GetLevels())
		{
			if (Level != NULL && Level->MapBuildData != NULL)
			{
				UPackage* BuildDataPackage = Level->MapBuildData->GetOutermost();
				if (BuildDataPackage != NULL && BuildDataPackage->IsDirty())
				{
					PackagesToSave.AddUnique(BuildDataPackage);
				}
			}
		}
		UE_LOG(LogUTReflBake, Display, TEXT("%s: %d dirty packages to save"), *MapName, PackagesToSave.Num());
		if (PackagesToSave.Num() == 0)
		{
			UE_LOG(LogUTReflBake, Warning, TEXT("%s: reflection capture build dirtied nothing (no captures in map?)"), *MapName);
		}

		GEngine->PerformGarbageCollectionAndCleanupActors();

		for (UPackage* Pkg : PackagesToSave)
		{
			const bool bIsMapPackage = (Pkg == Package);
			FString Filename;
			if (bIsMapPackage)
			{
				Filename = MapName;
			}
			else if (!FPackageName::TryConvertLongPackageNameToFilename(Pkg->GetName(), Filename, FPackageName::GetAssetPackageExtension()))
			{
				UE_LOG(LogUTReflBake, Error, TEXT("Could not resolve filename for %s"), *Pkg->GetName());
				NumFailed++;
				continue;
			}

			UE_LOG(LogUTReflBake, Display, TEXT("Saving %s..."), *Filename);
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = bIsMapPackage ? RF_NoFlags : RF_Standalone;
			SaveArgs.Error = GWarn;
			if (!GEditor->SavePackage(Pkg, bIsMapPackage ? Cast<UObject>(World) : NULL, *Filename, SaveArgs))
			{
				UE_LOG(LogUTReflBake, Error, TEXT("Failed to save %s"), *Filename);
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

	UE_LOG(LogUTReflBake, Display, TEXT("UTReflBake done, %d failures"), NumFailed);
	return (NumFailed == 0) ? 0 : 1;
#else
	return 0;
#endif
}
