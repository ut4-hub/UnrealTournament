// Copyright 1998-2015 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class BlueprintContextEditor : ModuleRules
{
    public BlueprintContextEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange( new string[] {
            "Core",
            "CoreUObject",
            "Engine",
            "Slate",
            "SlateCore",
            "UMG",
            "BlueprintContext",
        } );

        PrivateDependencyModuleNames.AddRange( new string[] {
            "UnrealEd",
            "GraphEditor",
            "KismetCompiler",
            "BlueprintGraph",
            "InputCore",
        } );

        PublicIncludePaths.AddRange( new string[] {
            "BlueprintContextEditor/Public",
        } );

        PrivateIncludePaths.AddRange( new string[] {
            "BlueprintContextEditor/Private",
        } );
    }
}
