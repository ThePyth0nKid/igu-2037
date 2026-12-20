// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
using UnrealBuildTool;

public class IgoultraUniversum : ModuleRules
{
	public IgoultraUniversum(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput" });
		PrivateDependencyModuleNames.AddRange(new string[] { "AnimationCore", "ApplicationCore", "Json", "RenderCore", "RHI" });
	}
}
