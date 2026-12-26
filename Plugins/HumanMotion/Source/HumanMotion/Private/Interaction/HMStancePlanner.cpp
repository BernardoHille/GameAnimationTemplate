// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMStancePlanner.h"

namespace HumanMotion::StancePlannerPrivate
{
	using namespace HumanMotion::Reach;

	// --- Custos, todos na escala do esforço (0..1) ---

	/** Tirar os pés do lugar, seja para andar ou só para se virar. É o que mantém parado quem já está razoavelmente bem. */
	constexpr double MoveCost = 0.08;
	/** 6 m de caminho, ou duas voltas e meia, valem o esforço inteiro: quem já vai andar não para antes do lugar confortável. */
	constexpr double TravelCost = 1.0 / 600.0;
	constexpr double TurnCost = 1.0 / 900.0;

	// --- Amostragem. Distâncias em fração do comprimento do braço ---

	constexpr double MinRadius = 0.5;
	/** Espaço que o corpo costuma precisar entre o próprio eixo e a superfície. Mais perto que isto é possível, mas só como reserva. */
	constexpr double BodyRoom = 0.7;
	constexpr double ProfileStep = 0.25;
	constexpr double RingStep = 0.1;
	/** Desvios a partir da direção mais próxima, em graus: mais juntos perto dela, onde a posição escolhida costuma estar. */
	constexpr double Offsets[] = { 0.0, 15.0, -15.0, 30.0, -30.0, 45.0, -45.0, 60.0, -60.0, 80.0, -80.0, 100.0, -100.0, 120.0, -120.0, 150.0, -150.0, 180.0 };

	/** |Z| da normal a partir do qual a superfície conta como horizontal: até 45° de inclinação. */
	constexpr double HorizontalNormal = 0.7071;
	/** Seno do maior desvio entre o alvo e o eixo do corpo para pôr o alvo à frente do ombro. Rente ao corpo, ele viraria de lado. */
	constexpr double MaxShoulderSine = 0.5;

	// --- Previsão do esforço ---

	/** Quanto o esforço cresce ao se afastar um braço. Só vale até haver duas medidas. */
	constexpr double TypicalSlope = 0.7;
	/** Esforço a mais com o alvo a 90° da frente do corpo. */
	constexpr double SideEffort = 0.4;
	/** Dedos pedidos ao contrário de onde o braço os poria: tão improvável quanto um lugar em que o corpo não coube ao lado. A 90°, metade. */
	constexpr double FingerDoubt = 1.0;

	// --- Ordem de conferência, na escala do custo ---

	/**
	 * Um móvel é quase sempre convexo e o alvo está nele: entre o alvo e as posições em que o corpo não coube, ele também não cabe.
	 * Perto dessa região a chance ainda é pouca, até BlockedReach, em fração do braço.
	 */
	constexpr double BodyRefusal = 1.0;
	constexpr double BlockedReach = 0.8;
	/** Caminho ou braço obstruído só desfavorece as posições parecidas. */
	constexpr double SideRefusal = 1.0;
	/** Direção, em graus, a partir da qual o caminho é outro. */
	constexpr double PathShadow = 45.0;
	/** Volta em torno do alvo, em graus, a partir da qual o lado é outro, e diferença, em fração do braço, com que a distância é outra. */
	constexpr double RefusalAngle = 30.0;
	constexpr double RefusalRetreat = 0.3;
	/** Recusas seguidas indicam um móvel largo: vale tentar mais longe do alvo. Custo por recusa e por braço de distância. */
	constexpr double RetreatUrgency = 0.35;
	/** Conferências gastas para voltar a se aproximar, e o que se aceita andar a mais por isso, na escala do custo. */
	constexpr int32 MaxRefinements = 3;
	/** Conferências gastas, depois da primeira posição aceita, com as que prometem custar menos que ela. */
	constexpr int32 MaxImprovements = 3;
	constexpr double RefinementCost = 0.04;
	/** Um passo de costas custa isto a mais que um de frente; de lado, metade. */
	constexpr double BackwardCost = 2.0;
	/** Virar andando custa esta fração de virar parado: o passo já está sendo dado. */
	constexpr double WalkingTurn = 0.5;
	/** Um trajeto que passa a menos que isto do alvo, em fração do braço, o atravessa: a frente e os ombros não cabem ao lado. */
	constexpr double PassRoom = 0.6;
	/** Posição sem BodyRoom. */
	constexpr double TightPenalty = 0.35;
	/**
	 * Posição tão longe quanto uma que não alcançou. O esforço satura bem antes do fim do alcance e não serve para prevê-lo, e avaliar
	 * além dele custa como dez avaliações: a dúvida cresce da maior distância que alcançou até a menor que não.
	 */
	constexpr double ReachDoubt = 0.2;

	/** Distância, em fração do braço, em que uma falha do punho se repete. */
	constexpr double WristRange = 0.15;

	/** Correção de piso, em cm, que muda o alcance o bastante para refazer a conta. */
	constexpr double FloorTolerance = 0.5;

	bool IsWristReason(EHMReachReason Reason)
	{
		return Reason == EHMReachReason::WristLimit || Reason == EHMReachReason::WrongSide;
	}

	struct FOption
	{
		FVector Location = FVector::ZeroVector;
		double Yaw = 0.0;
		double Distance = 0.0;
		double Turn = 0.0;
		/** Distância e direção no plano, em graus, a partir do alvo. */
		double Radius = 0.0;
		double Angle = 0.0;
		/** O que faltou girar para ficar de frente para o alvo, por causa do limite do modo. graus. */
		double Residual = 0.0;
		/** Caminho, giro e mão: conhecidos sem avaliar. */
		double FixedCost = 0.0;
		/** Custo total: previsto até a avaliação e exato depois dela. */
		double Cost = 0.0;
		/** Só para a ordem de conferência. */
		double Penalty = 0.0;
		/** Distância à região em que o corpo não coube. */
		double Clearance = TNumericLimits<double>::Max();
		/** Avaliação em FPlanner::Evaluated, ou INDEX_NONE. */
		int32 Stance = INDEX_NONE;
		/** None = ficar como está, com a mão que SolveHands escolher. */
		EHMHand Hand = EHMHand::None;
		/** Fica na linha reta entre o personagem e o alvo. */
		bool bStraight = false;
		bool bDone = false;
	};

	/** Conta motivos na ordem em que aparecem: no empate vale o da posição mais barata. */
	struct FReasonTally
	{
		void Add(EHMReachReason Reason)
		{
			for (TPair<EHMReachReason, int32>& Entry : Entries)
			{
				if (Entry.Key == Reason)
				{
					++Entry.Value;
					return;
				}
			}
			Entries.Emplace(Reason, 1);
		}

		EHMReachReason GetMostFrequent(EHMReachReason Default) const
		{
			int32 Most = 0;
			for (const TPair<EHMReachReason, int32>& Entry : Entries)
			{
				if (Entry.Value > Most)
				{
					Most = Entry.Value;
					Default = Entry.Key;
				}
			}
			return Default;
		}

		TArray<TPair<EHMReachReason, int32>, TInlineAllocator<8>> Entries;
	};

	/** Esforço em função da distância ao alvo, de frente para ele. Serve para prever e ordenar, nunca para aceitar. */
	struct FEffortProfile
	{
		TArray<FVector2D, TInlineAllocator<12>> Samples;
		/** Para onde os dedos apontam em cada medida, no referencial do corpo, com a mão livre para se acomodar. Mão direita. */
		TArray<FVector, TInlineAllocator<12>> Fingers;
		double TypicalGrowth = 0.0;

		/** Dedos da medida mais próxima. */
		FVector PredictFingers(double Radius) const
		{
			int32 Nearest = 0;
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				Nearest = FMath::Abs(Samples[Index].X - Radius) < FMath::Abs(Samples[Nearest].X - Radius) ? Index : Nearest;
			}
			return Samples.IsEmpty() ? FVector::ZeroVector : Fingers[Nearest];
		}

		double Predict(double Radius) const
		{
			if (Samples.IsEmpty())
			{
				return 1.0;
			}
			if (Radius <= Samples[0].X)
			{
				return Samples[0].Y;
			}
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				if (Radius <= Samples[Index].X)
				{
					return FMath::GetMappedRangeValueUnclamped(FVector2D(Samples[Index - 1].X, Samples[Index].X), FVector2D(Samples[Index - 1].Y, Samples[Index].Y), Radius);
				}
			}
			const FVector2D& Last = Samples.Last();
			const double Growth = Samples.Num() > 1 ? (Last.Y - Samples.Last(1).Y) / (Last.X - Samples.Last(1).X) : 0.0;
			return Last.Y + FMath::Max(Growth, TypicalGrowth) * (Radius - Last.X);
		}

		/** Distância em que o esforço passa de Effort. A menor medida, se já nela ele é maior. */
		double FindRadius(double Effort) const
		{
			if (Samples[0].Y >= Effort)
			{
				return Samples[0].X;
			}
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				if (Samples[Index].Y >= Effort)
				{
					return FMath::GetMappedRangeValueUnclamped(FVector2D(Samples[Index - 1].Y, Samples[Index].Y), FVector2D(Samples[Index - 1].X, Samples[Index].X), Effort);
				}
			}
			return Samples.Last().X;
		}
	};

	/** Distância no plano até o triângulo, que pode ser só um segmento. Zero dentro dele. */
	double GetTriangleDistance(const FVector2D& Point, const FVector2D& A, const FVector2D& B, const FVector2D& C)
	{
		const double Area = FVector2D::CrossProduct(B - A, C - A);
		if (FMath::Abs(Area) > UE_KINDA_SMALL_NUMBER)
		{
			const double Side = FMath::Sign(Area);
			if (Side * FVector2D::CrossProduct(B - A, Point - A) >= 0.0 && Side * FVector2D::CrossProduct(C - B, Point - B) >= 0.0
				&& Side * FVector2D::CrossProduct(A - C, Point - C) >= 0.0)
			{
				return 0.0;
			}
		}
		const auto ToSegment = [&Point](const FVector2D& Start, const FVector2D& End)
		{
			return FVector2D::Distance(Point, FMath::ClosestPointOnSegment2D(Point, Start, End));
		};
		return FMath::Min3(ToSegment(A, B), ToSegment(B, C), ToSegment(C, A));
	}

	/** Ângulo entre duas direções no plano, em graus. */
	double GetAngleBetween(const FVector& A, const FVector& B)
	{
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(A.GetSafeNormal2D() | B.GetSafeNormal2D(), -1.0, 1.0)));
	}

	class FPlanner
	{
	public:
		FPlanner(const FStanceRequest& InRequest, FStanceValidator InValidate, FStancePlan& InPlan)
			: Request(InRequest)
			, Validate(InValidate)
			, Plan(InPlan)
		{
		}

		void Run(TArray<FStance>* OutCandidates);

	private:
		bool Prepare();
		/** Falso se o alvo não é alcançável de lugar nenhum. */
		bool MeasureEffort(double Near, double Far);
		void AddAround(double Near, double Far);
		/** Resolve a fila até haver uma posição aceita com custo de até MaxCost. Falso se nenhuma serviu. */
		bool Search(double MaxCost);

		EHMReachReason CheckRules(const FVector& Location) const;
		/** O caminho reto até lá passa por onde o alvo está. Nem todo alvo tem colisão, e a conferência no mundo ignora o que não tem. */
		bool WalksThroughGoal(const FVector& Location) const;
		/** Direção do corpo que põe o alvo à frente do ombro, sem contar os limites de giro. */
		double GetFacingYaw(const FVector& Location, EHMHand Hand) const;
		bool IsWithinArm() const;
		void AddOption(const FVector& Location, EHMHand Hand);
		FHMReachGoal ToBody(const FVector& Location, double Yaw) const;
		FQuery MakeQuery() const;
		void Evaluate(int32 Index);
		void EvaluateOption(int32 Index);
		void EvaluateInPlace(int32 Index);
		void StoreSolution(FOption& Option, const FHMBodyReachSolution& Reach);
		void DropHarder(const FOption& Failed, EHMReachReason Reason);
		void Refuse(const FOption& Refused, EHMReachReason Reason);
		/** Aproxima do alvo, na mesma direção, uma posição aceita longe demais. */
		void Refine(int32 Accepted);
		/** Fica onde está se isso custa menos que a posição aceita: as recusas em volta mudam a ordem da fila, não o que é melhor. */
		void PreferStaying();

		static FVector GetRadial(double Angle) { return FRotator(0.0, Angle, 0.0).Vector(); }
		double GetEffortCost(double Effort) const { return FMath::Square(Effort - Request.Settings->PreferredEffort); }
		double GetHandCost(EHMHand Hand) const;
		/** Andar e girar até lá, como o deslocamento preciso faz: longe, o corpo vira para o caminho e depois para o alvo; perto, vai de lado ou de costas. */
		double GetMoveCost(const FOption& Option) const;
		/** Do eixo do corpo ao alvo ou, numa superfície vertical, ao plano dela. */
		double GetRoom(const FOption& Option) const { return bFacing ? (Option.Location - Request.Goal.Location) | GetRadial(FacingAngle) : Option.Radius; }
		const FHMArmGeometry& GetArm(EHMHand Hand) const { return Request.Body->GetArm(Hand); }

		const FStanceRequest& Request;
		FStanceValidator Validate;
		FStancePlan& Plan;

		/** Na ordem de preferência. */
		TArray<EHMHand, TInlineAllocator<2>> Hands;
		double ArmLength = 0.0;
		/** Nenhuma postura leva a mão, no plano, mais longe que isto do eixo do corpo. */
		double ReachBound = 0.0;
		bool bFacing = false;
		/** Direção pedida para os dedos na superfície. Zero = livre. */
		FVector Fingers = FVector::ZeroVector;
		/** Direções no plano, em graus: da normal da superfície e do alvo ao personagem. */
		double FacingAngle = 0.0;
		double AwayAngle = 0.0;
		double StartRadius = 0.0;

		FEffortProfile Profile;
		TArray<FOption, TInlineAllocator<64>> Options;
		TArray<FStance, TInlineAllocator<16>> Evaluated;
		/** Motivos dados pelo mundo e pela avaliação do corpo. */
		FReasonTally Refusals;
		FReasonTally Failures;
		int32 NumNoRoom = 0;
		/** Onde o corpo não coube. */
		TArray<FVector2D, TInlineAllocator<16>> Blocked;
		/** O fim do alcance está entre estas distâncias: a maior de onde se alcançou e a menor de onde não. */
		double Reached = 0.0;
		double Unreached = 0.0;
	};

	bool FPlanner::Prepare()
	{
		if (!Request.Body || !Request.Limits || !Request.Settings || !Request.Body->bValid || Request.Goal.Location.ContainsNaN()
			|| Request.Goal.Normal.ContainsNaN() || Request.Goal.Fingers.ContainsNaN() || Request.Location.ContainsNaN()
			|| !FMath::IsFinite(Request.Yaw + Request.MaxTravel + Request.MaxTurn + Request.MinDistance + Request.MaxDistance + Request.MaxAngle))
		{
			Plan.Reason = EHMReachReason::InvalidData;
			return false;
		}

		const FHandChoice& Choice = Request.Hands;
		bool bAnyBusy = false;
		for (const EHMHand Hand : { EHMHand::Right, EHMHand::Left })
		{
			if (IsHandAllowed(Choice.Rule, Hand) && GetArm(Hand).bValid)
			{
				const bool bBusy = Hand == EHMHand::Left ? Choice.bLeftBusy : Choice.bRightBusy;
				bAnyBusy |= bBusy;
				if (!bBusy)
				{
					Hands.Add(Hand);
				}
			}
		}
		if (Hands.IsEmpty())
		{
			Plan.Reason = bAnyBusy ? EHMReachReason::HandBusy : EHMReachReason::HandNotAllowed;
			return false;
		}
		if (Hands.Num() > 1 && GetHandCost(Hands[1]) < GetHandCost(Hands[0]))
		{
			Hands.Swap(0, 1);
		}

		const FHMArmGeometry& Arm = GetArm(Hands[0]);
		ArmLength = Arm.GetLength();
		ReachBound = ArmLength + Arm.GetContactOffset(Request.Goal.Contact).Size() + FMath::Abs(Arm.Shoulder.Y) + Request.Limits->MaxPelvisShift
			+ FVector::Dist(Arm.Shoulder, Request.Body->Pelvis) * FMath::Sin(FMath::DegreesToRadians(FMath::Min(Request.Limits->MaxForwardLean, 90.0f)));
		Unreached = ReachBound;
		Profile.TypicalGrowth = TypicalSlope / FMath::Max(ArmLength, 1.0);

		const FVector Normal = Request.Goal.Normal.GetSafeNormal();
		bFacing = !Normal.IsZero() && FMath::Abs(Normal.Z) < HorizontalNormal;
		FacingAngle = bFacing ? Normal.Rotation().Yaw : 0.0;
		Fingers = Request.Goal.Fingers.GetSafeNormal();
		Fingers = (Fingers - Normal * (Fingers | Normal)).GetSafeNormal(0.01);
		const FVector Away = Request.Location - Request.Goal.Location;
		StartRadius = Away.Size2D();
		// Em cima do alvo não há direção: recuar de frente para ele é o que menos muda.
		AwayAngle = StartRadius > 1.0 ? Away.Rotation().Yaw : bFacing ? FacingAngle : Request.Yaw + 180.0;
		return true;
	}

	/** A mesma preferência de SolveHands, para o plano não escolher uma mão e a execução, a outra. */
	double FPlanner::GetHandCost(EHMHand Hand) const
	{
		const FHandChoice& Choice = Request.Hands;
		const EHMHand Preferred = Choice.Rule == EHMHandRule::PreferLeft ? EHMHand::Left : Choice.Rule == EHMHandRule::PreferRight ? EHMHand::Right : Hand;
		return (Hand != Choice.Dominant ? Choice.Bias : 0.0) + (Hand != Preferred ? 2.0 * Choice.Bias : 0.0);
	}

	double FPlanner::GetMoveCost(const FOption& Option) const
	{
		if (Option.Distance <= UE_KINDA_SMALL_NUMBER)
		{
			return FMath::Abs(Option.Turn) * TurnCost;
		}
		const double Path = (Option.Location - Request.Location).Rotation().Yaw;
		const double Leaving = FMath::Abs(FMath::FindDeltaAngleDegrees(Request.Yaw, Path));
		if (Option.Distance > Request.Settings->StepDistance)
		{
			const double Arriving = FMath::Abs(FMath::FindDeltaAngleDegrees(Path, Request.Yaw + Option.Turn));
			return Option.Distance * TravelCost + (Leaving + Arriving) * WalkingTurn * TurnCost;
		}
		const double Backward = 0.5 * (1.0 - FMath::Cos(FMath::DegreesToRadians(Leaving)));
		return Option.Distance * TravelCost * (1.0 + BackwardCost * Backward) + FMath::Abs(Option.Turn) * TurnCost;
	}

	EHMReachReason FPlanner::CheckRules(const FVector& Location) const
	{
		const FVector Away = Location - Request.Goal.Location;
		const double Radius = Away.Size2D();
		if (Radius < Request.MinDistance - UE_KINDA_SMALL_NUMBER)
		{
			return EHMReachReason::TooClose;
		}
		if (Radius > ReachBound || (Request.MaxDistance > 0.0f && Radius > Request.MaxDistance + UE_KINDA_SMALL_NUMBER))
		{
			return EHMReachReason::TooFar;
		}
		if (bFacing && Radius > 1.0 && FMath::Abs(FMath::FindDeltaAngleDegrees(FacingAngle, Away.Rotation().Yaw)) > Request.MaxAngle + UE_KINDA_SMALL_NUMBER)
		{
			return EHMReachReason::WrongSide;
		}
		return EHMReachReason::None;
	}

	bool FPlanner::WalksThroughGoal(const FVector& Location) const
	{
		const double Height = Request.Goal.Location.Z - Request.Location.Z;
		if (Height > Request.Body->Height)
		{
			return false;
		}
		const FVector2D Goal(Request.Goal.Location);
		const FVector2D Start(Request.Location);
		const FVector2D End(Location);
		const double Nearest = FVector2D::Distance(Goal, FMath::ClosestPointOnSegment2D(Goal, Start, End));
		// Quem já está perto dele, ou vai ficar, não o atravessa por isso: só conta o que chega mais perto no meio do trajeto.
		return Nearest < FMath::Min3(PassRoom * ArmLength, 0.9 * FVector2D::Distance(Goal, Start), 0.9 * FVector2D::Distance(Goal, End));
	}

	double FPlanner::GetFacingYaw(const FVector& Location, EHMHand Hand) const
	{
		const FVector ToGoal = Request.Goal.Location - Location;
		const double Radius = ToGoal.Size2D();
		if (Radius < 1.0)
		{
			return Request.Yaw;
		}
		const double Sine = FMath::Clamp(GetArm(Hand).Shoulder.Y / Radius, -MaxShoulderSine, MaxShoulderSine);
		return ToGoal.Rotation().Yaw - FMath::RadiansToDegrees(FMath::Asin(Sine));
	}

	/** O alvo está à frente e perto do ombro: quase certamente ao alcance de onde o personagem está. */
	bool FPlanner::IsWithinArm() const
	{
		const FVector Goal = ToBody(Request.Location, Request.Yaw).Location;
		return Goal.X > FMath::Abs(Goal.Y) && Hands.ContainsByPredicate([&](EHMHand Hand)
		{
			return FVector::Dist(GetArm(Hand).Shoulder, Goal) <= ArmLength + GetArm(Hand).GetContactOffset(Request.Goal.Contact).Size();
		});
	}

	void FPlanner::AddOption(const FVector& Location, EHMHand Hand)
	{
		if (WalksThroughGoal(Location))
		{
			Failures.Add(EHMReachReason::PathObstructed);
			return;
		}
		FOption Option;
		Option.Location = Location;
		Option.Hand = Hand;
		const FVector Away = Location - Request.Goal.Location;
		Option.Radius = Away.Size2D();
		Option.Angle = Option.Radius > 1.0 ? Away.Rotation().Yaw : AwayAngle;
		Option.Distance = FVector::Dist2D(Location, Request.Location);
		Option.bStraight = FMath::Abs(FMath::FindDeltaAngleDegrees(AwayAngle, Option.Angle)) < 1.0;

		const double Wanted = FMath::FindDeltaAngleDegrees(Request.Yaw, GetFacingYaw(Location, Hand != EHMHand::None ? Hand : Hands[0]));
		Option.Turn = Hand != EHMHand::None ? FMath::Clamp(Wanted, -Request.MaxTurn, Request.MaxTurn) : 0.0;
		// Quem não sai do lugar só vira a partir de certo ângulo: um giro menor não aconteceria.
		if (Option.Distance <= UE_KINDA_SMALL_NUMBER && FMath::Abs(Option.Turn) < Request.Settings->MinBodyTurn)
		{
			Option.Turn = 0.0;
			if (Hand != EHMHand::None)
			{
				// É a opção de ficar como está, que já existe e não paga por sair do lugar.
				return;
			}
		}
		Option.Yaw = Request.Yaw + Option.Turn;
		Option.Residual = FMath::Abs(Wanted - Option.Turn);
		// Com o tórax no limite do giro, o braço ainda se abre até o lado dele, e não mais.
		if (Option.Residual > 90.0 + Request.Limits->MaxTwist)
		{
			Failures.Add(EHMReachReason::BehindBody);
			return;
		}

		if (Hand != EHMHand::None)
		{
			Option.FixedCost = MoveCost + GetMoveCost(Option) + GetHandCost(Hand) - GetHandCost(Hands[0]);
		}
		const double Effort = Profile.Predict(Option.Radius) + SideEffort * FMath::Square(Option.Residual / 90.0);
		Option.Cost = Option.FixedCost + GetEffortCost(FMath::Min(Effort, 1.0));
		if (Option.Distance > 0.0)
		{
			Option.Penalty += TightPenalty * FMath::Clamp(1.0 - GetRoom(Option) / (BodyRoom * ArmLength), 0.0, 1.0);
		}
		if (!Fingers.IsZero())
		{
			FVector Natural = Profile.PredictFingers(Option.Radius);
			Natural.Y *= Hand == EHMHand::Left ? -1.0 : 1.0;
			const FVector Asked = FRotator(0.0, Option.Yaw, 0.0).UnrotateVector(Fingers);
			Option.Penalty += Natural.IsZero() ? 0.0 : 0.5 * FingerDoubt * (1.0 - (Natural | Asked));
		}
		Options.Add(Option);
	}

	bool FPlanner::MeasureEffort(double Near, double Far)
	{
		if (Near > Far)
		{
			Failures.Add(EHMReachReason::TooFar);
			return false;
		}
		// Com os dedos livres basta uma mão e uma direção: a outra mão é espelho dela, e o que não se alcança assim não se alcança de
		// jeito nenhum. Os dedos pedidos mudam de onde o punho serve, não até onde o corpo vai.
		const EHMHand Hand = Hands[0];
		const FVector Radial = GetRadial(bFacing ? FacingAngle : AwayAngle);
		// Metade do orçamento, no máximo: a medida não pode tomar o lugar das posições.
		const int32 MaxSamples = FMath::Max(Request.Settings->MaxCandidates / 2, 1);
		EHMReachReason Crowded = EHMReachReason::None;
		for (int32 Index = 0; Index < MaxSamples; ++Index)
		{
			const double Radius = FMath::Min(Near + Index * ProfileStep * ArmLength, Far);
			FVector Location = Request.Goal.Location + Radial * Radius;
			Location.Z = Request.Location.Z;
			++Plan.NumEvaluated;
			FHMReachGoal Goal = ToBody(Location, GetFacingYaw(Location, Hand));
			Goal.Fingers = FVector::ZeroVector;
			const FHMBodyReachSolution Reach = Solve(*Request.Body, Goal, Hand, MakeQuery());
			if (Reach.IsReachable())
			{
				const FVector Natural = Reach.HandRotation.GetAxisX();
				Profile.Samples.Add(FVector2D(Radius, Reach.Effort));
				Profile.Fingers.Add(FVector(Natural.X, Hand == EHMHand::Left ? -Natural.Y : Natural.Y, Natural.Z));
				Reached = FMath::Max(Reached, Radius);
			}
			else if (!Profile.Samples.IsEmpty())
			{
				// O punho pode voltar a servir mais longe ou por outro lado; o comprimento do braço, não.
				if (!IsWristReason(Reach.Reason))
				{
					Unreached = FMath::Min(Unreached, Radius);
				}
				break;
			}
			else if (Radius < Far && Index + 1 < MaxSamples && (Reach.Reason == EHMReachReason::TooClose || IsWristReason(Reach.Reason)))
			{
				// Quem se agacha precisa de espaço à frente, e de longe o punho dobra menos: mais longe pode servir.
				Crowded = Reach.Reason;
				continue;
			}
			else if (Reach.Class == EHMReachClass::OutOfReach || Radius >= Far)
			{
				// Nem mudando de distância. É o motivo que importa, e não o de estar longe agora.
				Failures.Entries.Reset();
				Failures.Add(Crowded != EHMReachReason::None ? Crowded : Reach.Reason);
				return false;
			}
			// Dali em diante o esforço cresce quase em linha reta, e avaliar além do alcance custa muito mais do que dentro dele.
			if (Radius >= Far || (Profile.Samples.Num() > 1 && Reach.Effort > Request.Settings->PreferredEffort))
			{
				break;
			}
		}
		return !Profile.Samples.IsEmpty();
	}

	void FPlanner::AddAround(double Near, double Far)
	{
		const double MinMove = Request.Settings->PosturalDistance;
		const auto Try = [this, MinMove](FVector Location)
		{
			Location.Z = Request.Location.Z;
			const double Travel = FVector::Dist2D(Location, Request.Location);
			if (Travel > MinMove && Travel <= Request.MaxTravel + UE_KINDA_SMALL_NUMBER && CheckRules(Location) == EHMReachReason::None)
			{
				for (const EHMHand Hand : Hands)
				{
					AddOption(Location, Hand);
				}
			}
		};

		const double Comfortable = FMath::Max(Profile.FindRadius(Request.Settings->PreferredEffort), FMath::Min3(BodyRoom * ArmLength, Profile.FindRadius(1.0), Far));
		const double MaxAngle = Request.MaxAngle;
		const double Reference = bFacing ? FacingAngle + FMath::Clamp(FMath::FindDeltaAngleDegrees(FacingAngle, AwayAngle), -MaxAngle, MaxAngle) : AwayAngle;
		// A posição atual levada ao raio confortável, ou até onde o modo deixa ir nessa direção.
		const FVector Projection = Request.Goal.Location + GetRadial(Reference) * Comfortable - Request.Location;
		Try(Request.Location + Projection.GetSafeNormal2D() * FMath::Min(Projection.Size2D(), Request.MaxTravel));
		for (int32 Ring = -2; true; ++Ring)
		{
			const double Radius = Comfortable + Ring * RingStep * ArmLength;
			if (Radius > Far || Radius >= Unreached)
			{
				break;
			}
			if (Radius < Near)
			{
				continue;
			}
			for (const double Offset : Offsets)
			{
				if (Ring != 0 || Offset != 0.0)
				{
					Try(Request.Goal.Location + GetRadial(Reference + Offset) * Radius);
				}
			}
			// Bem de frente para a superfície é onde sobra mais espaço entre ela e o corpo.
			if (bFacing && Reference != FacingAngle)
			{
				Try(Request.Goal.Location + GetRadial(FacingAngle) * Radius);
			}
		}
	}

	FHMReachGoal FPlanner::ToBody(const FVector& Location, double Yaw) const
	{
		return HumanMotion::Reach::Transform(Request.Goal, FTransform(FRotator(0.0, Yaw, 0.0), Location).Inverse());
	}

	FQuery FPlanner::MakeQuery() const
	{
		FQuery Query;
		Query.Limits = Request.Limits;
		Query.StepDistance = Request.Settings->StepDistance;
		Query.bFindReposition = false;
		return Query;
	}

	void FPlanner::StoreSolution(FOption& Option, const FHMBodyReachSolution& Reach)
	{
		if (Option.Stance == INDEX_NONE)
		{
			Option.Stance = Evaluated.AddDefaulted();
		}
		Option.Cost = Option.FixedCost + GetEffortCost(Reach.Effort);
		FStance& Stance = Evaluated[Option.Stance];
		Stance.Location = Option.Location;
		Stance.Yaw = FRotator::NormalizeAxis(Option.Yaw);
		Stance.Distance = Option.Distance;
		Stance.Turn = Option.Turn;
		Stance.Cost = Option.Cost;
		Stance.Reach = Reach;
		Stance.Rejection = Reach.IsReachable() ? EHMReachReason::None : Reach.Reason;
		if (Reach.IsReachable())
		{
			Reached = FMath::Max(Reached, Option.Radius);
		}
		else
		{
			Option.bDone = true;
			Failures.Add(Reach.Reason);
		}
	}

	void FPlanner::EvaluateOption(int32 Index)
	{
		FOption& Option = Options[Index];
		++Plan.NumEvaluated;
		StoreSolution(Option, Solve(*Request.Body, ToBody(Option.Location, Option.Yaw), Option.Hand, MakeQuery()));
		if (Option.bDone)
		{
			DropHarder(Option, Evaluated[Option.Stance].Reach.Reason);
		}
	}

	void FPlanner::EvaluateInPlace(int32 Index)
	{
		// A outra mão entra como uma segunda opção, sempre depois da que SolveHands prefere: serve se o braço dela estiver obstruído.
		FHMBodyReachSolution OtherReach;
		const FHMBodyReachSolution Reach = SolveHands(*Request.Body, ToBody(Options[Index].Location, Options[Index].Yaw), Request.Hands, MakeQuery(), &OtherReach);
		Plan.NumEvaluated += Hands.Num();
		FOption Other = Options[Index];
		Options[Index].Hand = Reach.Hand;
		Options[Index].FixedCost = GetHandCost(Reach.Hand) - GetHandCost(Hands[0]);
		StoreSolution(Options[Index], Reach);
		if (OtherReach.IsReachable())
		{
			Other.Hand = OtherReach.Hand;
			Other.FixedCost = GetHandCost(OtherReach.Hand) - GetHandCost(Hands[0]);
			StoreSolution(Other, OtherReach);
			Other.Penalty = FMath::Max(Options[Index].Cost - Other.Cost, 0.0) + UE_KINDA_SMALL_NUMBER;
			Options.Add(Other);
		}
	}

	/** Quem falhou por distância ou ângulo leva junto as posições ainda mais difíceis: uma avaliação que falha custa como dez que não. */
	void FPlanner::DropHarder(const FOption& Failed, EHMReachReason Reason)
	{
		const bool bWrist = IsWristReason(Reason);
		for (FOption& Option : Options)
		{
			if (Option.bDone || Option.Stance != INDEX_NONE || Option.Hand == EHMHand::None || Option.Residual < Failed.Residual - 1.0)
			{
				continue;
			}
			if (bWrist)
			{
				// O punho depende do lado e da distância, sem uma ordem entre as posições: só as quase iguais caem junto.
				Option.bDone = Option.Hand == Failed.Hand && FMath::Abs(Option.Radius - Failed.Radius) < WristRange * ArmLength
					&& ((!bFacing && Fingers.IsZero()) || FMath::Abs(FMath::FindDeltaAngleDegrees(Option.Angle, Failed.Angle)) < 10.0);
			}
			else if (Reason == EHMReachReason::TooClose)
			{
				Option.bDone = Option.Radius <= Failed.Radius + UE_KINDA_SMALL_NUMBER;
			}
			else
			{
				Option.bDone = Option.Radius >= Failed.Radius - UE_KINDA_SMALL_NUMBER;
			}
		}
		if (!bWrist && Reason != EHMReachReason::TooClose)
		{
			Unreached = FMath::Min(Unreached, Failed.Radius);
		}
	}

	void FPlanner::Refuse(const FOption& Refused, EHMReachReason Reason)
	{
		Refusals.Add(Reason);
		if (Reason == EHMReachReason::NoStance || Reason == EHMReachReason::PathObstructed)
		{
			// O corpo não cabe ali, ou não chega lá: com a outra mão seria o mesmo.
			for (FOption& Option : Options)
			{
				Option.bDone |= Option.Distance > 0.0 && FVector::DistSquared2D(Option.Location, Refused.Location) < 1.0;
			}
		}
		if (Reason == EHMReachReason::NoStance)
		{
			++NumNoRoom;
			const FVector2D Goal(Request.Goal.Location);
			const FVector2D Place(Refused.Location);
			Blocked.Add(Place);
			for (FOption& Option : Options)
			{
				if (Option.bStraight)
				{
					// Num vão, o corpo não cabe de um lado nem do outro, e cabe no meio. A linha reta até o alvo só responde pelo que se viu nela.
					if (Refused.bStraight)
					{
						Option.Clearance = FMath::Min(Option.Clearance, FMath::Max(Option.Radius - Refused.Radius, 0.0));
					}
				}
				else
				{
					for (const FVector2D& Other : Blocked)
					{
						Option.Clearance = FMath::Min(Option.Clearance, GetTriangleDistance(FVector2D(Option.Location), Goal, Place, Other));
					}
				}
				if (bFacing && GetRoom(Refused) < BodyRoom * ArmLength)
				{
					// Tão perto assim, foi a própria superfície que não deixou, e ela continua para os lados.
					Option.Clearance = FMath::Min(Option.Clearance, FMath::Max(GetRoom(Option) - GetRoom(Refused), 0.0));
				}
			}
			return;
		}
		for (FOption& Option : Options)
		{
			double Likeness = 0.0;
			if (Reason == EHMReachReason::PathObstructed)
			{
				// O que está no caminho faz sombra: quem fica na mesma direção, vista de onde o personagem está, tem o mesmo obstáculo.
				const double Around = GetAngleBetween(Refused.Location - Request.Location, Option.Location - Request.Location);
				Likeness = 1.0 - Around / PathShadow;
			}
			else if (Reason != EHMReachReason::ArmObstructed || Option.Hand == Refused.Hand)
			{
				// Um braço obstruído não diz nada sobre o outro. O mesmo pode bater de longe, por cima do móvel, e de perto, na lateral dele.
				const double Around = GetAngleBetween(Refused.Location - Request.Goal.Location, Option.Location - Request.Goal.Location);
				Likeness = FMath::Max(1.0 - Around / RefusalAngle, 0.0) * (1.0 - FMath::Abs(Option.Radius - Refused.Radius) / (RefusalRetreat * ArmLength));
			}
			Option.Penalty += SideRefusal * FMath::Max(Likeness, 0.0);
		}
	}

	void FPlanner::Refine(int32 Accepted)
	{
		const FOption Start = Options[Accepted];
		double Outer = Start.Radius;
		double Inner = Profile.FindRadius(Request.Settings->PreferredEffort);
		for (const FOption& Option : Options)
		{
			const bool bRefused = Option.bDone && Option.Stance != INDEX_NONE && Option.Radius < Outer;
			if (bRefused && FMath::Abs(FMath::FindDeltaAngleDegrees(Option.Angle, Start.Angle)) < 1.0)
			{
				Inner = FMath::Max(Inner, Option.Radius);
			}
		}
		for (int32 Attempt = 0; Attempt < MaxRefinements && Outer - Inner > RingStep * ArmLength; ++Attempt)
		{
			const double Middle = 0.5 * (Inner + Outer);
			FVector Location = Request.Goal.Location + GetRadial(Start.Angle) * Middle;
			Location.Z = Plan.Best.Location.Z;
			if (FVector::Dist2D(Location, Request.Location) <= Request.Settings->PosturalDistance)
			{
				// Um passo tão curto não seria dado: o corpo ficaria onde está, e é daqui que não serve.
				Inner = Middle;
				continue;
			}
			const int32 Index = Options.Num();
			if (Plan.NumEvaluated >= Request.Settings->MaxCandidates || Plan.NumValidated >= Request.Settings->MaxValidated
				|| FVector::Dist2D(Location, Request.Location) > Request.MaxTravel || CheckRules(Location) != EHMReachReason::None)
			{
				return;
			}
			AddOption(Location, Start.Hand);
			if (Index == Options.Num())
			{
				return;
			}
			EvaluateOption(Index);
			if (Options[Index].bDone || Options[Index].Cost > Plan.Best.Cost + RefinementCost)
			{
				return;
			}
			FStance& Stance = Evaluated[Options[Index].Stance];
			++Plan.NumValidated;
			if (Validate(Stance) && FMath::Abs(Stance.Location.Z - Location.Z) <= FloorTolerance)
			{
				Plan.Best = Stance;
				Outer = Middle;
			}
			else
			{
				Inner = Middle;
			}
		}
	}

	void FPlanner::Evaluate(int32 Index)
	{
		if (Options[Index].Hand == EHMHand::None)
		{
			EvaluateInPlace(Index);
		}
		else
		{
			EvaluateOption(Index);
		}
	}

	void FPlanner::PreferStaying()
	{
		// Avaliar no lugar acrescenta a outra mão ao fim da lista, e ela também é conferida aqui. São poucas, e não contam nos limites da busca.
		for (int32 Index = 0; Index < Options.Num(); ++Index)
		{
			if (Options[Index].bDone || Options[Index].Distance > 0.0)
			{
				continue;
			}
			// O custo previsto não basta para descartar: aqui um centímetro de erro faria o personagem andar à toa.
			if (Options[Index].Stance == INDEX_NONE)
			{
				Evaluate(Index);
			}
			if (!Options[Index].bDone && Options[Index].Cost < Plan.Best.Cost)
			{
				FStance& Stance = Evaluated[Options[Index].Stance];
				Options[Index].bDone = true;
				++Plan.NumValidated;
				if (Validate(Stance))
				{
					Plan.Best = Stance;
				}
			}
		}
	}

	bool FPlanner::Search(double MaxCost)
	{
		const int32 MaxEvaluated = FMath::Max(Request.Settings->MaxCandidates, 1);
		int32 MaxValidated = FMath::Max(Request.Settings->MaxValidated, 1);
		int32 Accepted = INDEX_NONE;
		while (true)
		{
			// Afastar-se só ajuda até onde o alcance é provável: no meio do que falta medir, como numa bisseção.
			const double Urgency = RetreatUrgency * NumNoRoom / ArmLength;
			const double Outermost = 0.5 * (Reached + Unreached);
			const auto GetKey = [this, Urgency, Outermost](const FOption& Option)
			{
				const double Beyond = Option.Stance != INDEX_NONE ? 0.0 : FMath::Clamp((Option.Radius - Reached) / FMath::Max(Unreached - Reached, 1.0), 0.0, 1.0);
				const double Doubt = FMath::Max(1.0 - Option.Clearance / (BlockedReach * ArmLength), 0.0);
				return Option.Cost + Option.Penalty + ReachDoubt * Beyond + BodyRefusal * Doubt - Urgency * FMath::Min(Option.Radius, Outermost);
			};
			int32 Next = INDEX_NONE;
			for (int32 Index = 0; Index < Options.Num(); ++Index)
			{
				const FOption& Option = Options[Index];
				const bool bAffordable = Option.Stance != INDEX_NONE || Plan.NumEvaluated < MaxEvaluated;
				if (!Option.bDone && bAffordable && Option.Cost <= MaxCost
					&& (Next == INDEX_NONE || GetKey(Option) < GetKey(Options[Next])))
				{
					Next = Index;
				}
			}
			if (Next == INDEX_NONE || Plan.NumValidated >= MaxValidated)
			{
				break;
			}
			// O custo de quem ainda não foi avaliado é uma previsão: avaliado, ele volta para a fila com o custo exato.
			if (Options[Next].Stance == INDEX_NONE)
			{
				Evaluate(Next);
				continue;
			}

			FOption& Option = Options[Next];
			FStance& Stance = Evaluated[Option.Stance];
			++Plan.NumValidated;
			if (!Validate(Stance))
			{
				Option.bDone = true;
				Refuse(Option, Stance.Rejection != EHMReachReason::None ? Stance.Rejection : EHMReachReason::NoStance);
				continue;
			}
			if (FMath::Abs(Stance.Location.Z - Option.Location.Z) > FloorTolerance && Plan.NumEvaluated < MaxEvaluated)
			{
				// O piso de lá não é o daqui: com outra altura o alvo pede outro alcance, e o braço tem de ser conferido de novo.
				Option.Location.Z = Stance.Location.Z;
				EvaluateOption(Next);
				continue;
			}
			// As recusas mudam a ordem da fila, não o que é melhor: a primeira aceita pode custar mais que outra que ficou para trás.
			Plan.bFound = true;
			Plan.Best = Stance;
			Plan.Reason = EHMReachReason::None;
			Option.bDone = true;
			MaxCost = Stance.Cost - RefinementCost;
			MaxValidated = Accepted == INDEX_NONE ? FMath::Min(MaxValidated, Plan.NumValidated + MaxImprovements) : MaxValidated;
			Accepted = Next;
		}
		if (Accepted == INDEX_NONE)
		{
			return false;
		}
		if (Plan.Best.Distance > 0.0 && NumNoRoom > 0)
		{
			Refine(Accepted);
		}
		if (Plan.Best.Distance > 0.0 || Plan.Best.Turn != 0.0)
		{
			PreferStaying();
		}
		return true;
	}

	void FPlanner::Run(TArray<FStance>* OutCandidates)
	{
		if (!Prepare())
		{
			return;
		}
		const bool bCanWalk = Request.MaxTravel >= Request.Settings->PosturalDistance;
		const bool bCanMove = bCanWalk || Request.MaxTurn > 0.0;
		const EHMReachReason InPlace = CheckRules(Request.Location);
		if (InPlace != EHMReachReason::None)
		{
			Failures.Add(InPlace);
		}
		else if (!bCanMove || IsWithinArm())
		{
			AddOption(Request.Location, EHMHand::None);
			if (!Options.IsEmpty())
			{
				EvaluateInPlace(0);
			}
		}

		// Ninguém que saia do lugar custa menos que MoveCost: quem fica por menos que isso já é o melhor.
		if (!Search(MoveCost) && bCanMove)
		{
			const double Near = FMath::Max3(MinRadius * ArmLength, static_cast<double>(Request.MinDistance), StartRadius - Request.MaxTravel);
			const double Limit = Request.MaxDistance > 0.0f ? FMath::Min(ReachBound, static_cast<double>(Request.MaxDistance)) : ReachBound;
			const double Far = FMath::Min(Limit, StartRadius + Request.MaxTravel);
			if (MeasureEffort(FMath::Min(Near, FMath::Max(Far, StartRadius - Request.MaxTravel)), Far))
			{
				if (InPlace == EHMReachReason::None)
				{
					if (Options.IsEmpty())
					{
						AddOption(Request.Location, EHMHand::None);
					}
					for (const EHMHand Hand : Hands)
					{
						AddOption(Request.Location, Hand);
					}
				}
				if (bCanWalk)
				{
					AddAround(Near, Far);
				}
				Search(TNumericLimits<double>::Max());
			}
		}
		else if (!Plan.bFound)
		{
			Search(TNumericLimits<double>::Max());
		}
		if (!Plan.bFound)
		{
			EHMReachReason Failure = Failures.GetMostFrequent(EHMReachReason::NoStance);
			if (Refusals.Entries.IsEmpty() && (Failure == EHMReachReason::TooFar || Failure == EHMReachReason::TooClose))
			{
				// Sem procurar reposicionamento, a avaliação só sabe dizer "longe" ou "perto". A completa distingue o que nenhum lugar resolve.
				FQuery Query = MakeQuery();
				Query.bFindReposition = true;
				const FHMBodyReachSolution Reach = SolveHands(*Request.Body, ToBody(Request.Location, Request.Yaw), Request.Hands, Query);
				Failure = Reach.Class == EHMReachClass::OutOfReach ? Reach.Reason : Failure;
			}
			Plan.Reason = Refusals.GetMostFrequent(Failure);
		}
		if (OutCandidates)
		{
			OutCandidates->Append(Evaluated);
		}
	}
}

namespace HumanMotion::Reach
{
	FStancePlan PlanStance(const FStanceRequest& Request, FStanceValidator Validate, TArray<FStance>* OutCandidates)
	{
		if (OutCandidates)
		{
			OutCandidates->Reset();
		}
		FStancePlan Plan;
		HumanMotion::StancePlannerPrivate::FPlanner(Request, Validate, Plan).Run(OutCandidates);
		return Plan;
	}
}
