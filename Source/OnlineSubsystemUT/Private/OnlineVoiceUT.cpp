// UT4 UE5.9 port: voice interface for the UT online subsystem.
#include "OnlineVoiceUT.h"
#include "OnlineSubsystem.h"
#include "VoiceEngineImpl.h"
#include "Interfaces/VoiceCapture.h"
#include "Interfaces/VoiceCodec.h"
#include "VoiceModule.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/StringOutputDevice.h"
#include "HAL/PlatformTime.h"
#include "GenericPlatform/GenericApplication.h"
#if !UE_SERVER
#include "Framework/Application/SlateApplication.h"
#endif
#include "OnlineSubsystemUTTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogUTVoice, Log, All);

#ifndef UT_VOICE_TEST_CAPTURE
#define UT_VOICE_TEST_CAPTURE 0
#endif

#if UT_VOICE_TEST_CAPTURE
/**
 * TEST ONLY. Feeds a PCM16 mono WAV (at the engine voice sample rate) into the voice engine at
 * real-time speed, looping, instead of a microphone.
 */
class FWavFeedCapture : public IVoiceCapture
{
public:
	explicit FWavFeedCapture(TArray<uint8>&& InPcm) : Pcm(MoveTemp(InPcm)) {}

	virtual bool Init(const FString&, int32 InRate, int32) override { Rate = InRate; State = EVoiceCaptureState::NotCapturing; return true; }
	virtual void Shutdown() override { State = EVoiceCaptureState::UnInitialized; }
	virtual bool Start() override { StartTime = FPlatformTime::Seconds(); Delivered = 0; State = EVoiceCaptureState::Ok; return true; }
	virtual void Stop() override { State = EVoiceCaptureState::NotCapturing; }
	virtual bool ChangeDevice(const FString&, int32, int32) override { return true; }
	virtual bool IsCapturing() override { return State == EVoiceCaptureState::Ok; }
	virtual EVoiceCaptureState::Type GetCaptureState(uint32& OutAvailable) const override
	{
		OutAvailable = 0;
		if (State != EVoiceCaptureState::Ok) { return State; }
		const uint64 Total = (uint64)((FPlatformTime::Seconds() - StartTime) * Rate) * 2;
		OutAvailable = (uint32)(Total > Delivered ? Total - Delivered : 0);
		return OutAvailable ? EVoiceCaptureState::Ok : EVoiceCaptureState::NoData;
	}
	virtual EVoiceCaptureState::Type GetVoiceData(uint8* Out, uint32 OutSize, uint32& OutAvailable) override
	{
		uint32 Avail = 0;
		GetCaptureState(Avail);
		const uint32 N = FMath::Min(Avail, OutSize) & ~1u;
		for (uint32 i = 0; i < N; ++i) { Out[i] = Pcm[(Delivered + i) % Pcm.Num()]; }
		Delivered += N;
		OutAvailable = N;
		return N ? EVoiceCaptureState::Ok : EVoiceCaptureState::NoData;
	}
	virtual int32 GetBufferSize() const override { return 32768; }
	virtual void DumpState() const override {}

private:
	TArray<uint8> Pcm;
	int32 Rate = 16000;
	double StartTime = 0;
	uint64 Delivered = 0;
	EVoiceCaptureState::Type State = EVoiceCaptureState::UnInitialized;
};

static TSharedPtr<IVoiceCapture> MakeTestCapture()
{
	FString Path;
	if (!FParse::Value(FCommandLine::Get(), TEXT("-VoiceTestWav="), Path))
	{
		return nullptr;
	}
	TArray<uint8> File;
	if (!FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 44 || FMemory::Memcmp(File.GetData(), "RIFF", 4) != 0)
	{
		UE_LOG(LogUTVoice, Error, TEXT("VoiceTestWav: cannot read a WAV from '%s'"), *Path);
		return nullptr;
	}
	// Minimal chunk walk: expect fmt (PCM16 mono) then data.
	int32 Pos = 12;
	int32 Rate = 0, Chans = 0, Bits = 0;
	TArray<uint8> Pcm;
	while (Pos + 8 <= File.Num())
	{
		const uint32 Len = *(const uint32*)&File[Pos + 4];
		if (FMemory::Memcmp(&File[Pos], "fmt ", 4) == 0 && Pos + 8 + 16 <= File.Num())
		{
			Chans = *(const uint16*)&File[Pos + 10];
			Rate = *(const uint32*)&File[Pos + 12];
			Bits = *(const uint16*)&File[Pos + 22];
		}
		else if (FMemory::Memcmp(&File[Pos], "data", 4) == 0)
		{
			const int32 N = FMath::Min<int32>(Len, File.Num() - Pos - 8);
			Pcm.Append(&File[Pos + 8], N);
			break;
		}
		Pos += 8 + Len + (Len & 1);
	}
	if (Chans != 1 || Bits != 16 || Rate != DEFAULT_VOICE_SAMPLE_RATE || Pcm.Num() < 2)
	{
		UE_LOG(LogUTVoice, Error, TEXT("VoiceTestWav: need PCM16 mono %d Hz (got ch=%d bits=%d rate=%d)"), DEFAULT_VOICE_SAMPLE_RATE, Chans, Bits, Rate);
		return nullptr;
	}
	UE_LOG(LogUTVoice, Warning, TEXT("TEST BUILD: microphone replaced by WAV file %s"), *Path);
	return MakeShared<FWavFeedCapture>(MoveTemp(Pcm));
}
#endif // UT_VOICE_TEST_CAPTURE

/** Voice engine = stock engine voice, plus the test capture hook in test builds. */
class FVoiceEngineUT : public FVoiceEngineImpl
{
public:
	explicit FVoiceEngineUT(IOnlineSubsystem* InSubsystem) : FVoiceEngineImpl(InSubsystem) {}

	bool ApplyBitrate(int32 Bitrate)
	{
		TSharedPtr<IVoiceEncoder>& Encoder = GetVoiceEncoder();
		return Encoder.IsValid() && Encoder->SetBitrate(Bitrate);
	}

#if UT_VOICE_TEST_CAPTURE
	virtual uint32 RegisterLocalTalker(uint32 LocalUserNum) override
	{
		const uint32 Result = FVoiceEngineImpl::RegisterLocalTalker(LocalUserNum);
		TSharedPtr<IVoiceCapture> Test = MakeTestCapture();
		if (Test.IsValid() && Test->Init(FString(), UVOIPStatics::GetVoiceSampleRate(), 1))
		{
			GetVoiceCapture() = Test;
			return ONLINE_SUCCESS;
		}
		return Result;
	}
#endif
};

FOnlineVoiceUT::FOnlineVoiceUT(IOnlineSubsystem* InSubsystem)
	: FOnlineVoiceImpl(InSubsystem)
{
}

FOnlineVoiceUT::~FOnlineVoiceUT()
{
}

IVoiceEnginePtr FOnlineVoiceUT::CreateVoiceEngine()
{
	return MakeShareable(new FVoiceEngineUT(OnlineSubsystem));
}

bool FOnlineVoiceUT::Init()
{
	const bool bOk = FOnlineVoiceImpl::Init();
	bCaptureOpen.Init(false, FMath::Max(MaxLocalTalkers, 1));
	if (bOk && VoiceEngine.IsValid())
	{
		// Voice has to fit beside movement in MaxClientRate (see DefaultEngine.ini); the codec
		// default is far above that for several talkers.
		int32 Bitrate = 12000;
		GConfig->GetInt(TEXT("OnlineSubsystemUT"), TEXT("VoiceBitrate"), Bitrate, GEngineIni);
		if (Bitrate > 0)
		{
			if (!static_cast<FVoiceEngineUT*>(VoiceEngine.Get())->ApplyBitrate(Bitrate))
			{
				UE_LOG(LogUTVoice, Warning, TEXT("Could not set the voice bitrate to %d"), Bitrate);
			}
		}
#if !UE_SERVER
		if (FSlateApplication::IsInitialized())
		{
			ActivationHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddRaw(this, &FOnlineVoiceUT::OnApplicationActivationChanged);
		}
#endif
	}
	return bOk;
}

void FOnlineVoiceUT::Shutdown()
{
	CloseAllCaptures();
#if !UE_SERVER
	if (ActivationHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(ActivationHandle);
	}
#endif
	ActivationHandle.Reset();
	FOnlineVoiceImpl::Shutdown();
}

void FOnlineVoiceUT::Tick(float DeltaTime)
{
	if (OnlineSubsystem && !OnlineSubsystem->IsDedicated() && VoiceEngine.IsValid())
	{
		VoiceEngine->Tick(DeltaTime);
		ProcessLocalVoicePackets();
		ProcessRemoteVoicePackets();
		ProcessTalkingDelegates(DeltaTime);
	}
}

bool FOnlineVoiceUT::RegisterLocalTalker(uint32 LocalUserNum)
{
	// Registering must not open the microphone (see class comment).
	TGuardValue<bool> Guard(bRegistering, true);
	return FOnlineVoiceImpl::RegisterLocalTalker(LocalUserNum);
}

bool FOnlineVoiceUT::RegisterRemoteTalker(const FUniqueNetId& UniqueId)
{
	if (!OnlineSubsystem || !VoiceEngine.IsValid()) { return false; }
	if (FindRemoteTalker(UniqueId) != nullptr) { return true; }  // already known: nothing to redo
	const int32 AddIndex = RemoteTalkers.AddZeroed();
	RemoteTalkers[AddIndex].TalkerId = UniqueId.AsShared();
	VoiceEngine->RegisterRemoteTalker(UniqueId);
	ProcessMuteChangeNotification();
	return VoiceEngine->StartRemoteVoiceProcessing(UniqueId) == ONLINE_SUCCESS;
}

bool FOnlineVoiceUT::UnregisterRemoteTalker(const FUniqueNetId& UniqueId)
{
	if (!OnlineSubsystem || !VoiceEngine.IsValid() || FindRemoteTalker(UniqueId) == nullptr) { return false; }
	for (int32 Index = 0; Index < RemoteTalkers.Num(); Index++)
	{
		const FRemoteTalker& Talker = RemoteTalkers[Index];
		if (*Talker.TalkerId == UniqueId)
		{
			if (OnPlayerTalkingStateChangedDelegates.IsBound() && (Talker.bIsTalking || Talker.bWasTalking))
			{
				OnPlayerTalkingStateChangedDelegates.Broadcast(Talker.TalkerId.ToSharedRef(), false);
			}
			RemoteTalkers.RemoveAtSwap(Index);
			break;
		}
	}
	return VoiceEngine->UnregisterRemoteTalker(UniqueId) == ONLINE_SUCCESS;
}

bool FOnlineVoiceUT::MuteRemoteTalker(uint8 LocalUserNum, const FUniqueNetId& PlayerId, bool bIsSystemWide)
{
	if (LocalUserNum >= MaxLocalTalkers) { return false; }
	if (bIsSystemWide)
	{
		SystemMuteList.AddUnique(FUniqueNetIdWrapper(PlayerId.AsShared()));
		ProcessMuteChangeNotification();
		return false;
	}
	if (VoiceEngine.IsValid() && FindRemoteTalker(PlayerId) != nullptr)
	{
		MuteList.AddUnique(FUniqueNetIdWrapper(PlayerId.AsShared()));
		return true;
	}
	return false;
}

bool FOnlineVoiceUT::UnmuteRemoteTalker(uint8 LocalUserNum, const FUniqueNetId& PlayerId, bool bIsSystemWide)
{
	if (LocalUserNum >= MaxLocalTalkers) { return false; }
	if (bIsSystemWide)
	{
		SystemMuteList.RemoveSingleSwap(FUniqueNetIdWrapper(PlayerId.AsShared()));
		ProcessMuteChangeNotification();
		return false;
	}
	if (VoiceEngine.IsValid() && FindRemoteTalker(PlayerId) != nullptr && !IsSystemWideMuted(PlayerId))
	{
		MuteList.RemoveSingleSwap(FUniqueNetIdWrapper(PlayerId.AsShared()));
	}
	return false;
}

void FOnlineVoiceUT::ProcessMuteChangeNotification()
{
	if (VoiceEngine.IsValid())
	{
		for (int32 Index = 0; Index < MaxLocalTalkers; Index++) { UpdateMuteListForLocalTalker(Index); }
	}
}

void FOnlineVoiceUT::StartNetworkedVoice(uint8 LocalUserNum)
{
	if (bRegistering || !bAppActive)
	{
		return;
	}
	if (bCaptureOpen.IsValidIndex(LocalUserNum))
	{
		bCaptureOpen[LocalUserNum] = true;
	}
	FOnlineVoiceImpl::StartNetworkedVoice(LocalUserNum);
}

void FOnlineVoiceUT::StopNetworkedVoice(uint8 LocalUserNum)
{
	if (bCaptureOpen.IsValidIndex(LocalUserNum))
	{
		bCaptureOpen[LocalUserNum] = false;
	}
	FOnlineVoiceImpl::StopNetworkedVoice(LocalUserNum);
}

int32 FOnlineVoiceUT::GetNumOpenCaptures() const
{
	int32 N = 0;
	for (bool b : bCaptureOpen) { N += b ? 1 : 0; }
	return N;
}

void FOnlineVoiceUT::CloseAllCaptures()
{
	for (int32 i = 0; i < bCaptureOpen.Num(); ++i)
	{
		FOnlineVoiceImpl::StopNetworkedVoice((uint8)i);
		bCaptureOpen[i] = false;
	}
}

void FOnlineVoiceUT::OnApplicationActivationChanged(bool bIsActive)
{
	bAppActive = bIsActive;
	if (!bIsActive)
	{
		UE_LOG(LogUTVoice, Log, TEXT("Window lost focus: closing microphone"));
		CloseAllCaptures();
	}
}

void FOnlineVoiceUT::LogVoiceStats(const TCHAR* Dir, int32& Packets, int32& Bytes, double& Last)
{
	const double Now = FPlatformTime::Seconds();
	if (Last == 0.0) { Last = Now; }
	if (Packets > 0 && Now - Last >= 1.0)
	{
		UE_LOG(LogUTVoice, Log, TEXT("Voice%s: %d packets, %d bytes in %.2fs"), Dir, Packets, Bytes, Now - Last);
		Packets = 0; Bytes = 0; Last = Now;
	}
	else if (Packets == 0)
	{
		Last = Now;
	}
}

TSharedPtr<FVoicePacket> FOnlineVoiceUT::GetLocalPacket(uint32 LocalUserNum)
{
	TSharedPtr<FVoicePacket> Packet = FOnlineVoiceImpl::GetLocalPacket(LocalUserNum);
	if (Packet.IsValid())
	{
		TxPackets++;
		TxBytes += Packet->GetBufferSize();
	}
	LogVoiceStats(TEXT("TX"), TxPackets, TxBytes, TxLast);
	return Packet;
}

void FOnlineVoiceUT::ProcessRemoteVoicePackets()
{
	for (const TSharedPtr<FVoicePacket>& Packet : VoiceData.RemotePackets)
	{
		if (Packet.IsValid())
		{
			RxPackets++;
			RxBytes += Packet->GetBufferSize();
		}
	}
	LogVoiceStats(TEXT("RX"), RxPackets, RxBytes, RxLast);
	FOnlineVoiceImpl::ProcessRemoteVoicePackets();
}
