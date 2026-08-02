// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.
#pragma once

#include "UTAudioSettings.h"
#include "UTGameUserSettings.generated.h"

UENUM()
enum EBotSpeechOption
{
	// bots are silent
	BSO_None,
	// bots send status messages as text only
	BSO_StatusTextOnly,
	// bots send voice taunts and status messages
	BSO_All,
};

UCLASS()
class UNREALTOURNAMENT_API UUTGameUserSettings : public UGameUserSettings, public FTickableGameObject
{
	GENERATED_UCLASS_BODY()

public:
	virtual void SetToDefaults();
	virtual void ApplySettings(bool bCheckForCommandLineOverrides) override;
	virtual void UpdateVersion();
	virtual bool IsVersionValid();

	virtual void SetSoundClassVolume(EUTSoundClass::Type Category, float NewValue);
	virtual float GetSoundClassVolume(EUTSoundClass::Type Category);

	virtual FString GetEpicID();
	virtual void SetEpicID(FString NewID);

	virtual FString GetEpicAuth();
	virtual void SetEpicAuth(FString NewAuth);

	virtual float GetServerBrowserColumnWidth(int32 ColumnIndex);
	virtual void SetServerBrowserColumnWidth(int32 ColumnIndex, float NewWidth);

	virtual float GetServerBrowserRulesColumnWidth(int32 ColumnIndex);
	virtual void SetServerBrowserRulesColumnWidth(int32 ColumnIndex, float NewWidth);

	virtual float GetServerBrowserPlayersColumnWidth(int32 ColumnIndex);
	virtual void SetServerBrowserPlayersColumnWidth(int32 ColumnIndex, float NewWidth);

	virtual float GetServerBrowserSplitterPositions(int32 SplitterIndex);
	virtual void SetServerBrowserSplitterPositions(int32 SplitterIndex, float NewWidth);

	virtual int32 GetAAMode();
	virtual void SetAAMode(int32 NewAAMode);
	static int32 ConvertAAScalabilityQualityToAAMode(int32 AAScalabilityQuality);

	virtual int32 GetScreenPercentage();
	virtual void SetScreenPercentage(int32 NewScreenPercentage);

	virtual EBotSpeechOption GetBotSpeech() const;
	virtual void SetBotSpeech(EBotSpeechOption NewSetting);

	/** Persistent player-facing FPS/ping readout (the NetInfo HUD widget). Toggled from System Settings. */
	virtual bool GetShowPerformanceStats() const;
	virtual void SetShowPerformanceStats(bool bEnabled);

	virtual bool IsHRTFEnabled();
	virtual void SetHRTFEnabled(bool NewHRTFEnabled);

	virtual bool IsVoiceChatEnabled();
	virtual void SetVoiceChatEnabled(bool NewChatEnabled);
	virtual float GetVoiceChatPlaybackVolume();
	virtual void SetVoiceChatPlaybackVolume(float InVolume);
	virtual FString GetVoiceChatInputDevice();
	virtual void SetVoiceChatInputDevice(const FString& CustomInputDevice);

	virtual bool IsKeyboardLightingEnabled();
	virtual void SetKeyboardLightingEnabled(bool NewKeyboardLightingEnabled);

	/** Opt-in: when true, the next launch after an unclean shutdown uploads the previous session's log anonymously. */
	virtual bool GetAutoReportCrashes() const;
	virtual void SetAutoReportCrashes(bool bNewAutoReportCrashes);

	/** Whether the one-time "auto-send crash logs?" consent prompt has been shown. */
	virtual bool GetCrashReportConsentAsked() const;
	virtual void SetCrashReportConsentAsked(bool bNewConsentAsked);

#if !UE_SERVER
	DECLARE_EVENT_OneParam(UUTGameUserSettings, FSettingsAutodetected, const Scalability::FQualityLevels& /*DetectedQuality*/);
	virtual FSettingsAutodetected& OnSettingsAutodetected() { return SettingsAutodetectedEvent; }

	void BenchmarkDetailSettingsIfNeeded(class UUTLocalPlayer* LocalPlayer);
	void BenchmarkDetailSettings(class UUTLocalPlayer* LocalPlayer, bool bSaveSettingsOnceDetected);
#endif // !UE_SERVER

protected:
	UPROPERTY(config)
	uint32 UTVersion;

	UPROPERTY(config)
	float SoundClassVolumes[EUTSoundClass::MAX];

	UPROPERTY(config)
	FString EpicIDLogin;

	UPROPERTY(config)
	FString EpicIDAuthToken;

	UPROPERTY(config)
	float ServerBrowserColumnWidths[10];

	UPROPERTY(config)
	float ServerBrowserRulesColumnWidths[2];

	UPROPERTY(config)
	float ServerBrowserPlayerColumnWidths[2];

	UPROPERTY(config)
	float ServerBrowserSplitterPositions[4];

	UPROPERTY(config)
	int32 AAMode;

	UPROPERTY(config)
	int32 ScreenPercentage;

	/**
	 * Current state of the initial benchmark
	 *  -1: Not run yet
	 *   0: Started, but not completed
	 *   1: Completed
	 */
	UPROPERTY(config)
	int32 InitialBenchmarkState;

	UPROPERTY(config)
	TEnumAsByte<EBotSpeechOption> BotSpeech;

	/** If true, always show the FPS/ping (NetInfo) HUD widget in matches. */
	UPROPERTY(config)
	bool bShowPerformanceStats;

	UPROPERTY(config)
	bool bHRTFEnabled;
	
	UPROPERTY(config)
	bool bVoiceChatEnabled;

	UPROPERTY(config)
	float VoiceChatPlaybackVolume;
	
	UPROPERTY(config)
	FString VoiceChatInputDevice;

	UPROPERTY(config)
	bool bDisableKeyboardLighting;

	/** Opt-in (default off): automatically upload the previous session's log after a detected crash. */
	UPROPERTY(config)
	bool bAutoReportCrashes;

	/** Tracks whether the one-time crash-report consent prompt has been shown on the main menu. */
	UPROPERTY(config)
	bool bCrashReportConsentAsked;

public:
	UPROPERTY(config)
	bool bShouldSuppressLanWarning;

	bool bRequestBenchmark;
	bool bBenchmarkInProgress;
	bool bBenchmarkSaveSettingsOnceDetected;
	int32 TickCount;

	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override;
	virtual void Tick( float DeltaTime ) override;
	
	void SetFullscreenMode(EWindowMode::Type InFullscreenMode);

private:
#if !UE_SERVER
	void RunSynthBenchmark(bool bSaveSettingsOnceDetected);
	void CorrectScreenPercentageOnHighResLowGPU(Scalability::FQualityLevels& DetectedLevels);

	FSettingsAutodetected SettingsAutodetectedEvent;
	TSharedPtr<class SUTDialogBase> AutoDetectingSettingsDialog;

	TWeakObjectPtr<UUTLocalPlayer> BenchmarkingLocalPlayer;
#endif // !UE_SERVER

};
