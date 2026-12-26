using UnrealBuildTool;

// Plain C++ physics. Only ImpactCoreModule.cpp touches Unreal; CMakeLists.txt builds the rest on its own.
public class ImpactCore : ModuleRules
{
	public ImpactCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		PublicDependencyModuleNames.Add("Core");
	}
}
