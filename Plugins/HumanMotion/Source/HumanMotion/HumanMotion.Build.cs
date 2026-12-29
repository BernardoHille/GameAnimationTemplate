// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

using UnrealBuildTool;

public class HumanMotion : ModuleRules
{
	public HumanMotion(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"AnimGraphRuntime",
			"Core",
			"CoreUObject",
			"Engine",
			"PoseSearch",
			"UMG",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AnimationCore",
			"BlendStack",
			"EnhancedInput",
			"GameplayTags",
			"ImageCore",
			"InputCore",
			"Json",
			"MotionWarping",
			"RenderCore",
			"RHI",
			"Slate",
			"SlateCore",
		});
	}
}
