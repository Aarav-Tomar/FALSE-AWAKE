using UnrealBuildTool;

public class FPS_NorthernLightsClientTarget : TargetRules
{
	public FPS_NorthernLightsClientTarget(TargetInfo Target) : base(Target)
	{
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		Type = TargetType.Client;
		ExtraModuleNames.Add("FPS_NorthernLights");
	}
}
