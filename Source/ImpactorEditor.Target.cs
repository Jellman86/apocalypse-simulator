using UnrealBuildTool;

public class ImpactorEditorTarget : TargetRules
{
	public ImpactorEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new[] { "ImpactCore", "Impactor" });
	}
}
