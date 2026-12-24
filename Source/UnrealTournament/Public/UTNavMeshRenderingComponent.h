// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "NavMesh/NavMeshRenderingComponent.h"

#include "UTNavMeshRenderingComponent.generated.h"

UCLASS()
class UNREALTOURNAMENT_API UUTNavMeshRenderingComponent : public UNavMeshRenderingComponent
{
	GENERATED_BODY()

protected:
	// UE5: UDebugDrawComponent::CreateSceneProxy() is final (DebugDrawComponent.h:55);
	// the override seam is CreateDebugSceneProxy(), guarded exactly like the engine
	// override (NavMeshRenderingComponent.h:207-211).
#if UE_ENABLE_DEBUG_DRAWING
	virtual FDebugRenderSceneProxy* CreateDebugSceneProxy() override;
#endif
public:
	virtual void GatherTriangleData(struct FNavMeshSceneProxyData* CurrentData) const;
};