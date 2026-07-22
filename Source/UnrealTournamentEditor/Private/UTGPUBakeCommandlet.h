// GPU Lightmass headless bake commandlet for the UT4 UE5.8 port.
// Subclasses ResavePackages so we inherit its map loading/saving flow,
// but replaces the lighting step with a GPULightmass (Vulkan RT) bake.
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/ResavePackagesCommandlet.h"
#include "UTGPUBakeCommandlet.generated.h"

UCLASS()
class UUTGPUBakeCommandlet : public UResavePackagesCommandlet
{
	GENERATED_BODY()

public:
	virtual void PerformAdditionalOperations(class UWorld* World, bool& bSavePackage) override;
};
