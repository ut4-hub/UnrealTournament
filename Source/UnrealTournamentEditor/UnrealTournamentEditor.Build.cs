// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.IO;

public class UnrealTournamentEditor : ModuleRules
{
    bool IsLicenseeBuild()
    {
        return !Directory.Exists("Runtime/NotForLicensees");
    }

    public UnrealTournamentEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        bUseUnity = false;
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;


        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "Engine",
            "InputCore",
            "UnrealEd",
            "Slate",
            "SlateCore",
            "SlateRHIRenderer",
            "UnrealTournament",
            "OnlineSubsystem",
            "OnlineSubsystemUtils",
            "BlueprintContext",
            "BlueprintContextEditor",
            "PakFile",
            "PerfCounters",
            "UMG",
            "RenderCore",
            "RHI"
        });

        // UE5-PORT(bake): GPULightmass drives -run=UTGPUBake on the Linux bake host, but the
        // module registers shader types from static initialisers. Linking it into the editor
        // module makes every cook die on "Assertion failed: !AreShaderTypesInitialized()"
        // before cooking a single asset, because the module loads after shader types are
        // initialised. This killed Mac cooks first and then Windows cooks (2026-08-02, once a
        // fresh Win64 editor link actually pulled the DLL in). Keep it Linux-bake-host only;
        // the commandlet is compiled out to match (see UTGPUBakeCommandlet.cpp).
        if (Target.Platform != UnrealTargetPlatform.Mac && Target.Platform != UnrealTargetPlatform.Win64 && Target.Platform != UnrealTargetPlatform.Linux)
        {
            // DISABLED-FOR-RELEASE-COOK: PublicDependencyModuleNames.Add("GPULightmass");
        }

        if (!IsLicenseeBuild())
        {
            PublicDependencyModuleNames.AddRange(
                new string[]
                {
                    "McpProfileSys",
                    "GameSubCatalog",
                    "GameSubCatalogEditor",
                    "UTMcpProfile",
                    "LootTables",
                }
            );
        }
        else
        {
            PublicDependencyModuleNames.AddRange(
                new string[]
                {
                    "GithubStubs",
                }
            );
        }
    }
}
