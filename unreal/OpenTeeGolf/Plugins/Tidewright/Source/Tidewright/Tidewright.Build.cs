// Copyright (c) 2026 the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

using UnrealBuildTool;

public class Tidewright : ModuleRules
{
	public Tidewright(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"ProceduralMeshComponent",
			"Niagara",
			"NiagaraCore",
			"VectorVM"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"RenderCore",
			"RHI"
		});
	}
}
