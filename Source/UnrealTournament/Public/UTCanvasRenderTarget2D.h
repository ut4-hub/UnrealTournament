// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "UTCanvasRenderTarget2D.generated.h"

DECLARE_DELEGATE_ThreeParams(FOnNonUOnjectRenderTargetUpdate, UCanvas*, int32, int32);

UCLASS()
class UNREALTOURNAMENT_API UUTCanvasRenderTarget2D : public UCanvasRenderTarget2D
{
	GENERATED_BODY()
public:
	UUTCanvasRenderTarget2D(const FObjectInitializer& OI)
		: Super(OI)
	{
		OnCanvasRenderTargetUpdate.AddDynamic(this, &UUTCanvasRenderTarget2D::UpdateDispatcher);
	}

	UFUNCTION()
	void UpdateDispatcher(UCanvas* Canvas, int32 Width, int32 Height)
	{
		OnNonUObjectRenderTargetUpdate.ExecuteIfBound(Canvas, Width, Height);
	}

	// UE5-PORT(modular-export): the inherited UTextureRenderTarget2D::CalcTextureMemorySizeEnum
	// is not exported, so this class's vtable cannot resolve it across the .so boundary in
	// modular builds. Stat/streaming display only; approximate at 4 bytes/pixel, single mip.
	virtual uint32 CalcTextureMemorySizeEnum(ETextureMipCount Enum) const override
	{
		return (uint32)(SizeX * SizeY * 4);
	}

	/** allows non-UObject based consumers (e.g. Slate widgets) to use a CanvasRenderTarget */
	FOnNonUOnjectRenderTargetUpdate OnNonUObjectRenderTargetUpdate;
};