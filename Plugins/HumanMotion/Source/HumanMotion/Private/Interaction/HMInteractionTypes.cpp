// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMInteractionTypes.h"

#include "GameFramework/Actor.h"
#include "Interaction/HMInteractionTargetComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMInteractionTypes)

FString FHMInteractionPointRef::Describe() const
{
	const UHMInteractionTargetComponent* Component = Target.Get();
	const AActor* Owner = Component ? Component->GetOwner() : nullptr;
	if (!Owner)
	{
		return IsSet() ? FString::Printf(TEXT("(destruído)/%s"), *Point.ToString()) : FString(TEXT("-"));
	}
	return FString::Printf(TEXT("%s/%s"), *Owner->GetActorNameOrLabel(), *Point.ToString());
}

FHMReachGoal FHMInteractionPointState::MakeGoal() const
{
	FHMReachGoal Goal;
	Goal.Location = World.GetLocation();
	Goal.Normal = Point.bUseNormal ? World.GetUnitAxis(EAxis::Z) : FVector::ZeroVector;
	Goal.Fingers = Point.bUseFingers ? World.GetUnitAxis(EAxis::X) : FVector::ZeroVector;
	Goal.Contact = Point.Contact;
	Goal.Grip = Point.Grip;
	return Goal;
}
