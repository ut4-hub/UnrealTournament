// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.IO;

public class UnrealTournament : ModuleRules
{
    bool IsLicenseeBuild()
    {
        return !Directory.Exists("Runtime/NotForLicensees");
    }

    public UnrealTournament(ReadOnlyTargetRules Target) : base(Target)
    {
        bUseUnity = false;
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Public/UnrealTournament.h";
        UnsafeTypeCastWarningLevel = WarningLevel.Off;
        bEnableUndefinedIdentifierWarnings = false;


        PublicIncludePaths.AddRange(new string[] {
            "UnrealTournament/Public/UMG",
            // UE5 port: Party/PartyGameState/PartyMemberState stubs live here.
            // The 4.27 port put them in the ENGINE tree, so swapping engines
            // silently dropped them and UHT could not resolve UT4's parent
            // classes. Keeping them in the game makes them survive upgrades.
            "UnrealTournament/Public/Compat",
        });

        PrivateIncludePaths.AddRange(new string[] {
            "UnrealTournament/Private/Slate",
            "UnrealTournament/Private/Slate/Base",
            "UnrealTournament/Private/Slate/Dialogs",
            "UnrealTournament/Private/Slate/Menus",
            "UnrealTournament/Private/Slate/Panels",
            "UnrealTournament/Private/Slate/Toasts",
            "UnrealTournament/Private/Slate/Widgets",
            "UnrealTournament/Private/Slate/UIWindows",
            "UnrealTournament/Private/Online",
            "UnrealTournament/ThirdParty/sqlite",
        });

        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            PublicAdditionalLibraries.Add("sqlite3.lib");
            PublicAdditionalLibraries.Add("bcrypt.lib");
        }

        DynamicallyLoadedModuleNames.AddRange(
            new string[] {
                "UTReplayStreamer",
            }
        );

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "Engine",
            "InputCore",
            "GameplayTasks",
            "AIModule",
            "OnlineSubsystem",
            "OnlineSubsystemUtils",
            "RenderCore",
            "NavigationSystem",
            "Navmesh",
            "WebBrowser",
            "NetworkReplayStreaming",
            "InMemoryNetworkReplayStreaming",
            "Json",
            "JsonUtilities",
            "HTTP",
            "UMG",
            "Party",
            "Lobby",
            "Qos",
            "BlueprintContext",
            "EngineSettings",
            "Landscape",
            "Foliage",
            "PerfCounters",
            "HTTPServer",
            "GameplayCameras",
            "PakFile",
            "BuildSettings",
            "UnrealTournamentFullScreenMovie",
            "PhysicsCore"
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
            "Slate",
            "SlateCore",
            "Sockets",
            "Analytics",
            "AnalyticsET",
            "ApplicationCore",
        });

        if (Target.Type != TargetType.Server)
        {
            PublicDependencyModuleNames.AddRange(new string[] { "AppFramework", "RHI", "SlateRHIRenderer", "MoviePlayer" });
        }
        if (Target.Type == TargetType.Editor)
        {
            PublicDependencyModuleNames.AddRange(new string[] { "UnrealEd", "SourceControl", "PropertyEditor" });
        }

        CircularlyReferencedDependentModules.Add("BlueprintContext");

        if (!IsLicenseeBuild())
        {
            PublicDefinitions.Add("WITH_PROFILE=1");
            PublicDefinitions.Add("WITH_SOCIAL=1");

            PublicIncludePathModuleNames.Add("Social");

            PublicDependencyModuleNames.AddRange(
                new string[]
                {
                    "OnlineSubsystemMcp",
                    "McpProfileSys",
                    "UTMcpProfile",
                    "Social",
                }
            );
        }
        else
        {
            PublicDefinitions.Add("WITH_PROFILE=0");
            PublicDefinitions.Add("WITH_SOCIAL=0");

            PublicDependencyModuleNames.AddRange(
                new string[]
                {
                    "GithubStubs",
                }
            );
        }
    }
}
