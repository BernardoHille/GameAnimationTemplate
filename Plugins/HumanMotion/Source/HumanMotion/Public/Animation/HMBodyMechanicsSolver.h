// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"
#include "Locomotion/HMLocomotionTypes.h"

/**
 * Contas da camada de pose, sem esqueleto, componente nem estado: o nó HM Body Mechanics só as encadeia.
 * Posições em cm e ângulos em graus, no espaço do componente da malha.
 */
namespace HumanMotion::BodyMechanics
{
	/** Eixos do corpo. A frente vem de fora porque a malha pode estar girada em relação ao ator e à cápsula. */
	struct HUMANMOTION_API FBodyFrame
	{
		FVector Forward = FVector::YAxisVector;
		FVector Right = -FVector::XAxisVector;
		FVector Up = FVector::ZAxisVector;

		/** Usa só a parte horizontal de Forward. Sem ela, vale a frente dos personagens da Epic. */
		static FBodyFrame Make(const FVector& Forward);

		/**
		 * Giro descrito como uma pessoa o descreveria: X = inclinar para a direita, Y = para a frente, Z = virar para a direita.
		 * Um giro pequeno θ em torno de A move P em θ(A × P). Com Right = Up × Forward: em torno de Up, a frente vai para a direita;
		 * de Right, o topo vai para a frente; de Forward, o topo vai para a ESQUERDA, e por isso X entra com o sinal trocado.
		 */
		FQuat MakeTurn(const FVector& Degrees) const;
	};

	/**
	 * Cópia dos ossos que a camada altera. Mover ou girar um osso leva junto os que estão abaixo dele, como um corpo rígido, então
	 * nenhuma transformação local muda sem ter sido pedida e a escala dos ossos é preservada.
	 */
	class HUMANMOTION_API FPoseChain
	{
	public:
		static constexpr int32 MaxBones = 64;

		/** AncestorMask: um bit por posição da cadeia ocupada por um osso acima deste na hierarquia. */
		int32 Add(const FTransform& Transform, uint64 AncestorMask);
		/** Para o osso que entrou depois e fica acima de um que já estava. */
		void AddAncestor(int32 Bone, int32 Ancestor);

		int32 Num() const { return Transforms.Num(); }
		const FTransform& operator[](int32 Bone) const { return Transforms[Bone]; }
		/** Verdadeiro se o osso, ou algum acima dele, foi alterado. */
		bool IsTouched(int32 Bone) const { return (Touched & (uint64(1) << Bone)) != 0; }

		void Move(int32 Bone, const FVector& Delta);
		/** Gira em torno do próprio osso. */
		void Turn(int32 Bone, const FQuat& Rotation);
		void Set(int32 Bone, const FQuat& Rotation, const FVector& Location);

	private:
		TArray<FTransform, TInlineAllocator<32>> Transforms;
		TArray<uint64, TInlineAllocator<32>> Ancestors;
		uint64 Touched = 0;
	};

	/** Raiz do membro (coxa ou braço), meio (canela ou antebraço) e ponta (pé ou mão). */
	struct HUMANMOTION_API FLimbPose
	{
		FTransform Upper;
		FTransform Lower;
		FTransform End;

		double GetLength() const;
	};

	/**
	 * Leva a ponta até Target com a raiz em UpperLocation. O plano do joelho ou cotovelo acompanha o membro; sem alterar raiz nem alvo,
	 * a pose recebida volta intacta. Não estica: alvo longe demais deixa o membro reto na direção dele. End gira com Lower.
	 *
	 * @param FallbackBend	Para onde o membro dobra quando está reto e a pose não informa o plano.
	 * @param Pole			Direção pedida para o joelho ou cotovelo; PoleWeight diz quanto dela seguir.
	 */
	HUMANMOTION_API void SolveLimb(FLimbPose& Limb, const FVector& UpperLocation, const FVector& Target, const FVector& FallbackBend,
		const FVector& Pole = FVector::ZeroVector, double PoleWeight = 0.0);

	/** Distância efetiva para um alvo a Distance: igual até SoftStart, e daí em diante tende a Limit sem tranco. */
	HUMANMOTION_API double GetSoftReach(double Distance, double SoftStart, double Limit);

	/** max(0, Value) sem quina: a curva muda ao longo de Softness para cada lado. Nunca devolve menos que max(0, Value). */
	HUMANMOTION_API double SoftPositive(double Value, double Softness);

	/** Vetor limitado a Limit sem quina: quase igual perto de zero, saturado longe. */
	HUMANMOTION_API FVector SoftClamp(const FVector& Value, double Limit);

	/** Inclinação para a frente de um segmento que aponta para cima, no plano frente-cima. */
	HUMANMOTION_API double GetForwardPitch(const FVector& Segment, const FBodyFrame& Axes);

	/** Fase da passada, -1..1: positiva com o pé esquerdo à frente. Suave também nos extremos. */
	HUMANMOTION_API double GetStridePhase(const FVector& LeftFoot, const FVector& RightFoot, double LegLength, const FBodyFrame& Axes);

	/** Quanto Top precisa descer, na vertical, para ficar a Reach de Bottom. Negativo = há folga. */
	HUMANMOTION_API double GetVerticalExcess(const FVector& Top, const FVector& Bottom, double Reach);

	/** Balanço lento, -1..1, que não se repete em tempo de jogo: a razão entre os períodos das duas ondas é irracional. */
	HUMANMOTION_API double GetWander(double Time, double Period);

	/** Pontos da sola na pose recebida. */
	struct HUMANMOTION_API FSolePoints
	{
		FVector Heel = FVector::ZeroVector;
		FVector Ball = FVector::ZeroVector;
		FVector Toe = FVector::ZeroVector;
	};

	struct HUMANMOTION_API FFootAdjustment
	{
		/** cm. Negativo = descer até o piso. */
		double Lift = 0.0;
		/** graus. Ponta para cima, com o calcanhar parado. */
		double Tilt = 0.0;
		/** cm, na direção do pé. Negativo = recuar. */
		double Slide = 0.0;
	};

	/**
	 * O que o pé precisa para acompanhar o piso, antes de qualquer suavização. Com o pé apoiado, a sola encosta no piso; em balanço,
	 * passa das quinas com folga. Só a ponta ou só o calcanhar dentro de um degrau: em balanço o pé inclina e sobe; apoiado, sai da
	 * quina andando poucos centímetros, porque erguê-lo o deixaria no ar.
	 *
	 * @param Contact	1 = apoiado.
	 * @param Speed		cm/s. Parado não há quina a cruzar, mesmo que a curva de contato diga que o pé está livre.
	 */
	HUMANMOTION_API FFootAdjustment GetFootAdjustment(const FSolePoints& Sole, const FHMFootGround& Ground, double Contact, double Speed, const FHMFootContactSettings& Settings);

	/**
	 * Quanto da elevação sobra quando a pose recebida sobe sozinha Rise cm com o pé apoiado. A sola fica onde estava, em vez de subir
	 * com as duas correções somadas. Nunca tira o que o piso ainda exige.
	 */
	HUMANMOTION_API double GetYieldedLift(double Lift, double Needed, double Rise, double Contact);
}
