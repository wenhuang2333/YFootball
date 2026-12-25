using UnrealBuildTool;
using System.Collections.Generic;

public class YFootball2027UnrealEditorTarget : TargetRules
{
	public YFootball2027UnrealEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("YFootball2027Unreal");
	}
}
