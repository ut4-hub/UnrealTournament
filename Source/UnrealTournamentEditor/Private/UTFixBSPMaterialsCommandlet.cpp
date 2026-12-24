// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTFixBSPMaterialsCommandlet.h"
#include "UnrealTournamentEditor.h"

#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/Brush.h"
#include "Engine/Polys.h"
#include "Model.h"
#include "Components/ModelComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectGlobals.h"
#include "FileHelpers.h"
#include "Engine/MapBuildDataRegistry.h"
#include "Components/LightComponent.h"
#include "GameFramework/Actor.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogUTFixBSPMaterials, Log, All);

UUTFixBSPMaterialsCommandlet::UUTFixBSPMaterialsCommandlet(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

int32 UUTFixBSPMaterialsCommandlet::Main(const FString& FullCommandLine)
{
	TArray<FString> Tokens;
	TArray<FString> Switches;
	TMap<FString, FString> Params;
	ParseCommandLine(*FullCommandLine, Tokens, Switches, Params);

	const FString MapName = Params.FindRef(TEXT("Map"));
	const FString MaterialPath = Params.FindRef(TEXT("Material"));
	const FString FromMaterialPath = Params.FindRef(TEXT("From"));
	const FString SurfIndexStr = Params.FindRef(TEXT("SurfIndex"));
	const int32 TargetSurfIndex = SurfIndexStr.IsEmpty() ? INDEX_NONE : FCString::Atoi(*SurfIndexStr);
	const bool bApply = Switches.Contains(TEXT("Apply"));

	// -SplitSurfs=431,432 : pull every node of the listed surfs out of its shared render
	// element into a NEW element using -Material, with a FRESH MapBuildDataId. The new id has
	// no entry in the MapBuildData registry, so those faces stop sampling the (corrupt)
	// per-face lightmap while the remaining nodes keep the original element + baked lighting.
	TArray<int32> SplitSurfs;
	{
		const FString SplitSurfsStr = Params.FindRef(TEXT("SplitSurfs"));
		TArray<FString> SurfStrs;
		SplitSurfsStr.ParseIntoArray(SurfStrs, TEXT(","));
		for (const FString& S : SurfStrs)
		{
			SplitSurfs.Add(FCString::Atoi(*S));
		}
	}

	// -RegisterIrrelevant=GUID1,GUID2 : allocate FMeshMapBuildData entries in the level's
	// MapBuildData registry for the given element MapBuildDataIds, listing EVERY
	// static/stationary light as irrelevant. This makes the renderer treat all light
	// interactions with those elements as cached ("built") so the in-game
	// "LIGHTING NEEDS TO BE REBUILT" banner is not triggered, while still providing no
	// lightmap to sample (element renders with its material only).
	TArray<FGuid> RegisterIrrelevantIds;
	{
		const FString IdsStr = Params.FindRef(TEXT("RegisterIrrelevant"));
		TArray<FString> IdStrs;
		IdsStr.ParseIntoArray(IdStrs, TEXT(","));
		for (const FString& S : IdStrs)
		{
			FGuid Id;
			if (FGuid::Parse(S, Id))
			{
				RegisterIrrelevantIds.Add(Id);
			}
			else
			{
				UE_LOG(LogUTFixBSPMaterials, Error, TEXT("RegisterIrrelevant: cannot parse guid '%s'"), *S);
				return 1;
			}
		}
	}

	if (MapName.IsEmpty() || MaterialPath.IsEmpty())
	{
		UE_LOG(LogUTFixBSPMaterials, Error, TEXT("Usage: -run=UTFixBSPMaterials -Map=/Game/Path/MapName -Material=/Game/Path/Mat.Mat [-Apply]"));
		return 1;
	}

	// RegisterIrrelevant step 1: allocation must happen BEFORE the map package loads, because
	// level rendering init runs UMapBuildDataRegistry::SetupLightmapResourceClusters() and
	// AllocateMeshBuildData() asserts (!bSetupResourceClusters) afterwards. Load the registry's
	// own package directly and allocate placeholder entries now; they are filled in (and saved)
	// after the map load below.
	UMapBuildDataRegistry* PreloadedRegistry = nullptr;
	if (RegisterIrrelevantIds.Num() > 0)
	{
		const FString BuildDataPackageName = MapName + TEXT("_BuiltData");
		UPackage* BuildDataPackage = LoadPackage(nullptr, *BuildDataPackageName, LOAD_None);
		if (!BuildDataPackage)
		{
			UE_LOG(LogUTFixBSPMaterials, Error, TEXT("RegisterIrrelevant: failed to load build data package '%s'"), *BuildDataPackageName);
			return 1;
		}
		for (FThreadSafeObjectIterator It(UMapBuildDataRegistry::StaticClass()); It; ++It)
		{
			if (It->GetOutermost() == BuildDataPackage)
			{
				PreloadedRegistry = Cast<UMapBuildDataRegistry>(*It);
				break;
			}
		}
		if (!PreloadedRegistry)
		{
			UE_LOG(LogUTFixBSPMaterials, Error, TEXT("RegisterIrrelevant: no UMapBuildDataRegistry in '%s'"), *BuildDataPackageName);
			return 1;
		}
		for (const FGuid& Id : RegisterIrrelevantIds)
		{
			if (!PreloadedRegistry->GetMeshBuildDataDuringBuild(Id))
			{
				PreloadedRegistry->AllocateMeshBuildData(Id, true);
				UE_LOG(LogUTFixBSPMaterials, Display, TEXT("RegisterIrrelevant: allocated placeholder MeshBuildData for %s"), *Id.ToString());
			}
			else
			{
				UE_LOG(LogUTFixBSPMaterials, Display, TEXT("RegisterIrrelevant: entry for %s already exists"), *Id.ToString());
			}
		}
	}

	UMaterialInterface* NewMat = LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
	if (!NewMat)
	{
		UE_LOG(LogUTFixBSPMaterials, Error, TEXT("Failed to load replacement material '%s'"), *MaterialPath);
		return 1;
	}

	UPackage* MapPackage = LoadPackage(nullptr, *MapName, LOAD_None);
	if (!MapPackage)
	{
		UE_LOG(LogUTFixBSPMaterials, Error, TEXT("Failed to load map package '%s'"), *MapName);
		return 1;
	}

	UWorld* World = UWorld::FindWorldInPackage(MapPackage);
	if (!World)
	{
		UE_LOG(LogUTFixBSPMaterials, Error, TEXT("No UWorld in package '%s'"), *MapName);
		return 1;
	}

	UMaterialInterface* FromMat = nullptr;
	if (!FromMaterialPath.IsEmpty())
	{
		FromMat = LoadObject<UMaterialInterface>(nullptr, *FromMaterialPath);
		if (!FromMat)
		{
			UE_LOG(LogUTFixBSPMaterials, Error, TEXT("Failed to load -From material '%s'"), *FromMaterialPath);
			return 1;
		}
	}

	UMaterialInterface* DefaultMat = UMaterial::GetDefaultMaterial(MD_Surface);
	auto ShouldReplace = [FromMat, DefaultMat](UMaterialInterface* Current) -> bool
	{
		if (FromMat)
		{
			return Current == FromMat;
		}
		return Current == nullptr || Current == DefaultMat;
	};
	int32 NumSurfsFixed = 0;
	int32 NumPolysFixed = 0;
	int32 NumElementsFixed = 0;

	TArray<ULevel*> LevelsToProcess;
	if (World->PersistentLevel)
	{
		LevelsToProcess.Add(World->PersistentLevel);
	}
	for (ULevel* StreamedLevel : World->GetLevels())
	{
		LevelsToProcess.AddUnique(StreamedLevel);
	}

	for (ULevel* Level : LevelsToProcess)
	{
		if (!Level || !Level->Model)
		{
			continue;
		}

		UModel* Model = Level->Model;
		UE_LOG(LogUTFixBSPMaterials, Display, TEXT("Level %s: %d surfs, %d model components, %d nodes"),
			*Level->GetPathName(), Model->Surfs.Num(), Level->ModelComponents.Num(), Model->Nodes.Num());

		// Read-only diagnostic: -DumpNodes=71,72 resolves node indices to surfs + materials + owning elements
		FString DumpNodesStr;
		if (FParse::Value(*FullCommandLine, TEXT("DumpNodes="), DumpNodesStr, false))
		{
			TArray<FString> NodeStrs;
			DumpNodesStr.ParseIntoArray(NodeStrs, TEXT(","));
			for (const FString& NS : NodeStrs)
			{
				const int32 NodeIdx = FCString::Atoi(*NS);
				if (!Model->Nodes.IsValidIndex(NodeIdx))
				{
					UE_LOG(LogUTFixBSPMaterials, Display, TEXT("DUMPNODE %d: INVALID"), NodeIdx);
					continue;
				}
				const FBspNode& Node = Model->Nodes[NodeIdx];
				const int32 iSurf = Node.iSurf;
				FBspSurf& Surf = Model->Surfs[iSurf];
				UE_LOG(LogUTFixBSPMaterials, Display, TEXT("DUMPNODE %d: iSurf=%d mat=%s brush=%s plane=(%.2f,%.2f,%.2f,%.2f) polyflags=0x%08x"),
					NodeIdx, iSurf,
					Surf.Material ? *Surf.Material->GetPathName() : TEXT("NULL"),
					Surf.Actor ? *Surf.Actor->GetName() : TEXT("none"),
					Node.Plane.X, Node.Plane.Y, Node.Plane.Z, Node.Plane.W, Surf.PolyFlags);
				for (UModelComponent* Comp : Level->ModelComponents)
				{
					if (!Comp) { continue; }
					int32 ElemIdx = 0;
					for (FModelElement& Element : Comp->GetElements())
					{
						if (Element.Nodes.Contains((uint16)NodeIdx))
						{
							UE_LOG(LogUTFixBSPMaterials, Display, TEXT("  in comp=%s element=%d elemMat=%s elemNodes=%d mapBuildId=%s"),
								*Comp->GetName(), ElemIdx,
								Element.Material ? *Element.Material->GetPathName() : TEXT("NULL"),
								Element.Nodes.Num(), *Element.MapBuildDataId.ToString());
						}
						ElemIdx++;
					}
				}
			}
		}
		if (RegisterIrrelevantIds.Num() > 0)
		{
			UMapBuildDataRegistry* Registry = Level->MapBuildData;
			if (!Registry)
			{
				UE_LOG(LogUTFixBSPMaterials, Error, TEXT("RegisterIrrelevant: level %s has no MapBuildData registry"), *Level->GetPathName());
				continue;
			}

			// Every static/stationary light in the world becomes "irrelevant" for these ids.
			TArray<FGuid> StaticLightGuids;
			for (AActor* Actor : Level->Actors)
			{
				if (!Actor)
				{
					continue;
				}
				TInlineComponentArray<ULightComponent*> LightComponents(Actor);
				for (ULightComponent* Light : LightComponents)
				{
					if (Light && Light->HasStaticShadowing())
					{
						StaticLightGuids.AddUnique(Light->LightGuid);
					}
				}
			}
			UE_LOG(LogUTFixBSPMaterials, Display, TEXT("RegisterIrrelevant: %d static/stationary lights in %s"),
				StaticLightGuids.Num(), *Level->GetPathName());

			if (Registry != PreloadedRegistry)
			{
				UE_LOG(LogUTFixBSPMaterials, Warning, TEXT("RegisterIrrelevant: level registry %p differs from preloaded %p"),
					(void*)Registry, (void*)PreloadedRegistry);
			}
			int32 NumRegistered = 0;
			for (const FGuid& Id : RegisterIrrelevantIds)
			{
				FMeshMapBuildData* Data = Registry->GetMeshBuildDataDuringBuild(Id);
				UE_LOG(LogUTFixBSPMaterials, Display, TEXT("RegisterIrrelevant %s: entry=%s"),
					*Id.ToString(), Data ? TEXT("found") : TEXT("MISSING"));
				if (!Data)
				{
					continue;
				}
				if (bApply)
				{
					Data->IrrelevantLights = StaticLightGuids;
					NumRegistered++;
					UE_LOG(LogUTFixBSPMaterials, Display, TEXT("RegisterIrrelevant %s: set %d irrelevant lights"),
						*Id.ToString(), StaticLightGuids.Num());
				}
			}

			if (bApply && NumRegistered > 0)
			{
				UPackage* BuildDataPackage = Registry->GetOutermost();
				BuildDataPackage->MarkPackageDirty();
				const bool bSavedBD = UEditorLoadingAndSavingUtils::SavePackages({ BuildDataPackage }, /*bOnlyDirty*/ false);
				UE_LOG(LogUTFixBSPMaterials, Display, TEXT("RegisterIrrelevant: SaveBuildData '%s' -> %s"),
					*BuildDataPackage->GetName(), bSavedBD ? TEXT("OK") : TEXT("FAILED"));
			}
			continue; // independent mode; skip material-fix loops
		}
		if (SplitSurfs.Num() > 0)
		{
			// Update the surf + owning-brush-poly materials so the editor view and any future
			// BSP rebuild agree with the new render element.
			for (int32 SurfIdx : SplitSurfs)
			{
				if (!Model->Surfs.IsValidIndex(SurfIdx))
				{
					UE_LOG(LogUTFixBSPMaterials, Error, TEXT("SPLIT: surf %d out of range (%d surfs)"), SurfIdx, Model->Surfs.Num());
					continue;
				}
				FBspSurf& Surf = Model->Surfs[SurfIdx];
				UE_LOG(LogUTFixBSPMaterials, Display, TEXT("SPLIT-SURF %d mat=%s -> %s brush=%s"),
					SurfIdx, Surf.Material ? *Surf.Material->GetPathName() : TEXT("NULL"),
					*NewMat->GetPathName(), Surf.Actor ? *Surf.Actor->GetName() : TEXT("none"));
				if (bApply)
				{
					Surf.Material = NewMat;
					NumSurfsFixed++;
					if (Surf.Actor && Surf.Actor->Brush && Surf.Actor->Brush->Polys &&
						Surf.Actor->Brush->Polys->Element.IsValidIndex(Surf.iBrushPoly))
					{
						Surf.Actor->Brush->Polys->Element[Surf.iBrushPoly].Material = NewMat;
						Surf.Actor->Brush->MarkPackageDirty();
						NumPolysFixed++;
					}
				}
			}

			for (UModelComponent* Comp : Level->ModelComponents)
			{
				if (!Comp)
				{
					continue;
				}
				TIndirectArray<FModelElement>& Elements = Comp->GetElements();
				const int32 NumOriginalElements = Elements.Num();
				for (int32 ElemIdx = 0; ElemIdx < NumOriginalElements; ElemIdx++)
				{
					FModelElement& Element = Elements[ElemIdx];
					TArray<uint16> KeepNodes;
					TArray<uint16> MoveNodes;
					for (uint16 NodeIdx : Element.Nodes)
					{
						const bool bIsTarget = Model->Nodes.IsValidIndex(NodeIdx) && SplitSurfs.Contains(Model->Nodes[NodeIdx].iSurf);
						(bIsTarget ? MoveNodes : KeepNodes).Add(NodeIdx);
					}
					if (MoveNodes.Num() == 0)
					{
						continue;
					}
					UE_LOG(LogUTFixBSPMaterials, Display, TEXT("SPLIT comp=%s element=%d: %d target nodes, %d kept (oldMapBuildId=%s)"),
						*Comp->GetName(), ElemIdx, MoveNodes.Num(), KeepNodes.Num(), *Element.MapBuildDataId.ToString());
					if (!bApply)
					{
						continue;
					}
					if (KeepNodes.Num() == 0)
					{
						// Element is entirely target surfs: retarget it in place with a fresh id.
						Element.Material = NewMat;
						Element.MapBuildDataId = FGuid::NewGuid();
						UE_LOG(LogUTFixBSPMaterials, Display, TEXT("SPLIT comp=%s element=%d RETARGETED newMapBuildId=%s"),
							*Comp->GetName(), ElemIdx, *Element.MapBuildDataId.ToString());
					}
					else
					{
						Element.Nodes = KeepNodes;
						FModelElement* NewElement = new FModelElement(Comp, NewMat); // ctor assigns a fresh MapBuildDataId
						NewElement->Nodes = MoveNodes;
						Elements.Add(NewElement);
						UE_LOG(LogUTFixBSPMaterials, Display, TEXT("SPLIT comp=%s NEW element=%d nodes=%d mat=%s newMapBuildId=%s"),
							*Comp->GetName(), Elements.Num() - 1, NewElement->Nodes.Num(),
							*NewMat->GetPathName(), *NewElement->MapBuildDataId.ToString());
					}
					NumElementsFixed++;
					Comp->MarkPackageDirty();
				}
			}
			if (bApply)
			{
				Model->MarkPackageDirty();
			}
			continue; // split mode replaces the null-material fix loops below
		}
		for (int32 SurfIdx = 0; SurfIdx < Model->Surfs.Num(); SurfIdx++)
		{
			FBspSurf& Surf = Model->Surfs[SurfIdx];
			const bool bSurfMatches = (TargetSurfIndex != INDEX_NONE) ? (SurfIdx == TargetSurfIndex) : ShouldReplace(Surf.Material);
			if (bSurfMatches)
			{
				const FVector Normal(Model->Vectors.IsValidIndex(Surf.vNormal) ? (FVector)Model->Vectors[Surf.vNormal] : FVector::ZeroVector);
				UE_LOG(LogUTFixBSPMaterials, Display, TEXT("NULL-MATERIAL SURF %d normal=(%.2f,%.2f,%.2f) brush=%s polyflags=0x%08x"),
					SurfIdx, Normal.X, Normal.Y, Normal.Z,
					Surf.Actor ? *Surf.Actor->GetName() : TEXT("none"), Surf.PolyFlags);

				if (bApply)
				{
					Surf.Material = NewMat;
					NumSurfsFixed++;

					// Also push into the owning brush's source polys so a future BSP rebuild keeps it
					if (Surf.Actor && Surf.Actor->Brush && Surf.Actor->Brush->Polys &&
						Surf.Actor->Brush->Polys->Element.IsValidIndex(Surf.iBrushPoly))
					{
						FPoly& Poly = Surf.Actor->Brush->Polys->Element[Surf.iBrushPoly];
						if (ShouldReplace(Poly.Material))
						{
							Poly.Material = NewMat;
							Surf.Actor->Brush->MarkPackageDirty();
							NumPolysFixed++;
						}
					}
				}
			}
		}

		// Fix the serialized render payload (elements) directly; lightmap MapBuildDataId is per
		// element and unaffected, so baked lighting stays valid.
		for (UModelComponent* Comp : Level->ModelComponents)
		{
			if (!Comp)
			{
				continue;
			}
			for (FModelElement& Element : Comp->GetElements())
			{
				bool bElementMatches;
				if (TargetSurfIndex != INDEX_NONE)
				{
					// Match elements whose nodes all belong to the target surf
					bElementMatches = Element.Nodes.Num() > 0;
					for (uint16 NodeIdx : Element.Nodes)
					{
						if (!Model->Nodes.IsValidIndex(NodeIdx) || Model->Nodes[NodeIdx].iSurf != TargetSurfIndex)
						{
							bElementMatches = false;
							break;
						}
					}
				}
				else
				{
					bElementMatches = ShouldReplace(Element.Material);
				}
				if (bElementMatches)
				{
					UE_LOG(LogUTFixBSPMaterials, Display, TEXT("NULL-MATERIAL ELEMENT comp=%s nodes=%d"),
						*Comp->GetName(), Element.Nodes.Num());
					if (bApply)
					{
						Element.Material = NewMat;
						NumElementsFixed++;
					}
				}
			}
		}

		if (bApply)
		{
			Model->MarkPackageDirty();
		}
	}

	UE_LOG(LogUTFixBSPMaterials, Display, TEXT("Summary: surfs=%d brushpolys=%d elements=%d apply=%d"),
		NumSurfsFixed, NumPolysFixed, NumElementsFixed, bApply ? 1 : 0);

	if (bApply && (NumSurfsFixed > 0 || NumElementsFixed > 0))
	{
		MapPackage->MarkPackageDirty();
		const FString Filename = FPackageName::LongPackageNameToFilename(MapName, FPackageName::GetMapPackageExtension());
		const bool bSaved = UEditorLoadingAndSavingUtils::SavePackages({ MapPackage }, /*bOnlyDirty*/ false);
		UE_LOG(LogUTFixBSPMaterials, Display, TEXT("SaveMap '%s' -> %s"), *Filename, bSaved ? TEXT("OK") : TEXT("FAILED"));
		return bSaved ? 0 : 1;
	}

	return 0;
}
