// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Telemetry/HMSkeletonProfile.h"

// Nomes padrão do UE Mannequin (UEFN, Manny e Quinn). Outros esqueletos usam um asset próprio.
UHMSkeletonProfile::UHMSkeletonProfile()
	: RootBone(TEXT("root"))
	, PelvisBone(TEXT("pelvis"))
	, LeftHandBone(TEXT("hand_l"))
	, RightHandBone(TEXT("hand_r"))
{
	LeftLeg.FootBone = TEXT("foot_l");
	LeftLeg.BallBone = TEXT("ball_l");
	LeftLeg.ContactCurve = TEXT("contact_l");
	RightLeg.FootBone = TEXT("foot_r");
	RightLeg.BallBone = TEXT("ball_r");
	RightLeg.ContactCurve = TEXT("contact_r");
}

float UHMSkeletonProfile::NormalizeContact(float RawValue) const
{
	switch (ContactCurveEncoding)
	{
	case EHMContactCurveEncoding::InvertedPercent:
		return FMath::Clamp(1.0f - RawValue * 0.01f, 0.0f, 1.0f);
	case EHMContactCurveEncoding::PlantedIsOne:
	default:
		return FMath::Clamp(RawValue, 0.0f, 1.0f);
	}
}
