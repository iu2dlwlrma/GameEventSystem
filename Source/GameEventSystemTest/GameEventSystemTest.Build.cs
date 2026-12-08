// Copyright LetsGo. All Rights Reserved.

using UnrealBuildTool;

/**
 * GameEventSystemTest 模块构建配置
 * 该模块是GameEventSystem的自动化测试模块，提供全面的单元测试覆盖
 */
public class GameEventSystemTest : ModuleRules
{
	public GameEventSystemTest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"GameplayTags",
				"GameEventSystem"
			});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(
				new string[]
				{
					"GameEventNode",
					"BlueprintGraph",
					"UnrealEd",
					"AutomationController",
					"ToolMenus",
					"AssetRegistry",
					"KismetCompiler"
				});
		}
	}
}
