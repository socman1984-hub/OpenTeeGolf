using UnrealBuildTool;

// The game: rounds of golf on course packs built from OpenTeeGolf's web version (see unreal/README.md)
public class OpenTeeGolf : ModuleRules
{
	public OpenTeeGolf(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		RuntimeDependencies.Add("$(ProjectDir)/MenuArt/...", StagedFileType.UFS);
		// (the ball's recorded sounds: OTGBallRecordings.cpp)
		RuntimeDependencies.Add("$(ProjectDir)/BallSounds/...", StagedFileType.UFS);
		// (every header by its folder - "Round/OTGRound.h", "UI/SOTGHud.h" - public or private; see README.md)
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "Private"));
		// (clang - the Linux build - stops on two things MSVC never sees: "find the first one" loops,
		// for (It...) { return *It; }, and the round's Res, which GENERATED_BODY's serializer shadows)
		CppCompileWarningSettings.UnreachableCodeWarningLevel = WarningLevel.Warning;
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Warning;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "DeveloperSettings" });
		// (the project's own plugins: the ball physics and the launch monitors - Plugins/OTGBallPhysics,
		// Plugins/OTGLaunchMonitor. Public: the round's header uses their types)
		PublicDependencyModuleNames.AddRange(new string[] { "OTGBallPhysics", "OTGLaunchMonitor" });
		// (and the small pieces anyone can take: Plugins/OTGUiKit, OTGMinimap, OTGWindIndicator, OTGWeatherSound, OTGGlb, OTGShotTracer)
		PrivateDependencyModuleNames.AddRange(new string[] { "OTGUiKit", "OTGMinimap", "OTGWindIndicator", "OTGWeatherSound", "OTGGlb", "OTGShotTracer" });
		// (the course helper's sockets, JSON, the course pictures and meshes)
		PrivateDependencyModuleNames.AddRange(new string[] { "Sockets", "Networking", "Json", "WebSockets", "ImageWrapper", "MeshDescription", "StaticMeshDescription" });
		// (the round: the tracer, the HUD)
		PrivateDependencyModuleNames.AddRange(new string[] { "ProceduralMeshComponent", "Slate", "SlateCore", "ApplicationCore", "JsonUtilities", "HTTP", "EngineSettings", "RenderCore", "RHI" });
		// (the loading screen kept moving while a course's build step holds the game thread: SOTGLoading)
		PrivateDependencyModuleNames.AddRange(new string[] { "MoviePlayer" });
		// (the weather's sound, made as it plays: OTGWeatherSound)
		PrivateDependencyModuleNames.AddRange(new string[] { "AudioExtensions" });
		// (the caddie's microphone: OTGRoundCaddieTalk.cpp - the engine's AudioCapture plugin behind it)
		PrivateDependencyModuleNames.AddRange(new string[] { "AudioCaptureCore" });
		// (the speakers the game plays through, picked in Settings: OTGAudioDevices.cpp)
		PrivateDependencyModuleNames.AddRange(new string[] { "AudioMixer", "AudioMixerCore" });
		// (the sky, the time of day and the weather's look: the Meridian Sky plugin - OTGSky.cpp. The
		// Greensward plugin's grass mats need no code: OTGGrass loads them by path)
		PrivateDependencyModuleNames.AddRange(new string[] { "MeridianSky" });
		// (the ground mist at dawn, in fog and rain: the Mistwright plugin - OTGMist.cpp)
		PrivateDependencyModuleNames.AddRange(new string[] { "Mistwright" });
		// (the ponds, lakes, rivers and sea: the Tidewright Water plugin - OTGWater.cpp)
		PrivateDependencyModuleNames.AddRange(new string[] { "Tidewright", "ProceduralMeshComponent" });
		// (the splash a ball throws up: NS_WaterSplash - OTGRoundExtras.cpp)
		PrivateDependencyModuleNames.AddRange(new string[] { "Niagara" });
		// (the houses round the course: the Hearthline Homes plugin - OTGHouses.cpp - its houses made static meshes here)
		PrivateDependencyModuleNames.AddRange(new string[] { "HearthlineHomes", "GeometryCore", "GeometryFramework" });
		// (the mountains on the horizon: the Farcrest plugin's backdrop ring - OTGCourseMountains.cpp)
		PrivateDependencyModuleNames.AddRange(new string[] { "Farcrest" });
	}
}
