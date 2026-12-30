using UnrealBuildTool;

// The half of Google's libwebp 1.6.0 that reads pictures, for maps in that format, which Unreal cannot read. Unchanged, but for the files left out.
public class WebP : ModuleRules
{
	public WebP(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Off;
		CppCompileWarningSettings.UnsafeTypeCastWarningLevel = WarningLevel.Off;
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "libwebp"));
		PublicDependencyModuleNames.Add("Core");
	}
}
