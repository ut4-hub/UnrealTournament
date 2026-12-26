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

void UUTIpNetDriver::ReplicateVoicePacket(TSharedPtr<FVoicePacket> VoicePacket, UNetConnection* CameFromConn)
{
	if (!VoicePacket.IsValid())
	{
		return;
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
		return;
	}
	// The id inside the packet must be the connection's own id.
	if (!(TalkerPC->PlayerState->GetUniqueId() == FUniqueNetIdRepl(SenderId)))
	{
		UE_LOG(LogUTVoiceRelay, Warning, TEXT("Dropped voice packet whose sender id does not match its connection"));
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
			continue;
		}
		// Engine side: voice handshake done + listener's own mutes (manual mutes stay in force).
		if (!Conn->ShouldReplicateVoicePacketFrom(*SenderId))
		{
			continue;
		}
		if (UVoiceChannel* Channel = Conn->GetVoiceChannel())
		{
			Channel->AddVoicePacket(VoicePacket);
		}
	}
}
