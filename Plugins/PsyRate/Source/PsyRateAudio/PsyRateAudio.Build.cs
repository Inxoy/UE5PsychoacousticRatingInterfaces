using UnrealBuildTool;

public class PsyRateAudio : ModuleRules
{
	public PsyRateAudio(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "PsyRateCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "OSC", "Networking", "Sockets" });
	}
}
