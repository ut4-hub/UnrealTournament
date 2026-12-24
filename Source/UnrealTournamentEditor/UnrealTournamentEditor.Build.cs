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

        // UE5-PORT(bake): GPULightmass registers shader types from static initialisers, and its
        // .uplugin is Win64-only, so on Linux/Mac it is not loaded at PostConfigInit and is only
        // pulled in late as a link dependency -> every editor start/cook dies on
        // "Assertion failed: GAllowLateShaderRegistration || !AreShaderTypesInitialized()".
        // Matches the 5.8 tree ("gate GPULightmass out of editor build"): the dependency is
        // disabled on ALL platforms and the UTGPUBake commandlet body is compiled out
        // (UT_WITH_GPULIGHTMASS=0, see UTGPUBakeCommandlet.cpp).
        PrivateDefinitions.Add("UT_WITH_GPULIGHTMASS=0");
        // DISABLED-FOR-RELEASE-COOK: PublicDependencyModuleNames.Add("GPULightmass");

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
