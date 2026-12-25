using UnrealBuildTool;
using System.Collections.Generic;

public class YFootball2027UnrealTarget : TargetRules
{
	public YFootball2027UnrealTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("YFootball2027Unreal");
	}
}
