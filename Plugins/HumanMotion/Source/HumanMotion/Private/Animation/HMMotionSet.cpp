// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Animation/HMMotionSet.h"
#include "PoseSearch/PoseSearchDatabase.h"

namespace
{
/** Acima disto quem inverte a direção ainda tem velocidade para frear: uma partida, que começa parada, deixaria o pé para trás. cm/s. */
constexpr float MaxStartPivotSpeed = 90.0f;

/** A situação está ativa neste estado? A ordem das regras é a prioridade: aterrissar vence continuar a passada. */
bool IsActive(EHMMotionSituation Situation, const FHMMotionQuery& Query)
{
	const bool bLanded = Query.bLandedLight || Query.bLandedHeavy;
	switch (Situation)
	{
	case EHMMotionSituation::InAir:
		return Query.bInAir;
	case EHMMotionSituation::LandLight:
		return !Query.bInAir && Query.bLandedLight;
	case EHMMotionSituation::LandHeavy:
		return !Query.bInAir && Query.bLandedHeavy;
	case EHMMotionSituation::Idle:
		return !Query.bInAir && !Query.bMoving && !bLanded && !Query.bTurningInPlace;
	case EHMMotionSituation::TurnInPlace:
		return !Query.bInAir && !Query.bMoving && !bLanded && Query.bTurningInPlace;
	case EHMMotionSituation::Stop:
		return !Query.bInAir && !Query.bMoving && !bLanded;
	case EHMMotionSituation::Start:
		return !Query.bInAir && Query.bMoving && !bLanded && Query.bStarting && !(Query.bPivoting && Query.Speed > MaxStartPivotSpeed);
	case EHMMotionSituation::Loop:
		return !Query.bInAir && Query.bMoving && !bLanded;
	case EHMMotionSituation::Pivot:
		return !Query.bInAir && Query.bMoving && !bLanded && Query.bPivoting;
	case EHMMotionSituation::Spin:
		return !Query.bInAir && Query.bMoving && Query.bSpinning;
	case EHMMotionSituation::FromTraversal:
		return !Query.bInAir && Query.bMoving && !bLanded && Query.bFromTraversal;
	default:
		return false;
	}
}

/** Parado, a marcha não separa bancos: quem escolhe a parada certa é a velocidade restante. */
bool UsesGait(EHMMotionSituation Situation)
{
	switch (Situation)
	{
	case EHMMotionSituation::Idle:
	case EHMMotionSituation::TurnInPlace:
	case EHMMotionSituation::Stop:
	case EHMMotionSituation::InAir:
		return false;
	default:
		return true;
	}
}
}

void UHMMotionSet::Select(const FHMMotionQuery& Query, TArray<UPoseSearchDatabase*>& OutDatabases) const
{
	OutDatabases.Reset();
	if (Query.bStrafing)
	{
		return;
	}
	const uint8 GaitBit = Query.bMoving ? static_cast<uint8>(1 << FMath::Min<uint8>(Query.Gait, 2)) : 8;
	for (const FHMMotionSetEntry& Entry : Entries)
	{
		if (Entry.bCrouching != Query.bCrouching && Entry.Situation != EHMMotionSituation::InAir)
		{
			continue;
		}
		if (Query.Speed < Entry.MinSpeed || Query.Speed >= Entry.MaxSpeed || (Entry.bOnGaitChange && !Query.bGaitChanged))
		{
			continue;
		}
		if (UsesGait(Entry.Situation) && (Entry.GaitMask & GaitBit) == 0)
		{
			continue;
		}
		if (!IsActive(Entry.Situation, Query))
		{
			continue;
		}
		for (UPoseSearchDatabase* Database : Entry.Databases)
		{
			if (Database)
			{
				OutDatabases.AddUnique(Database);
			}
		}
	}
}

EHMMotionSituation UHMMotionSet::FindSituation(const UPoseSearchDatabase* Database) const
{
	if (Database)
	{
		for (const FHMMotionSetEntry& Entry : Entries)
		{
			if (Entry.Databases.Contains(Database))
			{
				return Entry.Situation;
			}
		}
	}
	return EHMMotionSituation::Unknown;
}
