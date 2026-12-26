// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMInteractionTypes.h"
#include "Interaction/HMReachProfile.h"

/** Escolha do alvo entre candidatos já medidos. Só contas: quem mede o mundo é o UHMSpatialAwarenessComponent. */
namespace HumanMotion::Reach
{
	/** O que o ponto aceita, copiado do FHMInteractionPoint, e o que se sabe do ator. */
	struct FSelectionFacts
	{
		float Priority = 0.5f;
		bool bEnabled = true;
		/** O personagem tem a etiqueta que o ponto exige. */
		bool bAllowed = true;
		/** Reservado por outro personagem. */
		bool bReserved = false;
		bool bAllowApproach = true;
		EHMApproachMode Mode = EHMApproachMode::Assisted;
		/** O quanto o personagem pode andar e girar neste modo, como em FStanceRequest. */
		float MaxTravel = TNumericLimits<float>::Max();
		float MaxTurn = 180.0f;
	};

	/**
	 * Preenche as notas, Score e Rejection de um candidato cujos campos medidos (Distance, ângulos, Reach, visibilidade) já estão
	 * prontos. Notas contínuas e normalizadas em 0..1; Score é a média ponderada, também em 0..1.
	 * Um ponto oculto, longe demais, fora do cone da câmera E do corpo, reservado, desligado ou impossível é rejeitado com o motivo.
	 * Fora de alcance no lugar não é motivo de rejeição quando o ponto permite aproximação e o modo a faria.
	 * bMarginal marca quem está dentro de um desses limites por menos do que a câmera e as medidas oscilam sozinhas.
	 */
	HUMANMOTION_API void ScoreCandidate(FHMInteractionCandidate& Candidate, const FSelectionFacts& Facts, const FHMTargetScoring& Scoring);

	/** Memória da escolha: o alvo atual só sai se deixar de valer ou se outro for melhor por uma margem e por um tempo. */
	class HUMANMOTION_API FTargetSelector
	{
	public:
		/**
		 * Candidates não precisa estar em ordem. Devolve o índice do escolhido ou INDEX_NONE. Independe da ordem da lista: empates
		 * são decididos por distância, depois pelo nome do ponto e, se os nomes coincidirem, pelo lugar.
		 * O atual sai na hora se for rejeitado. Um novo só entra depois de conferido no mundo (bVisibilityKnown) e se não for
		 * bMarginal. Quanto maior a vantagem dele, menor a espera; com uma vantagem clara, não há espera.
		 */
		int32 Update(TConstArrayView<FHMInteractionCandidate> Candidates, const FHMTargetScoring& Scoring, float DeltaTime);
		void Reset();

		const FHMInteractionPointRef& GetSelected() const { return Selected; }
		/** Há quanto tempo o atual está escolhido. s. */
		double GetSelectionTime() const { return SelectionTime; }

	private:
		FHMInteractionPointRef Selected;
		FHMInteractionPointRef Challenger;
		double SelectionTime = 0.0;
		double ChallengeTime = 0.0;
	};
}
