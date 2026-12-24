// Copyright 1998-2015 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.IO;

public class BlueprintContext : ModuleRules
{
    bool IsLicenseeBuild()
    {
        return !Directory.Exists("Runtime/NotForLicensees");
    }

    public BlueprintContext(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange( new string[] {
            "Core",
            "CoreUObject",
            "Engine",
            "Slate",
            "SlateCore",
            "UMG",
            "UnrealTournament",
            "OnlineSubsystem",
            "GameplayTags",
            "Party"
        });

        if (!IsLicenseeBuild())
        {
            PublicIncludePathModuleNames.Add("Social");

            PublicDependencyModuleNames.AddRange(
                new string[]
                {
                    "McpProfileSys",
                    "Social",
                    "OnlineSubsystemMcp",
                    "GameSubCatalog"
                }
            );
        }

        PrivateDependencyModuleNames.AddRange(new string[] {
            "OnlineSubsystemUtils",
            "InputCore",
            "GameplayAbilities",
            "Qos",
            "Json",
        } );

        PublicIncludePaths.AddRange( new string[] {
            "BlueprintContext/Public",
        } );

        PrivateIncludePaths.AddRange( new string[] {
            "BlueprintContext/Private",
        } );
    }
}
