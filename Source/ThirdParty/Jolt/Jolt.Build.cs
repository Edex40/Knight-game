// Jolt Physics (https://github.com/jrouwe/JoltPhysics), MIT license. Prebuilt Jolt.lib (x64, /MD, Release).
using UnrealBuildTool;
using System.IO;

public class Jolt : ModuleRules
{
	public Jolt(ReadOnlyTargetRules Target) : base(Target)
	{
		Type = ModuleType.External;
		PublicSystemIncludePaths.Add(Path.Combine(ModuleDirectory, "include"));
		PublicAdditionalLibraries.Add(Path.Combine(ModuleDirectory, "lib", "Win64", "Jolt.lib"));
		// Core.h detects the platform and instruction set itself; do not define JPH_PLATFORM_WINDOWS here (macro redefinition warning).
		PublicDefinitions.Add("NOMINMAX");
		PublicDefinitions.Add("_CRT_SECURE_NO_WARNINGS");
	}
}
