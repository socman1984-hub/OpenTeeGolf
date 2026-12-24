// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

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