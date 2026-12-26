// UT4 UE5.9 port: game net driver with a server-side voice relay that enforces FUTVoicePolicy.
#pragma once

#include "IpNetDriver.h"
#include "UTIpNetDriver.generated.h"

/**
 * Same as the stock IP net driver except for ReplicateVoicePacket(): the server decides per
 * connection whether a voice packet is relayed. The talker is the player of the connection the
 * packet arrived on, never the id written inside the packet (a modified client cannot claim a
 * teammate's id), and the listener must have announced voice support (old clients would be
 * disconnected by a voice bunch they cannot decode).
 */
UCLASS(transient, config = Engine)
class UNREALTOURNAMENT_API UUTIpNetDriver : public UIpNetDriver
{
	GENERATED_BODY()
public:
	virtual bool InitListen(FNetworkNotify* InNotify, FURL& ListenURL, bool bReuseAddressAndPort, FString& Error) override;
	virtual void ReplicateVoicePacket(TSharedPtr<class FVoicePacket> VoicePacket, class UNetConnection* CameFromConn) override;
};
