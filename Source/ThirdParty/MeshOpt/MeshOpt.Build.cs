// meshoptimizer (https://github.com/zeux/meshoptimizer), MIT license. Prebuilt MeshOpt.lib (x64, /MD, Release).
using UnrealBuildTool;
using System.IO;

public class MeshOpt : ModuleRules
{
	public MeshOpt(ReadOnlyTargetRules Target) : base(Target)
	{
		Type = ModuleType.External;
		PublicSystemIncludePaths.Add(Path.Combine(ModuleDirectory, "include"));
		PublicAdditionalLibraries.Add(Path.Combine(ModuleDirectory, "lib", "Win64", "MeshOpt.lib"));
	}
}
