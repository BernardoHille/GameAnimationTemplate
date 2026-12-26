// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMReachMeasures.h"

#include "Telemetry/HMStatistics.h"

namespace HumanMotion::ReachMeasuresPrivate
{
	// --- Alcance óbvio: o que qualquer adulto em pé faz sem esforço ---
	/** Inclinação do tronco pelo quadril, sem a coluna ajudar. graus. */
	constexpr double EasyLean = 45.0;
	constexpr double LeanStep = 5.0;
	/** Quanto o quadril desce dobrando os joelhos. cm. */
	constexpr double EasyDrop = 20.0;
	constexpr double DropStep = 5.0;
	/** O braço ainda bem dobrado: longe de qualquer limite de extensão. */
	constexpr double EasyExtension = 0.9;
	/** Mais perto que isto do ombro, a mão não tem por onde chegar. cm. */
	constexpr double MinShoulderDistance = 15.0;
	/** Mais perto que isto dos pés, o alvo está dentro do espaço do corpo. cm. */
	constexpr double MinStandingDistance = 25.0;
	/** Desvio lateral que o braço cobre sem torcer o tronco. graus. */
	constexpr double EasyBearing = 50.0;
	/** Quanto a mão passa para o lado do outro braço sem que o corpo atrapalhe. cm. */
	constexpr double EasyCrossing = 15.0;
	constexpr double TravelStep = 5.0;

	// --- Impossível: nem com o corpo esticado em linha reta até o alvo ---
	/** Quanto o quadril avança com os pés no lugar antes de o corpo cair. cm. */
	constexpr double MaxHipShift = 20.0;
	/** Agachado até o fim. cm. */
	constexpr double MaxHipDrop = 60.0;
	/** O ombro sai do lugar com a clavícula. cm. */
	constexpr double MaxShoulderShift = 5.0;

	/** Abaixo deste seno do ângulo do cotovelo, o plano do braço é só ruído. */
	constexpr double MinElbowSine = 0.15;
	/** Num quadro mais longo que este, a chegada e a partida de um gesto rápido cabem num quadro só e parecem salto. s. */
	constexpr double MaxJumpFrame = 0.021;
	/** Parado, a cápsula não se move nada; acima disto o personagem saiu andando. cm/s. */
	constexpr double StandingSpeed = 1.0;

	bool IsAllowed(const EHMHandRule Rule, const int32 Side)
	{
		return !(Rule == EHMHandRule::OnlyLeft && Side == 1) && !(Rule == EHMHandRule::OnlyRight && Side == 0);
	}

	FVector GetArmPlane(const FHMReachSample& Sample, const int32 Side, double& OutSine)
	{
		const FVector Upper = (Sample.Elbows[Side] - Sample.Shoulders[Side]).GetSafeNormal();
		const FVector Lower = (Sample.Wrists[Side] - Sample.Elbows[Side]).GetSafeNormal();
		const FVector Normal = Upper ^ Lower;
		OutSine = Normal.Size();
		return Normal.GetSafeNormal();
	}

	/**
	 * Graus que a canela tomba sobre o pé. Do tornozelo à bola a linha já desce com o pé inteiro no chão: Planted, em que ele está assim, diz
	 * quanto.
	 */
	double GetAnkleBend(const FHMReachSample& Sample, const FHMReachSample& Planted, const int32 Side)
	{
		const FVector Flat = Planted.Balls[Side] - Planted.Feet[Side];
		const FVector Foot = (Sample.Balls[Side] - Sample.Feet[Side]).GetSafeNormal();
		const FVector Shin = (Sample.Knees[Side] - Sample.Feet[Side]).GetSafeNormal();
		return 90.0 + FMath::RadiansToDegrees(FMath::Atan2(-Flat.Z, Flat.Size2D()) - FMath::Acos(FMath::Clamp(Foot | Shin, -1.0, 1.0)));
	}

	void Raise(TOptional<double>& Value, const double Candidate)
	{
		// Um valor que não é número fica: FMath::Max o esqueceria no quadro seguinte, e a verificação aprovaria.
		if (!Value.IsSet() || (FMath::IsFinite(Value.GetValue()) && !(Candidate <= Value.GetValue())))
		{
			Value = Candidate;
		}
	}
}

namespace HumanMotion::ReachMeasures
{
	using namespace HumanMotion::ReachMeasuresPrivate;

	EVerdict JudgeReach(const FHMInteractionAttempt& Attempt)
	{
		const FHMStandingBody& Body = Attempt.Body;
		if (!Body.bValid || !Attempt.bHasGoal || Attempt.Goal.ContainsNaN())
		{
			return EVerdict::Undecided;
		}
		const FVector ToGoal = Attempt.Goal - Body.Feet;
		const double Distance = ToGoal.Size2D();
		const FVector Direction = Distance > 1.0 ? ToGoal.GetSafeNormal2D() : Body.Forward;
		const double Contact = Attempt.bFingertips ? Body.FingertipLength : Body.PalmLength;

		double Trunk = 0.0;
		double Arm = 0.0;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (IsAllowed(Attempt.Options.Hand, Side))
			{
				Trunk = FMath::Max(Trunk, FVector::Dist(Body.Hip, Body.Shoulders[Side]));
				Arm = FMath::Max(Arm, Body.ArmLength[Side]);
			}
		}
		const double Below = FMath::Max(0.0, Body.Hip.Z - MaxHipDrop - Attempt.Goal.Z);
		const double Above = FMath::Max(0.0, Attempt.Goal.Z - Body.Hip.Z);
		if (FMath::Sqrt(FMath::Square(FMath::Max(0.0, Distance - Attempt.Travel - MaxHipShift)) + FMath::Square(Below + Above)) > Trunk + Arm + Contact + MaxShoulderShift)
		{
			return EVerdict::Unreachable;
		}

		const FVector Up = FVector::UpVector;
		const double Bearing = FMath::RadiansToDegrees(FMath::Atan2((Body.Forward ^ Direction) | Up, Body.Forward | Direction));
		const double Residual = FMath::Sign(Bearing) * FMath::Max(0.0, FMath::Abs(Bearing) - Attempt.Turn);
		if (FMath::Abs(Residual) > EasyBearing)
		{
			return EVerdict::Undecided;
		}
		const FQuat Turned(Up, FMath::DegreesToRadians(Bearing - Residual));
		const FVector Right = Turned.RotateVector(Up ^ Body.Forward);
		const FVector LeanAxis = Up ^ Direction;
		// A chegada nem sempre é um múltiplo do passo: o último deslocamento é o permitido por inteiro.
		const int32 NumMoves = FMath::CeilToInt32(FMath::Max(0.0, Attempt.Travel) / TravelStep);
		for (int32 Move = 0; Move <= NumMoves; ++Move)
		{
			const double Moved = FMath::Min(Move * TravelStep, FMath::Max(0.0, Attempt.Travel));
			if (Distance - Moved < MinStandingDistance)
			{
				break;
			}
			const FVector Feet = Body.Feet + Direction * Moved;
			const FVector Hip = Feet + Turned.RotateVector(Body.Hip - Body.Feet);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const double Crossing = ((Attempt.Goal - Feet) | Right) * (Side == 0 ? 1.0 : -1.0);
				if (!IsAllowed(Attempt.Options.Hand, Side) || Crossing > EasyCrossing)
				{
					continue;
				}
				const FVector HipToShoulder = Turned.RotateVector(Body.Shoulders[Side] - Body.Hip);
				for (double Lean = 0.0; Lean <= EasyLean; Lean += LeanStep)
				{
					const FVector Shoulder = Hip + FQuat(LeanAxis, FMath::DegreesToRadians(Lean)).RotateVector(HipToShoulder);
					for (double Drop = 0.0; Drop <= EasyDrop; Drop += DropStep)
					{
						const double Reach = FVector::Dist(Shoulder - Up * Drop, Attempt.Goal);
						if (Reach >= MinShoulderDistance && Reach <= EasyExtension * Body.ArmLength[Side])
						{
							return EVerdict::Reachable;
						}
					}
				}
			}
		}
		return EVerdict::Undecided;
	}

	EHMReachExpectation ResolveExpectation(const FHMInteractionAttempt& Attempt)
	{
		if (Attempt.Expected != EHMReachExpectation::Geometry)
		{
			return Attempt.Expected;
		}
		switch (JudgeReach(Attempt))
		{
		case EVerdict::Reachable:
			return EHMReachExpectation::Touch;
		case EVerdict::Unreachable:
			return EHMReachExpectation::Refuse;
		default:
			return EHMReachExpectation::Either;
		}
	}

	EResult Classify(const FHMInteractionAttempt& Attempt)
	{
		const EHMReachExpectation Expected = ResolveExpectation(Attempt);
		if (Expected == EHMReachExpectation::Interrupted || Expected == EHMReachExpectation::Ignored)
		{
			return EResult::NotCounted;
		}
		const FHMInteractionRecord& Record = Attempt.Record;
		// O alvo também tem de ter visto o toque; destruído ou reiniciado antes da conferência, vale o registro.
		const bool bNoticed = !Attempt.bClosed || Attempt.ReservationsAtClose == INDEX_NONE || Attempt.TouchesAfter > Attempt.TouchesBefore;
		const bool bTouched = Attempt.bEnded && Record.Outcome == EHMInteractionOutcome::Completed && Record.bTouched && bNoticed;
		const bool bRefused = Attempt.bEnded && Record.Outcome == EHMInteractionOutcome::Refused && Record.Reason != EHMReachReason::None;
		if (Expected == EHMReachExpectation::Refuse)
		{
			return bRefused ? EResult::CorrectRefusal : Attempt.HasStarted() ? EResult::FalseAcceptance : EResult::ExecutionFailure;
		}
		const bool bLimit = Expected == EHMReachExpectation::Either;
		if (bTouched)
		{
			return bLimit ? EResult::LimitTouch : EResult::CorrectTouch;
		}
		return !bRefused ? EResult::ExecutionFailure : bLimit ? EResult::LimitRefusal : EResult::FalseRefusal;
	}

	const TCHAR* ToString(const EVerdict Verdict)
	{
		switch (Verdict)
		{
		case EVerdict::Reachable:
			return TEXT("reachable");
		case EVerdict::Unreachable:
			return TEXT("unreachable");
		default:
			return TEXT("undecided");
		}
	}

	const TCHAR* ToString(const EResult Result)
	{
		switch (Result)
		{
		case EResult::CorrectTouch:
			return TEXT("correctTouch");
		case EResult::CorrectRefusal:
			return TEXT("correctRefusal");
		case EResult::LimitTouch:
			return TEXT("limitTouch");
		case EResult::LimitRefusal:
			return TEXT("limitRefusal");
		case EResult::FalseRefusal:
			return TEXT("falseRefusal");
		case EResult::FalseAcceptance:
			return TEXT("falseAcceptance");
		case EResult::ExecutionFailure:
			return TEXT("executionFailure");
		default:
			return TEXT("notCounted");
		}
	}

	TOptional<double> GetElbowTurn(const FHMReachSample& Before, const FHMReachSample& After, const int32 Side)
	{
		double SineBefore = 0.0;
		double SineAfter = 0.0;
		const FVector PlaneBefore = GetArmPlane(Before, Side, SineBefore);
		const FVector PlaneAfter = GetArmPlane(After, Side, SineAfter);
		const FVector LineBefore = (Before.Wrists[Side] - Before.Shoulders[Side]).GetSafeNormal();
		const FVector LineAfter = (After.Wrists[Side] - After.Shoulders[Side]).GetSafeNormal();
		if (SineBefore < MinElbowSine || SineAfter < MinElbowSine || LineBefore.IsNearlyZero() || LineAfter.IsNearlyZero())
		{
			return TOptional<double>();
		}
		// O braço inteiro também gira: sem levar o plano junto com a linha, apontar para outro lado pareceria virar o cotovelo.
		const FVector Carried = FQuat::FindBetweenNormals(LineBefore, LineAfter).RotateVector(PlaneBefore);
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Carried | PlaneAfter, -1.0, 1.0)));
	}

	bool HasOnlyFiniteValues(const FHMReachSample& Sample)
	{
		bool bFinite = FMath::IsFinite(Sample.Time) && FMath::IsFinite(Sample.LocationError) && FMath::IsFinite(Sample.AngleError) && FMath::IsFinite(Sample.Speed)
			&& !Sample.ContactPoint.ContainsNaN() && !Sample.Goal.ContainsNaN() && !Sample.Pelvis.ContainsNaN() && !Sample.ActorLocation.ContainsNaN() && !Sample.TrunkTurn.ContainsNaN();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			bFinite &= !Sample.Shoulders[Side].ContainsNaN() && !Sample.Elbows[Side].ContainsNaN() && !Sample.Wrists[Side].ContainsNaN() && !Sample.Feet[Side].ContainsNaN()
				&& !Sample.Balls[Side].ContainsNaN() && !Sample.Knees[Side].ContainsNaN();
		}
		return bFinite;
	}

	FMetrics Measure(const FHMInteractionObservation& Observation, const FHMInteractionAttempt& Attempt)
	{
		FMetrics Out;
		if (!Attempt.HasStarted())
		{
			return Out;
		}
		if (Attempt.bReturned)
		{
			Out.ReturnTime = Attempt.ReturnTime - Attempt.EndTime;
		}

		const TArray<FHMReachSample>& Samples = Observation.Samples;
		const FHMReachSample* Rest = Samples.FindByPredicate([](const FHMReachSample& Sample) { return Sample.bValid; });
		// Depois de um cancelamento por movimento ou queda os pés saem do lugar, e têm mesmo de sair.
		bool bFeetStay = Attempt.Record.Reason != EHMReachReason::PlayerMoved && Attempt.Record.Reason != EHMReachReason::Falling;
		const FHMReachSample* Planted = nullptr;
		const EHMHand Hand = Attempt.Record.Hand;
		const int32 Side = Hand == EHMHand::Left ? 0 : 1;
		TArray<double> Errors;
		/** Maior ângulo entre o braço que age e a vertical, com a mão no alvo e fora dele. graus. */
		double RaisedInContact = 0.0;
		double RaisedFree = 0.0;
		/** A mão já chegou ao alvo. Daí em diante, sair dele também é erro de contato. */
		bool bEverTouched = false;
		/** Só fica de fora a perda que o próprio teste provoca. */
		const bool bMustHold = Attempt.Expected != EHMReachExpectation::Interrupted;
		/** A mão já foi pedida: vale até o corpo ser devolvido, inclusive com o componente de volta a Idle. */
		bool bArmed = false;
		for (int32 Index = 0; Index < Samples.Num(); ++Index)
		{
			const FHMReachSample& Sample = Samples[Index];
			if (Sample.Interaction != Attempt.Record.Id || (Attempt.bReturned && Sample.Time > Attempt.ReturnTime))
			{
				continue;
			}
			const bool bInProgress = Sample.Outcome == EHMInteractionOutcome::InProgress;
			switch (bInProgress ? Sample.State : EHMInteractionState::Idle)
			{
			case EHMInteractionState::Evaluating:
				Out.EvaluationTime += Sample.DeltaTime;
				break;
			case EHMInteractionState::Approaching:
			case EHMInteractionState::Aligning:
				Out.ApproachTime += Sample.DeltaTime;
				break;
			case EHMInteractionState::Preparing:
				Out.PreparationTime += Sample.DeltaTime;
				break;
			case EHMInteractionState::Reaching:
			case EHMInteractionState::PreContact:
				Out.ReachTime += Sample.DeltaTime;
				break;
			case EHMInteractionState::Contact:
			case EHMInteractionState::Holding:
				Out.HoldTime += Sample.DeltaTime;
				break;
			default:
				break;
			}
			if (!Sample.bValid)
			{
				if (!bInProgress)
				{
					// Cortado por um teleporte, ele cai e assenta em outro lugar com a animação de quem chega. Isso já não é do alcance.
					break;
				}
				Planted = nullptr;
				bEverTouched = false;
				continue;
			}
			// Os vizinhos podem ser de outro pedido, mas nunca de outro instante: o quadro sem continuidade não é válido.
			const FHMReachSample* Previous = Index > 0 && Samples[Index - 1].bValid && Sample.DeltaTime > UE_DOUBLE_SMALL_NUMBER ? &Samples[Index - 1] : nullptr;
			if (Previous && Sample.State == EHMInteractionState::Approaching && Previous->State == EHMInteractionState::Approaching)
			{
				Raise(Out.ApproachSpeed, FVector::Dist2D(Sample.ActorLocation, Previous->ActorLocation) / Sample.DeltaTime);
			}
			if (bInProgress)
			{
				bArmed = Sample.State >= EHMInteractionState::Preparing;
			}
			if (!bArmed || Hand == EHMHand::None)
			{
				// Voltou a se aproximar: os pés mudam de lugar e a conta recomeça.
				Planted = nullptr;
				bEverTouched = false;
				continue;
			}

			// Terminado o toque, só o jogador leva a cápsula: daí em diante os pés são dele, mesmo com o braço ainda voltando.
			bFeetStay &= bInProgress || Sample.Speed <= StandingSpeed;
			if (bInProgress || bFeetStay)
			{
				if (!Planted)
				{
					Planted = &Sample;
				}
				for (int32 Foot = 0; Foot < 2; ++Foot)
				{
					Raise(Out.FootDrift, FVector::Dist2D(Sample.Balls[Foot], Planted->Balls[Foot]));
					Raise(Out.FootLift, FMath::Abs(Sample.Balls[Foot].Z - Planted->Balls[Foot].Z));
					Raise(Out.HeelRise, Sample.Feet[Foot].Z - Planted->Feet[Foot].Z);
					Raise(Out.AnkleBend, GetAnkleBend(Sample, *Planted, Foot));
				}
				Raise(Out.PelvisTravel, FVector::Dist(Sample.Pelvis, Planted->Pelvis));
				Raise(Out.MaxTrunkTurn, Sample.TrunkTurn.Size());
			}

			if (bInProgress && (Sample.bTouching || (bEverTouched && bMustHold)))
			{
				if (bEverTouched)
				{
					// Fora da tolerância o componente já não chama de toque: o erro vem dos pontos.
					const double Error = Sample.bTouching || !Sample.bHasGoal ? Sample.LocationError : FVector::Dist(Sample.ContactPoint, Sample.Goal);
					Errors.Add(Error);
					Raise(Out.MaxError, Error);
					if (Attempt.bOriented)
					{
						Raise(Out.MaxAngle, Sample.AngleError);
					}
					const double Arm = Attempt.Body.ArmLength[Side];
					if (Arm > 0.0)
					{
						Raise(Out.MaxExtension, FVector::Dist(Sample.Shoulders[Side], Sample.Wrists[Side]) / Arm);
					}
					const double Contact = Attempt.bFingertips ? Attempt.Body.FingertipLength : Attempt.Body.PalmLength;
					if (Sample.bHasGoal && Contact > 0.0)
					{
						Raise(Out.WristError, FMath::Abs(FVector::Dist(Sample.Wrists[Side], Sample.Goal) - Contact));
					}
				}
				bEverTouched = true;
			}

			const double Raised = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((Sample.Shoulders[Side] - Sample.Elbows[Side]).GetSafeNormal().Z, -1.0, 1.0)));
			double& Highest = Sample.bTouching ? RaisedInContact : RaisedFree;
			Highest = FMath::Max(Highest, Raised);
			Raise(Out.Penetration, Sample.ArmInside);
			Raise(Out.WristBend, Sample.WristBend);
			if (Rest)
			{
				Raise(Out.HeadTurn, FMath::RadiansToDegrees(Sample.HeadInChest.AngularDistance(Rest->HeadInChest)));
				Raise(Out.ChestTurn, FMath::RadiansToDegrees(Sample.ChestInPelvis.AngularDistance(Rest->ChestInPelvis)));
				for (int32 Arm = 0; Arm < 2; ++Arm)
				{
					const double Upper = FVector::Dist(Sample.Shoulders[Arm], Sample.Elbows[Arm]) - FVector::Dist(Rest->Shoulders[Arm], Rest->Elbows[Arm]);
					const double Lower = FVector::Dist(Sample.Elbows[Arm], Sample.Wrists[Arm]) - FVector::Dist(Rest->Elbows[Arm], Rest->Wrists[Arm]);
					Raise(Out.BoneStretch, FMath::Max(FMath::Abs(Upper), FMath::Abs(Lower)));
				}
			}
			if (!Previous)
			{
				continue;
			}
			if (const TOptional<double> Turn = GetElbowTurn(*Previous, Sample, Side))
			{
				Raise(Out.ElbowRate, Turn.GetValue() / Sample.DeltaTime);
			}
			Raise(Out.HandRate, FMath::RadiansToDegrees(Sample.HandsInChest[Side].AngularDistance(Previous->HandsInChest[Side])) / Sample.DeltaTime);
			Raise(Out.HeadRate, FMath::RadiansToDegrees(Sample.HeadInChest.AngularDistance(Previous->HeadInChest)) / Sample.DeltaTime);
			const auto SpeedAt = [&Samples, Side](const int32 At) -> TOptional<double>
			{
				if (At < 1 || At >= Samples.Num() || !Samples[At].bValid || !Samples[At - 1].bValid || Samples[At].DeltaTime <= UE_DOUBLE_SMALL_NUMBER)
				{
					return TOptional<double>();
				}
				const FVector Now = Samples[At].Wrists[Side] - Samples[At].Pelvis;
				const FVector Then = Samples[At - 1].Wrists[Side] - Samples[At - 1].Pelvis;
				return FVector::Dist(Now, Then) / Samples[At].DeltaTime;
			};
			const double Speed = SpeedAt(Index).Get(0.0);
			Raise(Out.HandSpeed, Speed);
			const TOptional<double> Before = SpeedAt(Index - 1);
			const TOptional<double> After = SpeedAt(Index + 1);
			if (Sample.DeltaTime <= MaxJumpFrame && Before.IsSet() && After.IsSet())
			{
				Raise(Out.HandJump, FMath::Max(0.0, Speed - FMath::Max(Before.GetValue(), After.GetValue())) * Sample.DeltaTime);
				// Ir e voltar num quadro só dá dois deslocamentos iguais, que se explicariam um ao outro: conta o desvio do caminho entre os vizinhos.
				const FHMReachSample& Next = Samples[Index + 1];
				const FVector Expected = FMath::Lerp(Previous->Wrists[Side] - Previous->Pelvis, Next.Wrists[Side] - Next.Pelvis, Sample.DeltaTime / (Sample.DeltaTime + Next.DeltaTime));
				Raise(Out.HandJump, FVector::Dist(Sample.Wrists[Side] - Sample.Pelvis, Expected));
			}
		}

		if (RaisedInContact > 0.0)
		{
			Out.ElbowRaise = FMath::Max(0.0, RaisedFree - RaisedInContact);
		}
		Out.NumContactSamples = Errors.Num();
		if (!Errors.IsEmpty())
		{
			const FHMDistribution Distribution = HumanMotion::Statistics::Summarize(Errors);
			Out.MeanError = Distribution.Mean;
			Out.P95Error = Distribution.P95;
		}
		return Out;
	}
}
