// UT4 UE5.9 port: who may hear whom in voice chat. This is the ONE place for the rule table.
#pragma once

#include "CoreMinimal.h"

class AUTBasePlayerController;
class UWorld;

/** What the rule needs to know about one participant, taken from live server state. */
struct FUTVoiceParty
{
	/** False when the participant cannot be judged (no player state, no id, no team in a team game). */
	bool bValid = false;
	bool bSpectator = false;
	/** Team index; only meaningful in team games. */
	int32 Team = INDEX_NONE;
};

struct FUTVoiceContext
{
	/** Hub lobby: everyone hears everyone. */
	bool bHub = false;
	bool bTeamGame = false;
};

/**
 * Rule table (identical for warm-up, match and post-match; eliminated players keep their team):
 *   - Hub lobby:             everyone hears everyone.
 *   - Spectators:            hear only spectators, and players never hear spectators.
 *   - Free-for-all match:    all non-spectators hear each other (one channel, as in the original game).
 *   - Team match:            non-spectators hear their own team only.
 *   - Anything not judgeable: not relayed.
 * Player-chosen mutes are NOT part of this; the engine applies them on top.
 */
struct UNREALTOURNAMENT_API FUTVoicePolicy
{
	/** Pure rule: may Listener hear Talker? */
	static bool CanHear(const FUTVoiceContext& Context, const FUTVoiceParty& Listener, const FUTVoiceParty& Talker);

	/** Build the context from the world's game state (server). */
	static FUTVoiceContext GetContext(const UWorld* World);

	/**
	 * Build a participant from a controller. Fails (bValid=false) if the controller has no player
	 * state or no valid unique id, or if another controller in the world has the same unique id
	 * (guests/offline players: voice mutes are keyed by id so such players are not relayed).
	 */
	static FUTVoiceParty GetParty(const AUTBasePlayerController* PC);

	/** Marker sent once to a client that announced voice support (never shown as chat). */
	/**
	 * The server may tell a client that voice is supported (the client then sends voice) only when the server's own
	 * voice rule driver is the game net driver. Without it nobody enforces who hears whom, so voice stays off.
	 */
	static bool MayAnnounceVoice(bool bRuleDriverActive, bool bClientAnnounced) { return bRuleDriverActive && bClientAnnounced; }

	static const TCHAR* GetServerMarker();
	/** URL option name a voice-capable client puts into its connect URL. */
	static const TCHAR* GetClientOption();
};
