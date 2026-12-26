// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMInteractionSubsystem.h"

#include "Interaction/HMInteractionTargetComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMInteractionSubsystem)

void UHMInteractionSubsystem::Register(UHMInteractionTargetComponent& Target)
{
	Targets.AddUnique(&Target);
	++Revision;
}

void UHMInteractionSubsystem::Unregister(UHMInteractionTargetComponent& Target)
{
	Targets.RemoveAllSwap([&Target](const TWeakObjectPtr<UHMInteractionTargetComponent>& Entry) { return !Entry.IsValid() || Entry.Get() == &Target; });
	++Revision;
}

void UHMInteractionSubsystem::FindNear(const FVector& Location, float Radius, TArray<UHMInteractionTargetComponent*, TInlineAllocator<16>>& OutTargets) const
{
	OutTargets.Reset();
	for (const TWeakObjectPtr<UHMInteractionTargetComponent>& Entry : Targets)
	{
		UHMInteractionTargetComponent* Target = Entry.Get();
		if (Target && FVector::DistSquared(Target->GetComponentLocation(), Location) <= FMath::Square(Radius + Target->GetPointsRadius()))
		{
			OutTargets.Add(Target);
		}
	}
}
