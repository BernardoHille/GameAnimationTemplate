// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMInteractionTypes.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMReachSolver.h"
#include "Interaction/HMTargetSelection.h"

/**
 * O que o personagem sabe dos alvos em volta, a partir de uma cópia do mundo. Só contas: quem copia o mundo e responde pela visão é o
 * UHMSpatialAwarenessComponent.
 */
namespace HumanMotion::Perception
{
	/** Quando atualizar. A média sai igual à taxa pedida com qualquer taxa de quadros, e um quadro longo não acumula atualizações. */
	class HUMANMOTION_API FUpdateClock
	{
	public:
		/** InPhase, 0..1: quanto do primeiro intervalo já passou. Afasta no tempo personagens criados no mesmo quadro. */
		void Reset(double InPhase);
		/** O próximo Advance atualiza, sem mudar o compasso. */
		void RequestNow() { bRequested = true; }
		/** Verdadeiro quando é hora. OutElapsed = tempo desde a última atualização. s. */
		bool Advance(double DeltaTime, double Rate, double& OutElapsed);

	private:
		/** Em intervalos, e não em segundos: mudar a taxa no meio dele não adianta nem atrasa o que já passou. */
		double Phase = 0.0;
		double SinceUpdate = 0.0;
		bool bRequested = false;
	};

	/** Regra do ponto e regra de quem pede. A obrigatória vale sobre a preferida e, entre duas preferências, vale a de quem pede. Falso = incompatíveis. */
	HUMANMOTION_API bool CombineHandRules(EHMHandRule Point, EHMHandRule Requested, EHMHandRule& OutRule);

	/** Onde nenhum alcance é possível sem andar, seja qual for a pose. Uma folga para mais, para dispensar o avaliador sem risco. cm. */
	struct HUMANMOTION_API FReachBounds
	{
		/** Distância horizontal, a partir do centro do corpo. */
		double Distance = 0.0;
		double Highest = 0.0;
		double Lowest = 0.0;
	};

	HUMANMOTION_API FReachBounds GetReachBounds(const FHMBodyGeometry& Body, const FHMReachLimits& Limits);

	/** Solução aproximada para um ponto, no referencial do corpo, que não vale a pena avaliar: só o quanto andar e girar. */
	HUMANMOTION_API FHMBodyReachSolution EstimateFarReach(const FReachBounds& Bounds, const FVector& Location);

	/**
	 * Distância e lado que o próprio ponto exige (MinDistance, MaxDistance, MaxAngle). Um alcance bom fora deles passa a exigir um passo
	 * ou uma aproximação. ToBody: do ponto ao corpo; Normal: a do ponto; no mesmo referencial, com Z para cima.
	 */
	HUMANMOTION_API void ApplyPointLimits(const FHMInteractionPoint& Point, const FVector& ToBody, const FVector& Normal, float StepDistance, FHMBodyReachSolution& Reach);

	/** Um ponto copiado do mundo no instante da atualização. */
	struct FPoint
	{
		FHMInteractionPointRef Ref;
		FHMInteractionPointState State;
		/** Reservado por outro personagem. */
		bool bReserved = false;
		/** O personagem tem a etiqueta que o ponto exige. */
		bool bAllowed = true;
	};

	struct FView
	{
		/** Pés e frente do corpo. Escala 1. */
		FTransform Body = FTransform::Identity;
		FVector CameraLocation = FVector::ZeroVector;
		FVector CameraDirection = FVector::XAxisVector;
	};

	struct FSettings
	{
		/** Obrigatórios. */
		const FHMTargetScoring* Scoring = nullptr;
		const FHMReachLimits* Limits = nullptr;
		const FHMApproachSettings* Approach = nullptr;
		EHMApproachMode Mode = EHMApproachMode::Assisted;
	};

	/**
	 * Candidatos e escolha. Avaliar um alcance e conferir a visão são caros: as duas coisas só são feitas para quem ainda pode ser
	 * escolhido, com um limite por atualização, e os que esperam há mais tempo vão primeiro. O resto vale o que se sabia.
	 */
	class HUMANMOTION_API FPerception
	{
	public:
		/** Avaliações de alcance por atualização. Poucas: cada uma custa mais que todas as consultas à visão da mesma atualização. */
		static constexpr int32 MaxSolves = 2;

		/** Corpo em pé, no referencial dele. Pode ser chamado a cada quadro: um corpo igual não desfaz o que já foi avaliado. */
		void SetBody(const FHMBodyGeometry& InBody);
		void SetHandChoice(const HumanMotion::Reach::FHandChoice& InChoice);
		const FHMBodyGeometry& GetBody() const { return Body; }
		const HumanMotion::Reach::FHandChoice& GetHandChoice() const { return Hands; }

		/** Os limites do corpo mudaram: tudo é avaliado de novo, no ritmo de sempre. */
		void ExpireReach();
		/** O que se sabe da visão vale até ser conferido de novo, o que passa a ser urgente. */
		void ExpireSight();
		void Reset();

		/** Vazio = sem orçamento: os que faltam ficam para a próxima. */
		using FSight = TFunctionRef<TOptional<bool>(const FPoint&)>;

		/** DeltaTime: desde a última atualização. Sem um corpo válido não há candidatos. */
		void Update(TConstArrayView<FPoint> Points, const FView& View, const FSettings& Settings, double DeltaTime, FSight CanSee);

		TConstArrayView<FHMInteractionCandidate> GetCandidates() const { return Candidates; }
		const FHMInteractionPointRef& GetSelected() const { return Selector.GetSelected(); }
		double GetSelectionTime() const { return Selector.GetSelectionTime(); }
		/** Avaliações de alcance feitas na última atualização. */
		int32 GetNumSolved() const { return NumSolved; }

	private:
		/** O que não se mede de novo a cada atualização. Na mesma ordem de Candidates. */
		struct FMemory
		{
			FHMInteractionPointRef Ref;
			int32 PointIndex = INDEX_NONE;
			/** Alvo e mão da última avaliação, e o resultado dela, sem os limites do ponto. Revision 0 = nunca avaliado. */
			FHMReachGoal Goal;
			EHMHandRule Rule = EHMHandRule::Any;
			FHMBodyReachSolution Solution;
			uint32 Revision = 0;
			double ReachAge = 0.0;
			double SightAge = 0.0;
			bool bSightKnown = false;
			bool bVisible = false;
			bool bSightExpired = false;
			/** O alcance está avaliado ou dispensa avaliação: vale a pena gastar uma consulta com a visão. */
			bool bReachKnown = false;
		};

		/** Alguém esperando a vez. */
		struct FTurn
		{
			int32 Index = INDEX_NONE;
			double Age = 0.0;
			float Score = 0.0f;
		};

		FMemory Recall(const FHMInteractionPointRef& Ref, int32 Hint) const;
		void AddTurn(int32 Index, bool bKnown, double Age);
		void SortTurns();
		void Score(int32 Index, const FPoint& Point, const FSettings& Settings);

		FHMBodyGeometry Body;
		HumanMotion::Reach::FHandChoice Hands;
		HumanMotion::Reach::FTargetSelector Selector;
		TArray<FHMInteractionCandidate> Candidates;
		TArray<FMemory> Memories;
		/** Os da atualização anterior. Guardados aqui, como Turns, para a memória ser reaproveitada. */
		TArray<FMemory> OldMemories;
		TArray<FTurn> Turns;
		uint32 Revision = 1;
		int32 NumSolved = 0;
	};
}
