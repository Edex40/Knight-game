// ozz-animation (https://github.com/guillaumeblanc/ozz-animation), MIT license. Prebuilt ozz.lib (x64, /MD, Release): base + animation runtime + animation offline.
using UnrealBuildTool;
using System.IO;

public class Ozz : ModuleRules
{
	public Ozz(ReadOnlyTargetRules Target) : base(Target)
	{
		Type = ModuleType.External;
		PublicSystemIncludePaths.Add(Path.Combine(ModuleDirectory, "include"));
		PublicAdditionalLibraries.Add(Path.Combine(ModuleDirectory, "lib", "Win64", "ozz.lib"));
	}
}
