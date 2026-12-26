// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Locomotion/HMPreciseMove.h"

namespace HumanMotion::PreciseMovePrivate
{
	// --- Velocidade. cm, s ---

	/** Passo mais lento que a animação acompanha. Abaixo disto só parando. */
	constexpr double SlowestSpeed = 12.0;
	/** Quem ajusta a posição sai devagar e freia cedo, mesmo podendo mais. */
	constexpr double StartAcceleration = 300.0;
	constexpr double ComfortBraking = 250.0;
	/** Fração da frenagem nominal com que o caminho é planejado: a real pode ser a metade, e ainda precisa sobrar para recuperar um atraso. */
	constexpr double BrakingShare = 0.36;
	/** Atraso esperado entre pedir menos velocidade e o corpo começar a perdê-la, além do próprio quadro. */
	constexpr double ResponseTime = 0.07;
	/** Onde a entrada é solta, antes do ponto. É o meio da faixa entre parar na hora e parar com todo o atraso esperado. */
	constexpr double ReleaseDistance = 0.5;
	/** Mais perto que isto, a direção até o ponto é ruído. */
	constexpr double AimDistance = 4.0;
	/** Mesmo limiar de repouso do componente de locomoção. */
	constexpr double RestSpeed = 5.0;
	/** Quem já se move para outro lado para antes de partir. O ângulo é menor que o de uma virada fechada da locomoção. */
	constexpr double MisalignedSpeed = 25.0;
	const double MisalignedCosine = FMath::Cos(FMath::DegreesToRadians(45.0));

	// --- Giro. graus, s ---

	/** O corpo começa a andar antes de terminar de virar. */
	constexpr double WalkingAngle = 35.0;
	/** Perto da meia-volta os dois lados se equivalem: continua para o que já começou. */
	constexpr double HalfTurn = 150.0;
	/** Diferença entre o giro pedido e o medido que um atraso de alguns quadros não explica. */
	constexpr double YawSlack = 20.0;
	constexpr double YawPrecision = 1.0e-6;

	// --- Desistência ---

	constexpr double StallTime = 0.5;
	/** Avanço que conta como progresso: maior que o ruído da medida, menor que meio segundo no passo mais lento. cm e graus. */
	constexpr double TravelStep = 1.0;
	constexpr double TurnStep = 2.0;
	/** Um quadro muito longo não prova que o corpo está preso. */
	constexpr double MaxStallFrame = 0.1;
	constexpr int32 MaxLegs = 3;

	// --- Escala. cm ---

	constexpr double WeightShiftDistance = 15.0;
	constexpr double SmallStepDistance = 45.0;
	constexpr double ShortWalkDistance = 120.0;

	bool IsUsable(const FHMPreciseMoveSample& Sample)
	{
		return !Sample.Location.ContainsNaN() && !Sample.Velocity.ContainsNaN() && FMath::IsFinite(Sample.Yaw) && FMath::IsFinite(Sample.MaxSpeed)
			&& FMath::IsFinite(Sample.Acceleration) && FMath::IsFinite(Sample.Braking) && Sample.MaxSpeed > 0.0 && Sample.Acceleration > 0.0 && Sample.Braking > 0.0;
	}

	double GetPlannedBraking(const FHMPreciseMoveSample& Sample)
	{
		return FMath::Min(ComfortBraking, BrakingShare * Sample.Braking);
	}

	/**
	 * Um passo do giro mais rápido até parar em Error, sem passar dos limites. Solução exata por trechos: não depende do tamanho do passo.
	 * Devolve o quanto girou.
	 */
	double StepTurn(double Error, double& Rate, double MaxRate, double Acceleration, double DeltaSeconds)
	{
		const double Start = Error;
		double Left = DeltaSeconds;
		// Voltar, acelerar, cruzar e frear, e mais uma vez se a velocidade inicial obriga a passar do alvo.
		for (int32 Piece = 0; Piece < 8 && Left > 0.0; ++Piece)
		{
			if (FMath::Abs(Error) < YawPrecision && FMath::Abs(Rate) < YawPrecision)
			{
				Error = 0.0;
				Rate = 0.0;
				break;
			}
			const double Side = Error != 0.0 ? FMath::Sign(Error) : FMath::Sign(Rate);
			const double Distance = FMath::Abs(Error);
			const double Along = Rate * Side;
			const double StopDistance = FMath::Square(Along) / (2.0 * Acceleration);
			double Change = Acceleration;
			double Time = 0.0;
			if (Along < 0.0)
			{
				Time = -Along / Acceleration;
			}
			else if (StopDistance >= Distance - YawPrecision)
			{
				Change = -Acceleration;
				Time = Along / Acceleration;
			}
			else
			{
				const double Peak = FMath::Sqrt(Acceleration * Distance + 0.5 * FMath::Square(Along));
				if (Along < FMath::Min(Peak, MaxRate) - YawPrecision)
				{
					Time = (FMath::Min(Peak, MaxRate) - Along) / Acceleration;
				}
				else if (Along > MaxRate + YawPrecision)
				{
					Change = -Acceleration;
					Time = (Along - MaxRate) / Acceleration;
				}
				else
				{
					Change = 0.0;
					Time = (Distance - StopDistance) / FMath::Max(Along, YawPrecision);
				}
			}
			const double Step = FMath::Min(Time, Left);
			Error -= Side * (Along * Step + 0.5 * Change * FMath::Square(Step));
			Rate = Side * (Along + Change * Step);
			Left -= Step;
		}
		return Start - Error;
	}
}

const TCHAR* LexToString(EHMPrecisePhase Phase)
{
	switch (Phase)
	{
	case EHMPrecisePhase::Turning: return TEXT("Turning");
	case EHMPrecisePhase::Starting: return TEXT("Starting");
	case EHMPrecisePhase::Moving: return TEXT("Moving");
	case EHMPrecisePhase::Braking: return TEXT("Braking");
	case EHMPrecisePhase::Settling: return TEXT("Settling");
	case EHMPrecisePhase::Done: return TEXT("Done");
	case EHMPrecisePhase::Failed: return TEXT("Failed");
	default: return TEXT("Idle");
	}
}

const TCHAR* LexToString(EHMStepScale Scale)
{
	switch (Scale)
	{
	case EHMStepScale::WeightShift: return TEXT("WeightShift");
	case EHMStepScale::SmallStep: return TEXT("SmallStep");
	case EHMStepScale::ShortWalk: return TEXT("ShortWalk");
	case EHMStepScale::Reposition: return TEXT("Reposition");
	default: return TEXT("PosturalAdjustment");
	}
}

const TCHAR* LexToString(EHMPreciseOutcome Outcome)
{
	switch (Outcome)
	{
	case EHMPreciseOutcome::Arrived: return TEXT("Arrived");
	case EHMPreciseOutcome::Postural: return TEXT("Postural");
	case EHMPreciseOutcome::Blocked: return TEXT("Blocked");
	case EHMPreciseOutcome::TimedOut: return TEXT("TimedOut");
	case EHMPreciseOutcome::Cancelled: return TEXT("Cancelled");
	case EHMPreciseOutcome::Missed: return TEXT("Missed");
	case EHMPreciseOutcome::Invalid: return TEXT("Invalid");
	default: return TEXT("None");
	}
}

EHMStepScale FHMPreciseMove::GetStepScale(double Distance, double PosturalDistance)
{
	using namespace HumanMotion::PreciseMovePrivate;

	if (Distance <= PosturalDistance)
	{
		return EHMStepScale::PosturalAdjustment;
	}
	if (Distance <= WeightShiftDistance)
	{
		return EHMStepScale::WeightShift;
	}
	return Distance <= SmallStepDistance ? EHMStepScale::SmallStep : Distance <= ShortWalkDistance ? EHMStepScale::ShortWalk : EHMStepScale::Reposition;
}

bool FHMPreciseMove::Start(const FHMPreciseMoveRequest& InRequest)
{
	const bool bWasActive = IsActive();
	Result = FHMPreciseMoveResult();
	Ending = EHMPreciseOutcome::None;
	// Escrito pela afirmativa para que NaN caia na recusa.
	const bool bUsable = !InRequest.Location.ContainsNaN() && (!InRequest.Yaw.IsSet() || FMath::IsFinite(InRequest.Yaw.GetValue()))
		&& InRequest.LocationTolerance > 0.0 && InRequest.YawTolerance > 0.0 && InRequest.MaxSpeed > 0.0 && InRequest.TimeLimit > 0.0
		&& InRequest.PosturalDistance >= 0.0 && InRequest.StepDistance >= 0.0 && InRequest.MaxYawRate > 0.0 && InRequest.YawAcceleration > 0.0;
	if (!bUsable)
	{
		if (bWasActive)
		{
			// O deslocamento anterior não vale mais, mas o corpo ainda precisa parar.
			End(EHMPreciseOutcome::Invalid);
		}
		else
		{
			Finish(EHMPreciseOutcome::Invalid);
		}
		return false;
	}
	Request = InRequest;
	bNewRequest = true;
	if (!bWasActive)
	{
		Speed = 0.0;
		Output = FHMPreciseMoveOutput();
		Output.Phase = EHMPrecisePhase::Starting;
	}
	return true;
}

void FHMPreciseMove::Cancel(bool bImmediate)
{
	if (!IsActive())
	{
		return;
	}
	End(EHMPreciseOutcome::Cancelled);
	if (bImmediate)
	{
		Finish(Ending);
	}
}

void FHMPreciseMove::End(EHMPreciseOutcome Outcome)
{
	// Vale o primeiro motivo.
	Ending = Ending == EHMPreciseOutcome::None ? Outcome : Ending;
	Output.Phase = EHMPrecisePhase::Braking;
}

void FHMPreciseMove::Finish(EHMPreciseOutcome Outcome)
{
	Result.Outcome = Outcome;
	Output.Input = FVector2D::ZeroVector;
	Output.YawRate = 0.0;
	Output.StopDistance = 0.0;
	Output.Phase = Outcome == EHMPreciseOutcome::Arrived || Outcome == EHMPreciseOutcome::Postural ? EHMPrecisePhase::Done : EHMPrecisePhase::Failed;
	Speed = 0.0;
}

void FHMPreciseMove::BeginLeg(const FHMPreciseMoveSample& Sample)
{
	using namespace HumanMotion::PreciseMovePrivate;

	const FVector2D Offset = Request.Location - Sample.Location;
	LegDistance = Offset.Size();
	Direction = LegDistance > 0.0 ? Offset / LegDistance : FVector2D::ZeroVector;
	Remaining = LegDistance;
	Speed = FMath::Max(Sample.Velocity | Direction, 0.0);
	// Parado, a postura absorve o que falta. Quem já vem andando para lá, porque o ponto mudou no caminho, só precisa terminar de chegar.
	bReleased = LegDistance <= (Speed > RestSpeed ? Request.LocationTolerance : FMath::Max(Request.PosturalDistance, Request.LocationTolerance));
	bFacesPath = !bReleased && LegDistance > Request.StepDistance;
	// Quem já vem andando para lá se vira sem parar.
	bAwaitsTurn = bFacesPath && Speed < MisalignedSpeed;
	Result.NumLegs += bReleased ? 0 : 1;
	Output.Phase = bReleased ? EHMPrecisePhase::Settling : EHMPrecisePhase::Starting;
	BestRemaining = LegDistance;
	TravelStall = 0.0;
	TurnMark = Sample.Yaw;
	TurnStall = 0.0;
}

bool FHMPreciseMove::GetYawGoal(double& OutYaw) const
{
	if (Ending != EHMPreciseOutcome::None)
	{
		return false;
	}
	// Perto do fim vale a mesma regra das distâncias curtas: dali em diante o corpo pode ir de lado, e chega já virado.
	if (bFacesPath && (!Request.Yaw.IsSet() || Remaining > FMath::Min(Request.StepDistance, 0.5 * LegDistance)))
	{
		OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
		return true;
	}
	OutYaw = Request.Yaw.Get(0.0);
	return Request.Yaw.IsSet();
}

double FHMPreciseMove::PlanSpeed(const FHMPreciseMoveSample& Sample, double DeltaSeconds)
{
	using namespace HumanMotion::PreciseMovePrivate;

	const double Actual = Sample.Velocity.Size();
	if (Actual > MisalignedSpeed && (Sample.Velocity | Direction) < Actual * MisalignedCosine)
	{
		Output.Phase = EHMPrecisePhase::Starting;
		return 0.0;
	}

	const double Left = Remaining - ReleaseDistance;
	const double SlowestStep = SlowestSpeed * DeltaSeconds;
	if (Left < 0.5 * SlowestStep)
	{
		bReleased = true;
		Output.Phase = EHMPrecisePhase::Settling;
		return 0.0;
	}

	// Maior velocidade da qual ainda se para em Left: v²/2a + v·t. O CharacterMovement muda a velocidade antes de mover, então o quadro
	// inteiro entra em t, e o resultado vale para qualquer duração dele.
	const double Braking = GetPlannedBraking(Sample);
	const double Reserve = Braking * (ResponseTime + DeltaSeconds);
	const double Allowed = FMath::Sqrt(FMath::Square(Reserve) + 2.0 * Braking * Left) - Reserve;
	const double Limit = FMath::Min(Request.MaxSpeed, Sample.MaxSpeed);
	const double Reachable = Speed + FMath::Min(StartAcceleration, Sample.Acceleration) * DeltaSeconds;
	// Freando não se volta a acelerar por causa do ruído da medida, só se o ponto ficou mesmo mais longe.
	const bool bKeepsBraking = Output.Phase == EHMPrecisePhase::Braking && Allowed < 1.5 * Speed + RestSpeed;
	if (!bKeepsBraking && Allowed > FMath::Min(Limit, Reachable))
	{
		Output.Phase = Reachable < Limit ? EHMPrecisePhase::Starting : EHMPrecisePhase::Moving;
		return FMath::Min(Limit, Reachable);
	}
	Output.Phase = EHMPrecisePhase::Braking;
	Output.StopDistance = Remaining;
	const double Fastest = FMath::Max(Speed, SlowestSpeed);
	if (Allowed <= SlowestSpeed)
	{
		// Divide o que falta em quadros iguais: um resto menor que o passo do quadro viraria erro de chegada.
		const double Frames = FMath::Max(FMath::CeilToDouble(Left / (Fastest * DeltaSeconds) - 0.01), 1.0);
		return Left / (Frames * DeltaSeconds);
	}
	return FMath::Min(Allowed, bKeepsBraking ? Fastest : Reachable);
}

void FHMPreciseMove::Settle(const FHMPreciseMoveSample& Sample)
{
	using namespace HumanMotion::PreciseMovePrivate;

	if (Sample.Velocity.Size() >= RestSpeed)
	{
		return;
	}
	const double Error = Result.Residual.Size();
	if (Error > FMath::Max(Request.PosturalDistance, Request.LocationTolerance))
	{
		if (Result.NumLegs < MaxLegs)
		{
			BeginLeg(Sample);
		}
		else
		{
			End(EHMPreciseOutcome::Missed);
		}
	}
	else if (Output.YawRate == 0.0 && FMath::Abs(Result.YawError) <= Request.YawTolerance)
	{
		Finish(Error <= Request.LocationTolerance ? EHMPreciseOutcome::Arrived : EHMPreciseOutcome::Postural);
	}
	else if (Result.NumLegs == 0)
	{
		Output.Phase = EHMPrecisePhase::Turning;
	}
}

void FHMPreciseMove::Turn(const FHMPreciseMoveSample& Sample, double DeltaSeconds)
{
	using namespace HumanMotion::PreciseMovePrivate;

	// Um giro que o personagem não executa não pode continuar só aqui.
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Output.Yaw, Sample.Yaw)) > YawSlack + FMath::Abs(Output.YawRate) * DeltaSeconds)
	{
		Output.Yaw = FMath::UnwindDegrees(Sample.Yaw);
	}

	double Goal = 0.0;
	// Sem para onde virar, o giro que houver só para.
	double Error = Output.YawRate * FMath::Abs(Output.YawRate) / (2.0 * Request.YawAcceleration);
	Output.bHasYawGoal = GetYawGoal(Goal);
	if (Output.bHasYawGoal)
	{
		Output.YawGoal = FMath::UnwindDegrees(Goal);
		Error = FMath::FindDeltaAngleDegrees(Output.Yaw, Goal);
		if (Error * Output.YawRate < 0.0 && FMath::Abs(Error) > HalfTurn)
		{
			Error += Error > 0.0 ? -360.0 : 360.0;
		}
		const bool bTurned = FMath::Abs(FMath::FindDeltaAngleDegrees(Sample.Yaw, Goal)) <= Request.YawTolerance;
		if (bTurned || FMath::Abs(FMath::FindDeltaAngleDegrees(TurnMark, Sample.Yaw)) >= TurnStep)
		{
			TurnMark = Sample.Yaw;
			TurnStall = 0.0;
		}
		TurnStall += FMath::Min(DeltaSeconds, MaxStallFrame);
		if (TurnStall >= StallTime && !bTurned)
		{
			End(EHMPreciseOutcome::Blocked);
		}
	}
	Output.Yaw = FMath::UnwindDegrees(Output.Yaw + StepTurn(Error, Output.YawRate, Request.MaxYawRate, Request.YawAcceleration, DeltaSeconds));
}

const FHMPreciseMoveOutput& FHMPreciseMove::Update(const FHMPreciseMoveSample& Sample, double DeltaSeconds)
{
	using namespace HumanMotion::PreciseMovePrivate;

	if (!IsActive() || !(DeltaSeconds > 0.0) || !FMath::IsFinite(DeltaSeconds))
	{
		return Output;
	}
	Result.Time += DeltaSeconds;
	Output.StopDistance = 0.0;
	if (!IsUsable(Sample))
	{
		// Mantém a última saída, que é finita, mas não para sempre: sem medida não há como saber onde parar.
		TravelStall += FMath::Min(DeltaSeconds, MaxStallFrame);
		if (TravelStall >= StallTime)
		{
			Finish(Ending == EHMPreciseOutcome::None ? EHMPreciseOutcome::Blocked : Ending);
		}
		return Output;
	}

	if (bNewRequest)
	{
		bNewRequest = false;
		Output.Yaw = Output.YawRate == 0.0 ? FMath::UnwindDegrees(Sample.Yaw) : Output.Yaw;
		BeginLeg(Sample);
		Output.Scale = GetStepScale(LegDistance, Request.PosturalDistance);
	}

	const FVector2D Offset = Request.Location - Sample.Location;
	Remaining = Offset | Direction;
	if (!bReleased && Remaining > AimDistance)
	{
		Remaining = Offset.Size();
		Direction = Offset / Remaining;
	}
	Result.Residual = Offset;
	Result.YawError = Request.Yaw.IsSet() ? FMath::FindDeltaAngleDegrees(Sample.Yaw, Request.Yaw.GetValue()) : 0.0;
	if (Result.NumLegs > 0)
	{
		Result.Overshoot = FMath::Max(Result.Overshoot, -Remaining);
	}
	if (Result.Time >= Request.TimeLimit)
	{
		End(EHMPreciseOutcome::TimedOut);
	}

	// Um corpo preso não pode acumular velocidade pedida: sairia num salto ao se soltar. A folga cobre o atraso da medida, e a proporção, uma
	// velocidade máxima informada maior que a real.
	const double Slack = StartAcceleration * (2.0 * DeltaSeconds + ResponseTime) + RestSpeed;
	Speed = FMath::Min(Speed, 1.5 * FMath::Max(Sample.Velocity | Direction, 0.0) + Slack);

	double Next = 0.0;
	if (Ending == EHMPreciseOutcome::None && !bReleased)
	{
		double PathYaw = 0.0;
		bAwaitsTurn = bAwaitsTurn && GetYawGoal(PathYaw) && FMath::Abs(FMath::FindDeltaAngleDegrees(Sample.Yaw, PathYaw)) > WalkingAngle;
		if (bAwaitsTurn)
		{
			Output.Phase = EHMPrecisePhase::Turning;
		}
		else
		{
			Next = PlanSpeed(Sample, DeltaSeconds);
		}
		if (Remaining <= BestRemaining - TravelStep || Next <= 0.0)
		{
			BestRemaining = Remaining;
			TravelStall = 0.0;
		}
		TravelStall += FMath::Min(DeltaSeconds, MaxStallFrame);
		if (TravelStall >= StallTime)
		{
			Next = 0.0;
			if (Offset.Size() <= Request.LocationTolerance)
			{
				bReleased = true;
				Output.Phase = EHMPrecisePhase::Settling;
			}
			else
			{
				End(EHMPreciseOutcome::Blocked);
			}
		}
	}
	Turn(Sample, DeltaSeconds);
	if (Ending != EHMPreciseOutcome::None)
	{
		const double Braking = GetPlannedBraking(Sample);
		Next = Speed - Braking * DeltaSeconds;
		Next = Next < SlowestSpeed ? 0.0 : Next;
		Output.StopDistance = FMath::Square(Next) / (2.0 * Braking);
		if (Next == 0.0 && Output.YawRate == 0.0)
		{
			Finish(Ending);
			return Output;
		}
	}
	else if (bReleased)
	{
		Settle(Sample);
	}

	// Quem chega andando em diagonal carrega uma velocidade lateral que o atrito demora a tirar: aponta para o outro lado dela.
	FVector2D Aim = Direction;
	if (Sample.Velocity.Size() > MisalignedSpeed)
	{
		Aim = (Direction * (2.0 * (Sample.Velocity | Direction)) - Sample.Velocity).GetSafeNormal();
	}
	// A magnitude vale para a velocidade máxima e para a aceleração: usa a maior das duas que o quadro precisa.
	const double ForSpeed = Next / Sample.MaxSpeed;
	const double ForAcceleration = Output.Phase == EHMPrecisePhase::Braking ? 0.0 : (Next - Speed) / (Sample.Acceleration * DeltaSeconds);
	Output.Input = Next > 0.0 ? Aim * FMath::Clamp(FMath::Max(ForSpeed, ForAcceleration), 0.0, 1.0) : FVector2D::ZeroVector;
	Speed = Next;
	return Output;
}
