// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

using UnrealBuildTool;

public class BodycamKit : ModuleRules
{
	public BodycamKit(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"AnimGraphRuntime",
			"DeveloperSettings",
			"Mover"
		});
	}
}
