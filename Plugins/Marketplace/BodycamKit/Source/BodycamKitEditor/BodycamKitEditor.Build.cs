// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

using UnrealBuildTool;

public class BodycamKitEditor : ModuleRules
{
	public BodycamKitEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"BodycamKit",
			"AnimGraph",
			"AnimGraphRuntime"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AssetRegistry",
			"BlueprintGraph",
			"DeveloperSettings",
			"DeveloperToolSettings",
			"Kismet",
			"UnrealEd"
		});
	}
}
