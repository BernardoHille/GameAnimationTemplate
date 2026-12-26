// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMTargetSelection.h"

namespace HumanMotion::TargetSelectionPrivate
{
	/**
	 * Quanto um alvo novo precisa estar dentro de cada limite. É mais do que a câmera e a medida de distância oscilam sozinhas; sem
	 * esta folga, um alvo bem no limite entraria e sairia da seleção a cada atualização.
	 */
	constexpr double EntryDistance = 10.0;
	constexpr double EntryAngle = 5.0;
	constexpr double EntryStep = 5.0;
	constexpr double EntryEffort = 0.1;

	/** Vantagem, além da margem, com que a troca não espera nada. Com os valores padrão, é olhar para outro alvo a uns 13° deste. */
	constexpr double ClearLead = 0.16;

	/** Nota de um alcance no limite do corpo. Dali em diante, precisar andar ou se virar só a diminui. */
	constexpr double LimitReachScore = 0.5;

	/** 1 em zero, 0 em Limit. */
	double GetCloseness(double Value, double Limit)
	{
		return Limit > 0.0 ? 1.0 - FMath::Clamp(FMath::Abs(Value) / Limit, 0.0, 1.0) : 0.0;
	}

	double GetWeight(float Weight)
	{
		return FMath::IsFinite(Weight) ? FMath::Max(static_cast<double>(Weight), 0.0) : 0.0;
	}

	double GetReachScore(const FHMBodyReachSolution& Reach, double Radius)
	{
		if (Reach.IsReachable())
		{
			return FMath::Lerp(1.0, LimitReachScore, FMath::Clamp(static_cast<double>(Reach.Effort), 0.0, 1.0));
		}
		return Reach.IsReachableAfterMoving() ? LimitReachScore * GetCloseness(Reach.StepNeeded, Radius) * GetCloseness(Reach.TurnNeeded, 180.0) : 0.0;
	}

	bool IsFinite(const FHMInteractionCandidate& Candidate)
	{
		return !Candidate.Location.ContainsNaN() && FMath::IsFinite(Candidate.Distance) && FMath::IsFinite(Candidate.BodyAngle)
			&& FMath::IsFinite(Candidate.CameraAngle) && FMath::IsFinite(Candidate.Reach.Effort) && FMath::IsFinite(Candidate.Reach.TurnNeeded)
			&& FMath::IsFinite(Candidate.Reach.StepNeeded);
	}

	/** Quanto Value está dentro de Limit: 1 = o bastante para um alvo novo ser escolhido, 0 ou menos = fora. */
	double GetRoom(double Value, double Limit, double Entry)
	{
		const double Size = FMath::Abs(Value);
		// Um limite menor que a folga ainda tem de deixar alguém entrar.
		return Size > 0.0 ? (Limit - Size) / FMath::Max(FMath::Min(Entry, 0.5 * Limit), UE_DOUBLE_SMALL_NUMBER) : 1.0;
	}

	double GetAngleRoom(double Angle, double Limit)
	{
		return Limit >= 180.0 ? 1.0 : GetRoom(Angle, Limit, EntryAngle);
	}

	double GetConeRoom(const FHMInteractionCandidate& Candidate, const FHMTargetScoring& Scoring)
	{
		// Basta um dos dois: olhar para trás com a câmera é intenção explícita, e o que está à frente do corpo não exige olhar.
		return FMath::Max(GetAngleRoom(Candidate.CameraAngle, Scoring.MaxCameraAngle), GetAngleRoom(Candidate.BodyAngle, Scoring.MaxBodyAngle));
	}

	double GetReachRoom(const FHMBodyReachSolution& Reach, const HumanMotion::Reach::FSelectionFacts& Facts)
	{
		const bool bCanMove = Facts.bAllowApproach && Facts.Mode != EHMApproachMode::Manual;
		if (Reach.IsReachable())
		{
			// No esforço máximo ele ainda vale; só não entra.
			return bCanMove ? 1.0 : FMath::Max((1.0 - Reach.Effort) / EntryEffort, UE_DOUBLE_SMALL_NUMBER);
		}
		if (!bCanMove || !Reach.IsReachableAfterMoving() || (Facts.Mode == EHMApproachMode::Assisted && Reach.Class == EHMReachClass::RequiresApproach))
		{
			return 0.0;
		}
		return FMath::Min(GetRoom(Reach.StepNeeded, Facts.MaxTravel, EntryStep), GetAngleRoom(Reach.TurnNeeded, Facts.MaxTurn));
	}

	/** Motivo dado pelo avaliador ou, se ele não deu nenhum, o que a classe quer dizer. */
	EHMReachReason GetReachRejection(const FHMBodyReachSolution& Reach)
	{
		if (Reach.Reason != EHMReachReason::None)
		{
			return Reach.Reason;
		}
		switch (Reach.Class)
		{
		case EHMReachClass::InvalidTarget:
			return EHMReachReason::InvalidData;
		case EHMReachClass::RequiresTurn:
			return EHMReachReason::BehindBody;
		case EHMReachClass::Blocked:
			return EHMReachReason::PathObstructed;
		default:
			return EHMReachReason::TooFar;
		}
	}

	/** Ordem total: a posição na lista não pode decidir. O lugar separa pontos de mesmo nome em objetos diferentes. */
	bool IsBetter(const FHMInteractionCandidate& A, const FHMInteractionCandidate& B)
	{
		if (A.Score != B.Score)
		{
			return A.Score > B.Score;
		}
		if (A.Distance != B.Distance)
		{
			return A.Distance < B.Distance;
		}
		if (A.Ref.Point != B.Ref.Point)
		{
			return A.Ref.Point.LexicalLess(B.Ref.Point);
		}
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (A.Location[Axis] != B.Location[Axis])
			{
				return A.Location[Axis] < B.Location[Axis];
			}
		}
		return false;
	}
}

namespace HumanMotion::Reach
{
	void ScoreCandidate(FHMInteractionCandidate& Candidate, const FSelectionFacts& Facts, const FHMTargetScoring& Scoring)
	{
		using namespace HumanMotion::TargetSelectionPrivate;

		Candidate.CameraScore = Candidate.BodyScore = Candidate.DistanceScore = Candidate.ReachScore = Candidate.PriorityScore = 0.0f;
		Candidate.Score = 0.0f;
		Candidate.bMarginal = false;
		Candidate.Rejection = EHMReachReason::InvalidData;
		if (!IsFinite(Candidate) || !FMath::IsFinite(Facts.Priority))
		{
			return;
		}

		// Bem mais íngreme no centro da tela, onde o jogador separa um alvo do vizinho: com os valores padrão, bastam 4° entre os dois.
		const double Camera = FMath::Square(FMath::Square(GetCloseness(Candidate.CameraAngle, Scoring.MaxCameraAngle)));
		// Plana no centro: a frente do corpo só importa quando está mesmo virada para outro lado.
		const double Body = FMath::SmoothStep(0.0, 1.0, GetCloseness(Candidate.BodyAngle, Scoring.MaxBodyAngle));
		const double Distance = GetCloseness(Candidate.Distance, Scoring.Radius);
		const double Reach = GetReachScore(Candidate.Reach, Scoring.Radius);
		const double Priority = FMath::Clamp(static_cast<double>(Facts.Priority), 0.0, 1.0);
		// Preenchidas também nos rejeitados: o debug mostra o que faltou.
		Candidate.CameraScore = static_cast<float>(Camera);
		Candidate.BodyScore = static_cast<float>(Body);
		Candidate.DistanceScore = static_cast<float>(Distance);
		Candidate.ReachScore = static_cast<float>(Reach);
		Candidate.PriorityScore = static_cast<float>(Priority);

		const double RangeRoom = GetRoom(Candidate.Distance, Scoring.Radius, EntryDistance);
		const double ConeRoom = GetConeRoom(Candidate, Scoring);
		const double ReachRoom = GetReachRoom(Candidate.Reach, Facts);
		// Do que o jogador não pode mudar para o que ele resolve andando: o motivo mostrado é o que mais explica.
		if (!Facts.bEnabled)
		{
			Candidate.Rejection = EHMReachReason::TargetDisabled;
		}
		else if (!Facts.bAllowed)
		{
			Candidate.Rejection = EHMReachReason::MissingRequirement;
		}
		else if (Facts.bReserved)
		{
			Candidate.Rejection = EHMReachReason::TargetReserved;
		}
		else if (Candidate.Reach.Class == EHMReachClass::InvalidTarget)
		{
			Candidate.Rejection = GetReachRejection(Candidate.Reach);
		}
		else if (RangeRoom <= 0.0)
		{
			Candidate.Rejection = EHMReachReason::TooFar;
		}
		else if (Candidate.bVisibilityKnown && !Candidate.bVisible)
		{
			Candidate.Rejection = EHMReachReason::Occluded;
		}
		else if (ConeRoom <= 0.0)
		{
			Candidate.Rejection = EHMReachReason::OutOfView;
		}
		else if (ReachRoom <= 0.0)
		{
			Candidate.Rejection = GetReachRejection(Candidate.Reach);
		}
		else
		{
			Candidate.Rejection = EHMReachReason::None;
			Candidate.bMarginal = FMath::Min3(RangeRoom, ConeRoom, ReachRoom) < 1.0;

			const double Weights[] = { GetWeight(Scoring.Camera), GetWeight(Scoring.Body), GetWeight(Scoring.Distance), GetWeight(Scoring.Reach), GetWeight(Scoring.Priority) };
			const double Total = Weights[0] + Weights[1] + Weights[2] + Weights[3] + Weights[4];
			const double Sum = Weights[0] * Camera + Weights[1] * Body + Weights[2] * Distance + Weights[3] * Reach + Weights[4] * Priority;
			Candidate.Score = Total > 0.0 ? static_cast<float>(Sum / Total) : 0.0f;
		}
	}

	void FTargetSelector::Reset()
	{
		*this = FTargetSelector();
	}

	int32 FTargetSelector::Update(TConstArrayView<FHMInteractionCandidate> Candidates, const FHMTargetScoring& Scoring, float DeltaTime)
	{
		using namespace HumanMotion::TargetSelectionPrivate;

		int32 Current = INDEX_NONE;
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			const FHMInteractionCandidate& Candidate = Candidates[Index];
			if (Candidate.Rejection != EHMReachReason::None || !Candidate.Ref.IsSet() || !FMath::IsFinite(Candidate.Score))
			{
				continue;
			}
			if (Candidate.Ref == Selected)
			{
				Current = Index;
			}
			// Antes da primeira conferência no mundo, o alvo pode estar atrás de uma parede.
			else if (Candidate.bVisibilityKnown && !Candidate.bMarginal && (Best == INDEX_NONE || IsBetter(Candidate, Candidates[Best])))
			{
				Best = Index;
			}
		}

		if (Current != INDEX_NONE)
		{
			const double Elapsed = FMath::IsFinite(DeltaTime) ? FMath::Max(static_cast<double>(DeltaTime), 0.0) : 0.0;
			SelectionTime += Elapsed;

			const double Lead = Best != INDEX_NONE ? static_cast<double>(Candidates[Best].Score) - Candidates[Current].Score - GetWeight(Scoring.SwitchMargin) : 0.0;
			if (Lead <= 0.0)
			{
				Challenger.Reset();
				ChallengeTime = 0.0;
				return Current;
			}
			// O tempo é o de o atual estar superado, por quem for: dois vizinhos que se alternam na frente não podem segurar a troca.
			if (Challenger.IsSet())
			{
				ChallengeTime += Elapsed;
			}
			Challenger = Candidates[Best].Ref;
			if (ChallengeTime < GetWeight(Scoring.MinSelectionTime) * GetCloseness(Lead, ClearLead))
			{
				return Current;
			}
		}

		Reset();
		if (Best != INDEX_NONE)
		{
			Selected = Candidates[Best].Ref;
		}
		return Best;
	}
}
