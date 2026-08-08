// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;
using System.IO;

public class UnrealTournamentTarget : TargetRules
{
	public UnrealTournamentTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V2;
		// UE 5.8 removed C++17: CppStandardVersion.Minimum = Cpp20
		// (5.6 had Minimum = Cpp17). Set the standard explicitly rather than
		// bumping DefaultBuildSettings, which would also escalate the V4-V7
		// warning levels to errors.
		CppStandard = CppStandardVersion.Cpp20;
		// UT4 changes engine-level settings (logging/checks in Shipping), so it
		// cannot share build products with UnrealGame under an Installed Build.
		BuildEnvironment = TargetBuildEnvironment.Unique;

		ExtraModuleNames.AddRange(new string[] {
			"UnrealTournament",
			"UnrealTournamentFullScreenMovie"
		});

		bUseLoggingInShipping = true;
		bUseChecksInShipping = true;

		// UE5-PORT(memory): compile the Low Level Memory tracker OUT of the client.
		// In Development builds LLM tracks from process start until Engine::Init parses the
		// command line, which (a) reserves tens of GB of VIRTUAL address space that reads as
		// a "70GB leak" in Activity Monitor, and (b) has a startup race in
		// FLLMTracker::PopTag (ProcessCommandLineInner) that intermittently crashes the
		// client on launch. There is no ini switch and -noLLM still runs the racy path, so
		// disable it at compile time. Takes effect on the NEXT client binary build.
		GlobalDefinitions.Add("LLM_ENABLED_IN_CONFIG=0");

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			// UT4 is old (UE4.15-era) code with many MSVC warnings (C4458 shadow,
			// C4800 implicit-bool, C4834 nodiscard, C4996 deprecations) that
			// clang/Linux/Mac don't flag. Disable them outright (/wd) - more
			// reliable than /WX-, which UBT's per-warning /we flags override.
			bOverrideBuildEnvironment = true;
			AdditionalCompilerArguments = "/wd4458 /wd4459 /wd4456 /wd4457 /wd4800 /wd4834 /wd4996 /wd4996 /WX-";
			ShadowVariableWarningLevel = WarningLevel.Off;
		}

		if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			bOverrideBuildEnvironment = true;
			AdditionalCompilerArguments = "-Wno-error -Wno-bitwise-instead-of-logical -Wno-unused-but-set-variable -Wno-ordered-compare-function-pointers -Wno-deprecated-builtins";

			// CEF3 (Chromium Embedded Framework) has no ARM64 Mac binaries
			if (Target.Architectures.Contains(UnrealArch.Arm64))
			{
				bCompileCEF3 = false;
			}
		}
	}
}
