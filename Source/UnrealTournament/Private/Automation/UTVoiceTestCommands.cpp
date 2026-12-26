// TEST ONLY. Console commands that drive two or more real clients through hub, match and travel
// for the voice test. Compiled to nothing unless the build sets UT_VOICE_TEST_CAPTURE=1 (never set by
// any release script).
#include "UnrealTournament.h"

#if UT_VOICE_TEST_CAPTURE && !UE_SERVER

#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "Misc/FileHelper.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "UTLocalPlayer.h"
#include "UTBasePlayerController.h"
#include "UTPlayerState.h"
#include "UTLobbyPC.h"
#include "UTLobbyPlayerState.h"
#include "UTLobbyGameState.h"
#include "UTLobbyMatchInfo.h"
#include "Misc/CoreDelegates.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogUTVoiceTest, Log, All);

namespace
{
	UWorld* TestWorld()
	{
		return GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	}

	APlayerController* LocalPC()
	{
		UWorld* W = TestWorld();
		return W ? W->GetFirstPlayerController() : nullptr;
	}

	void Dump(const TArray<FString>& Args)
	{
		UWorld* W = TestWorld();
		APlayerController* PC = LocalPC();
		if (!W || !PC || !W->GetGameState()) { UE_LOG(LogUTVoiceTest, Warning, TEXT("VOICETEST dump: not in a world")); return; }
		UUTLocalPlayer* LP = Cast<UUTLocalPlayer>(PC->GetLocalPlayer());
		FString Line = FString::Printf(TEXT("VOICETEST dump %s map=%s me=%s:"), Args.Num() ? *Args[0] : TEXT(""), *W->GetMapName(), PC->PlayerState ? *PC->PlayerState->GetPlayerName() : TEXT("?"));
		for (APlayerState* PS : W->GetGameState()->PlayerArray)
		{
			AUTPlayerState* UPS = Cast<AUTPlayerState>(PS);
			if (!PS || PS == PC->PlayerState) { continue; }
			const bool bTalking = UPS && UPS->bIsTalking;
			const bool bGameMuted = LP && UPS && LP->IsPlayerGameMuted(UPS);
			const bool bMuteList = PS->GetUniqueId().IsValid() && PC->MuteList.IsPlayerMuted(*PS->GetUniqueId());
			Line += FString::Printf(TEXT(" [%s team=%d talking=%d gamemuted=%d mutelist=%d]"), *PS->GetPlayerName(), UPS ? (int32)UPS->GetTeamNum() : -1, bTalking, bGameMuted, bMuteList);
		}
		UE_LOG(LogUTVoiceTest, Display, TEXT("%s"), *Line);
	}

	void Create(const TArray<FString>& Args)
	{
		AUTLobbyPC* PC = Cast<AUTLobbyPC>(LocalPC());
		AUTLobbyPlayerState* PS = PC ? Cast<AUTLobbyPlayerState>(PC->PlayerState) : nullptr;
		if (!PS || Args.Num() < 2) { UE_LOG(LogUTVoiceTest, Warning, TEXT("VOICETEST create: need a hub connection and <ruleset> <map>")); return; }
		AUTLobbyGameState* GS = TestWorld()->GetGameState<AUTLobbyGameState>();
		if (GS)
		{
			for (AUTReplicatedGameRuleset* R : GS->AvailableGameRulesets) { if (R) { UE_LOG(LogUTVoiceTest, Display, TEXT("VOICETEST ruleset %s"), *R->Data.UniqueTag); } }
		}
		PS->ServerCreateInstance(TEXT("VoiceTest"), Args[0], Args[1], false, false, true, false, false, /*bots*/ false, 0, false, false);
		UE_LOG(LogUTVoiceTest, Display, TEXT("VOICETEST create requested ruleset=%s map=%s"), *Args[0], *Args[1]);
	}

	void Join(const TArray<FString>& Args)
	{
		AUTLobbyPC* PC = Cast<AUTLobbyPC>(LocalPC());
		AUTLobbyPlayerState* PS = PC ? Cast<AUTLobbyPlayerState>(PC->PlayerState) : nullptr;
		AUTLobbyGameState* GS = TestWorld() ? TestWorld()->GetGameState<AUTLobbyGameState>() : nullptr;
		if (!PS || !GS || GS->AvailableMatches.Num() == 0) { UE_LOG(LogUTVoiceTest, Warning, TEXT("VOICETEST join: no match to join yet")); return; }
		PS->ServerJoinMatch(GS->AvailableMatches[0], false);
		UE_LOG(LogUTVoiceTest, Display, TEXT("VOICETEST join requested"));
	}

	void Mute(const TArray<FString>& Args)
	{
		UWorld* W = TestWorld();
		APlayerController* PC = LocalPC();
		UUTLocalPlayer* LP = PC ? Cast<UUTLocalPlayer>(PC->GetLocalPlayer()) : nullptr;
		if (!W || !LP || !W->GetGameState() || Args.Num() < 1) { return; }
		for (APlayerState* PS : W->GetGameState()->PlayerArray)
		{
			if (PS && PS != PC->PlayerState && PS->GetPlayerName().Contains(Args[0]) && PS->GetUniqueId().IsValid())
			{
				LP->GameMutePlayer(PS->GetUniqueId().ToString());
				LP->UpdateVoiceMuteList();
				UE_LOG(LogUTVoiceTest, Display, TEXT("VOICETEST mute toggled for %s"), *PS->GetPlayerName());
			}
		}
	}

	void Talk(const TArray<FString>& Args)
	{
		// the same path as the push-to-talk key, without needing a loaded profile
		AUTBasePlayerController* PC = Cast<AUTBasePlayerController>(LocalPC());
		if (!PC || Args.Num() < 1) { return; }
		PC->ToggleSpeaking(Args[0] != TEXT("0"));
		UE_LOG(LogUTVoiceTest, Display, TEXT("VOICETEST talk %s"), *Args[0]);
	}

	/** Lines: "<seconds> <console command>" ; "#" starts a comment. Times are from the start of the script. */
	struct FScript
	{
		TArray<TPair<double, FString>> Steps;
		int32 Next = 0;
		double Start = 0;
		FTSTicker::FDelegateHandle Handle;
	};
	TSharedPtr<FScript> GScript;

	void RunScript(const TArray<FString>& Args)
	{
		FString Text;
		if (Args.Num() < 1 || !FFileHelper::LoadFileToString(Text, *Args[0])) { UE_LOG(LogUTVoiceTest, Warning, TEXT("VOICETEST script: cannot read file")); return; }
		TSharedPtr<FScript> S = MakeShared<FScript>();
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines)
		{
			FString T = L.TrimStartAndEnd();
			FString Time, Cmd;
			if (T.IsEmpty() || T.StartsWith(TEXT("#")) || !T.Split(TEXT(" "), &Time, &Cmd)) { continue; }
			S->Steps.Add({ FCString::Atod(*Time), Cmd.TrimStartAndEnd() });
		}
		S->Steps.StableSort([](const TPair<double, FString>& A, const TPair<double, FString>& B) { return A.Key < B.Key; });
		S->Start = FPlatformTime::Seconds();
		GScript = S;
		S->Handle = FTSTicker::GetCoreTicker().AddTicker(TEXT("UTVoiceTestScript"), 0.05f, [S](float)
		{
			const double Now = FPlatformTime::Seconds() - S->Start;
			while (S->Next < S->Steps.Num() && S->Steps[S->Next].Key <= Now)
			{
				const FString& Cmd = S->Steps[S->Next++].Value;
				UE_LOG(LogUTVoiceTest, Display, TEXT("VOICETEST step t=%.1f %s"), Now, *Cmd);
				if (GEngine) { GEngine->Exec(TestWorld(), *Cmd); }
			}
			return S->Next < S->Steps.Num();
		});
		UE_LOG(LogUTVoiceTest, Display, TEXT("VOICETEST script started: %d steps"), S->Steps.Num());
	}

	/** -AuthCodeFile=<path>: the login code is read from a file so it never appears on a command line. */
	FDelegateHandle GAuthFileHook = FCoreDelegates::OnPostEngineInit.AddLambda([]()
	{
		FString Path, Code;
		if (FParse::Value(FCommandLine::Get(), TEXT("AuthCodeFile="), Path) && FFileHelper::LoadFileToString(Code, *Path))
		{
			Code.TrimStartAndEndInline();
			FCommandLine::Append(*FString::Printf(TEXT(" -AUTH_PASSWORD=%s"), *Code));
		}
	});

	FAutoConsoleCommand CmdDump(TEXT("ut.VoiceTestDump"), TEXT("log who talks and who is muted"), FConsoleCommandWithArgsDelegate::CreateStatic(&Dump));
	FAutoConsoleCommand CmdCreate(TEXT("ut.VoiceTestCreate"), TEXT("<ruleset> <map>: create a hub match"), FConsoleCommandWithArgsDelegate::CreateStatic(&Create));
	FAutoConsoleCommand CmdJoin(TEXT("ut.VoiceTestJoin"), TEXT("join the first hub match"), FConsoleCommandWithArgsDelegate::CreateStatic(&Join));
	FAutoConsoleCommand CmdMute(TEXT("ut.VoiceTestMute"), TEXT("<name part>: toggle the manual mute"), FConsoleCommandWithArgsDelegate::CreateStatic(&Mute));
	FAutoConsoleCommand CmdTalk(TEXT("ut.VoiceTestTalk"), TEXT("1|0: push to talk down or up"), FConsoleCommandWithArgsDelegate::CreateStatic(&Talk));
	FAutoConsoleCommand CmdScript(TEXT("ut.VoiceTestScript"), TEXT("<file>: run timed console commands"), FConsoleCommandWithArgsDelegate::CreateStatic(&RunScript));
}

#endif
