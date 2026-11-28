// Copyright __PUBLISHER__. All Rights Reserved.

using UnrealBuildTool;

public class FarcrestEditor : ModuleRules
{
	public FarcrestEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Farcrest" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MeshDescription", "StaticMeshDescription", "MaterialEditor", "AssetRegistry" });
	}
}