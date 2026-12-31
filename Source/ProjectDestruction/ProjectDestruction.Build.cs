using UnrealBuildTool;

public class ProjectDestruction : ModuleRules
{
	public ProjectDestruction(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"UMG",
			"Slate",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"RenderCore",
			"PhysicsCore",
			"Niagara"
		});

		// Allows includes such as "Movement/PDCharacter.h" from any module folder.
		PublicIncludePaths.Add(ModuleDirectory);
	}
}
