using UnrealBuildTool;

// Plain C++ physics. Only ImpactCoreModule.cpp touches Unreal; CMakeLists.txt builds the rest on its own.
public class ImpactCore : ModuleRules
{
	public ImpactCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false; // the files are written to stand alone, and use the same names for different things
		PublicDependencyModuleNames.Add("Core");
		PrivateDependencyModuleNames.Add("Zstd");
	}
}
