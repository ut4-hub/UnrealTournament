// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#include "UTNavMeshRenderingComponent.h"
#include "UnrealTournament.h"

#if UE_ENABLE_DEBUG_DRAWING
FDebugRenderSceneProxy* UUTNavMeshRenderingComponent::CreateDebugSceneProxy()
{
#if WITH_RECAST && WITH_EDITOR
	FNavMeshSceneProxy* NewSceneProxy = nullptr;
	ARecastNavMesh* NavMesh = Cast<ARecastNavMesh>(GetOwner());
	if (IsVisible() && NavMesh != nullptr && !NavMesh->IsPendingKillPending())
	{
		FNavMeshSceneProxyData ProxyData;
		// use our own handling of NavMesh->bDrawFilledPolys
		{
			bool bSavedDrawNavMesh = NavMesh->bDrawFilledPolys;
			NavMesh->bDrawFilledPolys = false;

			// 5.8: FNavMeshSceneProxyData::GetDetailFlags/GatherData(NavMesh, flags, tiles)
			// were replaced by the component-level GatherData (NavMeshRenderingComponent.h:218)
			GatherData(*NavMesh, ProxyData);

			NavMesh->bDrawFilledPolys = bSavedDrawNavMesh;
		}
		if (NavMesh->bDrawFilledPolys)
		{
			GatherTriangleData(&ProxyData);
		}

		NewSceneProxy = new FNavMeshSceneProxy(this, &ProxyData);
		// 5.8 delegate-helper pattern (NavMeshRenderingComponent.cpp:1917)
		NavMeshDebugDrawDelegateManager.SetupFromProxy(NewSceneProxy);
	}
	return NewSceneProxy;
#else
	return nullptr;
#endif
}
#endif // UE_ENABLE_DEBUG_DRAWING

void UUTNavMeshRenderingComponent::GatherTriangleData(FNavMeshSceneProxyData* CurrentData) const
{
#if WITH_EDITOR
	AUTRecastNavMesh* NavData = Cast<AUTRecastNavMesh>(GetOwner());
	NavData->BeginBatchQuery();

	TMap<const UUTPathNode*, FNavMeshTriangleList> TriangleMap;
	NavData->GetNodeTriangleMap(TriangleMap);
	// the vertices all go in one buffer in the scene proxy, so we need to keep track of the total verts added
	int32 CurrentBaseIndex = 0;
	for (TMap<const UUTPathNode*, FNavMeshTriangleList>::TConstIterator It(TriangleMap); It; ++It)
	{
		FColor NodeColor = It.Key()->DebugDrawColor.ToFColor(false);
		const FNavMeshTriangleList& TriangleData = It.Value();

		FNavMeshSceneProxyData::FDebugMeshData DebugMeshData;
		for (const FVector& Vert : TriangleData.Verts)
		{
			FNavMeshRenderingHelpers::AddVertex(DebugMeshData, Vert + CurrentData->NavMeshDrawOffset, NodeColor);
		}
		for (const FNavMeshTriangleList::FTriangle& Tri : TriangleData.Triangles)
		{
			FNavMeshRenderingHelpers::AddTriangleIndices(DebugMeshData, Tri.Indices[0] + CurrentBaseIndex, Tri.Indices[1] + CurrentBaseIndex, Tri.Indices[2] + CurrentBaseIndex);
		}
		DebugMeshData.ClusterColor = NodeColor;
		CurrentData->MeshBuilders.Add(DebugMeshData);
		CurrentBaseIndex += TriangleData.Verts.Num();
	}
	
	NavData->FinishBatchQuery();
#endif
}