// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMTestTypes.h"

/**
 * Verificações dos testes de interação, sobre FHMTestObservation::Interaction. Puras. Uma medida que não existe pula a verificação: nunca
 * a aprova. Distâncias em cm, ângulos em graus, tempos em s.
 */
namespace HumanMotion::InteractionChecks
{
	using FCheck = FHMTestDefinition::FCheck;

	/** Uma interação cortada de propósito. */
	struct FInterruption
	{
		/** Passo que pediu o toque. */
		FName Request;
		/** Passo em que a causa acontece. */
		FName Trigger;
		/** Ação que é a causa. None = o próprio começo do passo: tecla, direção, pulo. */
		EHMInteractionTestAction Action = EHMInteractionTestAction::None;
		/** Etapa em que ela tem de cair. */
		EHMInteractionState Phase = EHMInteractionState::Idle;
		/** Completed = a causa chega depois do toque e não o desfaz. */
		EHMInteractionOutcome Outcome = EHMInteractionOutcome::Cancelled;
		/** Vazio com Completed. */
		TArray<EHMReachReason> Reasons;
		/** Da causa ao fim da interação. */
		double MaxDelay = 0.0;
	};

	// --- Veredito: três contagens separadas, para uma não esconder a outra ---
	FCheck NoFalseRefusals();
	FCheck NoFalseAcceptances();
	FCheck NoExecutionFailures();
	/** Todos os pedidos definidos foram feitos. */
	FCheck AllRequested(int32 Expected);

	// --- Contato na pose final ---
	/** MaxError: 2 cm num alvo parado, 3 cm num que se move. */
	FCheck ContactWithin(double MaxError);
	/** Qualidade: 1 cm parado, 2 cm em movimento. */
	FCheck ContactPrecision(double MaxError);
	FCheck PalmFacesSurface();
	/** O osso do punho está a uma palma do alvo: confere o contato sem usar a medida do componente. */
	FCheck WristAgrees();

	// --- Corpo ---
	FCheck FeetStay();
	FCheck ElbowKeepsItsSide();
	FCheck HandTurnsContinuously();
	FCheck HeadTurnsContinuously();
	FCheck HandMovesContinuously();
	FCheck BonesKeepLength();
	FCheck ArmStaysBent();
	FCheck ApproachesWalking();
	/** Qualidade: quanto do braço entrou na colisão do cenário ou numa caixa posta pelo teste. */
	FCheck AvoidsObstacles();
	/** Qualidade: as articulações na pose final, contra a amplitude de um adulto. */
	FCheck WristStaysNatural();
	FCheck AnkleStaysNatural();
	FCheck HeadStaysNatural();
	FCheck HasOnlyFiniteValues();

	// --- Devolução e avisos ---
	/** Sem etapa, deslocamento, reserva, controle corporal nem ajuste do CharacterMovement que tenha sobrado. */
	FCheck EverythingReturned();
	/** Cada evento no máximo uma vez, na ordem, e um só fim. */
	FCheck EventsInOrder();
	FCheck ReturnsWithin(double MaxSeconds);

	// --- Interrupções ---
	FCheck InterruptedAsAsked(TArray<FInterruption> Cases);
	/** Pulada, e não aprovada, se uma etapa não foi observada. */
	FCheck InterruptedInPhase(TArray<FInterruption> Cases);
	FCheck InterruptedPromptly(TArray<FInterruption> Cases);
	/** Terminou sem concluir o toque, por um destes motivos. Recusar e desistir valem o mesmo. */
	FCheck DoesNotComplete(FName Step, TArray<EHMReachReason> Reasons);
	/** Concluiu, ou desistiu dizendo por quê. Ficar preso é que não pode. */
	FCheck EndsCleanly(FName Step);
	/** Depois de interromper, o personagem anda: a velocidade no fim de cada passo chega à mínima. */
	FCheck MovesAgain(TArray<FName> Steps, double MinSpeed);

	// --- Casos ---
	/** Step -> mão que tem de tocar. */
	FCheck UsesHand(TArray<TPair<FName, EHMHand>> Cases);
	/** Step -> o personagem saiu ou não do lugar. */
	FCheck Approaches(TArray<TPair<FName, bool>> Cases);
	/** O motivo de cada recusa está entre os aceitos. */
	FCheck RefusesBecause(FName Step, TArray<EHMReachReason> Reasons);
	FCheck IsIgnored(FName Step);
	/** O pedido tocou, com este resultado final. */
	FCheck Touches(TArray<FName> Steps);
	FCheck UsesStyle(TArray<TPair<FName, FName>> Cases);
	/** O pedido pela seleção foi para este alvo. */
	FCheck RequestsTarget(FName Step, FName Target);
	/** Faster chega ao contato em menos tempo que Slower. */
	FCheck TouchesSooner(FName Faster, FName Slower);

	// --- Percepção ---
	/** Escolhido dentro do prazo, a contar do início do passo, e até o fim dele. Alvo vazio = nada escolhido. */
	FCheck Selects(FName Step, FName Target, double MaxSeconds);
	FCheck NeverSelects(FName Step, FName Target);
	/** O alvo escolhido quando o passo começa dá lugar a outro dentro do prazo, e não volta. */
	FCheck SelectsAnother(FName Step, double MaxSeconds);
	/** Entre dois alvos simétricos, o de maior prioridade pontua mais. Pulada se a câmera favorece o outro. */
	FCheck PriorityWins(FName Step, FName Higher, FName Lower);
	/** Trocas de alvo no passo, depois de After. */
	FCheck SelectionHolds(FName Step, double After, int32 MaxChanges);
	/** No fim do passo, o candidato está rejeitado por este motivo. */
	FCheck CandidateRejected(FName Step, FName Target, EHMReachReason Reason);

	/** Veredito, contato, corpo, devolução e avisos: o que vale para qualquer toque. */
	void AddTouchChecks(FHMTestDefinition& Test, bool bMovingTarget = false);

	/** Resultado, etapa e prazo de cada interrupção, corpo, devolução e avisos. */
	void AddInterruptionChecks(FHMTestDefinition& Test, const TArray<FInterruption>& Cases);
}
