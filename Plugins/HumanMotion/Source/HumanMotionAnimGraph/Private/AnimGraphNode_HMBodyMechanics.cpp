// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "AnimGraphNode_HMBodyMechanics.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimGraphNode_HMBodyMechanics)

#define LOCTEXT_NAMESPACE "HumanMotion"

FText UAnimGraphNode_HMBodyMechanics::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return GetControllerDescription();
}

FText UAnimGraphNode_HMBodyMechanics::GetTooltipText() const
{
	return LOCTEXT("BodyMechanicsTooltip", "Corrige postura, inclinação, respiração, pés e regiões controladas, com os dados do componente HM Locomotion do personagem.");
}

FString UAnimGraphNode_HMBodyMechanics::GetNodeCategory() const
{
	return TEXT("HumanMotion");
}

FText UAnimGraphNode_HMBodyMechanics::GetControllerDescription() const
{
	return LOCTEXT("BodyMechanicsTitle", "HM Body Mechanics");
}

#undef LOCTEXT_NAMESPACE
