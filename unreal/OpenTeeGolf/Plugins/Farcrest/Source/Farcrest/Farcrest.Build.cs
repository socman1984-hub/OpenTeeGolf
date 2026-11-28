// Copyright __PUBLISHER__. All Rights Reserved.

using UnrealBuildTool;

public class Farcrest : ModuleRules
{
	public Farcrest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
	}
}