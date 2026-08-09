// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#include "UTGameEngine.h"
#include "UnrealTournament.h"
#include "HAL/PlatformApplicationMisc.h"
#include "UObject/UObjectThreadContext.h"
#include "UObject/UObjectIterator.h"
#include "Components/ActorComponent.h"
#include "Engine/World.h"
#include "UTAnalytics.h"
#include "Runtime/Core/Public/Features/IModularFeatures.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "UTLevelSummary.h"
#include "Engine/Console.h"
#include "Runtime/Launch/Resources/Version.h"
#include "Net/UnrealNetwork.h"
#include "UTConsole.h"
#include "UTFlagInfo.h"
#include "UTLobbyGameMode.h"
#include "UTMenuGameMode.h"
#include "UTGameInstance.h"
#include "Interfaces/IAnalyticsProvider.h"
#include "UTBotCharacter.h"
#include "UTEpicDefaultRulesets.h"
#include "UserActivityTracking.h"
#include "UTLogUploader.h"

#include "Online/UTPlaylistManager.h"
#if !UE_SERVER
#include "SlateBasics.h"
#include "MoviePlayer.h"
#include "SUWindowsStyle.h"
#endif
#if PLATFORM_WINDOWS
#undef ERROR_SUCCESS
#undef ERROR_IO_PENDING
#undef E_NOTIMPL
#undef E_FAIL
#undef S_OK
#include "Windows/WindowsHWrapper.h"
#endif

// prevent setting MipBias to an intentionally broken value to make textures turn solid color
static void MipBiasClamp()
{
	IConsoleVariable* MipBiasVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.MipBias"));
	if (MipBiasVar != NULL)
	{
		TConsoleVariableData<float>* FloatVar = MipBiasVar->AsVariableFloat();
		if (FloatVar != NULL && FloatVar->GetValueOnGameThread() > 1.0f)
		{
			MipBiasVar->ClearFlags(ECVF_SetByConsole);
			MipBiasVar->Set(1.0f);
		}
	}
}
FAutoConsoleVariableSink MipBiasSink(FConsoleCommandDelegate::CreateStatic(&MipBiasClamp));

UUTGameEngine::UUTGameEngine(const FObjectInitializer& ObjectInitializer)
: Super(ObjectInitializer)
{
	TSoftClassPtr<AUTWeapon> WeaponRef;
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/Enforcer/Enforcer.Enforcer_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/Flak/BP_FlakCannon.BP_FlakCannon_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/ImpactHammer/BP_ImpactHammer.BP_ImpactHammer_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/LinkGun/BP_LinkGun.BP_LinkGun_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/Minigun/BP_Minigun.BP_Minigun_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/RocketLauncher/BP_RocketLauncher.BP_RocketLauncher_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/ShockRifle/ShockRifle.ShockRifle_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/Sniper/BP_Sniper.BP_Sniper_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/LightningRifle/BP_LightningRifle.BP_LightningRifle_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);
	WeaponRef = FSoftObjectPath(TEXT("/Game/RestrictedAssets/Weapons/GrenadeLauncher/BP_GrenadeLauncher.BP_GrenadeLauncher_C"));
	AlwaysLoadedWeaponsStringRefs.Add(WeaponRef);

	static ConstructorHelpers::FObjectFinder<UTexture2D> DefaultLevelScreenshotObj(TEXT("Texture2D'/Game/RestrictedAssets/Textures/_T_NSA_2_D._T_NSA_2_D'"));
	DefaultLevelScreenshot = DefaultLevelScreenshotObj.Object;

	bFirstRun = true;
	bPreviousSessionCrashed = false;
	bAllowClientNetProfile = false;
	ReadEULACaption = NSLOCTEXT("UTGameEngine", "ReadEULACaption", "READ ME FIRST");
	ReadEULAText = NSLOCTEXT("UTGameEngine", "ReadEULAText", "EULA TEXT");

	SmoothedDeltaTime = 0.01f;

	HitchTimeThreshold = 0.05f;
	HitchScaleThreshold = 2.f;
	HitchSmoothingRate = 0.5f;
	NormalSmoothingRate = 0.1f;
	MaximumSmoothedTime = 0.04f;

	ServerMaxPredictionPing = 120.f;
	VideoRecorder = nullptr;

#if !UE_SERVER
	ConstructorHelpers::FObjectFinder<UClass> TutorialMenuFinder(TEXT("/Game/RestrictedAssets/Tutorials/Blueprints/TutMainMenuWidget.TutMainMenuWidget_C"));
	TutorialMenuClass = TutorialMenuFinder.Object;
#endif
}

void UUTGameEngine::Init(IEngineLoop* InEngineLoop)
{
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	FCommandLine::Append(TEXT(" -ddc=noshared"));
#endif

	FString Commandline = FCommandLine::Get();
	if (!Commandline.Contains(TEXT("?game=lobby")))
	{
		for (auto WeaponClassRef : AlwaysLoadedWeaponsStringRefs)
		{
			AlwaysLoadedWeapons.Add(Cast<UClass>(StaticLoadObject(UClass::StaticClass(), NULL, *WeaponClassRef.ToSoftObjectPath().ToString(), NULL, LOAD_NoWarn)));
		}
	}

	// workaround for engine bugs when loading classes that reference UMG on a dedicated server (i.e. mutators)
	FModuleManager::Get().LoadModule("Foliage");
	FModuleManager::Get().LoadModule("BlueprintContext");
	FModuleManager::Get().LoadModule("CinematicCamera");

	if (bFirstRun)
	{
		#if !UE_SERVER
		if (GetMoviePlayer()->IsMovieCurrentlyPlaying())
		{
			// When the movie ends, ask if the user accepts the eula.  
			// Note we cannot prompt while the movie is playing due to threading issues
			GetMoviePlayer()->OnMoviePlaybackFinished().AddUObject(this, &UUTGameEngine::OnLoadingMoviePlaybackFinished);
		}
		else
			#endif
		{
			// If the movie has already ended or was never played, prompt for eula now.
			PromptForEULAAcceptance();
		}
	}

	IndexExpansionContent();

	FUTAnalytics::Initialize();
	if (FUTAnalytics::IsAvailable())
	{
		FUTAnalytics::FireEvent_ApplicationStart();
	}

	Super::Init(InEngineLoop);


	// HACK: UGameUserSettings::ApplyNonResolutionSettings() isn't virtual so we need to force our settings to be applied...
	GetGameUserSettings()->ApplySettings(true);

	// Crash detection via a running.lock sentinel: created here, removed again in PreExit()
	// on a clean shutdown.  Must run after settings are loaded (auto-report is opt-in).
	if (!IsRunningDedicatedServer())
	{
		InitCrashReporting();
	}

	UE_LOG(UT, Log, TEXT("Running %d processors (%d logical cores)"), FPlatformMisc::NumberOfCores(), FPlatformMisc::NumberOfCoresIncludingHyperthreads());
	if (FPlatformMisc::NumberOfCoresIncludingHyperthreads() < ParallelRendererProcessorRequirement)
	{
		UE_LOG(UT, Log, TEXT("Enabling r.RHICmdBypass due to not having %d logical cores"), ParallelRendererProcessorRequirement);
		IConsoleVariable* BypassVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RHICmdBypass"));
		if (BypassVar)
		{
			BypassVar->Set(1);
		}
	}

	FParse::Value(FCommandLine::Get(), TEXT("ClientProcID="), OwningProcessID);

	if (!IsRunningDedicatedServer())
	{
		static const FName VideoRecordingFeatureName("VideoRecording");
		if (IModularFeatures::Get().IsModularFeatureAvailable(VideoRecordingFeatureName))
		{
			VideoRecorder = &IModularFeatures::Get().GetModularFeature<UTVideoRecordingFeature>(VideoRecordingFeatureName);
		}
	}

#if !UE_SERVER
	ChallengeManager = NewObject<UUTChallengeManager>(GetTransientPackage(),UUTChallengeManager::StaticClass());
	ChallengeManager->AddToRoot();
#endif

	IConsoleVariable* TonemapperFilm = IConsoleManager::Get().FindConsoleVariable(TEXT("r.TonemapperFilm"));
	if (TonemapperFilm != NULL)
	{
		TonemapperFilm->Set(0, ECVF_SetByCode);
	}

	// Reconstructed maps can leave world-scoped orphan components (owner-less registered FX from stock
	// BP construction) that trip UWorld::ValidateComponentsRegistration()'s ensure at teardown. Clean
	// them at world-cleanup time -- OnWorldCleanup runs before that validation (both on level transition
	// and at shutdown, while this engine is still alive).
	WorldCleanupOrphanHandle = FWorldDelegates::OnWorldCleanup.AddUObject(this, &UUTGameEngine::CleanupWorldOrphanComponents);
}

void UUTGameEngine::CleanupWorldOrphanComponents(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (World == NULL)
	{
		return;
	}

	// Unregister registered scene components in this world that have no owning actor -- precisely the
	// world-scoped orphans UWorld::ValidateComponentsRegistration() (cooked-only) would ensure on:
	// IsRegistered() && IsRenderStateCreated(), further filtered to GetOwner()==null so only the true
	// owner-less leaks (e.g. a reconstructed BP's world-attached Decal/ParticleSystem) are touched.
	for (TObjectIterator<UActorComponent> It; It; ++It)
	{
		UActorComponent* Component = *It;
		if (Component != NULL
			&& Component->GetWorld() == World
			&& Component->GetOwner() == NULL
			&& Component->IsRegistered()
			&& Component->IsRenderStateCreated())
		{
			Component->UnregisterComponent();
		}
	}
}

void UUTGameEngine::PreExit()
{
	// Clean shutdown: remove the crash-detection sentinel so the next launch doesn't
	// treat this session as crashed.
	if (!IsRunningDedicatedServer())
	{
		IFileManager::Get().Delete(*GetRunningLockFilePath(), false, false, true);
	}

	if (FUTAnalytics::IsAvailable())
	{
		FUTAnalytics::FireEvent_ApplicationStop();
	}

	// Sweep the current worlds for world-scoped orphan components before shutdown tears them down and
	// validates registration (the exit-time case of the OnWorldCleanup handler), then drop the binding.
	for (const FWorldContext& Context : GetWorldContexts())
	{
		if (Context.World() != NULL)
		{
			CleanupWorldOrphanComponents(Context.World(), true, true);
		}
	}
	if (WorldCleanupOrphanHandle.IsValid())
	{
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupOrphanHandle);
		WorldCleanupOrphanHandle.Reset();
	}

	Super::PreExit();
	FUTAnalytics::Shutdown();
}

FString UUTGameEngine::GetRunningLockFilePath()
{
	return FPaths::ProjectSavedDir() / TEXT("running.lock");
}

void UUTGameEngine::InitCrashReporting()
{
	const FString LockFilePath = GetRunningLockFilePath();

	// If the lock file survived from a previous run, that session never reached its
	// clean-shutdown path in PreExit() -- treat it as a crash.
	bPreviousSessionCrashed = IFileManager::Get().FileExists(*LockFilePath);

	// (Re)create the sentinel for this session.
	FArchive* LockWriter = IFileManager::Get().CreateFileWriter(*LockFilePath);
	if (LockWriter != nullptr)
	{
		const FString Contents = FString::Printf(TEXT("%s pid=%u\n"), *FDateTime::UtcNow().ToString(), FPlatformProcess::GetCurrentProcessId());
		FTCHARToUTF8 Utf8(*Contents);
		LockWriter->Serialize((void*)Utf8.Get(), Utf8.Length());
		LockWriter->Close();
		delete LockWriter;
	}
	else
	{
		// Not fatal -- we just can't detect a crash of this session.
		UE_LOG(UT, Warning, TEXT("CrashReport: could not create %s; crash detection disabled for this session"), *LockFilePath);
	}

	// A clean quit removes the sentinel in PreExit(); but a graceful OS termination (e.g. Cmd-Q /
	// SIGTERM on Mac -> GracefulTerminationHandler) can tear the process down before PreExit() runs,
	// leaving a stale lock that the NEXT launch mis-reports as a crash.  Clear the sentinel from the
	// will-terminate delegate too, which fires inside that handler before the process is killed.
	FCoreDelegates::GetApplicationWillTerminateDelegate().AddLambda([LockFilePath]()
	{
		IFileManager::Get().Delete(*LockFilePath, false, false, true);
	});

	if (bPreviousSessionCrashed)
	{
		UE_LOG(UT, Log, TEXT("CrashReport: previous session did not shut down cleanly"));
		AutoReportPreviousSessionCrash();
	}
}

void UUTGameEngine::AutoReportPreviousSessionCrash()
{
	// Strictly opt-in (asked once on the main menu, changeable in System Settings).
	UUTGameUserSettings* Settings = Cast<UUTGameUserSettings>(GetGameUserSettings());
	if (Settings == nullptr || !Settings->GetAutoReportCrashes())
	{
		return;
	}

	// The engine rotated the crashed session's log to <ProjectName>-backup-<timestamp>.log
	// before we got here; that backup -- NOT the fresh live log -- is what we want.
	FString PreviousLogPath;
	if (!FUTLogUploader::FindPreviousSessionLogFile(PreviousLogPath))
	{
		UE_LOG(UT, Warning, TEXT("CrashReport: no previous-session log backup found to upload"));
		return;
	}

	// The crash callstack lives in a SEPARATE file (Saved/Crashes/.../CrashContext.runtime-xml), not
	// in the rotated log -- pull it in so the report actually carries the fault, not just the log tail.
	FString CrashContextText;
	if (FUTLogUploader::FindPreviousSessionCrashContext(CrashContextText))
	{
		UE_LOG(UT, Log, TEXT("CrashReport: attaching crash callstack from previous session's crash context"));
	}

	// Fire-and-forget: the upload is async (never blocks startup), the HTTP manager keeps the
	// request alive, and failures are only logged.  Anonymous: no player field.
	UE_LOG(UT, Log, TEXT("CrashReport: auto-uploading previous session log %s"), *PreviousLogPath);
	FHttpRequestPtr Request = FUTLogUploader::StartUpload(PreviousLogPath, FString(), TEXT("auto: crash"),
		FUTLogUploadCompleteDelegate::CreateLambda([](bool bSucceeded, const FString& ReportId, int32 ResponseCode)
		{
			if (bSucceeded)
			{
				UE_LOG(UT, Log, TEXT("CrashReport: crash log uploaded, report id %s"), *ReportId);
			}
			else
			{
				UE_LOG(UT, Warning, TEXT("CrashReport: crash log upload failed (response code %d)"), ResponseCode);
			}
		}),
		CrashContextText);

	if (!Request.IsValid())
	{
		UE_LOG(UT, Warning, TEXT("CrashReport: failed to start crash log upload"));
	}
}

// @TODO FIXMESTEVE - we want open to be relative like it used to be
bool UUTGameEngine::HandleOpenCommand(const TCHAR* Cmd, FOutputDevice& Ar, UWorld *InWorld)
{
	// the netcode adds implicit "?game=" to network URLs that we don't want when going from online game to local game
	FWorldContext* Context = GetWorldContextFromWorld(InWorld);
	if (Context != NULL && !Context->LastURL.IsLocalInternal())
	{
		Context->LastURL.RemoveOption(TEXT("game="));
	}
	return HandleTravelCommand(Cmd, Ar, InWorld);
}

bool UUTGameEngine::GetMonitorRefreshRate(int32& MonitorRefreshRate)
{
#if PLATFORM_WINDOWS && !UE_SERVER
	DEVMODE DeviceMode;
	FMemory::Memzero(DeviceMode);
	DeviceMode.dmSize = sizeof(DEVMODE);

	if (EnumDisplaySettings(NULL, -1, &DeviceMode) != 0)
	{
		MonitorRefreshRate = DeviceMode.dmDisplayFrequency;
		return true;
	}
#endif

	return false;
}

bool UUTGameEngine::Exec(UWorld* InWorld, const TCHAR* Cmd, FOutputDevice& Out)
{
#if UE_BUILD_SHIPPING
	// make these debug commands illegal in shipping builds
	if (FParse::Command(&Cmd, TEXT("SET")) || FParse::Command(&Cmd, TEXT("SETNOPEC")) || 
		FParse::Command(&Cmd, TEXT("DISPLAYALL")) || FParse::Command(&Cmd, TEXT("DISPLAYALLLOCATION")) ||
		FParse::Command(&Cmd, TEXT("GET")) || FParse::Command(&Cmd, TEXT("GETALL")))
	{
		return true;
	}
#endif
	if (FParse::Command(&Cmd, TEXT("START")))
	{
		FWorldContext &WorldContext = GetWorldContextFromWorldChecked(InWorld);
		FURL TestURL(&WorldContext.LastURL, Cmd, TRAVEL_Absolute);
		// make sure the file exists if we are opening a local file
		if (TestURL.IsLocalInternal() && !MakeSureMapNameIsValid(TestURL.Map))
		{
			Out.Logf(TEXT("ERROR: The map '%s' does not exist."), *TestURL.Map);
			return true;
		}
		else
		{
			SetClientTravel(InWorld, Cmd, TRAVEL_Absolute);
			return true;
		}
	}
	else if (FParse::Command(&Cmd, TEXT("GAMEVER")) || FParse::Command(&Cmd, TEXT("GAMEVERSION")))
	{
		FString VersionString = FString::Printf(TEXT("GameVersion %s Date: %s Time: %s"),
			FApp::GetBuildVersion(), TEXT(__DATE__), TEXT(__TIME__));

		Out.Logf(TEXT("%s"), *VersionString);
		FPlatformApplicationMisc::ClipboardCopy(*VersionString);
		return true;
	}
	else if (FParse::Command(&Cmd, TEXT("MONITORREFRESH")))
	{
		FString OutputString;
#if PLATFORM_WINDOWS && !UE_SERVER

		int32 CurrentRefreshRate = 0;
		if (GetMonitorRefreshRate(CurrentRefreshRate))
		{
			OutputString = FString::Printf(TEXT("Monitor frequency is %dhz"), CurrentRefreshRate);
		}
		else
		{
			OutputString = TEXT("Could not detect monitor refresh frequency");
		}
		Out.Logf(TEXT("%s"), *OutputString);

		int32 NewRefreshRate = FCString::Atoi(Cmd);
		if (NewRefreshRate > 0 && NewRefreshRate != CurrentRefreshRate)
		{
			DEVMODE NewSettings;
			FMemory::Memzero(NewSettings);
			NewSettings.dmSize = sizeof(NewSettings);
			NewSettings.dmDisplayFrequency = NewRefreshRate;
			NewSettings.dmFields = DM_DISPLAYFREQUENCY;
			LONG ChangeDisplayReturn = ChangeDisplaySettings(&NewSettings, CDS_GLOBAL | CDS_UPDATEREGISTRY);
			if (ChangeDisplayReturn == DISP_CHANGE_SUCCESSFUL)
			{
				OutputString = FString::Printf(TEXT("Monitor frequency was changed to %dhz"), NewSettings.dmDisplayFrequency);
			}
			else if (ChangeDisplayReturn == DISP_CHANGE_BADMODE)
			{
				OutputString = FString::Printf(TEXT("Your monitor does not support running at %dhz"), NewSettings.dmDisplayFrequency);
			}
			else
			{
				OutputString = TEXT("Error setting monitor refresh frequency");
			}
			Out.Logf(TEXT("%s"), *OutputString);
		}
#else
		OutputString = TEXT("Could not detect monitor refresh frequency");
		Out.Logf(TEXT("%s"), *OutputString);
#endif

		return true;
	}
	else
	{
		return Super::Exec(InWorld, Cmd, Out);
	}

}

void UUTGameEngine::Tick(float DeltaSeconds, bool bIdleMode)
{
	// HACK: make sure our default URL options are in all travel URLs since FURL code to do this was removed
	for (int32 WorldIdx = 0; WorldIdx < WorldList.Num(); ++WorldIdx)
	{
		FWorldContext& Context = WorldList[WorldIdx];
		if (!Context.TravelURL.IsEmpty())
		{
			UUTLocalPlayer* UTLocalPlayer = Cast<UUTLocalPlayer>(GetLocalPlayerFromControllerId(GWorld,0));
			if (UTLocalPlayer != NULL)
			{
				//Hide the console when traveling to a new map
				UUTConsole* UTConsole = (UTLocalPlayer->ViewportClient != nullptr) ? Cast<UUTConsole>(UTLocalPlayer->ViewportClient->ViewportConsole) : nullptr;
				if (UTConsole != nullptr)
				{
					UTConsole->ClearReopenMenus();
					UTConsole->FakeGotoState(NAME_None);
				}
			}
		}
	}
	
	Super::Tick(DeltaSeconds, bIdleMode);

	if (OwningProcessID != 0 && !FPlatformProcess::IsApplicationRunning(OwningProcessID))
	{
		FPlatformMisc::RequestExit(false);
	}

#if !UE_SERVER
	if (GWorld->GetNetMode() != NM_DedicatedServer)
	{
		TSharedPtr<SWidget> Widget = FSlateApplication::Get().GetUserFocusedWidget(0);
		TSharedPtr<SViewport> Viewport = FSlateApplication::Get().GetGameViewport();
		if (Widget.IsValid() && Viewport.IsValid() && Widget->GetType() == Viewport->GetType())
		{
			UUTLocalPlayer* UTLocalPlayer = Cast<UUTLocalPlayer>(GetLocalPlayerFromControllerId(GWorld,0));
			if (UTLocalPlayer != NULL)
			{
				UTLocalPlayer->RegainFocus();
			}
		}
	}
#endif
}

EBrowseReturnVal::Type UUTGameEngine::Browse( FWorldContext& WorldContext, FURL URL, FString& Error )
{
	UUTLocalPlayer* UTLocalPlayer = Cast<UUTLocalPlayer>(GetLocalPlayerFromControllerId(WorldContext.World(),0));
	if (UTLocalPlayer != NULL)
	{
		FURL DefaultURL;
		DefaultURL.LoadURLConfig(TEXT("DefaultPlayer"), GGameIni);
		FURL NewURL(&DefaultURL, *URL.ToString(), TRAVEL_Absolute);
		for (int32 i = 0; i < DefaultURL.Op.Num(); i++)
		{
			NewURL.AddOption(*DefaultURL.Op[i]);
		}

		if (NewURL.HasOption(TEXT("Rank")))
		{
			NewURL.RemoveOption(TEXT("Rank"));
		}

		NewURL.AddOption(*FString::Printf(TEXT("Rank=%i"),UTLocalPlayer->GetBaseELORank()));

		UUTProfileSettings* ProfileSettings = UTLocalPlayer->GetProfileSettings();
		if (ProfileSettings && ProfileSettings->bNeedProfileWriteOnLevelChange)
		{
			UTLocalPlayer->SaveProfileSettings();
		}

		UUTProgressionStorage* Storage = UTLocalPlayer->GetProgressionStorage();
		if (Storage && Storage->NeedsToBeUpdate())
		{
			UTLocalPlayer->SaveProgression();
		}

		// clear Team from URL when leaving server (go back to no preference)
		if (URL.IsLocalInternal())
		{
			UTLocalPlayer->SetDefaultURLOption(TEXT("Team"), FString::FromInt(255));
		}

		URL = NewURL;
	}

#if !UE_SERVER && !UE_EDITOR
	if (URL.Valid && URL.HasOption(TEXT("downloadfiles")))
	{
		WorldContext.TravelURL = TEXT("");

		// Need to download files, load default map
		if (WorldContext.PendingNetGame)
		{
			CancelPending(WorldContext);
		}
		// Handle failure URL.
		UE_LOG(LogNet, Log, TEXT("%s"), TEXT("Returning to Entry"));
		if (WorldContext.World() != NULL)
		{
			ResetLoaders(WorldContext.World()->GetOuter());
		}

		const UGameMapsSettings* GameMapsSettings = GetDefault<UGameMapsSettings>();
		bool LoadSuccess = LoadMap(WorldContext, FURL(&URL, *(GameMapsSettings->GetGameDefaultMap() + GameMapsSettings->LocalMapOptions), TRAVEL_Partial), NULL, Error);
		if (LoadSuccess == false)
		{
			UE_LOG(LogNet, Fatal, TEXT("Failed to load default map (%s). Error: (%s)"), *(GameMapsSettings->GetGameDefaultMap() + GameMapsSettings->LocalMapOptions), *Error);
		}

		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

		WorldContext.LastURL = URL;
		// now remove "downloadfiles" options from LastURL so it doesn't get copied on to future URLs
		WorldContext.LastURL.RemoveOption(TEXT("downloadfiles"));
		
		BroadcastTravelFailure(WorldContext.World(), ETravelFailure::PackageMissing, TEXT("DownloadFiles"));

		return (LoadSuccess ? EBrowseReturnVal::Success : EBrowseReturnVal::Failure);
	}
#endif

	return Super::Browse(WorldContext, URL, Error);
}

static TAutoConsoleVariable<int32> CVarUnsteadyFPS(
	TEXT("ut.UnsteadyFPS"), 0,
	TEXT("Causes FPS to bounce around randomly in the 85-120 range."));

static TAutoConsoleVariable<int32> CVarSmoothFrameRate(
	TEXT("ut.SmoothFrameRate"), 1,
	TEXT("Enable frame rate smoothing."));

float UUTGameEngine::GetMaxTickRate(float DeltaTime, bool bAllowFrameRateSmoothing) const
{
	float MaxTickRate = 0;
	UWorld* World = NULL;

	for (int32 WorldIndex = 0; WorldIndex < WorldList.Num(); ++WorldIndex)
	{
		if (WorldList[WorldIndex].WorldType == EWorldType::Game)
		{
			World = WorldList[WorldIndex].World();
			break;
		}
	}

	// Don't smooth here if we're a dedicated server
	if (IsRunningDedicatedServer())
	{
		if (World)
		{
			UNetDriver* NetDriver = World->GetNetDriver();
			// In network games, limit framerate to not saturate bandwidth.
			if (NetDriver && (NetDriver->GetNetMode() == NM_DedicatedServer || (NetDriver->GetNetMode() == NM_ListenServer && NetDriver->bClampListenServerTickRate)))
			{
				// We're a dedicated server, use the LAN or Net tick rate.
				MaxTickRate = FMath::Clamp(NetDriver->NetServerMaxTickRate, 10, 120);

				// Allow hubs to override the tick rate
				AUTLobbyGameMode* LobbyGame = World->GetAuthGameMode<AUTLobbyGameMode>();
				if (LobbyGame)
				{
					MaxTickRate = LobbyGame->LobbyMaxTickRate;
				}
			}
		}
		return MaxTickRate;
	}

	if (VideoRecorder)
	{
		uint32 VideoRecorderTickRate = 0;
		if (VideoRecorder->IsRecording(VideoRecorderTickRate))
		{
			return VideoRecorderTickRate;
		}
	}

	if (CVarUnsteadyFPS.GetValueOnGameThread())
	{
		float RandDelta = 0.f;
		// random variation in frame time because of effects, etc.
		if (FMath::FRand() < 0.5f)
		{
			RandDelta = (1.f+FMath::FRand()) * DeltaTime;
		}
		// occasional large hitches
		if (FMath::FRand() < 0.002f)
		{
			RandDelta += 0.1f;
		}

		DeltaTime += RandDelta;
		MaxTickRate = 1.f / DeltaTime;
		//UE_LOG(UT, Warning, TEXT("FORCING UNSTEADY FRAME RATE desired delta %f adding %f maxtickrate %f"),  DeltaTime, RandDelta, MaxTickRate);
	}

	if (bSmoothFrameRate && bAllowFrameRateSmoothing && CVarSmoothFrameRate.GetValueOnGameThread())
	{
		MaxTickRate = 1.f / SmoothedDeltaTime;
	}

	// clamp frame rate based on negotiated net speed
	if (World)
	{
		UNetDriver* NetDriver = World->GetNetDriver();
		if (NetDriver && NetDriver->GetNetMode() == NM_Client)
		{
			UPlayer * LocalPlayer = World->GetFirstLocalPlayerFromController();
			if (LocalPlayer)
			{
				float NetRateClamp = float(LocalPlayer->CurrentNetSpeed) / 100.f;
				MaxTickRate = MaxTickRate > 0 ? FMath::Min(MaxTickRate, NetRateClamp) : NetRateClamp;
			}
		}
	}

	AUTMenuGameMode* MenuGame = Cast<AUTMenuGameMode>(World->GetAuthGameMode());
	if (MenuGame)
	{
		const float MaxMenuTickRate = 160.0f;
		if (MaxTickRate > 0)
		{
			MaxTickRate = FMath::Min(MaxMenuTickRate, MaxTickRate);
		}
		else
		{
			MaxTickRate = MaxMenuTickRate;
		}
	}

	// Hard cap at frame rate cap
	if (FrameRateCap > 0)
	{
		if (MaxTickRate > 0)
		{
			MaxTickRate = FMath::Min(FMath::Max(30.f, FrameRateCap), MaxTickRate);
		}
		else
		{
			MaxTickRate = FMath::Max(30.f, FrameRateCap);
		}
	}
	
	return MaxTickRate;
}

void UUTGameEngine::UpdateRunningAverageDeltaTime(float DeltaTime, bool bAllowFrameRateSmoothing)
{
	if (DeltaTime > SmoothedDeltaTime)
	{
		// can't slow down drop
		SmoothedDeltaTime = DeltaTime;
		// return 0.f; // @TODO FIXMESTEVE - not doing this so unsteady FPS is valid
	}
	else if (SmoothedDeltaTime > FMath::Max(HitchTimeThreshold, HitchScaleThreshold * DeltaTime))
	{
		// fast return from hitch - smoothing them makes game crappy a long time
		HitchSmoothingRate = FMath::Clamp(HitchSmoothingRate, 0.f, 1.f);
		SmoothedDeltaTime = (1.f - HitchSmoothingRate)*SmoothedDeltaTime + HitchSmoothingRate*DeltaTime;
	}
	else
	{
		// simply smooth the trajectory back up to limit mouse input variations because of difference in sampling frame time and this frame time
		NormalSmoothingRate = FMath::Clamp(NormalSmoothingRate, 0.f, 1.f);

		SmoothedDeltaTime = (1.f - NormalSmoothingRate)*SmoothedDeltaTime + NormalSmoothingRate*DeltaTime;
	}

	// Make sure that we don't try to smooth below a certain minimum
	SmoothedDeltaTime = FMath::Clamp(SmoothedDeltaTime, 0.001f, MaximumSmoothedTime);

	//UE_LOG(UT, Warning, TEXT("SMOOTHED TO %f"), SmoothedDeltaTime);
}

bool UUTGameEngine::CheckVersionOfPakFile(const FString& PakFilename) const
{
	bool bValidPak = false;

	if (!PakFilename.StartsWith(TEXT("UnrealTournament-"), ESearchCase::IgnoreCase))
	{
		int32 DashPosition = PakFilename.Find(TEXT("-"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		if (DashPosition != -1)
		{
			FString DashlessPakFilename = PakFilename.Left(DashPosition);

			FString VersionFilename = DashlessPakFilename + TEXT("-version.txt");
			FString VersionString;
			if (FFileHelper::LoadFileToString(VersionString, *(FPaths::ProjectDir() / VersionFilename)))
			{
				// The version file is just the number plus a line ending. The old LeftChop(2) assumed a
				// Windows "\r\n" and silently ate the last DIGIT of files written with a single "\n"
				// (e.g. "55116800\n" -> "5511680"), so every downloaded map mismatched and was rejected.
				// Trim whitespace/newlines instead so either line ending compares correctly.
				VersionString = VersionString.TrimStartAndEnd();
				FNetworkVersion::InvalidateNetworkChecksum();
				FString CompiledVersionString = FString::FromInt(FNetworkVersion::GetLocalNetworkVersion());

				if (VersionString == CompiledVersionString)
				{
					bValidPak = true;
				}
				else
				{
					UE_LOG(UT, Warning, TEXT("%s is version %s, but needs to be version %s"), *DashlessPakFilename, *VersionString, *CompiledVersionString);
				}
			}
			else
			{
				// UT4 port: redirect-downloaded map paks (the "Download All Maps" button, and hub-join
				// downloads) don't ship a companion <Map>-version.txt. Rejecting them made every downloaded
				// map fail to load ("Could Not Load Custom Content") and disappear from the map list. Accept
				// paks that carry no version file -- UE's own package-version guards still apply at asset load.
				UE_LOG(UT, Warning, TEXT("%s had no version file; accepting downloaded pak"), *DashlessPakFilename);
				bValidPak = true;
			}
		}
	}
	else
	{
		// Assume the stock pak is good
		bValidPak = true;
	}

	return bValidPak;
}

bool UUTGameEngine::AddAssetRegistry(const FString& PakFilename)
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");

	int32 DashPosition = PakFilename.Find(TEXT("-"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
	if (DashPosition != -1)
	{
		FString DashlessPakFilename = PakFilename.Left(DashPosition);
		FString AssetRegistryName = DashlessPakFilename + TEXT("-AssetRegistry.bin");
		FArrayReader SerializedAssetData;
		if (FFileHelper::LoadFileToArray(SerializedAssetData, *(FPaths::ProjectDir() / AssetRegistryName)))
		{
			// serialize the data with the memory reader (will convert FStrings to FNames, etc)
			AssetRegistryModule.Get().Serialize(SerializedAssetData);
			UE_LOG(UT, Log, TEXT("%s merged into the asset registry"), *AssetRegistryName);
			return true;
		}
		else
		{
			// itpick (ut4-install #32): downloaded map paks ship no sidecar; caller registers the
			// mounted content via ScanMountedMapPaths() instead, so this is expected -- not an error.
			UE_LOG(UT, Log, TEXT("%s could not be found; mounted content will be registered by scanning"), *AssetRegistryName);
		}
	}
	return false;
}

void UUTGameEngine::ScanMountedMapPaths()
{
	// itpick (ut4-install #32): downloaded map paks (installer -> Content/Paks, "Download All Maps" /
	// hub redirects -> Saved/Paks/DownloadedPaks) contain only the cooked map packages -- no
	// <Map>-AssetRegistry.bin sidecar, loose or in-pak. Mounting alone never adds their assets to the
	// AssetRegistry, so the maps stayed invisible in every map list. Register them by synchronously
	// scanning the map roots; the scan reads the cooked package headers of mounted content.
	// NOT a force-rescan: stock maps are already registered from the cooked AssetRegistry.bin WITH
	// their rich UTLevelSummary tags (screenshot/title/WIP); a forced rescan would overwrite those
	// with bare on-disk entries and re-read every map. A non-forced scan only reads packages not yet
	// known to the registry -- i.e. just the newly mounted paks -- so repeat calls are cheap.
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();
	TArray<FString> MapScanPaths;
	MapScanPaths.Add(TEXT("/Game/RestrictedAssets/Maps/"));
	MapScanPaths.Add(TEXT("/Game/Maps/"));
	// itpick: reconstructed community maps (converter output) mount under /Game/RecoveredMaps/ -- scan it
	// too so they appear in the map lists (e.g. Custom Game > Blitz), same as downloaded map paks.
	MapScanPaths.Add(TEXT("/Game/RecoveredMaps/"));
	AssetRegistry.ScanPathsSynchronous(MapScanPaths, /*bForceRescan=*/false);

	// itpick (ut4-install #35): the scan above registers the downloaded maps, but it can NEVER
	// recover their UTLevelSummary tags: scanning a COOKED package always yields an entry with an
	// empty tag map (FPackageReader::ReadAssetRegistryDataFromCookedPackage() -- the tags only
	// exist in the cooked AssetRegistry.bin, which downloaded paks don't ship). Stock maps got
	// their Title/Author/Description/ScreenshotReference/OptimalPlayerCount tags from the shipped
	// AssetRegistry.bin, so only the downloaded maps showed with no title/preview in the map lists.
	// Backfill: any map entry with no Title tag is a bare downloaded-map entry; load just its
	// LevelSummary export (linker-level -- does not load the map) and generate the same tags the
	// cooker would have (UObject::GetAssetRegistryTags() on the summary reads its
	// AssetRegistrySearchable properties, exactly what the editor save hook does), then
	// AppendState() updates the existing bare entries in place. Stock maps all carry a Title tag
	// and are skipped, so their cooked registry entries are never touched.
	static const FName NAME_LevelSummaryTitleTag(TEXT("Title"));
	FARFilter MapFilter;
	MapFilter.ClassPaths.Add(UWorld::StaticClass()->GetClassPathName());
	MapFilter.PackagePaths.Add(FName(TEXT("/Game/RestrictedAssets/Maps")));
	MapFilter.PackagePaths.Add(FName(TEXT("/Game/Maps")));
	MapFilter.PackagePaths.Add(FName(TEXT("/Game/RecoveredMaps")));
	MapFilter.bRecursivePaths = true;
	MapFilter.bIncludeOnlyOnDiskAssets = true;
	TArray<FAssetData> MapAssets;
	AssetRegistry.GetAssets(MapFilter, MapAssets);

	FAssetRegistryState EnrichedState;
	int32 NumEnriched = 0;
	for (const FAssetData& Asset : MapAssets)
	{
		if (!Asset.TagsAndValues.FindTag(NAME_LevelSummaryTitleTag).IsSet())
		{
			UUTLevelSummary* Summary = LoadLevelSummaryFromPackage(Asset.PackageName.ToString());
			if (Summary != NULL)
			{
				FAssetData* Enriched = new FAssetData(Asset);
				Summary->GetAssetRegistryTags(*Enriched); // fills Enriched->TagsAndValues from the summary's AssetRegistrySearchable properties
				EnrichedState.AddAssetData(Enriched); // state takes ownership
				NumEnriched++;
			}
		}
	}
	if (NumEnriched > 0)
	{
		AssetRegistry.AppendState(EnrichedState); // EAppendMode::Append: updates the existing bare entries in place
		UE_LOG(UT, Log, TEXT("Backfilled LevelSummary tags for %d downloaded map(s)"), NumEnriched);
	}
}

// UE5-PORT(startup hitch): pak checksums used to be computed by reading each entire pak into RAM
// and MD5ing it on the game thread during engine init -- with the larger 5.8 map paks (inline
// shader maps) this blocked startup for multiple seconds (black screen after the intro movie,
// before the menu). Stream the hash in chunks instead of one giant allocation, and cache the
// result keyed on file size + timestamp so it is only recomputed when a pak actually changes.
static FString GetPakMD5Cached(const FString& PakPath)
{
	IFileManager& FileManager = IFileManager::Get();
	const int64 FileSize = FileManager.FileSize(*PakPath);
	const FDateTime TimeStamp = FileManager.GetTimeStamp(*PakPath);
	const FString CacheKey = FPaths::GetBaseFilename(PakPath);
	const FString ExpectedPrefix = FString::Printf(TEXT("%lld,%lld,"), FileSize, TimeStamp.GetTicks());
	const TCHAR* CacheSection = TEXT("UT.PakChecksumCache");

	FString CachedValue;
	if (GConfig && GConfig->GetString(CacheSection, *CacheKey, CachedValue, GGameUserSettingsIni) &&
		CachedValue.StartsWith(ExpectedPrefix))
	{
		FString CachedMD5 = CachedValue.Mid(ExpectedPrefix.Len());
		if (CachedMD5.Len() == 32)
		{
			return CachedMD5;
		}
	}

	FMD5 Md5Gen;
	{
		TUniquePtr<FArchive> Reader(FileManager.CreateFileReader(*PakPath));
		if (!Reader.IsValid())
		{
			return FString();
		}
		TArray<uint8> Buffer;
		Buffer.SetNumUninitialized(8 * 1024 * 1024);
		int64 Remaining = Reader->TotalSize();
		while (Remaining > 0)
		{
			const int64 Chunk = FMath::Min<int64>(Remaining, Buffer.Num());
			Reader->Serialize(Buffer.GetData(), Chunk);
			Md5Gen.Update(Buffer.GetData(), Chunk);
			Remaining -= Chunk;
		}
	}

	uint8 Digest[16];
	Md5Gen.Final(Digest);
	FString MD5;
	for (int32 i = 0; i < 16; i++)
	{
		MD5 += FString::Printf(TEXT("%02x"), Digest[i]);
	}

	if (GConfig)
	{
		GConfig->SetString(CacheSection, *CacheKey, *(ExpectedPrefix + MD5), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	return MD5;
}

void UUTGameEngine::IndexExpansionContent()
{
	double IndexExpansionContentStartTime = FPlatformTime::Seconds();

	// Plugin manager should handle this instead of us, but we're not using plugin-based dlc just yet
	if (FPlatformProperties::RequiresCookedData())
	{
		// Helper class to find all pak files.
		class FPakFileSearchVisitor : public IPlatformFile::FDirectoryVisitor
		{
			TArray<FString>& FoundFiles;
		public:
			FPakFileSearchVisitor(TArray<FString>& InFoundFiles)
				: FoundFiles(InFoundFiles)
			{}
			virtual bool Visit(const TCHAR* FilenameOrDirectory, bool bIsDirectory)
			{
				if (bIsDirectory == false)
				{
					FString Filename(FilenameOrDirectory);
					if (Filename.MatchesWildcard(TEXT("*.pak")))
					{
						FoundFiles.Add(Filename);
					}
				}
				return true;
			}
		};
		
		// Search for pak files that were downloaded through redirects
		const bool bAltPaks = FParse::Param(FCommandLine::Get(), TEXT("altpaks"));
		// itpick (ut4-install #32): set when any mounted pak has no AssetRegistry sidecar; we then do
		// ONE ScanMountedMapPaths() after all the loops below instead of a rescan per pak (~40 map paks)
		bool bAnyPakWithoutSidecar = false;
		TArray<FString>	FoundPaks;
		FPakFileSearchVisitor PakVisitor(FoundPaks);
		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

		FoundPaks.Empty();

		FString PakFolder = bAltPaks
			? FPaths::Combine(FPlatformProcess::UserDir(), FApp::GetProjectName(), TEXT("Saved"), TEXT("Paks"), TEXT("DownloadedPaks"))
			: FPaths::Combine(*FPaths::ProjectSavedDir(), TEXT("Paks"), TEXT("DownloadedPaks"));

		PlatformFile.IterateDirectoryRecursively(*PakFolder, PakVisitor);
		for (const auto& PakPath : FoundPaks)
		{
			FString PakFilename = FPaths::GetBaseFilename(PakPath);

			//Log user activity so Crash Reporter knows if we crash during PakLoading
			FUserActivityTracking::SetActivity(FUserActivity(FString::Printf(TEXT("LoadingCustomContentPAK:_%s"),*PakFilename)));

			// If dedicated server, mount the pak
			if (bAltPaks && FCoreDelegates::MountPak.IsBound())
			{
				FCoreDelegates::MountPak.Execute(PakPath, 0);
			}

			bool bValidPak = CheckVersionOfPakFile(PakFilename);

			if (bValidPak)
			{
				FString MD5 = GetPakMD5Cached(PakPath);
				if (!MD5.IsEmpty())
				{
					DownloadedContentChecksums.Add(PakFilename, MD5);
					MountedDownloadedContentChecksums.Add(PakFilename, MD5);
				}

				bAnyPakWithoutSidecar |= !AddAssetRegistry(PakFilename);
			}
			else
			{
				// Unmount the pak
				if (FCoreDelegates::OnUnmountPak.IsBound())
				{
					FCoreDelegates::OnUnmountPak.Execute(PakPath);
					UE_LOG(UT, Warning, TEXT("Unmounted %s"), *PakPath);
				}
				PaksThatFailedToLoad.Add(PakFilename);
			}
		}

		// Only add MyContent pak files to LocalContentChecksums
		FoundPaks.Empty();
		PakFolder = bAltPaks
			? FPaths::Combine(FPlatformProcess::UserDir(), FApp::GetProjectName(), TEXT("Saved"), TEXT("Paks"), TEXT("MyContent"))
			: FPaths::Combine(*FPaths::ProjectSavedDir(), TEXT("Paks"), TEXT("MyContent"));
		PlatformFile.IterateDirectoryRecursively(*PakFolder, PakVisitor);
		for (const auto& PakPath : FoundPaks)
		{
			FString PakFilename = FPaths::GetBaseFilename(PakPath);

			// If dedicated server, mount the pak
			if (bAltPaks && FCoreDelegates::MountPak.IsBound())
			{
				FCoreDelegates::MountPak.Execute(PakPath, 0);
			}
			
			bool bValidPak = CheckVersionOfPakFile(PakFilename);

			if (bValidPak)
			{
				FString MD5 = GetPakMD5Cached(PakPath);
				if (!MD5.IsEmpty())
				{
					LocalContentChecksums.Add(PakFilename, MD5);
				}

				bAnyPakWithoutSidecar |= !AddAssetRegistry(PakFilename);
			}
			else
			{
				// Unmount the pak
				if (FCoreDelegates::OnUnmountPak.IsBound())
				{
					FCoreDelegates::OnUnmountPak.Execute(PakPath);
					UE_LOG(UT, Warning, TEXT("Unmounted %s"), *PakPath);
				}
				PaksThatFailedToLoad.Add(PakFilename);
			}
		}

		// Load asset registries from pak files that aren't the default one
		FoundPaks.Empty();
		PlatformFile.IterateDirectoryRecursively(*FPaths::Combine(*FPaths::ProjectContentDir(), TEXT("Paks")), PakVisitor);
		for (const auto& PakPath : FoundPaks)
		{
			bool bValidPak = false;

			FString PakFilename = FPaths::GetBaseFilename(PakPath);
			if (!PakFilename.StartsWith(TEXT("UnrealTournament-"), ESearchCase::IgnoreCase) && !PakFilename.StartsWith(TEXT("Engine-"), ESearchCase::IgnoreCase))
			{
				bValidPak = CheckVersionOfPakFile(PakFilename);
				if (bValidPak)
				{
					// TODO: temporary workaround until we have smarter checksum handling for hub instances is to use the .ini value without checking if it is set
					AUTBaseGameMode* DefGame = GetMutableDefault<AUTBaseGameMode>();
					FPackageRedirectReference Redirect;
					if (DefGame->FindRedirect(PakFilename, Redirect) && !Redirect.PackageChecksum.IsEmpty())
					{
						DownloadedContentChecksums.Add(PakFilename, Redirect.PackageChecksum);
						MountedDownloadedContentChecksums.Add(PakFilename, Redirect.PackageChecksum);
					}
					else
					{
						FString MD5 = GetPakMD5Cached(PakPath);
						if (!MD5.IsEmpty())
						{
							DownloadedContentChecksums.Add(PakFilename, MD5);
							MountedDownloadedContentChecksums.Add(PakFilename, MD5);
						}
					}
					bAnyPakWithoutSidecar |= !AddAssetRegistry(PakFilename);
				}
				else
				{
					PaksThatFailedToLoad.Add(PakFilename);
				}
			}
			else
			{
				// Assume the stock pak is good
				bValidPak = true;
			}

			if (!bValidPak)
			{
				// Unmount the pak
				if (FCoreDelegates::OnUnmountPak.IsBound())
				{
					FCoreDelegates::OnUnmountPak.Execute(PakPath);
					UE_LOG(UT, Warning, TEXT("Unmounted %s"), *PakPath);
				}
			}
		}

		// itpick (ut4-install #32): every mounted pak without an AssetRegistry sidecar (all downloaded
		// map paks) is registered here with a single scan of the map roots, after all paks are mounted
		if (bAnyPakWithoutSidecar)
		{
			ScanMountedMapPaths();
		}
	}

	double IndexExpansionContentDuration = FPlatformTime::Seconds() - IndexExpansionContentStartTime;
	UE_LOG(LogInit, Display, TEXT("IndexExpansionContent took %f seconds"), IndexExpansionContentDuration);
}

void UUTGameEngine::SetupLoadingScreen()
{
#if !UE_SERVER
/*
	if (IsMoviePlayerEnabled())
	{
		FLoadingScreenAttributes LoadingScreen;
		LoadingScreen.bAutoCompleteWhenLoadingCompletes = true;
		// TODO: probably need to do something to handle aspect ratio
		//LoadingScreen.WidgetLoadingScreen = SNew(SImage).Image(&LoadingScreenImage);
		LoadingScreen.WidgetLoadingScreen = SNew(SImage).Image(SUWindowsStyle::Get().GetBrush("LoadingScreen"));
		GetMoviePlayer()->SetupLoadingScreen(LoadingScreen);
		FCoreUObjectDelegates::PreLoadMap.Broadcast(TEXT(""));
	}
*/
#endif
}

static FName UT_DEFAULT_LOADING(TEXT("UT.LoadingScreen"));


bool UUTGameEngine::IsCloudAndLocalContentInSync()
{
	bool bFoundFileInCloud = false;

	for (auto LocalIt = LocalContentChecksums.CreateConstIterator(); LocalIt; ++LocalIt)
	{
		bFoundFileInCloud = false;
		for (auto CloudIt = CloudContentChecksums.CreateConstIterator(); CloudIt; ++CloudIt)
		{
			if (CloudIt.Key() == LocalIt.Key())
			{
				if (CloudIt.Value() == LocalIt.Value())
				{
					bFoundFileInCloud = true;
					UE_LOG(UT, Log, TEXT("%s is properly synced in the cloud"), *LocalIt.Key());
				}
				else
				{
					UE_LOG(UT, Log, TEXT("%s is on the cloud but out of date"), *LocalIt.Key());
				}
			}
		}

		if (!bFoundFileInCloud)
		{
			UE_LOG(UT, Log, TEXT("%s is not synced on the cloud"), *LocalIt.Key());
			return false;
		}
	}

	return true;
}

FString UUTGameEngine::MD5Sum(const TArray<uint8>& Data)
{
	uint8 Digest[16];

	FMD5 Md5Gen;

	Md5Gen.Update((uint8*)Data.GetData(), Data.Num());
	Md5Gen.Final(Digest);

	FString MD5;
	for (int32 i = 0; i < 16; i++)
	{
		MD5 += FString::Printf(TEXT("%02x"), Digest[i]);
	}

	return MD5;
}

void UUTGameEngine::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	// ignore connection loss on game net driver if we have a pending one; this happens during standard blocking server travel
	if (NetDriver == nullptr || NetDriver->NetDriverName != NAME_GameNetDriver || GEngine->GetWorldContextFromWorld(World)->PendingNetGame == NULL ||
		(FailureType != ENetworkFailure::ConnectionLost && FailureType != ENetworkFailure::FailureReceived) )
	{
		Super::HandleNetworkFailure(World, NetDriver, FailureType, ErrorString);
	}
}

bool UUTGameEngine::ShouldShutdownWorldNetDriver()
{
	return false;
}

void UUTGameEngine::OnLoadingMoviePlaybackFinished()
{
	PromptForEULAAcceptance();
}

void UUTGameEngine::PromptForEULAAcceptance()
{
#if PLATFORM_DESKTOP
	if (bFirstRun)
	{
		FString PasswordStr;
		FParse::Value(FCommandLine::Get(), TEXT("AUTH_PASSWORD="), PasswordStr);

		// PasswordStr will be empty if we were not run from the launcher
		if (PasswordStr.IsEmpty())
		{
#if !UE_SERVER
			if (FPlatformMisc::MessageBoxExt(EAppMsgType::YesNo, *ReadEULAText.ToString(), *ReadEULACaption.ToString()) != EAppReturnType::Yes)
			{
				FPlatformMisc::RequestExit(false);
				return;
			}
#else
			UE_LOG(LogExit, Warning, TEXT("Please accept the EULA before running the dedicated server!"));
			FPlatformMisc::RequestExit(false);
#endif
		}

		bFirstRun = false;
		SaveConfig();
		GConfig->Flush(false);
	}
#endif
}

UUTLevelSummary* UUTGameEngine::LoadLevelSummary(const FString& MapName)
{
	FString MapFullName;
	// querying the asset registry and iterating its results is actually faster than SearchForPackageOnDisk() assuming the registry has been initialized already
	TArray<FAssetData> AssetList;
	GetAllAssetData(UWorld::StaticClass(), AssetList, false);
	FName MapFName(*MapName);
	for (const FAssetData& Asset : AssetList)
	{
		if (Asset.AssetName == MapFName)
		{
			MapFullName = Asset.PackageName.ToString();
			break;
		}
	}
	if (MapFullName.Len() > 0 || FPackageName::SearchForPackageOnDisk(MapName + FPackageName::GetMapPackageExtension(), &MapFullName))
	{
		return LoadLevelSummaryFromPackage(MapFullName);
	}
	return NULL;
}

UUTLevelSummary* UUTGameEngine::LoadLevelSummaryFromPackage(const FString& MapPackageName)
{
	UUTLevelSummary* Summary = NULL;
	const FString& MapFullName = MapPackageName;
	{
		static FName NAME_LevelSummary(TEXT("LevelSummary"));

		UPackage* Pkg = CreatePackage(*MapFullName);
		Summary = FindObject<UUTLevelSummary>(Pkg, *NAME_LevelSummary.ToString());
		if (Summary == NULL)
		{
			// LoadObject() actually forces the whole package to be loaded for some reason so we need to take the long way around
			BeginLoad(FUObjectThreadContext::Get().GetSerializeContext());
			FLinkerLoad* Linker = GetPackageLinker(Pkg, FPackagePath::FromPackageNameChecked(MapFullName), LOAD_NoWarn | LOAD_Quiet, nullptr); // FPackagePath signature (Linker.h:662)
			if (Linker != NULL)
			{
				//UUTLevelSummary* Summary = Cast<UUTLevelSummary>(Linker->Create(UUTLevelSummary::StaticClass(), FName(TEXT("LevelSummary")), Pkg, LOAD_NoWarn | LOAD_Quiet, false));
				// ULinkerLoad::Create() not exported... even more hard way :(
				FPackageIndex SummaryClassIndex, SummaryPackageIndex;
				if (Linker->FindImportClassAndPackage(FName(TEXT("UTLevelSummary")), SummaryClassIndex, SummaryPackageIndex) && SummaryPackageIndex.IsImport() && Linker->ImportMap[SummaryPackageIndex.ToImport()].ObjectName == AUTGameMode::StaticClass()->GetOutermost()->GetFName())
				{
					for (int32 Index = 0; Index < Linker->ExportMap.Num(); Index++)
					{
						FObjectExport& Export = Linker->ExportMap[Index];
						if (Export.ObjectName == NAME_LevelSummary && Export.ClassIndex == SummaryClassIndex)
						{
							Export.Object = NewObject<UUTLevelSummary>(Linker->LinkerRoot, UUTLevelSummary::StaticClass(), Export.ObjectName, EObjectFlags(Export.ObjectFlags | RF_NeedLoad | RF_NeedPostLoad | RF_NeedPostLoadSubobjects | RF_WasLoaded));
							Export.Object->SetLinker(Linker, Index);
							//GObjLoaded.Add(Export.Object);
							Linker->Preload(Export.Object);
							Export.Object->ConditionalPostLoad();
							Summary = Cast<UUTLevelSummary>(Export.Object);
							break;
						}
					}
				}
			}
			EndLoad(FUObjectThreadContext::Get().GetSerializeContext());
		}
	}
	return Summary;
}

void UUTGameEngine::InitializeObjectReferences()
{
	Super::InitializeObjectReferences();

	//Load all the flags from the config
	TArray<FString> FlagClassNames;
	GConfig->GetPerObjectConfigSections(GetConfigFilename(UUTFlagInfo::StaticClass()->GetDefaultObject()), TEXT("UTFlagInfo"), FlagClassNames);

	for (FString& Class : FlagClassNames)
	{
		UUTFlagInfo* NewFlag = NewObject<UUTFlagInfo>(this, FName(*Class.Replace(TEXT(" UTFlagInfo"), TEXT(""))));
		if (NewFlag != nullptr)
		{
			FlagList.Add(NewFlag->GetFName(), NewFlag);
		}
	}
}

UUTFlagInfo* UUTGameEngine::GetFlag(FName FlagName)
{
	static const FName DefaultFlag(TEXT("Unreal"));
	if (FlagName == NAME_None)
	{
		FlagName = DefaultFlag;
	}
	UUTFlagInfo** Flag = FlagList.Find(FlagName);

	if (Flag != nullptr)
	{
		return *Flag;
	}
	UE_LOG(UT, Warning, TEXT("UUTGameEngine::GetFlag() Couldn't find flag for '%s'"), *FlagName.ToString());
	return nullptr;
}

bool UUTGameEngine::HandleReconnectCommand( const TCHAR* Cmd, FOutputDevice& Ar, UWorld *InWorld )
{
	UUTLocalPlayer* UTLocalPlayer = Cast<UUTLocalPlayer>(GetLocalPlayerFromControllerId(InWorld,0));
	if (UTLocalPlayer)
	{
		UTLocalPlayer->Reconnect(false);
		return true;
	}
	else
	{
		return Super::HandleReconnectCommand(Cmd, Ar, InWorld );
	}
}

UUTBotCharacter* UUTGameEngine::FindBotAsset(const FString& BotName)
{
	if (BotAssets.Num() == 0)
	{
		GetAllAssetData(UUTBotCharacter::StaticClass(), BotAssets);
	}

	UUTBotCharacter* BotData = NULL;
	for (const FAssetData& Asset : BotAssets)
	{
		if (Asset.AssetName.ToString() == BotName)
		{
			BotData = Cast<UUTBotCharacter>(Asset.GetAsset());
			if (BotData != NULL)
			{
				break;
			}
		}
	}
	return BotData;
}

