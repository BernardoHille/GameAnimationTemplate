// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMPerception.h"

namespace HumanMotion::PerceptionPrivate
{
	/** Mudança de uma articulação, ou do alvo visto pelo corpo, que não vale uma avaliação nova. cm e cosseno (cerca de meio grau). */
	constexpr double SameLocation = 0.25;
	constexpr double SameDirection = 0.99996;

	/** O alvo escolhido envelhece mais depressa: é o que mais importa manter em dia, e ainda assim ninguém fica sem a vez. */
	constexpr double SelectedAgeing = 2.0;

	/**
	 * Quem já foi avaliado continua a ser até este tanto além do limite de onde só se estima. A estimativa é otimista com as alturas: sem a
	 * folga, um alvo alto demais bem nesse limite entraria e sairia da seleção a cada atualização. cm.
	 */
	constexpr double EstimateMargin = 10.0;

	/** Superfície mais deitada que isto (45°, como para o planejador de posição) pode ser tocada por qualquer lado. Parte horizontal da normal. */
	constexpr double MinSideNormal = 0.7071;
	/** Em cima do ponto não há lado. cm. */
	constexpr double MinSideDistance = 5.0;
	/** Parte horizontal da direção da câmera abaixo da qual ela olha para o chão, sem lado. */
	constexpr double MinSideView = 0.2;

	bool IsSameLocation(const FVector& A, const FVector& B)
	{
		return FVector::DistSquared(A, B) <= FMath::Square(SameLocation);
	}

	bool IsSameDirection(const FVector& A, const FVector& B)
	{
		return A.IsNearlyZero() || B.IsNearlyZero() ? A.IsNearlyZero() == B.IsNearlyZero() : (A.GetSafeNormal() | B.GetSafeNormal()) >= SameDirection;
	}

	bool IsSameGoal(const FHMReachGoal& A, const FHMReachGoal& B)
	{
		return A.Contact == B.Contact && IsSameLocation(A.Location, B.Location) && IsSameDirection(A.Normal, B.Normal) && IsSameDirection(A.Fingers, B.Fingers);
	}

	bool IsSameLength(float A, float B)
	{
		return FMath::Abs(A - B) <= SameLocation;
	}

	bool IsSameBody(const FHMBodyGeometry& A, const FHMBodyGeometry& B)
	{
		bool bSame = A.bValid == B.bValid && IsSameLength(A.Height, B.Height) && IsSameLocation(A.Pelvis, B.Pelvis) && IsSameLocation(A.Neck, B.Neck)
			&& IsSameLocation(A.Head, B.Head) && A.Spine.Num() == B.Spine.Num() && IsSameLength(A.HeelLength, B.HeelLength)
			&& IsSameLength(A.ToeLength, B.ToeLength) && IsSameLength(A.FootWidth, B.FootWidth);
		for (int32 Index = 0; bSame && Index < A.Spine.Num(); ++Index)
		{
			bSame = IsSameLocation(A.Spine[Index], B.Spine[Index]);
		}
		for (int32 Side = 0; bSame && Side < 2; ++Side)
		{
			const FHMArmGeometry& ArmA = A.Arms[Side];
			const FHMArmGeometry& ArmB = B.Arms[Side];
			const FHMLegGeometry& LegA = A.Legs[Side];
			const FHMLegGeometry& LegB = B.Legs[Side];
			bSame = ArmA.bValid == ArmB.bValid && IsSameLocation(ArmA.Clavicle, ArmB.Clavicle) && IsSameLocation(ArmA.Shoulder, ArmB.Shoulder)
				&& IsSameLocation(ArmA.Elbow, ArmB.Elbow) && IsSameLocation(ArmA.Wrist, ArmB.Wrist) && IsSameLength(ArmA.UpperLength, ArmB.UpperLength)
				&& IsSameLength(ArmA.LowerLength, ArmB.LowerLength) && IsSameLocation(ArmA.PalmOffset, ArmB.PalmOffset)
				&& IsSameLocation(ArmA.FingertipOffset, ArmB.FingertipOffset) && IsSameLocation(LegA.Hip, LegB.Hip) && IsSameLocation(LegA.Ankle, LegB.Ankle)
				&& IsSameLength(LegA.UpperLength, LegB.UpperLength) && IsSameLength(LegA.LowerLength, LegB.LowerLength);
		}
		return bSame;
	}

	bool IsFinite(const FHMBodyGeometry& Body)
	{
		FVector Sum = Body.Pelvis + Body.Neck + Body.Head;
		double Lengths = Body.Height + Body.HeelLength + Body.ToeLength + Body.FootWidth;
		for (const FVector& Vertebra : Body.Spine)
		{
			Sum += Vertebra;
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FHMArmGeometry& Arm = Body.Arms[Side];
			const FHMLegGeometry& Leg = Body.Legs[Side];
			Sum += Arm.Clavicle + Arm.Shoulder + Arm.Elbow + Arm.Wrist + Arm.PalmOffset + Arm.FingertipOffset + Leg.Hip + Leg.Ankle;
			Lengths += Arm.GetLength() + Leg.GetLength();
		}
		// Um valor não finito não sai de uma soma.
		return !Sum.ContainsNaN() && FMath::IsFinite(Lengths);
	}

	/** A até uma altura do corpo acima ou abaixo do meio dele: bem mais do que se alcança, para o debug ainda explicar a recusa. */
	bool IsNearHeight(const FHMBodyGeometry& Body, double Height)
	{
		return FMath::Abs(Height - 0.5 * Body.Height) <= Body.Height;
	}

	double GetAngle(const FVector& A, const FVector& B)
	{
		return FMath::RadiansToDegrees(FMath::Atan2((A ^ B).Size(), A | B));
	}
}

namespace HumanMotion::Perception
{
	using namespace HumanMotion::PerceptionPrivate;

	// --- Ritmo ---

	void FUpdateClock::Reset(double InPhase)
	{
		*this = FUpdateClock();
		Phase = FMath::IsFinite(InPhase) ? FMath::Clamp(InPhase, 0.0, 1.0) : 0.0;
	}

	bool FUpdateClock::Advance(double DeltaTime, double Rate, double& OutElapsed)
	{
		OutElapsed = 0.0;
		if (FMath::IsFinite(DeltaTime) && DeltaTime > 0.0 && FMath::IsFinite(Rate) && Rate > 0.0)
		{
			SinceUpdate += DeltaTime;
			Phase += DeltaTime * Rate;
		}
		if (Phase < 1.0 && !bRequested)
		{
			return false;
		}
		// O que passou de um intervalo conta para o próximo. O que passou de dois se perdeu: refazer a conta não o traria de volta.
		Phase = FMath::Frac(Phase);
		OutElapsed = SinceUpdate;
		SinceUpdate = 0.0;
		bRequested = false;
		return true;
	}

	// --- Regras e estimativas ---

	bool CombineHandRules(EHMHandRule Point, EHMHandRule Requested, EHMHandRule& OutRule)
	{
		const auto IsOnly = [](EHMHandRule Rule) { return Rule == EHMHandRule::OnlyLeft || Rule == EHMHandRule::OnlyRight; };
		if (IsOnly(Point) && IsOnly(Requested) && Point != Requested)
		{
			OutRule = Point;
			return false;
		}
		const bool bPointDecides = IsOnly(Point) || Requested == EHMHandRule::Any;
		OutRule = bPointDecides ? Point : Requested;
		return true;
	}

	FReachBounds GetReachBounds(const FHMBodyGeometry& Body, const FHMReachLimits& Limits)
	{
		FReachBounds Bounds;
		Bounds.Lowest = UE_DOUBLE_BIG_NUMBER;
		const double LegLength = FMath::Max(Body.Legs[0].GetLength(), Body.Legs[1].GetLength());
		for (const FHMArmGeometry& Arm : Body.Arms)
		{
			if (!Arm.bValid)
			{
				continue;
			}
			// Cada parte no melhor caso, como se todas pudessem ajudar inteiras na mesma direção.
			const double Hand = FMath::Max(Arm.PalmOffset.Size(), Arm.FingertipOffset.Size());
			const double Reach = Arm.GetLength() * Limits.MaxExtension + Hand + FVector::Dist(Arm.Clavicle, Arm.Shoulder) * FMath::Sin(FMath::DegreesToRadians(Limits.MaxClavicle));
			const FVector Trunk = Arm.Shoulder - Body.Pelvis;
			const double Tilt = FMath::Abs(Trunk.Y) * FMath::Sin(FMath::DegreesToRadians(Limits.MaxSideLean));
			const double Lowered = Trunk.Z * FMath::Cos(FMath::DegreesToRadians(FMath::Min(Limits.MaxForwardLean + Limits.MaxSideLean, 90.0f)));
			Bounds.Distance = FMath::Max(Bounds.Distance, Body.Pelvis.Size2D() + Limits.MaxPelvisShift + Trunk.Size() + Reach);
			Bounds.Highest = FMath::Max(Bounds.Highest, Arm.Shoulder.Z + Tilt + Reach);
			Bounds.Lowest = FMath::Min(Bounds.Lowest, Body.Pelvis.Z - LegLength * Limits.MaxPelvisDrop + Lowered - Tilt - Reach);
		}
		return Bounds;
	}

	FHMBodyReachSolution EstimateFarReach(const FReachBounds& Bounds, const FVector& Location)
	{
		FHMBodyReachSolution Reach;
		const double Distance = Location.Size2D();
		Reach.StepNeeded = static_cast<float>(FMath::Max(0.0, Distance - Bounds.Distance));
		Reach.TurnNeeded = Distance > MinSideDistance ? static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Location.Y, Location.X))) : 0.0f;
		Reach.Effort = 1.0f;
		if (Location.Z > Bounds.Highest || Location.Z < Bounds.Lowest)
		{
			Reach.Class = EHMReachClass::OutOfReach;
			Reach.Reason = Location.Z > Bounds.Highest ? EHMReachReason::TooHigh : EHMReachReason::TooLow;
		}
		else
		{
			Reach.Class = EHMReachClass::RequiresApproach;
			Reach.Reason = EHMReachReason::TooFar;
		}
		return Reach;
	}

	void ApplyPointLimits(const FHMInteractionPoint& Point, const FVector& ToBody, const FVector& Normal, float StepDistance, FHMBodyReachSolution& Reach)
	{
		if (!Reach.IsReachable() && Reach.Class != EHMReachClass::RequiresTurn && Reach.Class != EHMReachClass::RequiresStep)
		{
			// Já é preciso ir até lá, ou não adianta ir.
			return;
		}
		const double Distance = ToBody.Size2D();
		double Travel = 0.0;
		EHMReachReason Reason = EHMReachReason::None;
		if (Point.MaxDistance > 0.0f && Distance > Point.MaxDistance)
		{
			Travel = Distance - Point.MaxDistance;
			Reason = EHMReachReason::TooFar;
		}
		else if (Distance < Point.MinDistance)
		{
			Travel = Point.MinDistance - Distance;
			Reason = EHMReachReason::TooClose;
		}
		if (Point.bUseNormal && Normal.Size2D() > MinSideNormal && Distance > MinSideDistance)
		{
			const double Excess = GetAngle(FVector(Normal.X, Normal.Y, 0.0), FVector(ToBody.X, ToBody.Y, 0.0)) - Point.MaxAngle;
			if (Excess > 0.0)
			{
				// A volta em torno do ponto, em linha reta.
				Travel = FMath::Max(Travel, 2.0 * Distance * FMath::Sin(FMath::DegreesToRadians(FMath::Min(Excess, 180.0) * 0.5)));
				Reason = EHMReachReason::WrongSide;
			}
		}
		if (Reason != EHMReachReason::None && (Reach.Class != EHMReachClass::RequiresStep || Travel > Reach.StepNeeded))
		{
			Reach.Class = Travel <= StepDistance ? EHMReachClass::RequiresStep : EHMReachClass::RequiresApproach;
			Reach.Reason = Reason;
			Reach.StepNeeded = static_cast<float>(Travel);
		}
	}

	// --- Percepção ---

	void FPerception::SetBody(const FHMBodyGeometry& InBody)
	{
		if (!InBody.bValid || !IsFinite(InBody))
		{
			Body.bValid = false;
		}
		else if (!IsSameBody(Body, InBody))
		{
			Body = InBody;
			ExpireReach();
		}
	}

	void FPerception::SetHandChoice(const HumanMotion::Reach::FHandChoice& InChoice)
	{
		if (Hands.Rule != InChoice.Rule || Hands.Dominant != InChoice.Dominant || Hands.Bias != InChoice.Bias || Hands.bLeftBusy != InChoice.bLeftBusy
			|| Hands.bRightBusy != InChoice.bRightBusy)
		{
			Hands = InChoice;
			ExpireReach();
		}
	}

	void FPerception::ExpireReach()
	{
		// Zero é reservado para quem nunca foi avaliado.
		Revision = FMath::Max(Revision + 1, 1u);
	}

	void FPerception::ExpireSight()
	{
		for (FMemory& Memory : Memories)
		{
			Memory.bSightExpired = true;
		}
	}

	void FPerception::Reset()
	{
		Selector.Reset();
		Candidates.Reset();
		Memories.Reset();
		OldMemories.Reset();
		NumSolved = 0;
	}

	FPerception::FMemory FPerception::Recall(const FHMInteractionPointRef& Ref, int32 Hint) const
	{
		// A lista quase sempre volta na mesma ordem.
		if (OldMemories.IsValidIndex(Hint) && OldMemories[Hint].Ref == Ref)
		{
			return OldMemories[Hint];
		}
		const FMemory* Found = OldMemories.FindByPredicate([&Ref](const FMemory& Entry) { return Entry.Ref == Ref; });
		FMemory Memory = Found ? *Found : FMemory();
		Memory.Ref = Ref;
		return Memory;
	}

	void FPerception::AddTurn(int32 Index, bool bKnown, double Age)
	{
		const bool bSelected = Memories[Index].Ref == Selector.GetSelected();
		Turns.Add({ Index, bKnown ? Age * (bSelected ? SelectedAgeing : 1.0) : UE_DOUBLE_BIG_NUMBER, Candidates[Index].Score });
	}

	void FPerception::SortTurns()
	{
		// Entre os que nunca tiveram a vez, primeiro o mais provável de ser escolhido.
		Turns.Sort([](const FTurn& A, const FTurn& B) { return A.Age != B.Age ? A.Age > B.Age : A.Score != B.Score ? A.Score > B.Score : A.Index < B.Index; });
	}

	void FPerception::Score(int32 Index, const FPoint& Point, const FSettings& Settings)
	{
		HumanMotion::Reach::FSelectionFacts Facts;
		Facts.Priority = Point.State.Point.Priority;
		Facts.bEnabled = Point.State.Point.bEnabled;
		Facts.bAllowed = Point.bAllowed;
		Facts.bReserved = Point.bReserved;
		Facts.bAllowApproach = Point.State.Point.bAllowApproach;
		Facts.Mode = Settings.Mode;
		Facts.MaxTravel = Settings.Mode == EHMApproachMode::Automatic ? Settings.Approach->AutomaticDistance : Settings.Approach->AssistedDistance;
		Facts.MaxTurn = Settings.Mode == EHMApproachMode::Automatic ? 180.0f : Settings.Approach->AssistedTurn;
		HumanMotion::Reach::ScoreCandidate(Candidates[Index], Facts, *Settings.Scoring);
	}

	void FPerception::Update(TConstArrayView<FPoint> Points, const FView& View, const FSettings& Settings, double DeltaTime, FSight CanSee)
	{
		check(Settings.Scoring && Settings.Limits && Settings.Approach);

		const FHMTargetScoring& Scoring = *Settings.Scoring;
		const double Elapsed = FMath::IsFinite(DeltaTime) ? FMath::Max(DeltaTime, 0.0) : 0.0;
		Swap(Memories, OldMemories);
		Memories.Reset();
		Candidates.Reset();
		NumSolved = 0;

		const bool bUsable = Body.bValid && !View.Body.ContainsNaN() && !View.CameraLocation.ContainsNaN() && !View.CameraDirection.ContainsNaN();
		const FReachBounds Bounds = GetReachBounds(Body, *Settings.Limits);
		const FTransform ToBody = FTransform(View.Body.GetRotation(), View.Body.GetLocation()).Inverse();

		// Medidas baratas de todos, com o alcance que já se conhecia. Quem não pode ser escolhido nem com um alcance perfeito para aqui.
		Turns.Reset();
		for (int32 PointIndex = 0; bUsable && PointIndex < Points.Num(); ++PointIndex)
		{
			const FPoint& Point = Points[PointIndex];
			const FVector Location = Point.State.World.GetLocation();
			const FVector Local = ToBody.TransformPositionNoScale(Location);
			// No plano, como a nota da distância. Medida na diagonal, um alvo no chão ou no alto sairia da lista antes do limite em que entra na
			// seleção, e ficaria a entrar e sair dela.
			if (!Point.Ref.IsSet() || Point.State.World.ContainsNaN() || Local.Size2D() > Scoring.Radius || !IsNearHeight(Body, Local.Z))
			{
				continue;
			}

			const int32 Index = Memories.Add(Recall(Point.Ref, Memories.Num()));
			FMemory& Memory = Memories[Index];
			Memory.PointIndex = PointIndex;
			Memory.ReachAge += Elapsed;
			Memory.SightAge += Elapsed;

			FHMInteractionCandidate& Candidate = Candidates.AddDefaulted_GetRef();
			Candidate.Ref = Point.Ref;
			Candidate.Location = Location;
			Candidate.Distance = static_cast<float>(Local.Size2D());
			Candidate.BodyAngle = Candidate.Distance > MinSideDistance ? static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X))) : 0.0f;
			// O centro da tela passa ao lado do corpo quando a câmera fica sobre o ombro: por ele, o escolhido seria o vizinho do alvo que está
			// à frente. Vale o maior dos dois desvios, o da câmera e o de quem olha do corpo para o mesmo lado que ela.
			double ViewAngle = GetAngle(View.CameraDirection, Location - View.CameraLocation);
			if (!Scoring.bAimByScreen && Candidate.Distance > MinSideDistance && View.CameraDirection.Size2D() > MinSideView)
			{
				ViewAngle = FMath::Max(ViewAngle, GetAngle(FVector(View.CameraDirection.X, View.CameraDirection.Y, 0.0), View.Body.TransformVectorNoScale(FVector(Local.X, Local.Y, 0.0))));
			}
			Candidate.CameraAngle = static_cast<float>(ViewAngle);
			Candidate.bVisibilityKnown = false;

			Candidate.Reach.Class = EHMReachClass::DirectReach;
			Candidate.Reach.Reason = EHMReachReason::None;
			Score(Index, Point, Settings);
			const bool bRelevant = Candidate.Rejection == EHMReachReason::None;

			EHMHandRule Rule = EHMHandRule::Any;
			const FHMReachGoal Goal = HumanMotion::Reach::Transform(Point.State.MakeGoal(), ToBody);
			Memory.bReachKnown = true;
			if (!CombineHandRules(Point.State.Point.Hand, Hands.Rule, Rule))
			{
				Memory.Solution = FHMBodyReachSolution();
				Memory.Solution.Class = EHMReachClass::OutOfReach;
				Memory.Solution.Reason = EHMReachReason::HandNotAllowed;
				Memory.Revision = 0;
			}
			else if (Candidate.Distance > Bounds.Distance + Settings.Approach->StepDistance + (Memory.Revision != 0 ? EstimateMargin : 0.0) || Local.Z > Bounds.Highest
				|| Local.Z < Bounds.Lowest)
			{
				Memory.Solution = EstimateFarReach(Bounds, Local);
				Memory.Revision = 0;
			}
			else if (Memory.Revision != Revision || Memory.Rule != Rule || !IsSameGoal(Memory.Goal, Goal))
			{
				Memory.bReachKnown = Memory.Revision != 0;
				if (!Memory.bReachKnown)
				{
					Memory.Solution = EstimateFarReach(Bounds, Local);
				}
				if (bRelevant)
				{
					AddTurn(Index, Memory.bReachKnown, Memory.ReachAge);
				}
			}
		}

		SortTurns();
		HumanMotion::Reach::FQuery Query;
		Query.Limits = Settings.Limits;
		Query.StepDistance = Settings.Approach->StepDistance;
		for (; NumSolved < FMath::Min(Turns.Num(), MaxSolves); ++NumSolved)
		{
			FMemory& Memory = Memories[Turns[NumSolved].Index];
			const FHMInteractionPointState& State = Points[Memory.PointIndex].State;
			HumanMotion::Reach::FHandChoice Choice = Hands;
			CombineHandRules(State.Point.Hand, Hands.Rule, Choice.Rule);
			const FHMBodyReachSolution Previous = Memory.Solution;
			Query.Previous = Memory.Revision != 0 && Previous.Hand != EHMHand::None ? &Previous : nullptr;
			Memory.Goal = HumanMotion::Reach::Transform(State.MakeGoal(), ToBody);
			Memory.Rule = Choice.Rule;
			Memory.Solution = HumanMotion::Reach::SolveHands(Body, Memory.Goal, Choice, Query);
			Memory.Revision = Revision;
			Memory.ReachAge = 0.0;
			Memory.bReachKnown = true;
		}

		// Com o alcance em mãos, sobra conferir a visão de quem ainda pode ser escolhido.
		Turns.Reset();
		for (int32 Index = 0; Index < Memories.Num(); ++Index)
		{
			FMemory& Memory = Memories[Index];
			const FPoint& Point = Points[Memory.PointIndex];
			Candidates[Index].Reach = Memory.Solution;
			ApplyPointLimits(Point.State.Point, View.Body.GetLocation() - Candidates[Index].Location, Point.State.GetNormal(), Settings.Approach->StepDistance, Candidates[Index].Reach);
			Score(Index, Point, Settings);
			if (Candidates[Index].Rejection == EHMReachReason::None && Memory.bReachKnown
				&& (!Memory.bSightKnown || Memory.bSightExpired || Memory.SightAge >= Scoring.VisibilityLifetime))
			{
				AddTurn(Index, Memory.bSightKnown, Memory.SightAge);
			}
		}
		SortTurns();
		for (const FTurn& Turn : Turns)
		{
			FMemory& Memory = Memories[Turn.Index];
			const TOptional<bool> Seen = CanSee(Points[Memory.PointIndex]);
			if (!Seen.IsSet())
			{
				break;
			}
			Memory.bVisible = Seen.GetValue();
			Memory.bSightKnown = true;
			Memory.bSightExpired = false;
			Memory.SightAge = 0.0;
		}
		for (int32 Index = 0; Index < Memories.Num(); ++Index)
		{
			FHMInteractionCandidate& Candidate = Candidates[Index];
			Candidate.bVisibilityKnown = Memories[Index].bSightKnown;
			Candidate.bVisible = Memories[Index].bVisible;
			if (Candidate.Rejection == EHMReachReason::None && Candidate.bVisibilityKnown && !Candidate.bVisible)
			{
				Score(Index, Points[Memories[Index].PointIndex], Settings);
			}
		}
		Selector.Update(Candidates, Scoring, static_cast<float>(Elapsed));
	}
}
