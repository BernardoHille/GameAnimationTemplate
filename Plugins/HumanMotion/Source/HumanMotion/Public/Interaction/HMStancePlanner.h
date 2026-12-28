// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMReachSolver.h"

/** Onde ficar para tocar um ponto. Só contas; a conferência no mundo entra por função. Posições no mundo. */
namespace HumanMotion::Reach
{
	/** Uma posição de onde o ponto é alcançável. */
	struct HUMANMOTION_API FStance
	{
		/** Pés do personagem, no piso. */
		FVector Location = FVector::ZeroVector;
		/** Frente do corpo. graus. */
		double Yaw = 0.0;
		/** Avaliação feita de lá, no referencial do corpo naquela posição. */
		FHMBodyReachSolution Reach;
		/** Do lugar atual até lá. cm e graus. */
		double Distance = 0.0;
		double Turn = 0.0;
		/** Menor é melhor. */
		double Cost = 0.0;
		/** Preenchido pela conferência. None = livre. */
		EHMReachReason Rejection = EHMReachReason::None;
	};

	struct FStanceRequest
	{
		/** Corpo em pé, no referencial dele. */
		const FHMBodyGeometry* Body = nullptr;
		const FHMReachLimits* Limits = nullptr;
		const FHMApproachSettings* Settings = nullptr;
		FHandChoice Hands;
		/** Alvo no mundo. */
		FHMReachGoal Goal;
		/** Limites do ponto. Zero em MaxDistance = sem limite próprio. MaxAngle só vale para superfícies não horizontais. */
		float MinDistance = 0.0f;
		float MaxDistance = 0.0f;
		float MaxAngle = 180.0f;
		/** Onde o personagem está: pés e frente do corpo. */
		FVector Location = FVector::ZeroVector;
		double Yaw = 0.0;
		/** O quanto ele pode andar e girar neste modo. */
		double MaxTravel = 0.0;
		double MaxTurn = 180.0;
	};

	/**
	 * Confere uma posição no mundo: piso (corrige Location.Z), espaço para a cápsula, caminho livre e espaço para o braço.
	 * Devolve falso e o motivo em Rejection se ela não serve. O motivo guia a busca: NoStance = o corpo não cabe ali, PathObstructed =
	 * não se chega lá, ArmObstructed = o braço bate, e então a outra mão ainda pode servir.
	 * Com Distance == 0 o personagem já está lá: exigir folga da cápsula recusaria quem está encostado num móvel.
	 */
	using FStanceValidator = TFunctionRef<bool(FStance&)>;

	struct FStancePlan
	{
		bool bFound = false;
		FStance Best;
		/** Motivo mais frequente entre as recusadas, quando nenhuma serviu. */
		EHMReachReason Reason = EHMReachReason::NoStance;
		int32 NumEvaluated = 0;
		int32 NumValidated = 0;
	};

	/**
	 * Gera posições em volta do alvo (raio e ângulo), sempre incluindo a atual e a projeção dela sobre o raio confortável; avalia o
	 * alcance de cada uma; ordena por custo (caminho a andar, giro, esforço, lado da mão) e confere no mundo só as melhores, até
	 * MaxValidated. A frente do corpo em cada posição deixa o alvo à frente do ombro da mão escolhida, não do nariz.
	 * Os custos da ordem são previstos: só quem chega ao topo é avaliado. OutCandidates, se dado, recebe as avaliadas, para o debug.
	 */
	HUMANMOTION_API FStancePlan PlanStance(const FStanceRequest& Request, FStanceValidator Validate, TArray<FStance>* OutCandidates = nullptr);
}
