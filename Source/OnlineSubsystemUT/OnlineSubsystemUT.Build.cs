// Copyright UT4 UE5.8 port. Clean-room OnlineSubsystem targeting UT4MasterServer.
using UnrealBuildTool;

// A minimal OnlineSubsystem that authenticates against a UT4MasterServer instance
// (github.com/timiimit/UT4MasterServer) via its REST API, replacing the internal
// OnlineSubsystemMcp that was never shipped in public UE source. UT4's login path
// uses the generic IOnlineIdentity interface (UTLocalPlayer.cpp:166-169), so
// registering this as a platform service is enough — no MCP-specific modules needed.
public class OnlineSubsystemUT : ModuleRules
{
	public OnlineSubsystemUT(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDefinitions.Add("ONLINESUBSYSTEMUT_PACKAGE=1");
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[] {
				"Core",
				"CoreUObject",
				"Engine",
				"HTTP",
				"Json",
				"OnlineBase",
				"Sockets",
				"Networking",
				"OnlineSubsystem",
				"OnlineSubsystemUtils",
				"Voice",
				"AudioMixer",
				"SignalProcessing",
				"Slate",
				"SlateCore",
				"ApplicationCore",
				"XMPP",
			}
		);

		// TEST ONLY: allows an unencrypted ws:// chat address (private test servers). Off unless the build
		// environment sets UT_SOCIAL_TEST_WS=1; no release script sets it.
		PrivateDefinitions.Add(
			System.Environment.GetEnvironmentVariable("UT_SOCIAL_TEST_WS") == "1"
				? "UT_SOCIAL_TEST_WS=1"
				: "UT_SOCIAL_TEST_WS=0");

		// TEST ONLY: replaces the microphone by a WAV file (-VoiceTestWav=). Off unless the build
		// environment explicitly sets UT_VOICE_TEST_CAPTURE=1; no release script sets it.
		PrivateDefinitions.Add(
			System.Environment.GetEnvironmentVariable("UT_VOICE_TEST_CAPTURE") == "1"
				? "UT_VOICE_TEST_CAPTURE=1"
				: "UT_VOICE_TEST_CAPTURE=0");
	}
}
