// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMMechanismMotion.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMMechanismMotion)

namespace HumanMotion::MechanismPrivate
{
	/** Passo interno. Um quadro longo é dividido, para uma máquina lenta não mudar até onde a porta vai. s. */
	constexpr double MaxStep = 1.0 / 120.0;
	/** Abaixo disto a peça está parada. Unidade do curso por segundo. */
	constexpr double RestSpeed = 0.6;

	template <typename StepType>
	void Subdivide(double DeltaTime, StepType Step)
	{
		const int32 Num = FMath::Clamp(FMath::CeilToInt32(DeltaTime / MaxStep - UE_DOUBLE_KINDA_SMALL_NUMBER), 1, 60);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Step(DeltaTime / Num);
		}
	}
}

void FHMMechanismMotion::Drive(double Goal, double Speed, double Acceleration, bool bStopAtGoal, double Range, double DeltaTime)
{
	Goal = FMath::Clamp(Goal, 0.0, Range);
	HumanMotion::MechanismPrivate::Subdivide(DeltaTime, [&](double Step)
	{
		const double ToGo = Goal - Position;
		// Quem para na meta freia a tempo com a mesma força com que empurra.
		const double Braked = bStopAtGoal ? FMath::Min(Speed, FMath::Sqrt(2.0 * Acceleration * FMath::Abs(ToGo))) : Speed;
		const double Wanted = FMath::Sign(ToGo) * Braked;
		const double Previous = Velocity;
		Velocity += FMath::Clamp(Wanted - Velocity, -Acceleration * Step, Acceleration * Step);
		double Move = 0.5 * (Previous + Velocity) * Step;
		if (FMath::Abs(Move) >= FMath::Abs(ToGo) && Move * ToGo >= 0.0)
		{
			Move = ToGo;
			Velocity = bStopAtGoal ? 0.0 : Velocity;
		}
		Position = FMath::Clamp(Position + Move, 0.0, Range);
	});
}

bool FHMMechanismMotion::Push(const FHMMechanismSettings& Settings, double Goal, double DeltaTime)
{
	const double Left = Goal - Position;
	const double Direction = FMath::Sign(Left);
	const double Needed = FMath::Min(FMath::Sqrt(2.0 * Settings.Friction * FMath::Abs(Left)), static_cast<double>(Settings.DriveSpeed));
	const double Speed = Velocity * Direction;
	if (Speed >= Needed || DeltaTime <= 0.0)
	{
		return false;
	}
	const double Next = FMath::Min(Speed + Settings.DriveAcceleration * DeltaTime, Needed);
	Position += Direction * 0.5 * (Speed + Next) * DeltaTime;
	Velocity = Direction * Next;
	return true;
}

void FHMMechanismMotion::Coast(const FHMMechanismSettings& Settings, double Range, double DeltaTime)
{
	using namespace HumanMotion::MechanismPrivate;

	Subdivide(DeltaTime, [&](double Step)
	{
		if (Velocity == 0.0)
		{
			return;
		}
		const double Direction = FMath::Sign(Velocity);
		const double ToEnd = FMath::Max(Direction > 0.0 ? Range - Position : Position, UE_DOUBLE_KINDA_SMALL_NUMBER);
		// A frenagem que a faria chegar parada ao batente. Se o atrito já basta, vale ele, e ela para no meio.
		const double Needed = Velocity * Velocity / (2.0 * ToEnd);
		const double Braking = FMath::Clamp(Needed, static_cast<double>(Settings.Friction), FMath::Max<double>(Settings.EndBraking, Settings.Friction));
		const double Speed = FMath::Max(0.0, FMath::Abs(Velocity) - Braking * Step);
		Position += Direction * 0.5 * (FMath::Abs(Velocity) + Speed) * Step;
		Velocity = Speed > RestSpeed ? Direction * Speed : 0.0;
		if (Position <= 0.0 || Position >= Range)
		{
			Position = FMath::Clamp(Position, 0.0, Range);
			const double Back = FMath::Abs(Velocity) * Settings.Bounce;
			Velocity = Back > RestSpeed * 4.0 ? -Direction * Back : 0.0;
		}
	});
}
