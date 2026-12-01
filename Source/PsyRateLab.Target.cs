using UnrealBuildTool;

public class PsyRateLabTarget : TargetRules
{
	public PsyRateLabTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("PsyRateLab");
	}
}
