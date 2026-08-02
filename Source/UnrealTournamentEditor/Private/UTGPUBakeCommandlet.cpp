// GPU Lightmass headless bake commandlet for the UT4 UE5.8 port.

#include "UTGPUBakeCommandlet.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/MapBuildDataRegistry.h"
// UE5-PORT(bake): GPULightmass is not linked on Mac or Windows (see
// UnrealTournamentEditor.Build.cs), so the bake body is compiled out there and the
// commandlet just reports that it is unavailable. Baking is done on the Linux host.
#if !PLATFORM_MAC && !PLATFORM_WINDOWS
#include "GPULightmassSettings.h"
#endif
#include "Misc/CommandLine.h"
#include "Misc/App.h"
#include "Misc/Parse.h"
#include "Containers/Ticker.h"
#include "HAL/ThreadManager.h"
#include "HAL/PlatformTime.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "StaticMeshCompiler.h"
#include "Async/TaskGraphInterfaces.h"
#include "EditorWorldUtils.h"
#include "Commandlets/Commandlet.h"

DEFINE_LOG_CATEGORY_STATIC(LogUTGPUBake, Log, All);

#if PLATFORM_MAC || PLATFORM_WINDOWS

void UUTGPUBakeCommandlet::PerformAdditionalOperations(UWorld* World, bool& bSavePackage)
{
	UE_LOGF(LogUTGPUBake, Error, "UTGPUBake is unavailable on this platform: linking the GPULightmass module into the editor makes every cook die on 'Assertion failed: !AreShaderTypesInitialized()' (its static initialisers register shader types after shader-type init). Bake on the Linux host instead.");
	bSavePackage = false;
}

#else

void UUTGPUBakeCommandlet::PerformAdditionalOperations(UWorld* World, bool& bSavePackage)
{
	UE_LOGF(LogUTGPUBake, Display, "=== UTGPUBake: starting GPU Lightmass bake for %ls ===", *World->GetOutermost()->GetName());

	// Initialize as an editor world (creates world subsystems incl. UGPULightmassSubsystem,
	// sets GWorld, registers components). Mirrors base ResavePackages -buildlighting flow.
	UWorld::InitializationValues IVS;
	IVS.RequiresHitProxies(false);
	IVS.ShouldSimulatePhysics(false);
	IVS.EnableTraceCollision(false);
	IVS.CreateNavigation(false);
	IVS.CreateAISystem(false);
	IVS.AllowAudioPlayback(false);
	IVS.CreatePhysicsScene(true);
	FScopedEditorWorld EditorWorld(World, IVS);

	// Bring in streaming levels (mirrors ResavePackages -buildlighting world prep)
	World->LoadSecondaryLevels(true, NULL);
	for (ULevelStreaming* StreamingLevel : World->GetStreamingLevels())
	{
		StreamingLevel->SetShouldBeVisible(true);
		StreamingLevel->SetShouldBeLoaded(true);
	}
	World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
	GEngine->TickDeferredCommands();

	// Finish outstanding async compilation before we launch the bake
	FStaticMeshCompilingManager::Get().FinishAllCompilation();
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}

	UGPULightmassSubsystem* GPULM = World->GetSubsystem<UGPULightmassSubsystem>();
	if (!GPULM)
	{
		UE_LOGF(LogUTGPUBake, Error, "UTGPUBake: no UGPULightmassSubsystem - is the GPULightmass plugin enabled?");
		bSavePackage = false;
		return;
	}

	UGPULightmassSettings* Settings = GPULM->GetSettings();
	if (!Settings)
	{
		UE_LOGF(LogUTGPUBake, Error, "UTGPUBake: no GPULightmass settings actor in world");
		bSavePackage = false;
		return;
	}

	Settings->Mode = EGPULightmassMode::FullBake;
	Settings->bShowProgressBars = false;
	Settings->DenoisingOptions = EGPULightmassDenoisingOptions::OnCompletion;
	// OIDN is not compiled into the Linux GPULightmass module (WITH_INTELOIDN=0)
	Settings->Denoiser = EGPULightmassDenoiser::SimpleFireflyRemover;

	int32 GISamples = 512;
	FParse::Value(FCommandLine::Get(), TEXT("-GISamples="), GISamples);
	Settings->GISamples = GISamples;

	int32 ShadowSamples = 128;
	FParse::Value(FCommandLine::Get(), TEXT("-ShadowSamples="), ShadowSamples);
	Settings->StationaryLightShadowSamples = ShadowSamples;

	int32 Workload = 32;
	FParse::Value(FCommandLine::Get(), TEXT("-Workload="), Workload);
	Settings->TilePassesInFullSpeedMode = Workload;

	int32 TilePoolSize = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("-TilePoolSize="), TilePoolSize) && TilePoolSize > 0)
	{
		Settings->LightmapTilePoolSize = TilePoolSize;
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("NoIrradianceCache")))
	{
		Settings->bUseIrradianceCaching = false;
	}

	bool bEnded = false;
	FDelegateHandle EndedHandle = GPULM->OnLightBuildEnded().AddLambda([&bEnded]() { bEnded = true; });

	const double StartTime = FPlatformTime::Seconds();
	GPULM->Launch();
	GPULM->SetRealtime(false); // full-speed (non-realtime) baking

	if (!GPULM->IsRunning())
	{
		UE_LOGF(LogUTGPUBake, Error, "UTGPUBake: GPU Lightmass failed to start (ray tracing unavailable on this RHI/GPU?)");
		GPULM->OnLightBuildEnded().Remove(EndedHandle);
		bSavePackage = false;
		return;
	}

	UE_LOGF(LogUTGPUBake, Display, "UTGPUBake: launched. GISamples=%d ShadowSamples=%d Workload=%d IrradianceCache=%d",
		Settings->GISamples, Settings->StationaryLightShadowSamples, Settings->TilePassesInFullSpeedMode, Settings->bUseIrradianceCaching ? 1 : 0);

	int32 LastPct = -1;
	double LastLogTime = StartTime;
	while (GPULM->IsRunning() && !bEnded)
	{
		GEditor->UpdateBuildLighting(); // pumps FStaticLightingSystemInterface::EditorTick()
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->ProcessAsyncResults(true, false);
		}
		// Full fake engine frame: advances GFrameCounter/GFrameNumberRenderThread and calls
		// RHICmdList.EndFrame(), which drains the RHI deferred-deletion queue. Without this,
		// transient RT/SBT buffers accumulate every pass and exhaust VRAM.
		CommandletHelpers::TickEngine(World);

		const double Now = FPlatformTime::Seconds();
		const int32 Pct = GPULM->GetPercentage();
		if (Pct != LastPct || (Now - LastLogTime) > 30.0)
		{
			UE_LOGF(LogUTGPUBake, Display, "UTGPUBake: progress %d%% (elapsed %.1fs)", Pct, Now - StartTime);
			LastPct = Pct;
			LastLogTime = Now;
		}
	}

	const double Elapsed = FPlatformTime::Seconds() - StartTime;
	UE_LOGF(LogUTGPUBake, Display, "=== UTGPUBake: GPU Lightmass bake finished in %.1f seconds (%.2f minutes) ===", Elapsed, Elapsed / 60.0);

	GPULM->OnLightBuildEnded().Remove(EndedHandle);

	// Optional reflection captures, to match the CPU bake invocation
	if (FParse::Param(FCommandLine::Get(), TEXT("buildreflectioncaptures")))
	{
		UE_LOGF(LogUTGPUBake, Display, "UTGPUBake: building reflection captures...");
		GEditor->BuildReflectionCaptures();
		UE_LOGF(LogUTGPUBake, Display, "UTGPUBake: reflection captures done");
	}

	// Save MapBuildData packages (the map .umap itself is saved by the ResavePackages base flow)
	TArray<FString> DummyCheckedOut;
	auto SaveMapBuildData = [this, &DummyCheckedOut](ULevel* Level)
	{
		if (Level && Level->MapBuildData)
		{
			UPackage* BuildDataPackage = Level->MapBuildData->GetOutermost();
			if (BuildDataPackage != Level->GetOutermost() && BuildDataPackage->IsDirty())
			{
				UE_LOGF(LogUTGPUBake, Display, "UTGPUBake: saving BuiltData package %ls", *BuildDataPackage->GetName());
				CheckoutAndSavePackage(BuildDataPackage, DummyCheckedOut, true);
			}
		}
	};
	SaveMapBuildData(World->PersistentLevel);
	for (ULevelStreaming* StreamingLevel : World->GetStreamingLevels())
	{
		if (StreamingLevel->GetLoadedLevel())
		{
			SaveMapBuildData(StreamingLevel->GetLoadedLevel());
		}
	}

	bSavePackage = true;
}

#endif // !PLATFORM_MAC
