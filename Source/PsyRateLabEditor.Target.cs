using UnrealBuildTool;

public class PsyRateLabEditorTarget : TargetRules
{
	public PsyRateLabEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("PsyRateLab");
	}
}
