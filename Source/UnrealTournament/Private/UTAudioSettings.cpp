// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "UTAudioSettings.h"
#include "UnrealTournament.h"
#include "AudioThread.h"

UUTAudioSettings::UUTAudioSettings(const class FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{

}

void UUTAudioSettings::SetSoundClassVolume(EUTSoundClass::Type SoundClassType, float NewVolume)
{
	const UEnum* EUTSoundClassPtr = FindFirstObject<UEnum>(TEXT("EUTSoundClass")); // ANY_PACKAGE removed
	checkSlow(EUTSoundClassPtr != NULL);
	if (EUTSoundClassPtr == NULL)
	{
		// add logging?
		return;
	}
	FString EnumValueDisplayName = EUTSoundClassPtr->GetNameStringByIndex(SoundClassType);
	SetSoundClassVolumeByName(EnumValueDisplayName, NewVolume);
}

/** iterate over all registered sound classes and update all matching sound classes' volumes */
void UUTAudioSettings::SetSoundClassVolumeByName(const FString& SoundClassName, float NewVolume)
{
	// no effect in editor because we're altering a savable object
	// also just unintuitive when editing sounds
	if (!GIsEditor)
	{
		FAudioDeviceHandle AudioDeviceHandle = GEngine->GetMainAudioDevice();
		FAudioDevice* AudioDevice = AudioDeviceHandle.GetAudioDevice();
		if (AudioDevice != NULL)
		{
			// This is a hack until UT-1201 is resolved to switch to using the correct SoundMixClassOverride system
			FAudioThreadSuspendContext AudioThreadSuspend;

			// 5.8: FAudioDevice::GetSoundClassPropertyMap removed; iterate sound class objects
			for (TObjectIterator<USoundClass> It; It; ++It)
			{
				USoundClass* ThisSoundClass = *It;
				if (ThisSoundClass != NULL && (ThisSoundClass->GetName() == SoundClassName))
				{
					// the audiodevice function logspams for some reason
					ThisSoundClass->Properties.Volume = NewVolume;
				}
			}
		}
	}
}
