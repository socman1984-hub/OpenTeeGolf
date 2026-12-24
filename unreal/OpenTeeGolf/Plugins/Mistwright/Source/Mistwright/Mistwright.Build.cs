// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).
using UnrealBuildTool;

public class Mistwright : ModuleRules
{
	public Mistwright(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI" });
	}
}
