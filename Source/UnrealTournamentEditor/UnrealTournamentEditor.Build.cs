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
        // plugin declares itself Win64-only and its module registers shader types from static
        // initialisers. Linking it into the Mac editor made every Mac cook die on
        // "Assertion failed: !AreShaderTypesInitialized()" before cooking a single asset,
        // because the module loads after shader types are initialised. Keep it off Mac; the
        // commandlet is compiled out to match (see UTGPUBakeCommandlet.h).
        if (Target.Platform != UnrealTargetPlatform.Mac)
        {
            PublicDependencyModuleNames.Add("GPULightmass");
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
