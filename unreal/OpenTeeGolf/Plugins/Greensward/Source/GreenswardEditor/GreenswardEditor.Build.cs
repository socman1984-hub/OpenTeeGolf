// Copyright (c) 2026 the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

using UnrealBuildTool;

public class GreenswardEditor : ModuleRules
{
	public GreenswardEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Greensward" });
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd", "MeshDescription", "StaticMeshDescription", "MaterialEditor",
			"AssetRegistry", "Landscape"
		});
	}
}
