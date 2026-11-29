// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

using UnrealBuildTool;
using System.Collections.Generic;

public class VRXUE5EditorTarget : TargetRules
{
	public VRXUE5EditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
		ExtraModuleNames.Add("VRXUE5");
	}
}
