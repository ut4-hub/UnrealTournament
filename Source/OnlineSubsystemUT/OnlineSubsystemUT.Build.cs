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
			}
		);
	}
}
