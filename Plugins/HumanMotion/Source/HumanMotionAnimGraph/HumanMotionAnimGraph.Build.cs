// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

using UnrealBuildTool;

/** Nós do editor de Animation Blueprint. UncookedOnly: o jogo empacotado só precisa dos nós de execução, que ficam em HumanMotion. */
public class HumanMotionAnimGraph : ModuleRules
{
	public HumanMotionAnimGraph(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"AnimGraph",
			"AnimGraphRuntime",
			"Core",
			"CoreUObject",
			"Engine",
			"HumanMotion",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"BlueprintGraph",
			"SlateCore",
			"UnrealEd",
		});
	}
}
