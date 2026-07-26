// Created by Brian 'Snake' Alexander, 2017
// UE5.8 port: ModuleRules(ReadOnlyTargetRules) API + reach into UnrealTournament
// module private Slate headers (same as the base game module does).
using UnrealBuildTool;
using System.IO;

public class MultiTeamGame : ModuleRules
{
    public MultiTeamGame(ReadOnlyTargetRules Target) : base(Target)
    {
        // Match the base UnrealTournament module's compat/warning posture so the
        // 4.15-era gameplay code (double->float narrowing, legacy includes) builds.
        bUseUnity = false;
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        UnsafeTypeCastWarningLevel = WarningLevel.Off;
        bEnableUndefinedIdentifierWarnings = false;
        bLegacyPublicIncludePaths = true;

        string UTModuleDir = Path.Combine(ModuleDirectory, "..", "..", "..", "Source", "UnrealTournament");
        PrivateIncludePaths.AddRange(new string[]
        {
            "MultiTeamGame/Private",
            Path.Combine(UTModuleDir, "Public", "UMG"),
            Path.Combine(UTModuleDir, "Public", "Compat"),
            Path.Combine(UTModuleDir, "Private"),
            Path.Combine(UTModuleDir, "Private", "Slate"),
            Path.Combine(UTModuleDir, "Private", "Slate", "Base"),
            Path.Combine(UTModuleDir, "Private", "Slate", "Dialogs"),
            Path.Combine(UTModuleDir, "Private", "Slate", "Menus"),
            Path.Combine(UTModuleDir, "Private", "Slate", "Panels"),
            Path.Combine(UTModuleDir, "Private", "Slate", "Toasts"),
            Path.Combine(UTModuleDir, "Private", "Slate", "Widgets"),
            Path.Combine(UTModuleDir, "Private", "Slate", "UIWindows"),
            Path.Combine(UTModuleDir, "Private", "Online"),
        });

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "CoreUObject",
                "Engine",
                "Navmesh",
                "UnrealTournament",
                "InputCore",
                "Slate",
                "SlateCore",
                "UMG",
                "OnlineSubsystem",
                "OnlineSubsystemUtils"
            }
            );
    }
}
