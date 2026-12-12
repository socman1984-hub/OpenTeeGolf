using UnrealBuildTool;

// The launch monitors: OpenConnect and Mevo+ sockets, JSON, FRP WebSockets; the Mevo+ camera's JPEG
// pictures (ImageWrapper); a webcam for the swing replay (Media Foundation, Windows). See ../../README.md
public class OTGLaunchMonitor : ModuleRules
{
	public OTGLaunchMonitor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Sockets", "Networking", "Json", "WebSockets", "ImageWrapper" });
		if (Target.Platform == UnrealTargetPlatform.Win64)
			PublicSystemLibraries.AddRange(new string[] { "mfplat.lib", "mf.lib", "mfreadwrite.lib", "mfuuid.lib", "ole32.lib" });
	}
}
