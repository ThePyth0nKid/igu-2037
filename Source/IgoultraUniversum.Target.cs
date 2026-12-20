// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
using UnrealBuildTool;

public class IgoultraUniversumTarget : TargetRules
{
	public IgoultraUniversumTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("IgoultraUniversum");
	}
}
