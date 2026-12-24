// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class UTReplayStreamer : ModuleRules
{
    public UTReplayStreamer(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PrivateIncludePaths.Add("UTReplayStreamer/Private");

        PrivateDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "CoreUObject",
                "Engine",
                "OnlineSubsystem",
                "OnlineSubsystemUtils",
                "Json",
                "HTTP",
                "NetworkReplayStreaming",
                "HttpNetworkReplayStreaming",
                "NullNetworkReplayStreaming",
            } );
    }
}
