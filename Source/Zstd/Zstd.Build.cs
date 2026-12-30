using UnrealBuildTool;

// Zstandard 1.5.7 (single-file amalgamation), for compressed baked and cached simulations.
public class Zstd : ModuleRules
{
	public Zstd(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.UnsafeTypeCastWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.UnreachableCodeWarningLevel = WarningLevel.Off;
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "zstd"));
		PublicDependencyModuleNames.Add("Core");
	}
}
