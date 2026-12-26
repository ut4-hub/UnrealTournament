// UT4 UE5.9 port: who may hear whom in voice chat (see UTVoicePolicy.h).
#include "UTVoicePolicy.h"
#include "UnrealTournament.h"
#include "UTBasePlayerController.h"
#include "UTGameState.h"
#include "UTLobbyGameState.h"
#include "UTPlayerState.h"
#include "UTTeamInfo.h"

const TCHAR* FUTVoicePolicy::GetServerMarker() { return TEXT("\x1f" "UTVOICE1"); }
const TCHAR* FUTVoicePolicy::GetClientOption() { return TEXT("VoiceV"); }

bool FUTVoicePolicy::CanHear(const FUTVoiceContext& Context, const FUTVoiceParty& Listener, const FUTVoiceParty& Talker)
{
	if (!Listener.bValid || !Talker.bValid)
	{
		return false;
	}
	if (Context.bHub)
	{
		return true;
	}
	if (Listener.bSpectator || Talker.bSpectator)
	{
		return Listener.bSpectator && Talker.bSpectator;
	}
	if (Context.bTeamGame)
	{
		return Listener.Team != INDEX_NONE && Listener.Team == Talker.Team;
	}
	return true;
}

FUTVoiceContext FUTVoicePolicy::GetContext(const UWorld* World)
{
	FUTVoiceContext Ctx;
	const AUTGameState* GS = World ? World->GetGameState<AUTGameState>() : nullptr;
	Ctx.bHub = Cast<AUTLobbyGameState>(GS) != nullptr;
	Ctx.bTeamGame = GS && GS->bTeamGame;
	return Ctx;
}

FUTVoiceParty FUTVoicePolicy::GetParty(const AUTBasePlayerController* PC)
{
	FUTVoiceParty Party;
	const AUTPlayerState* PS = PC ? Cast<AUTPlayerState>(PC->PlayerState) : nullptr;
	if (!PS || !PS->GetUniqueId().IsValid())
	{
		return Party;
	}
	// Duplicate ids cannot be told apart by the engine's id-keyed mutes: do not relay.
	for (FConstPlayerControllerIterator It = PC->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Other = It->Get();
		if (Other && Other != PC && Other->PlayerState && Other->PlayerState->GetUniqueId() == PS->GetUniqueId())
		{
			return Party;
		}
	}
	Party.bSpectator = PS->IsOnlyASpectator();
	Party.Team = (PS->Team != nullptr) ? PS->Team->TeamIndex : INDEX_NONE;
	Party.bValid = true;
	return Party;
}
