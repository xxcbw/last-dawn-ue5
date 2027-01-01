using UnrealBuildTool;
using System.Collections.Generic;

public class LastDawnTarget : TargetRules
{
	public LastDawnTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("LastDawn");
	}
}
