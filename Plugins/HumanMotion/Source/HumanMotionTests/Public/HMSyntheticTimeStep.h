// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineCustomTimeStep.h"
#include "HMSyntheticTimeStep.generated.h"

/**
 * Relógio que entrega ao jogo uma sequência escolhida de durações de quadro, tão depressa quanto a máquina conseguir. Separa o que
 * o personagem faz com quadros de um certo tamanho do que a máquina faz com a cadência: com ele, 144 quadros por segundo são
 * 6,94 ms em todos os quadros, mesmo que cada um tenha levado 12 ms para ser produzido.
 *
 * Não substitui o teste em tempo real: a entrada, a renderização e as esperas da máquina ficam de fora. Os resultados saem marcados.
 */
UCLASS(Transient)
class HUMANMOTIONTESTS_API UHMSyntheticTimeStep : public UEngineCustomTimeStep
{
	GENERATED_BODY()

public:
	/**
	 * Passa a valer no próximo quadro. FrameTimes, em segundos, é repetida em ciclo. Falso se a lista for vazia ou inválida, ou se o
	 * motor já estiver sob outro relógio.
	 */
	static bool Install(TConstArrayView<float> FrameTimes);
	/** Devolve o relógio ao motor, que retoma sem contar o tempo que passou fora dele. Sem efeito se não estiver em uso. */
	static void Uninstall();
	static bool IsInstalled();
	/** Quadro mais curto e mais longo aceitos. s. */
	static bool IsValidFrameTime(float Seconds) { return FMath::IsFinite(Seconds) && Seconds >= 0.001f && Seconds <= 0.5f; }

	virtual bool Initialize(UEngine* InEngine) override;
	virtual void Shutdown(UEngine* InEngine) override;
	virtual bool UpdateTimeStep(UEngine* InEngine) override;
	virtual ECustomTimeStepSynchronizationState GetSynchronizationState() const override;

private:
	enum class EHandover : uint8
	{
		None,
		/** O próximo quadro é do motor, com passo fixo. */
		Requested,
		/** O seguinte já é em tempo real. */
		Leaving
	};

	TArray<float> Pattern;
	int32 Next = 0;
	EHandover Handover = EHandover::None;
};
