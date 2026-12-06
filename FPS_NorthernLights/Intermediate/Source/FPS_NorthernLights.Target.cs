using UnrealBuildTool;

public class FPS_NorthernLightsTarget : TargetRules
{
	public FPS_NorthernLightsTarget(TargetInfo Target) : base(Target)
	{
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		Type = TargetType.Game;
		ExtraModuleNames.Add("FPS_NorthernLights");
	}
}
