// UT4 UE5.9 port: see UTIpNetDriver.h.
#include "UTIpNetDriver.h"
#include "UnrealTournament.h"
#include "UTBasePlayerController.h"
#include "UTVoicePolicy.h"
#include "Engine/NetConnection.h"
#include "Engine/VoiceChannel.h"
#include "Net/VoiceDataCommon.h"
#include "GameFramework/PlayerState.h"

DEFINE_LOG_CATEGORY_STATIC(LogUTVoiceRelay, Log, All);

namespace
{
	// Counters for one line every 10 s while voice flows (no player names, no ids).
	struct FRelayStats { int32 In = 0, Relayed = 0, DroppedPolicy = 0, DroppedMute = 0, DroppedSender = 0, DroppedUnannounced = 0; double Last = 0; };
	FRelayStats GStats;
}

bool UUTIpNetDriver::InitListen(FNetworkNotify* InNotify, FURL& ListenURL, bool bReuseAddressAndPort, FString& Error)
{
	const bool bOk = Super::InitListen(InNotify, ListenURL, bReuseAddressAndPort, Error);
	UE_LOG(LogUTVoiceRelay, Display, TEXT("VoiceRelay: the voice rule driver listens (ok=%d)"), bOk);
	return bOk;
}

void UUTIpNetDriver::ReplicateVoicePacket(TSharedPtr<FVoicePacket> VoicePacket, UNetConnection* CameFromConn)
{
	if (!VoicePacket.IsValid())
	{
		return;
	}
	GStats.In++;
	if (GStats.Last == 0) { GStats.Last = FPlatformTime::Seconds(); UE_LOG(LogUTVoiceRelay, Display, TEXT("VoiceRelay: the voice rule driver is in use")); }
	else if (FPlatformTime::Seconds() - GStats.Last > 10.0)
	{
		UE_LOG(LogUTVoiceRelay, Display, TEXT("VoiceRelay: in=%d relayed=%d refused: rule=%d mute=%d sender=%d unannounced=%d"), GStats.In, GStats.Relayed, GStats.DroppedPolicy, GStats.DroppedMute, GStats.DroppedSender, GStats.DroppedUnannounced);
		GStats = FRelayStats(); GStats.Last = FPlatformTime::Seconds();
	}
	const FUniqueNetIdPtr SenderId = VoicePacket->GetSender();
	if (!SenderId.IsValid())
	{
		return;
	}

	// Who is talking: the player behind the connection (or the local host player for local packets).
	AUTBasePlayerController* TalkerPC = nullptr;
	if (CameFromConn)
	{
		TalkerPC = Cast<AUTBasePlayerController>(CameFromConn->PlayerController);
	}
	else if (World)
	{
		TalkerPC = Cast<AUTBasePlayerController>(GEngine->GetFirstLocalPlayerController(World));
	}
	if (!TalkerPC || !TalkerPC->PlayerState)
	{
		return;
	}
	// Announced voice support is required to talk too: it proves the sender runs a voice-aware build.
	if (CameFromConn && !TalkerPC->bClientAnnouncedVoice)
	{
		GStats.DroppedUnannounced++;
		return;
	}
	// The id inside the packet must be the connection's own id.
	if (!(TalkerPC->PlayerState->GetUniqueId() == FUniqueNetIdRepl(SenderId)))
	{
		GStats.DroppedSender++;
		return;
	}

	const FUTVoiceContext Context = FUTVoicePolicy::GetContext(World);
	const FUTVoiceParty Talker = FUTVoicePolicy::GetParty(TalkerPC);

	for (UNetConnection* Conn : ClientConnections)
	{
		if (Conn == CameFromConn || !Conn)
		{
			continue;
		}
		AUTBasePlayerController* ListenerPC = Cast<AUTBasePlayerController>(Conn->PlayerController);
		if (!ListenerPC || !ListenerPC->bClientAnnouncedVoice)
		{
			continue;
		}
		if (!FUTVoicePolicy::CanHear(Context, FUTVoicePolicy::GetParty(ListenerPC), Talker))
		{
			GStats.DroppedPolicy++;
			continue;
		}
		// Engine side: voice handshake done + listener's own mutes (manual mutes stay in force).
		if (!Conn->ShouldReplicateVoicePacketFrom(*SenderId))
		{
			GStats.DroppedMute++;
			continue;
		}
		if (UVoiceChannel* Channel = Conn->GetVoiceChannel())
		{
			GStats.Relayed++;
			Channel->AddVoicePacket(VoicePacket);
		}
	}
}
