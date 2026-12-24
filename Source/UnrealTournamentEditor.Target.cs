// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;
using System.IO;

public class UnrealTournamentEditorTarget : TargetRules
{
	public UnrealTournamentEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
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
			"UnrealTournamentEditor"
		});

		if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			bOverrideBuildEnvironment = true;
			AdditionalCompilerArguments = "-Wno-error -Wno-bitwise-instead-of-logical -Wno-unused-but-set-variable -Wno-ordered-compare-function-pointers -Wno-deprecated-builtins -Wno-c++11-narrowing";
		}
	}
}
