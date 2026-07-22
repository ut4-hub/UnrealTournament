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
            "GPULightmass",
            "RenderCore",
            "RHI"
        });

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
