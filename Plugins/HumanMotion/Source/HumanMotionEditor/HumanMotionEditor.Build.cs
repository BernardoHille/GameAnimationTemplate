// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

using UnrealBuildTool;

public class HumanMotionEditor : ModuleRules
{
	public HumanMotionEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AssetRegistry",
			"HumanMotion",
			"LevelEditor",
			"PoseSearch",
			"Slate",
			"SlateCore",
			"ToolMenus",
			"UnrealEd",
		});
	}
}
