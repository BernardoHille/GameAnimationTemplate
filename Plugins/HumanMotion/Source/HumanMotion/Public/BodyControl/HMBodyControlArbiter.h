// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "BodyControl/HMBodyControlTypes.h"

/**
 * Decide quem controla cada região do corpo. Não conhece mundo, componente nem pose: recebe pedidos e tempo, devolve pesos.
 * É o que permite testá-lo sem abrir um mapa.
 *
 * Regras, nesta ordem:
 *  1. Regiões que se sobrepõem disputam entre si (LowerBody disputa com LeftLeg, por exemplo).
 *  2. Maior prioridade vence. Empate: o mais antigo.
 *  3. Additive não disputa com Additive nem com Override: soma-se a eles. Só um Exclusive vencedor o silencia.
 *  4. O vencedor entra em BlendInTime; quem perde sai em BlendOutTime e volta a entrar se o vencedor sair.
 *  5. O peso nunca salta: toda mudança parte do peso em vigor. A curva é suave (sem velocidade nas pontas).
 *  6. Solicitante destruído, prazo vencido, Release e Cancel terminam o pedido. Cancel ignora o BlendOutTime do pedido e
 *     usa um tempo curto, mas também não salta.
 *
 * Um pedido existe até o peso chegar a zero: durante a saída ele ainda responde a IsAlive, GetStatus e SetTarget, mas já não
 * disputa a região. As disputas são resolvidas na própria chamada; só os pesos esperam o Tick. BlendInTime e BlendOutTime
 * iguais a zero são trocas imediatas, a única exceção à regra 5.
 */
class HUMANMOTION_API FHMBodyControlArbiter
{
public:
	/** Limite de pedidos simultâneos. Evita que um chamador com defeito acumule pedidos todo quadro. */
	static constexpr int32 MaxRequests = 32;
	/** Transição mínima de um cancelamento. s. */
	static constexpr float CancelBlendTime = 0.12f;

	EHMBodyControlResult Request(const FHMBodyControlRequest& InRequest, FHMBodyControlHandle& OutHandle);

	/** Devolve o controle com a transição pedida. BlendOutTime negativo usa o do pedido. Falso se não existe ou já está saindo. */
	bool Release(FHMBodyControlHandle Handle, float BlendOutTime = -1.0f);
	bool Cancel(FHMBodyControlHandle Handle);
	/** Encerra todos os pedidos de um solicitante. Devolve quantos. */
	int32 ReleaseAll(const UObject* Requester);
	void CancelAll();

	/** Refaz a disputa com a nova prioridade. Falso se o pedido não existe ou já está saindo. */
	bool SetPriority(FHMBodyControlHandle Handle, int32 Priority);
	/** Troca o alvo sem reiniciar a transição. Vale também durante a saída. Falso se o alvo for inválido. */
	bool SetTarget(FHMBodyControlHandle Handle, const FHMBodyControlTarget& Target);
	/** Leva o peso ao novo valor em BlendInTime, se aumenta, ou BlendOutTime. Falso se inválido, inexistente ou já saindo. */
	bool SetWeight(FHMBodyControlHandle Handle, float Weight);

	/** Avança o tempo, resolve as disputas e atualiza os pesos. */
	void Tick(float DeltaSeconds);

	/** Verdadeiro enquanto o pedido existir, inclusive à espera da vez e durante a saída. */
	bool IsAlive(FHMBodyControlHandle Handle) const;
	/** Falso se o pedido já terminou; o estado devolvido é então Finished. */
	bool GetStatus(FHMBodyControlHandle Handle, FHMBodyControlStatus& OutStatus) const;
	void GetAllStatus(TArray<FHMBodyControlStatus>& OutStatus) const;
	/** Pedido que controla a região neste instante, ou inválido. Ignora aditivos. */
	FHMBodyControlHandle GetOwner(EHMBodyRegion Region) const;
	/** Um pedido novo assim valeria já? Except = um que ele substituiria. */
	bool IsFree(EHMBodyRegion Region, EHMBodyControlMode Mode, int32 Priority, FHMBodyControlHandle Except = FHMBodyControlHandle()) const;
	/** Peso total com que a região está sendo substituída, contando regiões que a contêm. 0 = só locomoção. */
	float GetRegionWeight(EHMBodyRegion Region) const;
	bool IsEmpty() const { return Entries.IsEmpty(); }

	/** Converte os pedidos com peso para o referencial da malha, na ordem de aplicação: do tronco para as extremidades. */
	void BuildSnapshot(const FTransform& ActorFeetTransform, const FTransform& MeshTransform, FHMBodyControlSnapshot& Out) const;

	/** Uma linha por decisão: aceito, recusado, venceu, perdeu, expirou, solicitante destruído. Consumido pelo componente. */
	TArray<FString> TakeLog();

private:
	struct FEntry
	{
		FHMBodyControlHandle Handle;
		FHMBodyControlRequest Request;
		EHMBodyControlPhase Phase = EHMBodyControlPhase::Waiting;
		/** Andamento linear da transição, 0..1. O peso aplicado é a versão suavizada. */
		float Alpha = 0.0f;
		double Age = 0.0;
		/** Tempo de saída em vigor: o do pedido, até Release ou Cancel imporem outro. */
		float ActiveBlendOutTime = 0.0f;
		bool bEnding = false;
		bool bWinning = false;

		/** Mudança do peso pedido em andamento, até Request.Weight: parte do valor que ele tinha. */
		float WeightFrom = 0.0f;
		/** Velocidade inicial da mudança, vezes a duração dela. */
		float WeightTangent = 0.0f;
		double WeightTime = 0.0;
		float WeightDuration = 0.0f;
	};

	FEntry* Find(FHMBodyControlHandle Handle);
	const FEntry* Find(FHMBodyControlHandle Handle) const;
	/** Pedido que já venceu e impede este de agir. Nulo se o caminho está livre. */
	const FEntry* FindBlocker(const FEntry& Entry) const;
	/** Refaz as disputas, aplica as trocas imediatas e retira os terminados. Invalida ponteiros para Entries. */
	void Resolve();
	void RemoveFinished();
	void End(FEntry& Entry, float BlendOutTime, const TCHAR* Reason);
	bool CancelEntry(FEntry& Entry);
	/** Encerra os pedidos cujo solicitante foi destruído. */
	void EndOrphans();
	void Log(const FString& Line);
	static void Advance(FEntry& Entry, double DeltaSeconds);
	static bool IsTargetValid(const FHMBodyControlTarget& Target);
	static bool AreParametersValid(const FHMBodyControlRequest& InRequest);
	/** Peso pedido neste instante, sem a transição de entrada e saída. */
	static float GetRequestedWeight(const FEntry& Entry);
	static float GetAppliedWeight(const FEntry& Entry);

	TArray<FEntry> Entries;
	TArray<FString> LogLines;
	int64 NextId = 1;
};
