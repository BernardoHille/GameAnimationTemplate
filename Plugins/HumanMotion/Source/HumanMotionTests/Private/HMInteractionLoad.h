// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMTestRunnerSubsystem.h"

class AHMTouchTarget;
class APawn;
class FJsonObject;
class UHMInteractionComponent;
class UHMReachComponent;
class UHMReachProfile;
class UHMSpatialAwarenessComponent;
struct FHMPerfFrame;

/** Contadores internos dos componentes num quadro, em média por personagem. Negativo = indisponível. */
struct FHMInteractionCosts
{
	/** ms. */
	double Interaction = -1.0;
	double Reach = -1.0;
	/** Zero num quadro em que nenhuma percepção se atualizou: ela não trabalha em todos. ms. */
	double Perception = -1.0;
	double Queries = -1.0;
	/** Parte dos personagens com uma interação em andamento ou com o braço voltando. 0 a 1. */
	double Busy = -1.0;
};

/**
 * A carga de interação de um benchmark: põe os componentes de todos os personagens no estado pedido, mantém os que tocam em ciclo e lê
 * os contadores deles. Cada personagem tem o seu alvo, criado aqui: um só para todos seria recusado pela reserva. Os alvos existem em
 * todas as configurações, para que a cena seja a mesma.
 */
class FHMInteractionLoad
{
public:
	/** Começa a levar os personagens à carga. Start = piso e frente da formação; Phase, de 0 a 1, em que parte do ciclo a medição cai. */
	bool Apply(UWorld& World, TConstArrayView<APawn*> Pawns, const FTransform& Start, const FHMBenchmarkArm& Arm, int32 ArmIndex, double Phase, FString& OutError);

	/** Uma vez por quadro. Verdadeiro quando a carga está estabelecida. Com OutError preenchido, ela não se sustenta. */
	bool Advance(double DeltaTime, FString& OutError);

	/** Ninguém mexeu nos componentes, no estilo nem nos alvos. */
	bool IsApplied() const;

	/** Guarda os contadores do último Advance para o quadro mais novo do gravador, que é sempre o anterior ao atual. */
	void RecordFrame(int32 NumFrames);
	/** Paralelo aos quadros do gravador. */
	const TArray<FHMInteractionCosts>& GetFrames() const { return Frames; }

	void WriteArm(int32 ArmIndex, TConstArrayView<FHMPerfFrame> PerfFrames, FJsonObject& Json) const;

	/** Devolve os componentes ao que eram e remove os alvos. */
	void End();

private:
	struct FCharacter
	{
		TWeakObjectPtr<APawn> Pawn;
		TWeakObjectPtr<UHMInteractionComponent> Interaction;
		TWeakObjectPtr<UHMReachComponent> Reach;
		TWeakObjectPtr<UHMSpatialAwarenessComponent> Awareness;
		TWeakObjectPtr<AHMTouchTarget> Target;

		/** Como os componentes estavam. */
		TWeakObjectPtr<UHMReachProfile> Style;
		bool bInteractionTick = false;
		bool bReachTick = false;
		bool bPerception = false;

		/** Pedido atual. Zero = nenhum nesta configuração. */
		int32 Request = 0;
		bool bTouched = false;
		bool bEverTouched = false;
		int32 MissesInARow = 0;

		/** Últimos valores lidos dos contadores que só crescem ou só mudam de vez em quando. */
		int64 Updates = 0;
		int64 Queries = 0;
		float PlanCost = 0.0f;
		int32 PlanQueries = 0;

		bool IsComplete() const { return Interaction.IsValid() && Reach.IsValid() && Awareness.IsValid(); }
		bool IsBusy() const;
		/** No ar todo pedido é recusado. */
		bool IsFalling() const;
	};

	/** O que aconteceu numa configuração, em todos os blocos e com a preparação deles. */
	struct FArmTotals
	{
		EHMInteractionLoad Load = EHMInteractionLoad::Unchanged;
		FName Style;
		int32 Touches = 0;
		int32 Misses = 0;
		TArray<double> PlanCosts;
		TArray<double> PlanQueries;
	};

	bool Acquire(UWorld& World, TConstArrayView<APawn*> Pawns, const FTransform& Start);
	UHMReachProfile* FindStyle(const FCharacter& Character) const;
	bool WantsTick(bool bOriginal) const;
	/** Verdadeiro quando todos já tocaram e a parte do ciclo pedida passou. */
	bool KeepReaching(FString& OutError);
	void ReadCounters();

	TArray<FCharacter> Characters;
	TMap<int32, FArmTotals> Totals;
	TArray<FHMInteractionCosts> Frames;
	FHMInteractionCosts Costs;

	EHMInteractionLoad Load = EHMInteractionLoad::Unchanged;
	FName StyleName;
	int32 Arm = INDEX_NONE;
	double Phase = 0.0;
	/** Os braços já voltaram e os componentes já estão no estado pedido. */
	bool bEstablished = false;
	/** Desde Apply ou, depois, desde que a carga foi estabelecida. s. */
	double Time = 0.0;
	/** Quando a medição pode começar. Negativo = alguém ainda não tocou. s. */
	double ReadyTime = -1.0;
};
