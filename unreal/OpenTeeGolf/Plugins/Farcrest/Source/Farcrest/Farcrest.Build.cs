// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

using UnrealBuildTool;

public class Farcrest : ModuleRules
{
	public Farcrest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
	}
}