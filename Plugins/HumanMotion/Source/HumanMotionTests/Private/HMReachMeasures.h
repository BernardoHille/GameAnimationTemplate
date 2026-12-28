// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMInteractionTestTypes.h"

/**
 * Contas sobre o que um teste de interação observou. Puras: não tocam em UObject nem perguntam nada ao solver, que é quem está sendo
 * julgado. Distâncias em cm, ângulos em graus, tempos em s.
 */
namespace HumanMotion::ReachMeasures
{
	enum class EVerdict : uint8
	{
		/** Perto demais do limite para uma conta simples decidir, ou sem as medidas do corpo. */
		Undecided,
		Reachable,
		Unreachable
	};

	/**
	 * O alvo está ao alcance? Só responde quando a resposta é óbvia. Reachable: um tronco rígido inclinado com conforto, sem torcer, põe o
	 * alvo dentro do braço ainda dobrado. Unreachable: nem com o tronco e o braço esticados em linha reta. Não considera obstáculos.
	 */
	EVerdict JudgeReach(const FHMInteractionAttempt& Attempt);

	/** Troca Geometry pelo veredito. */
	EHMReachExpectation ResolveExpectation(const FHMInteractionAttempt& Attempt);

	enum class EResult : uint8
	{
		CorrectTouch,
		CorrectRefusal,
		/** No limite, tocou. */
		LimitTouch,
		/** No limite, recusou com motivo. */
		LimitRefusal,
		FalseRefusal,
		/** Começou, ou tocou, o que não dava. */
		FalseAcceptance,
		/** Começou o que dava e não terminou, ou terminou sem o alvo saber do toque. */
		ExecutionFailure,
		/** Interrompido ou ignorado de propósito: não entra na contagem. */
		NotCounted
	};

	EResult Classify(const FHMInteractionAttempt& Attempt);
	/** Nomes gravados no JSON e lidos por hm_reach.py. */
	const TCHAR* ToString(EVerdict Verdict);
	const TCHAR* ToString(EResult Result);

	/** Medidas de um pedido. Vazias quando não houve o que medir. */
	struct FMetrics
	{
		// Contato, da segunda amostra em diante: a primeira ainda é da chegada.
		int32 NumContactSamples = 0;
		TOptional<double> MeanError;
		TOptional<double> P95Error;
		TOptional<double> MaxError;
		TOptional<double> MaxAngle;
		/** Diferença entre a distância do osso do punho ao alvo e o comprimento da palma: confere o contato sem usar a conta do componente. */
		TOptional<double> WristError;
		/** Distância do ombro ao punho em contato, em fração do braço reto. */
		TOptional<double> MaxExtension;

		// Com os pés no lugar, da preparação ao fim.
		/** Da bola do pé, que é o apoio: agachada, a pessoa sobe o calcanhar, e o tornozelo anda sem o pé sair do lugar. cm. */
		TOptional<double> FootDrift;
		/** Quanto o tornozelo subiu com a bola no chão. cm. */
		TOptional<double> HeelRise;
		/** Quanto a canela tomba sobre o pé, contado de quando ela está em ângulo reto com a sola. graus. */
		TOptional<double> AnkleBend;
		TOptional<double> PelvisTravel;
		TOptional<double> MaxTrunkTurn;
		/** Subida ou descida do pé que o deslocamento no plano não mostra. cm. */
		TOptional<double> FootLift;
		/** Giros medidos nos ossos, em relação ao repouso. graus. */
		TOptional<double> ChestTurn;
		TOptional<double> HeadTurn;

		// Continuidade, da preparação à devolução do corpo.
		/** Giro do cotovelo em volta da linha ombro-punho. graus/s. */
		TOptional<double> ElbowRate;
		/** Giro da mão que age e da cabeça, vistas do peito. Uma troca de lado aparece aqui, e em nenhuma medida de posição. graus/s. */
		TOptional<double> HandRate;
		TOptional<double> HeadRate;
		/** Fora do contato, quanto o braço que age subiu além do que estava em repouso e do que o contato pede: o cotovelo em asa. graus. */
		TOptional<double> ElbowRaise;
		/** Do punho em relação à pelve. cm/s. */
		TOptional<double> HandSpeed;
		/** Deslocamento de um quadro que os vizinhos não explicam. cm. Vazio quando os quadros são longos demais para distinguir. */
		TOptional<double> HandJump;
		/** Maior variação do comprimento de um osso dos braços. cm. */
		TOptional<double> BoneStretch;
		/** Comprimento de braço dentro da colisão do cenário ou de uma caixa criada pelo teste. cm. */
		TOptional<double> Penetration;
		/** Entre o antebraço e os dedos. graus. */
		TOptional<double> WristBend;
		/** Da cápsula enquanto o sistema a leva. cm/s. */
		TOptional<double> ApproachSpeed;

		// Duração de cada parte, somada quadro a quadro.
		double EvaluationTime = 0.0;
		double ApproachTime = 0.0;
		double PreparationTime = 0.0;
		double ReachTime = 0.0;
		double HoldTime = 0.0;
		/** Do fim da interação à devolução do corpo. */
		TOptional<double> ReturnTime;
	};

	FMetrics Measure(const FHMInteractionObservation& Observation, const FHMInteractionAttempt& Attempt);

	/** Giro de um cotovelo entre dois quadros, em volta da linha ombro-punho. Vazio com o braço quase reto, em que o plano dele não existe. */
	TOptional<double> GetElbowTurn(const FHMReachSample& Before, const FHMReachSample& After, int32 Side);

	bool HasOnlyFiniteValues(const FHMReachSample& Sample);
}
