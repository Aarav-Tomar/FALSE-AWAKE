using UnrealBuildTool;

public class FPS_NorthernLightsEditorTarget : TargetRules
{
	public FPS_NorthernLightsEditorTarget(TargetInfo Target) : base(Target)
	{
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		Type = TargetType.Editor;
		ExtraModuleNames.Add("FPS_NorthernLights");
	}
}
