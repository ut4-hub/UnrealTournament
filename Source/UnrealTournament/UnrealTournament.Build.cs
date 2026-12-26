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
        });

        // UE5-PORT-DEFERRED(modular-export): UTReplayStreamer subclasses
        // FHttpNetworkReplayStreamer, which HttpNetworkReplayStreaming.h:215 declares
        // WITHOUT an export macro. Monolithic targets (game/server) link fine; the
        // MODULAR editor target cannot import the vtable/methods across the .so
        // boundary. Excluded from editor builds until UTReplayStreamer is
        // reimplemented directly on INetworkReplayStreamer. Same mechanism as the
        // PARTY_API issue fixed in Compat/Party*.h - any UT subclass of a
        // non-exported engine class will only fail in modular builds.
        if (Target.Type != TargetType.Editor)
        {
            DynamicallyLoadedModuleNames.AddRange(
                new string[] {
                    "UTReplayStreamer",
                }
            );
        }

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "CoreOnline",  // FUniqueNetIdWrapper::ToString (COREONLINE_API) - modular link
            "NetCore",     // FNetPropertyConditionManager (NETCORE_API) - modular link
            "Engine",
            "CascadeRuntime",         // UE5.9: Cascade runtime moved from Engine to Engine/Plugins/FX/Cascade
            "CascadeVertexFactories",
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
            "EngineCameras",  // ULegacyCameraShake moved here in UE5 (Plugins/Cameras/EngineCameras, Shakes/LegacyCameraShake.h)
            "PakFile",
            "BuildSettings",
            "UnrealTournamentFullScreenMovie",
            "PhysicsCore"
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
                // UE5 port: our clean-room OSS shim vs UT4MasterServer. Hard
                // dependency so its module (and platform-service factory) always loads.
                "OnlineSubsystemUT",
                // UE5 port: use the engine SQLite instead of UT4's vendored copy —
                // both defined sqlite3_* and collided in the monolithic client link.
                "SQLiteCore",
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

        // TEST ONLY: voice test console commands (Private/Automation/UTVoiceTestCommands.cpp). Off unless
        // the build environment sets UT_VOICE_TEST_CAPTURE=1; no release script sets it.
        PrivateDefinitions.Add(
            System.Environment.GetEnvironmentVariable("UT_VOICE_TEST_CAPTURE") == "1"
                ? "UT_VOICE_TEST_CAPTURE=1"
                : "UT_VOICE_TEST_CAPTURE=0");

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
