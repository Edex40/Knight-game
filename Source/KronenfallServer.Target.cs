using UnrealBuildTool;
using System.Collections.Generic;

public class KronenfallServerTarget : TargetRules
{
	public KronenfallServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("Kronenfall");
	}
}
