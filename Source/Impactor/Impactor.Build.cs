using UnrealBuildTool;

public class Impactor : ModuleRules
{
	public Impactor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false; // as in ImpactCore
		if (Target.Platform == UnrealTargetPlatform.Win64)
			CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off; // there it also minds names that clash with private ones of the engine
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ImpactCore", "ProceduralMeshComponent" });
		PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "AudioMixer", "HTTP", "ImageCore", "ImageWrapper", "RenderCore", "RHI", "Slate", "SlateCore", "SynthBenchmark", "WebP" });
	}
}
