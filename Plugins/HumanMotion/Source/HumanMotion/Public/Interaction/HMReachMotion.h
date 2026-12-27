// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMReachTypes.h"

/** Movimento da mão no tempo. Contas exatas: o resultado depende do tempo decorrido, não do número de quadros. */
namespace HumanMotion::Reach
{
	/** Posição no caminho, 0..1, no instante T (0..1) de um movimento de jerk mínimo. Peak = instante do pico de velocidade, 0,2 a 0,8. */
	HUMANMOTION_API double GetMinimumJerk(double T, double Peak = 0.5);

	/** Quanto a mão já girou, 0..1, da orientação que o antebraço lhe dá para a do contato, no ponto S do caminho. */
	HUMANMOTION_API double GetHandTurn(double S);

	/**
	 * Quanto o punho pode dobrar no caminho: o que o contato pede, com folga, e nunca menos que uma dobra confortável. Sem isto, a mão que
	 * já aponta para o alvo com o antebraço ainda subindo dobraria mais do que um punho dobra. Direções no mesmo referencial. Radianos.
	 */
	HUMANMOTION_API double GetWristRange(const FVector& EndForearm, const FVector& EndFingers);

	/**
	 * Um número que vai de onde está até um alvo com posição, velocidade e aceleração contínuas nas pontas, qualquer que seja o
	 * instante em que o alvo muda. É o que permite cancelar ou retomar um alcance no meio sem tranco. Nunca sai do intervalo entre o
	 * começo e o fim por mais do que a velocidade inicial obriga.
	 *
	 * O movimento é a soma de uma freada, que absorve a velocidade e a aceleração do começo, com um jerk mínimo que cobre o que falta.
	 * Se a freada dura o movimento todo, a soma é o polinômio de 5º grau que casa valor, velocidade e aceleração. Ela é mais curta
	 * quando esse polinômio passaria do ponto: a excursão dele cresce com a duração, então alongá-la só pioraria. A excursão não passa
	 * de 0,075 s da velocidade inicial (mais 0,0019 s² da aceleração), nem do último alvo que esteve à frente: entre os alvos 0 e 1, o
	 * valor não sai de 0..1 por mais de 0,0001.
	 */
	class HUMANMOTION_API FTransition
	{
	public:
		/** Em repouso no valor dado. */
		void Reset(double InValue);
		/**
		 * Parte do valor e da velocidade atuais. Duration <= 0 salta. Peak só vale quando a partida é do repouso. Se a velocidade já leva
		 * ao alvo antes de Duration, termina antes. Um pedido com número não finito é ignorado: o movimento em curso continua.
		 */
		void Start(double InTarget, double InDuration, double Peak = 0.5);
		void Update(double DeltaTime);

		double GetValue() const { return Value; }
		/** Por segundo. */
		double GetVelocity() const { return Velocity; }
		double GetTarget() const { return Target; }
		double GetRemaining() const { return FMath::Max(0.0, Duration - Time); }
		bool IsDone() const { return Time >= Duration; }

	private:
		double Value = 0.0;
		double Velocity = 0.0;
		double Acceleration = 0.0;
		double Target = 0.0;
		/** Até onde o movimento pode ir em cada sentido: o último alvo que esteve daquele lado. */
		double Low = 0.0;
		double High = 0.0;
		double Time = 0.0;
		double Duration = 0.0;
		double From = 0.0;
		double PeakTime = 0.5;
		/** Freada: duração, e a velocidade e a aceleração do começo já multiplicadas por ela e pelo quadrado dela. */
		double BrakeTime = 0.0;
		double BrakeVelocity = 0.0;
		double BrakeAcceleration = 0.0;
		/** Distância que a freada percorre. O jerk mínimo cobre o resto. */
		double BrakeDistance = 0.0;
	};

	/** Duração de um alcance pela distância que a mão percorre (cm) e pelo esforço (0..1). s. */
	HUMANMOTION_API double GetReachDuration(const FHMReachTiming& Timing, double Distance, double Effort);

	/**
	 * Quanto a mão se afasta da reta em cada ponto do caminho. O caminho é
	 *     Lerp(mão da animação, alvo, s) + GetOffset(s)
	 * então a ida acompanha a animação que segue tocando, e a chegada acompanha um alvo que se move.
	 * Zero em s = 0 e em s = 1; perto de 1 o que resta é na direção da normal, para a mão chegar de frente à superfície.
	 *
	 * A curva arredonda uma linha quebrada: começo, ponto de passagem, ponto sobre a normal, alvo. É percorrida em ritmo quase uniforme
	 * em s, então a velocidade da mão no tempo é a de quem move s.
	 */
	struct HUMANMOTION_API FHandPath
	{
		/** Do ponto a ArcPosition da linha entre o começo e a chegada até o ponto de passagem. A curva o arredonda, sem tocá-lo. cm. */
		FVector Arc = FVector::ZeroVector;
		/** Direção de chegada, para fora da superfície, e a distância dela em que a chegada começa. */
		FVector Normal = FVector::ZeroVector;
		double PreContactDistance = 0.0;
		/** Onde Arc se aplica, 0..1. Perto de 0, a mão primeiro se afasta e só depois avança. */
		double ArcPosition = 0.5;
		/**
		 * Do alvo ao começo. Sem ele não há como anular o desvio lateral da reta na chegada. Com um alvo que anda, atualizá-lo a cada
		 * quadro (mão da animação menos alvo) mantém a chegada sobre a normal. cm.
		 */
		FVector Span = FVector::ZeroVector;

		FVector GetOffset(double S) const;
		/** Fração do caminho em que a mão entra na distância de pré-contato, para um percurso de Distance cm em linha reta. */
		double GetPreContactStart(double Distance) const;
		/** Quanto a mão percorre pela curva: a distância que interessa a GetReachDuration. cm. */
		double GetLength() const;
	};

	/** Leva o caminho para outro referencial. Escala uniforme. */
	HUMANMOTION_API FHandPath Transform(const FHandPath& Path, const FTransform& Transform);

	/**
	 * Caminho natural de ida: a mão sai por fora do corpo, passa pela frente do tronco se tiver de cruzá-lo e chega pela normal.
	 * Tudo no referencial do corpo: Shoulder é o ombro em repouso, e EndShoulder onde o tronco o leva até a mão chegar.
	 * Detour: 0 = natural; 1 a 6 = alternativas para desviar de obstáculos, em ordem de preferência: por cima de uma borda rente ao corpo,
	 * mais alto, mais por fora, mais alto e por fora, recolhido junto ao corpo antes de avançar, por dentro. A 1 só difere da natural
	 * quando a superfície olha para cima. Falso quando não há mais alternativas ou os dados não são números.
	 */
	HUMANMOTION_API bool MakeReachPath(const FHMReachTiming& Timing, EHMHand Hand, const FVector& Shoulder, const FVector& HandStart, const FHMReachGoal& Goal,
		const FVector& WristGoal, const FVector& EndShoulder, int32 Detour, FHandPath& OutPath);

	enum class EReturnRoute : uint8
	{
		/** Desce enquanto recua, sem contar com uma borda rente ao corpo. Só serve se o caminho foi conferido. */
		Direct,
		/** Por cima da borda, com a mão à frente do ombro: o cotovelo fica baixo. Só serve se o caminho foi conferido. */
		InFront,
		/** Por cima da borda, recuando o que os dedos pedem, mesmo que a mão passe para trás do ombro e o cotovelo suba. */
		OverEdge
	};

	/**
	 * Volta: por um caminho mais baixo e junto ao corpo que o da ida, saindo primeiro pela normal da superfície. Também é percorrido por
	 * Lerp + GetOffset, com s = 1 em HandNow e s = 0 em HandRest: quem recolhe leva s de 1 a 0.
	 */
	HUMANMOTION_API FHandPath MakeRetractPath(const FHMReachTiming& Timing, EHMHand Hand, const FVector& ShoulderNow, const FVector& HandNow, const FVector& ShoulderRest,
		const FVector& HandRest, const FVector& Normal, EReturnRoute Route = EReturnRoute::OverEdge);
}
