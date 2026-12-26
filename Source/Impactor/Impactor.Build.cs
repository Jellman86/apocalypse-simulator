using UnrealBuildTool;

public class Impactor : ModuleRules
{
	public Impactor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ImpactCore", "ProceduralMeshComponent" });
		PrivateDependencyModuleNames.AddRange(new[] { "Slate", "SlateCore" });
	}
}
