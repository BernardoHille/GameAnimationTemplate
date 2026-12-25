// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

using UnrealBuildTool;

public class HumanMotion : ModuleRules
{
	public HumanMotion(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AnimGraphRuntime",
			"BlendStack",
			"EnhancedInput",
			"GameplayTags",
			"InputCore",
			"Json",
			"PoseSearch",
			"RenderCore",
			"RHI",
			"Slate",
			"SlateCore",
		});
	}
}
