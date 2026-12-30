using UnrealBuildTool;
using System.Collections.Generic;

public class ProjectDestructionEditorTarget : TargetRules
{
	public ProjectDestructionEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("ProjectDestruction");
	}
}
