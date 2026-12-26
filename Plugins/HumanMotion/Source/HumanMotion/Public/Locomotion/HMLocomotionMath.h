// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"

/**
 * Contas da locomoção, sem mundo nem componente. Separadas para poderem ser testadas sem abrir um mapa.
 * Toda integração no tempo é exata para passo variável: 30 e 120 quadros por segundo dão o mesmo resultado.
 */
namespace HumanMotion::Locomotion
{
	/** Mola crítica. Integração exata: não oscila nem depende da taxa de quadros. */
	struct HUMANMOTION_API FCriticalSpring
	{
		double Value = 0.0;
		double Velocity = 0.0;

		void Reset(double NewValue = 0.0) { Value = NewValue; Velocity = 0.0; }
		/** Frequency em rad/s. */
		double Update(double Target, double Frequency, double DeltaSeconds);
	};

	/** Filtro exponencial exato para o passo de tempo. */
	HUMANMOTION_API double Smooth(double Current, double Target, double TimeConstant, double DeltaSeconds);

	/** Deflexão bruta -> resposta 0..1, com zona morta, saturação e expoente. Entrada não finita vale 0. */
	HUMANMOTION_API float ShapeInput(float Magnitude, const FHMAnalogSettings& Settings);

	/** Marcha pedida pela alavanca, com histerese. Teclado (deflexão total) nunca é rebaixado. */
	struct HUMANMOTION_API FGaitSelector
	{
		/** Requested é a marcha escolhida pelos botões: teto da analógica. Walk continua Walk; Sprint exige resposta de corrida. */
		EHMGait Update(EHMGait Requested, float Response, const FHMAnalogSettings& Settings, float DeltaSeconds);
		void Reset() { bRunning = false; BelowTime = 0.0f; }

	private:
		bool bRunning = false;
		float BelowTime = 0.0f;
	};

	/**
	 * Velocidade desejada na marcha para a resposta da alavanca. Contínua dentro da marcha: de MinSpeed a Speed. Com bWalkOnly o jogador
	 * travou a caminhada: ela usa o curso inteiro, em vez de saturar onde começaria a corrida.
	 */
	HUMANMOTION_API float GetGaitSpeed(const FHMGaitSettings& Gait, EHMGait GaitType, float Response, const FHMAnalogSettings& Settings, bool bWalkOnly = false);

	/** Fração da velocidade para um deslocamento a AngleDegrees da frente do corpo, sem saltos entre as direções. */
	HUMANMOTION_API float GetDirectionalScale(const FHMGaitSettings& Gait, float AngleDegrees);

	/** Aceleração para a velocidade atual: de Acceleration, parado, a AccelerationAtSpeed, na velocidade da marcha. */
	HUMANMOTION_API float GetAcceleration(const FHMGaitSettings& Gait, float Speed);

	/** Atrito que respeita o limite de aceleração lateral. O termo de giro do CharacterMovement vale 2·f·v·sen(θ/2). */
	HUMANMOTION_API float GetTurnFriction(const FHMGaitSettings& Gait, float Speed, float AngleDegrees);

	/** Marcha a que uma velocidade pertence: a mais lenta que a alcança. */
	HUMANMOTION_API EHMGait FindGaitOfSpeed(const UHMCharacterLocomotionProfile& Profile, float Speed);

	/**
	 * O termo de giro do CharacterMovement, que ele próprio pula enquanto a velocidade passa do limite. Sem isto, quem reduz a marcha
	 * numa curva só muda de direção pela aceleração, e segue reto por meio segundo. Direction unitário.
	 */
	HUMANMOTION_API FVector2D StepTurn(const FVector2D& Velocity, const FVector2D& Direction, float Friction, float DeltaSeconds);

	/**
	 * Um passo da virada em ângulo fechado: a velocidade anda em linha reta até a pedida, a Deceleration enquanto perde módulo e a
	 * Acceleration depois do ponto mais lento. Em 90° cai a 0,7 da velocidade; em 180° passa por zero. É a cinemática das animações
	 * de virada, e o resultado não depende da taxa de quadros.
	 */
	HUMANMOTION_API FVector2D StepPivot(const FVector2D& Velocity, const FVector2D& Target, float Deceleration, float Acceleration, float DeltaSeconds);

	/** Velocidade mais lenta da virada: a da linha reta entre as duas, encolhida por Depth conforme o ângulo. Ver FHMGaitSettings::PivotDepth. */
	HUMANMOTION_API FVector2D GetPivotTurnPoint(const FVector2D& Velocity, const FVector2D& Target, float Depth);

	/**
	 * StepPivot em dois trechos: até TurnPoint a Deceleration e dali até a pedida. SlowingTime é quanto falta do primeiro e vale zero no
	 * segundo; o passo que passa de um para o outro usa neste o que sobrou do tempo. O primeiro acaba no prazo mesmo sem chegar a
	 * TurnPoint: contra uma parede, a velocidade nunca chega lá.
	 */
	HUMANMOTION_API FVector2D StepPivotThrough(const FVector2D& Velocity, const FVector2D& TurnPoint, const FVector2D& Target, float Deceleration, float Acceleration, float DeltaSeconds, float& SlowingTime);

	/** Quanto StepPivot ainda leva para chegar à velocidade pedida, em segundos. */
	HUMANMOTION_API float GetPivotTime(const FVector2D& Velocity, const FVector2D& Target, float Deceleration, float Acceleration);

	/** Frenagem sem entrada, interpolada pela velocidade entre as marchas do perfil. */
	HUMANMOTION_API float GetBrakingDeceleration(const UHMCharacterLocomotionProfile& Profile, float Speed);

	/**
	 * Frenagem de uma virada: a da marcha pedida. Quem entra nela mais rápido que essa marcha freia conforme a velocidade que traz: com a da
	 * caminhada, vindo de uma corrida, a cápsula ainda andaria um metro depois de o pé da animação já estar parado.
	 */
	HUMANMOTION_API float GetPivotDeceleration(const UHMCharacterLocomotionProfile& Profile, EHMGait Gait, float Speed);

	/** v²/2a. Zero se algum valor não servir. */
	HUMANMOTION_API float GetStopDistance(float Speed, float Deceleration);

	/**
	 * Quanto da primeira passada já foi dado, 0..1, depois de Traveled cm desde o repouso. As animações de parada terminam uma passada:
	 * num toque curto não há o que terminar, e casar com elas só alongaria a frenagem declarada no perfil.
	 */
	HUMANMOTION_API float GetStrideCommitment(float Traveled);

	/** Frenagem que para em Distance, dentro dos limites em torno de Base. Longe demais para isso, volta aos poucos a Base. */
	HUMANMOTION_API float MatchBraking(float Speed, float Distance, float Base, const FHMBrakingSettings& Settings);

	/**
	 * Faz a cápsula seguir a curva de velocidade de uma animação de parada. Casar só a distância total não basta: a animação solta
	 * o passo, freia forte e assenta devagar. Com desaceleração constante, a cápsula se afasta dela no meio do caminho e o pé que
	 * já está no chão é arrastado pela diferença.
	 */
	struct HUMANMOTION_API FStopFollower
	{
		/**
		 * Começa a seguir. Remaining é o que falta à raiz da animação, e Step o que ela anda no próximo quadro, em cm. Falso se a
		 * parada resultante ficar fora dos limites em torno de Base ou se a animação estiver em outra velocidade.
		 */
		bool Begin(float Speed, float Remaining, float Step, float Base, const FHMBrakingSettings& Settings, float DeltaSeconds);

		/** Velocidade no fim deste quadro. Traveled é o que a cápsula já andou desde Begin. Nunca acelera. */
		float Update(float Speed, float Remaining, float Step, float Traveled, float DeltaSeconds);

		/** Falso se a animação saltou para outro instante: o que falta não é mais o que se esperava. */
		bool IsContinuous(float Remaining) const;

		/** Distância que falta à cápsula. */
		float GetDistanceLeft(float Traveled) const { return FMath::Max(Distance - Traveled, 0.0f); }

	private:
		float Scale = 1.0f;
		/** Da cápsula, de Begin até parar. */
		float Distance = 0.0f;
		float MaxDeceleration = 0.0f;
		float ExpectedRemaining = 0.0f;
	};

	/** Ângulo de inclinação para uma aceleração: atan(a/g) · escala, limitado. graus. */
	HUMANMOTION_API float GetLeanAngle(float Acceleration, float Scale, float MaxNegative, float MaxPositive);

	/** Esforço instantâneo que a velocidade pede, 0..1: quase zero andando, 1 na velocidade máxima. */
	HUMANMOTION_API float GetEffortTarget(const UHMCharacterLocomotionProfile& Profile, float Speed);

	/** Volume do pulmão para a fase 0..1. Inspira mais depressa que expira; em repouso há uma pausa no fim. Contínua e periódica. */
	HUMANMOTION_API float GetBreathVolume(float Phase, float Effort);
}
