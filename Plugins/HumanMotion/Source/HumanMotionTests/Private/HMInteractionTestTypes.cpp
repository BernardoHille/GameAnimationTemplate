// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMInteractionTestTypes.h"

FString FHMMovementSettings::DescribeChange(const FHMMovementSettings& After) const
{
	TArray<FString> Changes;
	if (FMath::IsNearlyEqual(StairAlpha, After.StairAlpha, 0.01) && !FMath::IsNearlyEqual(MaxWalkSpeed, After.MaxWalkSpeed, 0.5))
	{
		Changes.Add(FString::Printf(TEXT("velocidade máxima %.0f -> %.0f"), MaxWalkSpeed, After.MaxWalkSpeed));
	}
	if (!FMath::IsNearlyEqual(YawRotationRate, After.YawRotationRate, 0.5))
	{
		Changes.Add(FString::Printf(TEXT("rotação %.0f -> %.0f"), YawRotationRate, After.YawRotationRate));
	}
	if (bOrientToMovement != After.bOrientToMovement)
	{
		Changes.Add(TEXT("bOrientRotationToMovement"));
	}
	if (bFollowController != After.bFollowController)
	{
		Changes.Add(TEXT("bUseControllerDesiredRotation"));
	}
	if (bUseControllerYaw != After.bUseControllerYaw)
	{
		Changes.Add(TEXT("bUseControllerRotationYaw"));
	}
	return FString::Join(Changes, TEXT(", "));
}

const FHMInteractionAttempt* FHMInteractionObservation::FindAttempt(const FName Step) const
{
	return Attempts.FindByPredicate([Step](const FHMInteractionAttempt& Attempt) { return Attempt.Step == Step; });
}

const FHMInteractionStepRecord* FHMInteractionObservation::FindStep(const FName Step) const
{
	return Steps.FindByPredicate([Step](const FHMInteractionStepRecord& Record) { return Record.Step == Step; });
}
