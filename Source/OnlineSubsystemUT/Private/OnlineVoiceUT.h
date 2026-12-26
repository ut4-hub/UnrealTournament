// UT4 UE5.9 port: voice interface for the UT online subsystem.
#pragma once

#include "CoreMinimal.h"
#include "VoiceInterfaceImpl.h"

/**
 * The engine's own voice interface (Opus capture -> game connection relay), with three UT rules:
 *
 *  1. The microphone is never opened by registering a talker. The stock FOnlineVoiceImpl starts
 *     capture inside RegisterLocalTalker(); here capture starts only on an explicit
 *     StartNetworkedVoice() (push to talk pressed, or the player's own open-mic setting).
 *  2. Capture is closed whenever the application loses focus, and stays closed until the next
 *     explicit start (a push-to-talk key released while unfocused must not leave the mic open).
 *  3. Voice also runs when the client has no named online session (direct connect); the stock
 *     Tick skips voice at 0 sessions.
 *
 * Test builds only (UT_VOICE_TEST_CAPTURE=1, off by default, never set by release scripts):
 * the microphone can be replaced by a WAV file via -VoiceTestWav=<path>.
 */
class FOnlineVoiceUT : public FOnlineVoiceImpl
{
public:
	explicit FOnlineVoiceUT(class IOnlineSubsystem* InSubsystem);
	virtual ~FOnlineVoiceUT();

	virtual bool Init() override;
	virtual void Shutdown() override;
	virtual void Tick(float DeltaTime) override;

	virtual void StartNetworkedVoice(uint8 LocalUserNum) override;
	virtual void StopNetworkedVoice(uint8 LocalUserNum) override;
	virtual bool RegisterLocalTalker(uint32 LocalUserNum) override;

	// The engine only registers, mutes and unmutes remote talkers while a named online session exists, so
	// a player who connects by address (or whose session flow was skipped) would neither hear anyone nor be
	// able to mute anyone. The game connection decides who is in the match, not the session list, so these do
	// the same work without that check.
	virtual bool RegisterRemoteTalker(const FUniqueNetId& UniqueId) override;
	virtual bool UnregisterRemoteTalker(const FUniqueNetId& UniqueId) override;
	virtual bool MuteRemoteTalker(uint8 LocalUserNum, const FUniqueNetId& PlayerId, bool bIsSystemWide) override;
	virtual bool UnmuteRemoteTalker(uint8 LocalUserNum, const FUniqueNetId& PlayerId, bool bIsSystemWide) override;
	virtual void ProcessMuteChangeNotification() override;
	virtual TSharedPtr<class FVoicePacket> GetLocalPacket(uint32 LocalUserNum) override;

	/** Number of local talkers whose capture is currently open (for tests and diagnostics). */
	int32 GetNumOpenCaptures() const;

protected:
	virtual IVoiceEnginePtr CreateVoiceEngine() override;
	virtual void ProcessRemoteVoicePackets() override;

private:
	void OnApplicationActivationChanged(bool bIsActive);
	void CloseAllCaptures();

	/** Once a second while voice flows: one log line with packets/bytes, used to measure bandwidth. */
	void LogVoiceStats(const TCHAR* Dir, int32& Packets, int32& Bytes, double& Last);
	int32 RxPackets = 0, RxBytes = 0, TxPackets = 0, TxBytes = 0;
	double RxLast = 0, TxLast = 0;

	bool bRegistering = false;
	bool bAppActive = true;
	TArray<bool> bCaptureOpen;
	FDelegateHandle ActivationHandle;
};
