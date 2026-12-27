using UnrealBuildTool;

public class Impactor : ModuleRules
{
	public Impactor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false; // as in ImpactCore
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ImpactCore", "ProceduralMeshComponent" });
		PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "HTTP", "ImageCore", "ImageWrapper", "Slate", "SlateCore" });
	}
}
