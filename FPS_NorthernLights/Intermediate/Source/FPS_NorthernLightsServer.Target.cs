using UnrealBuildTool;

public class FPS_NorthernLightsServerTarget : TargetRules
{
	public FPS_NorthernLightsServerTarget(TargetInfo Target) : base(Target)
	{
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		Type = TargetType.Server;
		ExtraModuleNames.Add("FPS_NorthernLights");
	}
}
