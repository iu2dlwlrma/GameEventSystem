using UnrealBuildTool;

/// GameEventSystem 插件内运行时 3D 交互演示与打包验证模块
public class GameEventShowcase : ModuleRules
{
	public GameEventShowcase(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"GameplayTags",
			"UMG",
			"Slate",
			"SlateCore",
			"GameEventSystem"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"GameEventNode",
				"BlueprintGraph",
				"UnrealEd",
				"Kismet",
				"KismetCompiler",
				"UMGEditor",
				"AssetTools"
			});
		}
	}
}
