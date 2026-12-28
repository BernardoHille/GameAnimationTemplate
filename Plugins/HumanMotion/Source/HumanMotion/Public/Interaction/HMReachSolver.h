// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMReachTypes.h"

/**
 * Avaliação de alcance: dado o corpo e um ponto, como o corpo inteiro se dispõe para a mão chegar lá com o menor esforço.
 * Só contas, sem mundo nem componente. Contínua: um alvo que se move pouco muda pouco a solução, sem saltos entre categorias.
 *
 * O tronco gira pela mesma repartição que o nó de pose usa (HumanMotion::BodyMechanics::GetTrunkShare), então o ombro previsto
 * aqui é o ombro que a pose terá.
 */
namespace HumanMotion::Reach
{
	/** Área em que o corpo se apoia: envoltória convexa das duas solas, no plano do piso, em sentido constante. */
	struct HUMANMOTION_API FSupport
	{
		TArray<FVector2D, TInlineAllocator<12>> Hull;

		/** Distância até a borda mais próxima. Negativa do lado de fora. cm. */
		double GetMargin(const FVector2D& Point) const;
	};

	HUMANMOTION_API FSupport MakeSupport(const FHMBodyGeometry& Body);

	/** Corpo depois de girar o tronco e deslocar a pelve com os pés no lugar. Joelhos não fazem parte de FHMBodyGeometry. */
	HUMANMOTION_API FHMBodyGeometry PoseTrunk(const FHMBodyGeometry& Body, const FVector& TrunkTurn, const FVector& PelvisOffset);

	/**
	 * Centro de massa estimado por segmentos com frações de massa da literatura (cabeça e tronco, braços, pernas).
	 * É cinemático: não considera velocidade nem forças.
	 */
	HUMANMOTION_API FVector EstimateCenterOfMass(const FHMBodyGeometry& Body);

	/** Dados de uma avaliação que não são o corpo nem o alvo. */
	struct FQuery
	{
		/** Obrigatório. */
		const FHMReachLimits* Limits = nullptr;
		/** Até quanto conta como um ou dois passos, e não como aproximação. cm. */
		float StepDistance = 60.0f;
		/** Solução anterior do mesmo alvo com a mesma mão: ponto de partida da busca. Segura o lado do cotovelo e dos dedos até outro ser bem melhor. */
		const FHMBodyReachSolution* Previous = nullptr;
		/**
		 * Se não alcança, procurar o giro ou o passo com que alcançaria. É a parte cara: custa cerca de dez avaliações. Sem ela a classe é
		 * OutOfReach, e o motivo é só o do corpo onde ele está.
		 */
		bool bFindReposition = true;
	};

	/**
	 * Avalia uma mão. Sempre devolve uma classe e, se não for alcançável no lugar, o motivo, TurnNeeded e StepNeeded.
	 * Blocked nunca sai daqui: obstáculos são conferidos no mundo, por quem chama.
	 */
	HUMANMOTION_API FHMBodyReachSolution Solve(const FHMBodyGeometry& Body, const FHMReachGoal& Goal, EHMHand Hand, const FQuery& Query);

	/** Escolha entre as duas mãos. */
	struct FHandChoice
	{
		EHMHandRule Rule = EHMHandRule::Any;
		EHMHand Dominant = EHMHand::Right;
		/** Vantagem da mão dominante e da preferida pelo alvo, na escala do esforço. */
		float Bias = 0.06f;
		bool bLeftBusy = false;
		bool bRightBusy = false;
	};

	/**
	 * Avalia as mãos permitidas e devolve a de menor custo: classe, esforço, cruzamento do braço à frente do corpo e preferência.
	 * OutOther recebe a outra, se foi avaliada, para quem precisar trocar de mão por causa de um obstáculo.
	 */
	HUMANMOTION_API FHMBodyReachSolution SolveHands(const FHMBodyGeometry& Body, const FHMReachGoal& Goal, const FHandChoice& Choice, const FQuery& Query,
		FHMBodyReachSolution* OutOther = nullptr);

	/** Leva um corpo ou um alvo medidos num referencial para outro. Escala uniforme. */
	HUMANMOTION_API FHMBodyGeometry Transform(const FHMBodyGeometry& Body, const FTransform& Transform);
	HUMANMOTION_API FHMReachGoal Transform(const FHMReachGoal& Goal, const FTransform& Transform);
}
