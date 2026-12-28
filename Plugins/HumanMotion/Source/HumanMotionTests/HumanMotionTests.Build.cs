// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

using UnrealBuildTool;

public class HumanMotionTests : ModuleRules
{
	public HumanMotionTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"DeveloperSettings",
			"Engine",
			"HumanMotion",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"EnhancedInput",
			"HumanMotionEditor",
			"InputCore",
			"Json",
			"LevelEditor",
			"PoseSearch",
			"Projects",
			"RenderCore",
			"RHI",
			"Slate",
			"SlateCore",
			"UnrealEd",
		});
	}
}
