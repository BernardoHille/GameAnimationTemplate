// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "BodyControl/HMBodyControlTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMBodyControlTypes)

namespace HumanMotion::BodyControl
{
	EHMBodyRegion GetParent(EHMBodyRegion Region)
	{
		switch (Region)
		{
		case EHMBodyRegion::LeftHand:
			return EHMBodyRegion::LeftArm;
		case EHMBodyRegion::RightHand:
			return EHMBodyRegion::RightArm;
		case EHMBodyRegion::LeftFoot:
			return EHMBodyRegion::LeftLeg;
		case EHMBodyRegion::RightFoot:
			return EHMBodyRegion::RightLeg;
		case EHMBodyRegion::LeftLeg:
		case EHMBodyRegion::RightLeg:
			return EHMBodyRegion::LowerBody;
		case EHMBodyRegion::Head:
		case EHMBodyRegion::LeftArm:
		case EHMBodyRegion::RightArm:
			return EHMBodyRegion::Chest;
		case EHMBodyRegion::Chest:
			return EHMBodyRegion::Spine;
		default:
			return EHMBodyRegion::Root;
		}
	}

	bool Contains(EHMBodyRegion Outer, EHMBodyRegion Inner)
	{
		if (Outer >= EHMBodyRegion::Count || Inner >= EHMBodyRegion::Count)
		{
			return false;
		}
		EHMBodyRegion Region = Inner;
		while (Region != Outer && Region != EHMBodyRegion::Root)
		{
			Region = GetParent(Region);
		}
		return Region == Outer;
	}

	bool Overlaps(EHMBodyRegion A, EHMBodyRegion B)
	{
		return Contains(A, B) || Contains(B, A);
	}

	FString ToString(EHMBodyRegion Region)
	{
		return StaticEnum<EHMBodyRegion>()->GetNameStringByValue(static_cast<int64>(Region));
	}

	FString ToString(EHMBodyControlResult Result)
	{
		return StaticEnum<EHMBodyControlResult>()->GetNameStringByValue(static_cast<int64>(Result));
	}
}
