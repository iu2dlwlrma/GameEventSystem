using UnrealBuildTool;

public class GameEventNode : ModuleRules
{
	public GameEventNode(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"BlueprintGraph",
				"KismetWidgets"
			});

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"AssetRegistry",
				"Json",
				"KismetCompiler",
				"PropertyEditor",
				"GameEventSystem",
				"UnrealEd",
				"Slate",
				"SlateCore",
				"ToolMenus",
				"InputCore",
				"GraphEditor",
				"EditorWidgets",
				"GameplayTags"
			});
	}
}
