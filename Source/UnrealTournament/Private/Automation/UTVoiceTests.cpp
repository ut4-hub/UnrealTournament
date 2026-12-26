// UT4 UE5.9 port: unit checks for voice chat rules (see UTVoicePolicy.h).
#include "UnrealTournament.h"
#include "UTVoicePolicy.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	FUTVoiceParty P(int32 Team, bool bSpec = false, bool bValid = true)
	{
		FUTVoiceParty Out;
		Out.bValid = bValid;
		Out.bSpectator = bSpec;
		Out.Team = Team;
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUTVoicePolicyTeamTest, "UT.Voice.Policy.TeamMatch", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FUTVoicePolicyTeamTest::RunTest(const FString& Parameters)
{
	FUTVoiceContext Ctx; Ctx.bTeamGame = true;
	TestTrue(TEXT("same team hears"), FUTVoicePolicy::CanHear(Ctx, P(0), P(0)));
	TestFalse(TEXT("enemy team does not hear"), FUTVoicePolicy::CanHear(Ctx, P(0), P(1)));
	TestFalse(TEXT("enemy team does not hear (reverse)"), FUTVoicePolicy::CanHear(Ctx, P(1), P(0)));
	TestFalse(TEXT("no team: not relayed"), FUTVoicePolicy::CanHear(Ctx, P(INDEX_NONE), P(INDEX_NONE)));
	TestFalse(TEXT("player never hears spectator"), FUTVoicePolicy::CanHear(Ctx, P(0), P(0, true)));
	TestFalse(TEXT("spectator never hears player"), FUTVoicePolicy::CanHear(Ctx, P(0, true), P(0)));
	TestTrue(TEXT("spectators hear spectators"), FUTVoicePolicy::CanHear(Ctx, P(INDEX_NONE, true), P(INDEX_NONE, true)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUTVoicePolicyFFATest, "UT.Voice.Policy.FreeForAllAndHub", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FUTVoicePolicyFFATest::RunTest(const FString& Parameters)
{
	FUTVoiceContext Ffa;
	TestTrue(TEXT("ffa players hear each other"), FUTVoicePolicy::CanHear(Ffa, P(INDEX_NONE), P(INDEX_NONE)));
	TestFalse(TEXT("ffa player does not hear spectator"), FUTVoicePolicy::CanHear(Ffa, P(INDEX_NONE), P(INDEX_NONE, true)));
	FUTVoiceContext Hub; Hub.bHub = true;
	TestTrue(TEXT("hub: everyone"), FUTVoicePolicy::CanHear(Hub, P(0), P(1)));
	TestTrue(TEXT("hub: even spectators"), FUTVoicePolicy::CanHear(Hub, P(0), P(1, true)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUTVoicePolicyInvalidTest, "UT.Voice.Policy.UnjudgeableIsNotRelayed", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FUTVoicePolicyInvalidTest::RunTest(const FString& Parameters)
{
	for (int32 Mode = 0; Mode < 3; ++Mode)
	{
		FUTVoiceContext Ctx; Ctx.bHub = (Mode == 0); Ctx.bTeamGame = (Mode == 1);
		TestFalse(TEXT("invalid talker"), FUTVoicePolicy::CanHear(Ctx, P(0), P(0, false, false)));
		TestFalse(TEXT("invalid listener"), FUTVoicePolicy::CanHear(Ctx, P(0, false, false), P(0)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUTVoiceMacMicTextTest, "UT.Voice.Build.MacMicrophoneUsageText", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FUTVoiceMacMicTextTest::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::ProjectDir() / TEXT("Build/Mac/Resources/Info.Template.plist");
	FString Plist;
	if (!FFileHelper::LoadFileToString(Plist, *Path))
	{
		AddWarning(TEXT("Info.Template.plist not present in this layout; skipped"));
		return true;
	}
	TestTrue(TEXT("macOS microphone usage text present (without it macOS ends the app on first mic use)"), Plist.Contains(TEXT("<key>NSMicrophoneUsageDescription</key>")));
	return true;
}

#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUTVoiceNoRuleDriverTest, "UT.Voice.Policy.NoRuleDriverMeansNoVoice", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FUTVoiceNoRuleDriverTest::RunTest(const FString& Parameters)
{
	// Without the voice rule driver the server never announces voice, whoever asks.
	TestFalse(TEXT("no driver, client announced"), FUTVoicePolicy::MayAnnounceVoice(false, true));
	TestFalse(TEXT("no driver, client did not announce"), FUTVoicePolicy::MayAnnounceVoice(false, false));
	TestFalse(TEXT("driver, client did not announce"), FUTVoicePolicy::MayAnnounceVoice(true, false));
	TestTrue(TEXT("driver and announced"), FUTVoicePolicy::MayAnnounceVoice(true, true));
	return true;
}
