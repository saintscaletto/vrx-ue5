// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

using UnrealBuildTool;
using System.Collections.Generic;

public class VRXUE5Target : TargetRules
{
	public VRXUE5Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
		ExtraModuleNames.Add("VRXUE5");
	}
}
