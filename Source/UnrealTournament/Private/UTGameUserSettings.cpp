// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTGameUserSettings.h"
#include "UnrealTournament.h"
#include "UTGameEngine.h"
#include "UTVoiceChatFeature.h"

#if PLATFORM_WINDOWS
#undef ERROR_SUCCESS
#undef ERROR_IO_PENDING
#undef E_NOTIMPL
#undef E_FAIL
#undef S_OK
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "WinUser.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace EUTGameUserSettingsVersion
{
	enum Type
	{
		UT_GAMEUSERSETTINGS_VERSION = 1
	};
}


UUTGameUserSettings::UUTGameUserSettings(const class FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SoundClassVolumes[EUTSoundClass::Master] = 1.0f;
	SoundClassVolumes[EUTSoundClass::Music] = 0.5f;
	SoundClassVolumes[EUTSoundClass::SFX] = 1.0f;
	SoundClassVolumes[EUTSoundClass::Voice] = 1.0f;
	SoundClassVolumes[EUTSoundClass::VOIP] = 1.0f;
	SoundClassVolumes[EUTSoundClass::Music_Stingers] = 1.0f;
	SoundClassVolumes[EUTSoundClass::GameMusic] = 0.f;
	VoiceChatPlaybackVolume = 0.5f;
	bVoiceChatEnabled = true;
	InitialBenchmarkState = -1;
	bBenchmarkInProgress=false;
	BotSpeech = BSO_All;
	// Crash reporting is strictly opt-in; the main menu asks for consent once.
	bAutoReportCrashes = false;
	bCrashReportConsentAsked = false;
}

bool UUTGameUserSettings::IsVersionValid()
{
	return (Super::IsVersionValid() && (UTVersion == EUTGameUserSettingsVersion::UT_GAMEUSERSETTINGS_VERSION));
}

void UUTGameUserSettings::UpdateVersion()
{
	Super::UpdateVersion();
	UTVersion = EUTGameUserSettingsVersion::UT_GAMEUSERSETTINGS_VERSION;
}


void UUTGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	SoundClassVolumes[EUTSoundClass::Master] = 1.0f;
	SoundClassVolumes[EUTSoundClass::Music] = 0.5f;
	SoundClassVolumes[EUTSoundClass::SFX] = 1.0f;
	SoundClassVolumes[EUTSoundClass::Voice] = 1.0f; 
	SoundClassVolumes[EUTSoundClass::VOIP] = 1.0f; 
	SoundClassVolumes[EUTSoundClass::Music_Stingers] = 1.0f;
	SoundClassVolumes[EUTSoundClass::GameMusic] = 0.f;
	FullscreenMode = EWindowMode::Fullscreen;
	VoiceChatPlaybackVolume = 0.5f;
	bVoiceChatEnabled = true;
	ScreenPercentage = 100;
	InitialBenchmarkState = -1;
	bShowPerformanceStats = false;
}

void UUTGameUserSettings::ApplySettings(bool bCheckForCommandLineOverrides)
{
	Super::ApplySettings(bCheckForCommandLineOverrides);

	for (int32 i = 0; i < UE_ARRAY_COUNT(SoundClassVolumes); i++)
	{
		SetSoundClassVolume(EUTSoundClass::Type(i), SoundClassVolumes[i]);
	}

	SetAAMode(AAMode);
	SetScreenPercentage(ScreenPercentage);
	SetHRTFEnabled(bHRTFEnabled);
	SetVoiceChatEnabled(bVoiceChatEnabled);
	SetVoiceChatPlaybackVolume(VoiceChatPlaybackVolume);
	SetBotSpeech(BotSpeech);
}

void UUTGameUserSettings::SetFullscreenMode(EWindowMode::Type InFullscreenMode)
{
	Super::SetFullscreenMode(InFullscreenMode);

#if PLATFORM_WINDOWS
	if (InFullscreenMode == EWindowMode::Fullscreen)
	{
		LockSetForegroundWindow(LSFW_LOCK);
	}
	else
	{
		LockSetForegroundWindow(LSFW_UNLOCK);
	}
#endif
}

void UUTGameUserSettings::SetSoundClassVolume(EUTSoundClass::Type Category, float NewValue)
{
	if (Category < UE_ARRAY_COUNT(SoundClassVolumes))
	{
		SoundClassVolumes[Category] = NewValue;
		UUTAudioSettings* AudioSettings = UUTAudioSettings::StaticClass()->GetDefaultObject<UUTAudioSettings>();
		if (AudioSettings)
		{
			AudioSettings->SetSoundClassVolume(Category, NewValue);
		}
	}
}
float UUTGameUserSettings::GetSoundClassVolume(EUTSoundClass::Type Category)
{
	return (Category < UE_ARRAY_COUNT(SoundClassVolumes)) ? SoundClassVolumes[Category] : 0.0f;
}

FString UUTGameUserSettings::GetEpicID()
{
	return EpicIDLogin;
}
void UUTGameUserSettings::SetEpicID(FString NewID)
{
	EpicIDLogin = NewID;
}

FString UUTGameUserSettings::GetEpicAuth()
{
	return EpicIDAuthToken;
}

void UUTGameUserSettings::SetEpicAuth(FString NewAuth)
{
	EpicIDAuthToken = NewAuth;
}

float UUTGameUserSettings::GetServerBrowserColumnWidth(int32 ColumnIndex)
{
	return (ColumnIndex >= 0 && ColumnIndex < 10) ? ServerBrowserColumnWidths[ColumnIndex] : 0;
}
void UUTGameUserSettings::SetServerBrowserColumnWidth(int32 ColumnIndex, float NewWidth)
{
	if (ColumnIndex >=0 && ColumnIndex < 10)
	{
		ServerBrowserColumnWidths[ColumnIndex] = NewWidth;	
	}
}

float UUTGameUserSettings::GetServerBrowserRulesColumnWidth(int32 ColumnIndex)
{
	return (ColumnIndex >= 0 && ColumnIndex < 2) ? ServerBrowserRulesColumnWidths[ColumnIndex] : 0;
}

void UUTGameUserSettings::SetServerBrowserRulesColumnWidth(int32 ColumnIndex, float NewWidth)
{
	if (ColumnIndex >=0 && ColumnIndex < 2)
	{
		ServerBrowserRulesColumnWidths[ColumnIndex] = NewWidth;	
	}
}

float UUTGameUserSettings::GetServerBrowserPlayersColumnWidth(int32 ColumnIndex)
{
	return (ColumnIndex >= 0 && ColumnIndex < 2) ? ServerBrowserPlayerColumnWidths[ColumnIndex] : 0;
}
void UUTGameUserSettings::SetServerBrowserPlayersColumnWidth(int32 ColumnIndex, float NewWidth)
{
	if (ColumnIndex >=0 && ColumnIndex < 2)
	{
		ServerBrowserPlayerColumnWidths[ColumnIndex] = NewWidth;	
	}
}

float UUTGameUserSettings::GetServerBrowserSplitterPositions(int32 SplitterIndex)
{
	return (SplitterIndex >= 0 && SplitterIndex < 4) ? ServerBrowserSplitterPositions[SplitterIndex] : 0;
}
void UUTGameUserSettings::SetServerBrowserSplitterPositions(int32 SplitterIndex, float NewWidth)
{
	if (SplitterIndex >=0 && SplitterIndex < 4)
	{
		ServerBrowserSplitterPositions[SplitterIndex] = NewWidth;	
	}
}

int32 UUTGameUserSettings::GetAAMode()
{
	return AAMode;
}

void UUTGameUserSettings::SetAAMode(int32 NewAAMode)
{
	AAMode = NewAAMode;

	// UE5-PORT: FindConsoleVariable returns null when the CVar does not exist or its owning
	// module has not registered yet (renderer CVars register later than game settings apply).
	// 4.15 dereferenced these unconditionally, which segfaults editor startup on 5.8.
	if (IConsoleVariable* AAModeCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.PostProcessAAQuality")))
	{
		AAModeCVar->ClearFlags(EConsoleVariableFlags::ECVF_SetBySystemSettingsIni);
		AAModeCVar->Set(AAMode, ECVF_SetByGameSetting);
	}

	// PERF 2026-08-02: r.PostProcessAAQuality no longer exists in UE5.8 (above is a no-op kept
	// for 4.15-era ini compat), which left the in-game AA selector dead and every player locked
	// to the project default (TAA, from r.DefaultFeature.AntiAliasing=2). Drive the UE5 CVar so
	// the selector works again and low-end GPUs can drop to FXAA or no AA:
	// legacy AAMode semantics 0=off, 1/2=FXAA, 3/4=TAA -> r.AntiAliasingMethod 0=None 1=FXAA 2=TAA.
	// (Never selects 4=TSR - too expensive for a 100+ FPS target on low-end hardware.)
	if (IConsoleVariable* AAMethodCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		const int32 NewAAMethod = (NewAAMode <= 0) ? 0 : ((NewAAMode <= 2) ? 1 : 2);
		AAMethodCVar->ClearFlags(EConsoleVariableFlags::ECVF_SetBySystemSettingsIni);
		AAMethodCVar->Set(NewAAMethod, ECVF_SetByGameSetting);
	}

	IConsoleVariable* ContactShadowsCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ContactShadows"));
	IConsoleVariable* SharpenCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Tonemapper.Sharpen"));
	if (SharpenCVar)
	{
		SharpenCVar->ClearFlags(EConsoleVariableFlags::ECVF_SetBySystemSettingsIni);
		SharpenCVar->Set((NewAAMode == 4) ? 1 : 0, ECVF_SetByGameSetting);
	}
	if (ContactShadowsCVar)
	{
		ContactShadowsCVar->ClearFlags(EConsoleVariableFlags::ECVF_SetBySystemSettingsIni);
		ContactShadowsCVar->Set((NewAAMode == 4) ? 1 : 0, ECVF_SetByGameSetting);
	}
}

int32 UUTGameUserSettings::ConvertAAScalabilityQualityToAAMode(int32 AAScalabilityQuality)
{
	const int32 AAScalabilityQualityToModeLookup[] = { 0, 2, 2, 2 };
	int32 AAQuality = FMath::Clamp(AAScalabilityQuality, 0, 3);

	return AAScalabilityQualityToModeLookup[AAQuality];
}

int32 UUTGameUserSettings::GetScreenPercentage()
{
	return ScreenPercentage;
}

void UUTGameUserSettings::SetScreenPercentage(int32 NewScreenPercentage)
{
	ScreenPercentage = NewScreenPercentage;
	if (IConsoleVariable* ScreenPercentageCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		ScreenPercentageCVar->Set(ScreenPercentage, ECVF_SetByGameSetting);
	}
}

bool UUTGameUserSettings::GetShowPerformanceStats() const
{
	return bShowPerformanceStats;
}

void UUTGameUserSettings::SetShowPerformanceStats(bool bEnabled)
{
	bShowPerformanceStats = bEnabled;
}

EBotSpeechOption UUTGameUserSettings::GetBotSpeech() const
{
	return BotSpeech;
}

void UUTGameUserSettings::SetBotSpeech(EBotSpeechOption NewSetting)
{
	BotSpeech = NewSetting;
}

bool UUTGameUserSettings::IsHRTFEnabled()
{
	return bHRTFEnabled;
}

void UUTGameUserSettings::SetHRTFEnabled(bool NewHRTFEnabled)
{
	bHRTFEnabled = NewHRTFEnabled;
#if 0
	FAudioDevice* AudioDevice = GEngine->GetMainAudioDevice();
	if (AudioDevice)
	{
		AudioDevice->SetSpatializationExtensionEnabled(bHRTFEnabled);
		AudioDevice->SetHRTFEnabledForAll(bHRTFEnabled);
	}
#endif
}

bool UUTGameUserSettings::GetAutoReportCrashes() const
{
	return bAutoReportCrashes;
}

void UUTGameUserSettings::SetAutoReportCrashes(bool bNewAutoReportCrashes)
{
	bAutoReportCrashes = bNewAutoReportCrashes;
}

bool UUTGameUserSettings::GetCrashReportConsentAsked() const
{
	return bCrashReportConsentAsked;
}

void UUTGameUserSettings::SetCrashReportConsentAsked(bool bNewConsentAsked)
{
	bCrashReportConsentAsked = bNewConsentAsked;
}

bool UUTGameUserSettings::IsVoiceChatEnabled()
{
	return bVoiceChatEnabled;
}

void UUTGameUserSettings::SetVoiceChatEnabled(bool NewVoiceChatEnabled)
{
	bVoiceChatEnabled = NewVoiceChatEnabled;

	static const FName VoiceChatFeatureName("VoiceChat");
	if (IModularFeatures::Get().IsModularFeatureAvailable(VoiceChatFeatureName))
	{
		UTVoiceChatFeature* VoiceChat = &IModularFeatures::Get().GetModularFeature<UTVoiceChatFeature>(VoiceChatFeatureName);
		if (!bVoiceChatEnabled)
		{
			// If we're already connected, we should disconnect now
			VoiceChat->Disconnect();
		}
		else
		{
			// If we're not connected, we should connect now
			VoiceChat->Connect();
		}
	}
}

float UUTGameUserSettings::GetVoiceChatPlaybackVolume()
{
	return VoiceChatPlaybackVolume;
}

void UUTGameUserSettings::SetVoiceChatPlaybackVolume(float InVolume)
{
	VoiceChatPlaybackVolume = InVolume;

	static const FName VoiceChatFeatureName("VoiceChat");
	if (IModularFeatures::Get().IsModularFeatureAvailable(VoiceChatFeatureName))
	{
		UTVoiceChatFeature* VoiceChat = &IModularFeatures::Get().GetModularFeature<UTVoiceChatFeature>(VoiceChatFeatureName);
		VoiceChat->SetPlaybackVolume(VoiceChatPlaybackVolume);
	}
}

FString UUTGameUserSettings::GetVoiceChatInputDevice()
{
	return VoiceChatInputDevice;
}

void UUTGameUserSettings::SetVoiceChatInputDevice(const FString& CustomInputDevice)
{
	VoiceChatInputDevice = CustomInputDevice;

	static const FName VoiceChatFeatureName("VoiceChat");
	if (IModularFeatures::Get().IsModularFeatureAvailable(VoiceChatFeatureName))
	{
		UTVoiceChatFeature* VoiceChat = &IModularFeatures::Get().GetModularFeature<UTVoiceChatFeature>(VoiceChatFeatureName);
		VoiceChat->SetCustomInputDevice(CustomInputDevice);
	}
}

bool UUTGameUserSettings::IsKeyboardLightingEnabled()
{
	return !bDisableKeyboardLighting;
}

void UUTGameUserSettings::SetKeyboardLightingEnabled(bool NewKeyboardLightingEnabled)
{
	bDisableKeyboardLighting = !NewKeyboardLightingEnabled;
}

#if !UE_SERVER
void UUTGameUserSettings::BenchmarkDetailSettingsIfNeeded(UUTLocalPlayer* LocalPlayer)
{
	// breaks internal perf testing on non-desktop platforms
#if PLATFORM_DESKTOP
	if (ensure(LocalPlayer))
	{
		if (InitialBenchmarkState == -1)
		{
			InitialBenchmarkState = 0;
			BenchmarkDetailSettings(LocalPlayer, true);
		}
		else if (InitialBenchmarkState == 0)
		{
			// Benchmark was previously run but didn't complete. 
			// Perhaps prompt the user?
			SetBenchmarkFallbackValues();
		}
		else
		{
			//  Must be successfully completed
			ensure(InitialBenchmarkState == 1);
		}
	}
#endif
}
#endif // !UE_SERVER

TStatId UUTGameUserSettings::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UUTGameUserSetting, STATGROUP_Tickables);
}

bool UUTGameUserSettings::IsTickable() const
{
	return true;
}

bool UUTGameUserSettings::IsTickableWhenPaused() const
{
	return true;
}


void UUTGameUserSettings::Tick( float DeltaTime )
{
#if !UE_SERVER
	if (bRequestBenchmark)
	{
		TickCount++;
		if (TickCount > 5)
		{
			bRequestBenchmark = false;
			RunSynthBenchmark(bBenchmarkSaveSettingsOnceDetected);
		}
	}
#endif // !UE_SERVER
}

#if !UE_SERVER
void UUTGameUserSettings::BenchmarkDetailSettings(UUTLocalPlayer* LocalPlayer, bool bSaveSettingsOnceDetected)
{
	if (ensure(LocalPlayer))
	{
		AutoDetectingSettingsDialog = LocalPlayer->ShowMessage(
			NSLOCTEXT("UTLocalPlayer", "BenchmarkingTitle", "Finding Settings"),
			NSLOCTEXT("UTLocalPlayer", "BenchmarkingText", "Automatically finding the settings that will give you the best experience.\n\nThis could take some time..."),
			0
			);

		TickCount = 0;
		bBenchmarkSaveSettingsOnceDetected = bSaveSettingsOnceDetected;
		bRequestBenchmark = true;
		BenchmarkingLocalPlayer = LocalPlayer;
		bBenchmarkInProgress = true;
	}
}

void UUTGameUserSettings::RunSynthBenchmark(bool bSaveSettingsOnceDetected)
{
	Scalability::FQualityLevels DetectedLevels = Scalability::BenchmarkQualityLevels();

	if (bSaveSettingsOnceDetected)
	{
		// If monitor refresh rate is under 120, we're going to cap framerate at 60 by default, else 120
		UUTGameEngine* UTEngine = Cast<UUTGameEngine>(GEngine);
		if (UTEngine != NULL)
		{
			UTEngine->FrameRateCap = FMath::Max(UTEngine->FrameRateCap, 120.f);
			UTEngine->SaveConfig();
		}

		CorrectScreenPercentageOnHighResLowGPU(DetectedLevels);

		ScalabilityQuality = DetectedLevels;
		Scalability::SetQualityLevels(ScalabilityQuality);
		Scalability::SaveState(GGameUserSettingsIni);

		// Set specific features in game settings. These values are controlled by scalability initially but can be overwritten in the settings screen.
		int32 NewAAMode = UUTGameUserSettings::ConvertAAScalabilityQualityToAAMode(DetectedLevels.AntiAliasingQuality);
		SetAAMode(NewAAMode);
		SetScreenPercentage(DetectedLevels.ResolutionQuality);

		// Mark initial benchmark state as being complete. Even if this benchmark wasn't triggered by the initial run system, it
		// is still valid to disable any future benchmarking now.
		InitialBenchmarkState = 1;

		SaveSettings();
	}

	SettingsAutodetectedEvent.Broadcast(DetectedLevels);
	bBenchmarkInProgress = false;
	if (AutoDetectingSettingsDialog.IsValid() && BenchmarkingLocalPlayer != nullptr)
	{
		BenchmarkingLocalPlayer->CloseDialog(AutoDetectingSettingsDialog.ToSharedRef());
	}
}

/**
 Looks for cases with High Res machines with low/mid hardware and lowers the ScreenPercentage to accommodate
*/
void UUTGameUserSettings::CorrectScreenPercentageOnHighResLowGPU(Scalability::FQualityLevels& DetectedLevels)
{
	const int MaxResolutionForLowerEndSystems = 1080;
	const int ValueOfHighSetting = 2;
	const int ScreenResY = UUTGameUserSettings::GetScreenResolution().Y;

	const float NumberOfScalabilitySettings = 6;
	const float AverageScalabilitySetting = static_cast<float>(DetectedLevels.AntiAliasingQuality +
															   DetectedLevels.EffectsQuality +
															   DetectedLevels.PostProcessQuality +
															   DetectedLevels.ShadowQuality +
															   DetectedLevels.TextureQuality +
															   DetectedLevels.ViewDistanceQuality)
															   / NumberOfScalabilitySettings;

	//our resolution is >1080p but we don't have a system good enough to run everything on high, we need to turn down screen res!
	if ((ScreenResY > MaxResolutionForLowerEndSystems) && (AverageScalabilitySetting < ValueOfHighSetting))
	{
		const float ResPercentage = static_cast<float>(MaxResolutionForLowerEndSystems) / static_cast<float>(ScreenResY);
		const int32 NewScreenPercentage = static_cast<int32>(ResPercentage * 100);

		//If we already set it to something lower, no point in changing it
		if (NewScreenPercentage < DetectedLevels.ResolutionQuality)
		{
			DetectedLevels.ResolutionQuality = NewScreenPercentage;
		}
	}

}
#endif // !UE_SERVER