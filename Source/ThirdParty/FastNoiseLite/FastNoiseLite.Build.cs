// FastNoiseLite (https://github.com/Auburn/FastNoiseLite), MIT license. Header-only module.
using UnrealBuildTool;
using System.IO;

public class FastNoiseLite : ModuleRules
{
	public FastNoiseLite(ReadOnlyTargetRules Target) : base(Target)
	{
		Type = ModuleType.External;
		PublicSystemIncludePaths.Add(Path.Combine(ModuleDirectory, "include"));
	}
}
