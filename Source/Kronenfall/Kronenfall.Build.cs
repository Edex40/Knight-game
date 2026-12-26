using UnrealBuildTool;

public class Kronenfall : ModuleRules
{
	public Kronenfall(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"AIModule",
			"Landscape"
		});

		// Bundled third-party libraries (Source/ThirdParty, prebuilt static libs) and the Effekseer plugin.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"FastNoiseLite",
			"MeshOpt",
			"Ozz",
			"Jolt",
			"Effekseer"
		});

		PublicIncludePaths.Add(ModuleDirectory);
	}
}
