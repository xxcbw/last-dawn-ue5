using UnrealBuildTool;
using System.Collections.Generic;

public class LastDawnEditorTarget : TargetRules
{
	public LastDawnEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("LastDawn");
	}
}
