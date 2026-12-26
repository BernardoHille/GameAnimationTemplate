// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Locomotion/HMLocomotionMath.h"

namespace HumanMotion::LocomotionMathPrivate
{
	/** cm/s². */
	constexpr float Gravity = 980.0f;
	constexpr float WalkingEffort = 0.05f;

	/** Diferença de velocidade entre a cápsula e a animação de parada que ainda se corrige esticando o passo. */
	constexpr float MaxFollowScale = 1.4f;
	/** Correção do atraso de posição ao seguir uma parada. 1/s. */
	constexpr float FollowGain = 6.0f;
	/** Salto da animação, em cm, que não vem de arredondamento nem de oscilação da taxa de quadros. */
	constexpr float FollowJump = 8.0f;
	// Fração da frenagem mínima abaixo da qual a parada da animação está longe demais para o ajuste ajudar.
	constexpr float UnreachableMatch = 0.5f;

	/** Faixa de ângulo em que FHMGaitSettings::PivotDepth entra. Em 90° as animações ainda seguem quase a linha reta; em 135° quase param. */
	constexpr double PivotDepthStart = 80.0;
	constexpr double PivotDepthFull = 135.0;

	/** Duração da inspiração e da pausa, em fração do ciclo. A expiração fica com o resto. */
	constexpr float RestInhale = 0.38f;
	constexpr float EffortInhale = 0.45f;
	constexpr float RestPause = 0.15f;

	/** Dados de fora podem trazer NaN, que passa por qualquer comparação e por Clamp. */
	float Finite(float Value)
	{
		return FMath::IsFinite(Value) ? Value : 0.0f;
	}

	/** Posição de Value entre From e To, 0..1. Faixa vazia vira um degrau em To. */
	float Fraction(float Value, float From, float To)
	{
		if (To <= From)
		{
			return Value >= To ? 1.0f : 0.0f;
		}
		return FMath::Clamp((Value - From) / (To - From), 0.0f, 1.0f);
	}
}

namespace HumanMotion::Locomotion
{
	using namespace HumanMotion::LocomotionMathPrivate;

	double FCriticalSpring::Update(double Target, double Frequency, double DeltaSeconds)
	{
		if (!FMath::IsFinite(Target) || !(Frequency > 0.0) || !(DeltaSeconds > 0.0))
		{
			return Value;
		}
		// Solução fechada de x'' = -w²x - 2wx', com x medido a partir do alvo.
		const double Offset = Value - Target;
		const double Slope = Velocity + Frequency * Offset;
		const double Decay = FMath::Exp(-Frequency * DeltaSeconds);
		Value = Target + (Offset + Slope * DeltaSeconds) * Decay;
		Velocity = (Velocity - Frequency * Slope * DeltaSeconds) * Decay;
		return Value;
	}

	double Smooth(double Current, double Target, double TimeConstant, double DeltaSeconds)
	{
		if (!FMath::IsFinite(Target) || !(DeltaSeconds > 0.0))
		{
			return Current;
		}
		if (!(TimeConstant > 0.0))
		{
			return Target;
		}
		return Target + (Current - Target) * FMath::Exp(-DeltaSeconds / TimeConstant);
	}

	float ShapeInput(float Magnitude, const FHMAnalogSettings& Settings)
	{
		const float Travel = Fraction(Finite(Magnitude), Settings.DeadZone, Settings.Saturation);
		return Travel > 0.0f ? FMath::Pow(Travel, FMath::Max(Settings.Exponent, UE_KINDA_SMALL_NUMBER)) : 0.0f;
	}

	EHMGait FGaitSelector::Update(EHMGait Requested, float Response, const FHMAnalogSettings& Settings, float DeltaSeconds)
	{
		if (!Settings.bEnabled)
		{
			return Requested;
		}
		const float Safe = FMath::Clamp(Finite(Response), 0.0f, 1.0f);
		// Com os limiares invertidos no asset, a marcha alternaria a cada quadro.
		const float Exit = FMath::Min(Settings.RunExit, Settings.RunEnter);
		if (Safe >= Settings.RunEnter || Safe >= 1.0f)
		{
			bRunning = true;
			BelowTime = 0.0f;
		}
		else if (Safe <= 0.0f)
		{
			Reset();
		}
		else if (bRunning && Safe < Exit)
		{
			BelowTime += DeltaSeconds;
			if (BelowTime >= Settings.DownshiftDelay)
			{
				Reset();
			}
		}
		else
		{
			BelowTime = 0.0f;
		}
		return bRunning ? Requested : EHMGait::Walk;
	}

	float GetGaitSpeed(const FHMGaitSettings& Gait, EHMGait GaitType, float Response, const FHMAnalogSettings& Settings, bool bWalkOnly)
	{
		if (!Settings.bEnabled)
		{
			return Gait.Speed;
		}
		// Cada marcha usa só o trecho da resposta em que pode estar ativa, para percorrer a faixa inteira de velocidade.
		const float Exit = FMath::Min(Settings.RunExit, Settings.RunEnter);
		const float Alpha = GaitType == EHMGait::Walk ? Fraction(Finite(Response), 0.0f, bWalkOnly ? 1.0f : Settings.RunEnter)
			: Fraction(Finite(Response), Exit, 1.0f);
		return FMath::Lerp(FMath::Min(Gait.MinSpeed, Gait.Speed), Gait.Speed, Alpha);
	}

	float GetDirectionalScale(const FHMGaitSettings& Gait, float AngleDegrees)
	{
		const float Angle = FMath::Abs(FMath::UnwindDegrees(Finite(AngleDegrees)));
		// Na diagonal da frente ainda são os ciclos para a frente que tocam: a redução só começa depois de 45 graus.
		return Angle <= 90.0f ? FMath::Lerp(1.0f, Gait.LateralSpeedScale, Fraction(Angle, 45.0f, 90.0f))
			: FMath::Lerp(Gait.LateralSpeedScale, Gait.BackwardSpeedScale, Fraction(Angle, 90.0f, 135.0f));
	}

	float GetAcceleration(const FHMGaitSettings& Gait, float Speed)
	{
		return FMath::Lerp(Gait.Acceleration, Gait.AccelerationAtSpeed, Fraction(Finite(Speed), 0.0f, Gait.Speed));
	}

	float GetTurnFriction(const FHMGaitSettings& Gait, float Speed, float AngleDegrees)
	{
		if (Gait.TurnAcceleration <= 0.0f)
		{
			return Gait.GroundFriction;
		}
		const float Angle = FMath::Clamp(FMath::Abs(Finite(AngleDegrees)), 0.0f, 180.0f);
		const float TurnPerFriction = 2.0f * FMath::Max(Finite(Speed), 0.0f) * FMath::Sin(FMath::DegreesToRadians(0.5f * Angle));
		if (TurnPerFriction <= UE_KINDA_SMALL_NUMBER)
		{
			return Gait.GroundFriction;
		}
		return FMath::Min(Gait.GroundFriction, Gait.TurnAcceleration / TurnPerFriction);
	}

	EHMGait FindGaitOfSpeed(const UHMCharacterLocomotionProfile& Profile, float Speed)
	{
		for (const EHMGait Gait : { EHMGait::Walk, EHMGait::Run })
		{
			if (Speed <= Profile.GetGait(Gait).Speed * 1.05f)
			{
				return Gait;
			}
		}
		return EHMGait::Sprint;
	}

	FVector2D StepTurn(const FVector2D& Velocity, const FVector2D& Direction, float Friction, float DeltaSeconds)
	{
		const double Alpha = 1.0 - FMath::Exp(-FMath::Max(Friction, 0.0f) * FMath::Max(DeltaSeconds, 0.0f));
		return FMath::Lerp(Velocity, Direction * Velocity.Size(), Alpha);
	}

	FVector2D StepPivot(const FVector2D& Velocity, const FVector2D& Target, float Deceleration, float Acceleration, float DeltaSeconds)
	{
		const FVector2D Change = Target - Velocity;
		const double Length = Change.Size();
		// Escrito pela afirmativa para que NaN caia na recusa.
		if (!(Length > UE_DOUBLE_KINDA_SMALL_NUMBER && Deceleration > 0.0f && Acceleration > 0.0f && DeltaSeconds > 0.0f))
		{
			return Velocity;
		}
		const FVector2D Direction = Change / Length;
		const double Slowest = FMath::Clamp(-(Velocity | Direction), 0.0, Length);
		const double SlowingTime = Slowest / Deceleration;
		const double Step = DeltaSeconds <= SlowingTime ? Deceleration * DeltaSeconds : Slowest + Acceleration * (DeltaSeconds - SlowingTime);
		return Velocity + Direction * FMath::Min(Step, Length);
	}

	FVector2D GetPivotTurnPoint(const FVector2D& Velocity, const FVector2D& Target, float Depth)
	{
		const FVector2D Change = Target - Velocity;
		const double Length = Change.SizeSquared();
		if (!(Length > UE_DOUBLE_KINDA_SMALL_NUMBER))
		{
			return Velocity;
		}
		const FVector2D Slowest = Velocity + Change * FMath::Clamp(-(Velocity | Change) / Length, 0.0, 1.0);
		const double Cosine = FVector2D::DotProduct(Velocity.GetSafeNormal(), Target.GetSafeNormal());
		const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cosine, -1.0, 1.0)));
		const double Weight = FMath::GetMappedRangeValueClamped(FVector2D(PivotDepthStart, PivotDepthFull), FVector2D(0.0, 1.0), Angle);
		return Slowest * (1.0 - Weight * FMath::Clamp(Finite(Depth), 0.0f, 1.0f));
	}

	FVector2D StepPivotThrough(const FVector2D& Velocity, const FVector2D& TurnPoint, const FVector2D& Target, float Deceleration, float Acceleration, float DeltaSeconds, float& SlowingTime)
	{
		if (!(SlowingTime > 0.0f && Deceleration > 0.0f && DeltaSeconds > 0.0f))
		{
			return StepPivot(Velocity, Target, Deceleration, Acceleration, DeltaSeconds);
		}
		const float Needed = static_cast<float>(FVector2D::Distance(Velocity, TurnPoint)) / Deceleration;
		const float Slowing = FMath::Min3(DeltaSeconds, Needed, SlowingTime);
		SlowingTime = Slowing < DeltaSeconds ? 0.0f : SlowingTime - Slowing;
		const FVector2D Slowed = StepPivot(Velocity, TurnPoint, Deceleration, Deceleration, Slowing);
		return StepPivot(Slowed, Target, Deceleration, Acceleration, DeltaSeconds - Slowing);
	}

	float GetPivotTime(const FVector2D& Velocity, const FVector2D& Target, float Deceleration, float Acceleration)
	{
		const FVector2D Change = Target - Velocity;
		const double Length = Change.Size();
		if (!(Length > UE_DOUBLE_KINDA_SMALL_NUMBER && Deceleration > 0.0f && Acceleration > 0.0f))
		{
			return 0.0f;
		}
		const double Slowest = FMath::Clamp(-(Velocity | Change) / Length, 0.0, Length);
		return static_cast<float>(Slowest / Deceleration + (Length - Slowest) / Acceleration);
	}

	float GetBrakingDeceleration(const UHMCharacterLocomotionProfile& Profile, float Speed)
	{
		const float Safe = Finite(Speed);
		if (Safe <= Profile.Run.Speed)
		{
			return FMath::Lerp(Profile.Walk.BrakingDeceleration, Profile.Run.BrakingDeceleration, Fraction(Safe, Profile.Walk.Speed, Profile.Run.Speed));
		}
		return FMath::Lerp(Profile.Run.BrakingDeceleration, Profile.Sprint.BrakingDeceleration, Fraction(Safe, Profile.Run.Speed, Profile.Sprint.Speed));
	}

	float GetPivotDeceleration(const UHMCharacterLocomotionProfile& Profile, EHMGait Gait, float Speed)
	{
		const FHMGaitSettings& Settings = Profile.GetGait(Gait);
		const float Safe = Finite(Speed);
		if (Settings.PivotDeceleration <= 0.0f || Safe <= Settings.Speed)
		{
			return Settings.PivotDeceleration;
		}
		const float BySpeed = Safe <= Profile.Run.Speed
			? FMath::Lerp(Profile.Walk.PivotDeceleration, Profile.Run.PivotDeceleration, Fraction(Safe, Profile.Walk.Speed, Profile.Run.Speed))
			: FMath::Lerp(Profile.Run.PivotDeceleration, Profile.Sprint.PivotDeceleration, Fraction(Safe, Profile.Run.Speed, Profile.Sprint.Speed));
		return FMath::Max(Settings.PivotDeceleration, BySpeed);
	}

	float GetStopDistance(float Speed, float Deceleration)
	{
		// Escrito pela afirmativa para que NaN caia no zero.
		if (FMath::IsFinite(Speed) && FMath::IsFinite(Deceleration) && Deceleration > 0.0f)
		{
			return FMath::Square(Speed) / (2.0f * Deceleration);
		}
		return 0.0f;
	}

	float GetStrideCommitment(float Traveled)
	{
		// cm. Uma passada de quem sai do repouso andando tem de 40 a 50 cm; antes de um terço dela o pé de trás nem saiu do chão.
		return FMath::SmoothStep(15.0f, 45.0f, Traveled);
	}

	float MatchBraking(float Speed, float Distance, float Base, const FHMBrakingSettings& Settings)
	{
		if (!FMath::IsFinite(Speed) || !FMath::IsFinite(Distance))
		{
			return Base;
		}
		const float Lowest = Base * FMath::Min(Settings.MinMatchScale, 1.0f);
		const float Highest = Base * FMath::Max(Settings.MaxMatchScale, 1.0f);
		if (Distance <= UE_KINDA_SMALL_NUMBER)
		{
			return Highest;
		}
		const float Wanted = FMath::Square(Speed) / (2.0f * Distance);
		if (Wanted < Lowest)
		{
			// Frear no limite só compensa se a parada ainda cair perto da animação. Quando ela anda muito mais do que o corpo pode andar, como
			// depois de um toque curto na entrada, o limite alongaria a parada sem casar nada.
			return FMath::Lerp(Base, Lowest, Fraction(Wanted, UnreachableMatch * Lowest, Lowest));
		}
		return FMath::Min(Wanted, Highest);
	}

	bool FStopFollower::Begin(float Speed, float Remaining, float Step, float Base, const FHMBrakingSettings& Settings, float DeltaSeconds)
	{
		// Escrito pela afirmativa para que NaN caia na recusa.
		if (!(Speed > 0.0f && Remaining > 0.0f && Step > 0.0f && Base > 0.0f && DeltaSeconds > 0.0f))
		{
			return false;
		}
		const float NewScale = Speed * DeltaSeconds / Step;
		const float NewDistance = NewScale * Remaining;
		const float Shortest = GetStopDistance(Speed, Base * FMath::Max(Settings.MaxMatchScale, 1.0f));
		const float Longest = GetStopDistance(Speed, Base * FMath::Min(Settings.MinMatchScale, 1.0f));
		if (!(NewScale <= MaxFollowScale && NewScale >= 1.0f / MaxFollowScale && NewDistance >= Shortest && NewDistance <= Longest))
		{
			return false;
		}
		Scale = NewScale;
		Distance = NewDistance;
		// A animação concentra a frenagem no meio: o pico passa da média, que é o que o perfil limita.
		MaxDeceleration = 2.0f * Base * FMath::Max(Settings.MaxMatchScale, 1.0f);
		ExpectedRemaining = Remaining;
		return true;
	}

	float FStopFollower::Update(float Speed, float Remaining, float Step, float Traveled, float DeltaSeconds)
	{
		if (!(DeltaSeconds > 0.0f))
		{
			return Speed;
		}
		// Atraso da cápsula em relação ao ponto em que a animação está agora.
		const float Lag = Distance - Scale * Finite(Remaining) - Finite(Traveled);
		const float Target = Scale * Finite(Step) / DeltaSeconds + FollowGain * Lag;
		ExpectedRemaining = Finite(Remaining) - Finite(Step);
		return FMath::Clamp(Target, FMath::Max(Speed - MaxDeceleration * DeltaSeconds, 0.0f), Speed);
	}

	bool FStopFollower::IsContinuous(float Remaining) const
	{
		return FMath::Abs(Remaining - ExpectedRemaining) <= FollowJump;
	}

	float GetLeanAngle(float Acceleration, float Scale, float MaxNegative, float MaxPositive)
	{
		const float Angle = FMath::RadiansToDegrees(FMath::Atan(Finite(Acceleration) / Gravity)) * Scale;
		return FMath::Clamp(Angle, -FMath::Max(MaxNegative, 0.0f), FMath::Max(MaxPositive, 0.0f));
	}

	float GetEffortTarget(const UHMCharacterLocomotionProfile& Profile, float Speed)
	{
		const float Top = FMath::Max3(Profile.Walk.Speed, Profile.Run.Speed, Profile.Sprint.Speed);
		if (Top <= 0.0f)
		{
			return 0.0f;
		}
		// O limite protege perfis em que as marchas têm a mesma velocidade: sem ele, não haveria faixa entre andar e correr.
		const float Easy = FMath::Min(Profile.Walk.Speed, 0.4f * Top);
		const float Safe = FMath::Max(Finite(Speed), 0.0f);
		const float Strain = Fraction(Safe, Easy, Top);
		return FMath::Lerp(WalkingEffort * Fraction(Safe, 0.0f, Easy), 1.0f, Strain * FMath::Sqrt(Strain));
	}

	float GetBreathVolume(float Phase, float Effort)
	{
		const float Safe = Finite(Phase);
		const float Cycle = Safe - FMath::FloorToFloat(Safe);
		const float Strain = FMath::Clamp(Finite(Effort), 0.0f, 1.0f);
		const float Inhale = FMath::Lerp(RestInhale, EffortInhale, Strain);
		const float Exhale = 1.0f - Inhale - FMath::Lerp(RestPause, 0.0f, Strain);
		// Meio cosseno em cada trecho: a velocidade é zero nas trocas, como a do ar.
		if (Cycle < Inhale)
		{
			return 0.5f - 0.5f * FMath::Cos(UE_PI * Cycle / Inhale);
		}
		const float Released = Cycle - Inhale;
		return Released < Exhale ? 0.5f + 0.5f * FMath::Cos(UE_PI * Released / Exhale) : 0.0f;
	}
}
