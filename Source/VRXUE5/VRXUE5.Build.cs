// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

using UnrealBuildTool;

public class VRXUE5 : ModuleRules
{
	public VRXUE5(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Headers live in feature folders (Water/, Sensors/, ...) rather than a strict
		// Public/Private split, so the module root is an include path.
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Water",
			"GeoReferencing",
			"RenderCore",
			"RHI",
			"Json",
			"JsonUtilities"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"Projects"
		});
	}
}
