// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
using UnrealBuildTool;

public class IgoultraUniversumEditorTarget : TargetRules
{
	public IgoultraUniversumEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("IgoultraUniversum");
	}
}
