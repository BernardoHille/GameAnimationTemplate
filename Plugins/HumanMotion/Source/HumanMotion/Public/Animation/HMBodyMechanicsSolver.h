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
	 * Mede o giro do cotovelo em torno da linha ombro-punho a partir de como um braço dobra naturalmente naquela direção.
	 *
	 * Pedir ao cotovelo uma direção no espaço não basta durante o movimento: quando a mão passa rente a essa direção, ela deixa de dizer para
	 * que lado dobrar, e o cotovelo salta. Toda referência tem uma direção assim. A desta é atrás e acima do ombro, aonde a mão não vai.
	 */
	struct HUMANMOTION_API FElbowFrame
	{
		FVector RestAxis = FVector(UE_INV_SQRT_2, 0.0, -UE_INV_SQRT_2);
		FVector RestBend = FVector(-UE_INV_SQRT_2, 0.0, -UE_INV_SQRT_2);

		static FElbowFrame Make(const FBodyFrame& Axes, bool bLeft);

		/** Axis é a direção do ombro ao punho, unitária. */
		FVector GetNaturalBend(const FVector& Axis) const;
		/** Radianos, de -PI a PI. Zero se Bend não tem lado. */
		double GetSwivel(const FVector& Axis, const FVector& Bend) const;
		FVector GetBend(const FVector& Axis, double Swivel) const;
	};

	/** Giro pedido ao cotovelo, medido onde a mão vai chegar, e quanto dele já vale. */
	struct FElbowGoal
	{
		FElbowFrame Frame;
		double Swivel = 0.0;
		double Weight = 0.0;
	};

	/**
	 * Leva a ponta até Target com a raiz em UpperLocation. O plano do joelho ou cotovelo acompanha o membro; sem alterar raiz nem alvo,
	 * a pose recebida volta intacta. Não estica: alvo longe demais deixa o membro reto na direção dele. End gira com Lower.
	 *
	 * @param FallbackBend	Para onde o membro dobra quando está reto e a pose não informa o plano.
	 */
	HUMANMOTION_API void SolveLimb(FLimbPose& Limb, const FVector& UpperLocation, const FVector& Target, const FVector& FallbackBend,
		const FElbowGoal* Goal = nullptr);

	/**
	 * O giro que traz os dedos de volta para a direção do antebraço quando o punho dobraria além de Range. Até Range não mexe em nada; daí em
	 * diante o excesso se achata, sem tranco, em mais WristSlack graus. Forearm e Fingers são direções. Range em radianos.
	 */
	HUMANMOTION_API FQuat GetWristRelief(const FVector& Forearm, const FVector& Fingers, double Range);

	/**
	 * Fração Share do giro que leva From a To, sem trocar de lado. Perto de 180 graus o caminho mais curto passa de um lado para o outro de um
	 * quadro para o seguinte, e a meio caminho a mão saltaria. Turn é o giro inteiro do quadro anterior e recebe o deste; com bRestart, ou com
	 * Share zero, vale de novo o mais curto.
	 */
	HUMANMOTION_API FQuat TurnToward(const FQuat& From, const FQuat& To, double Share, bool bRestart, FQuat& Turn);

	/**
	 * Quanto o calcanhar sobe para a canela não tombar sobre o pé além de Range. Agachada além disso, uma pessoa não dobra mais o tornozelo:
	 * gira o pé sobre a bola, e a ponta fica onde está. Zero enquanto o tornozelo dá conta. Radianos.
	 *
	 * @param Sole	Frente, direita e topo da sola com o pé inteiro no chão, que deixaria o tornozelo em Ankle.
	 */
	HUMANMOTION_API double GetHeelRise(const FLimbPose& Leg, const FVector& Hip, const FVector& Ankle, const FVector& Ball, const FBodyFrame& Sole, double Range);

	/** Distância efetiva para um alvo a Distance: igual até SoftStart, e daí em diante tende a Limit sem tranco. */
	HUMANMOTION_API double GetSoftReach(double Distance, double SoftStart, double Limit);

	/** max(0, Value) sem quina: a curva muda ao longo de Softness para cada lado. Nunca devolve menos que max(0, Value). */
	HUMANMOTION_API double SoftPositive(double Value, double Softness);

	/** Vetor limitado a Limit sem quina: quase igual perto de zero, saturado longe. */
	HUMANMOTION_API FVector SoftClamp(const FVector& Value, double Limit);

	/** Inclinação para a frente de um segmento que aponta para cima, no plano frente-cima. */
	HUMANMOTION_API double GetForwardPitch(const FVector& Segment, const FBodyFrame& Axes);

	/**
	 * Parte de um giro do tronco que cabe a cada segmento: 0 = pelve, 1..NumSpine = vértebras da lombar ao tórax. Um valor por eixo, na
	 * convenção de FBodyFrame::MakeTurn; a soma dos segmentos é 1. A flexão é do quadril e da lombar; o giro em torno da vertical, do
	 * tórax. O giro inteiro resulta de girar cada segmento em torno da própria origem, da pelve para cima, com os eixos do corpo parados.
	 */
	HUMANMOTION_API FVector GetTrunkShare(int32 Segment, int32 NumSpine);

	/** Fase da passada, -1..1: positiva com o pé esquerdo à frente. Suave também nos extremos. */
	HUMANMOTION_API double GetStridePhase(const FVector& LeftFoot, const FVector& RightFoot, double LegLength, const FBodyFrame& Axes);

	/** Quanto Top precisa descer, na vertical, para ficar a Reach de Bottom. Negativo = há folga. */
	HUMANMOTION_API double GetVerticalExcess(const FVector& Top, const FVector& Bottom, double Reach);

	/**
	 * Quanto um pé pode descer dos Descent pedidos sem a perna bater no fim do curso. Perto da perna reta, o último centímetro sozinho vale
	 * quase vinte graus de joelho: a descida se achata antes dele. Ankle é o tornozelo antes de descer; nunca devolve menos que zero.
	 */
	HUMANMOTION_API double GetReachableDescent(const FVector& Hip, const FVector& Ankle, double Descent, double LegLength);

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
		/** cm que o pé recua para não entrar numa parede. À parte de Slide porque vale também em balanço, sem o atraso de uma mola. */
		double Wall = 0.0;

		/** O recuo da quina e o da parede não se somam: o maior deles já tira o pé das duas. */
		static double GetTotalSlide(double Slide, double Wall) { return Slide > 0.0 ? Slide - Wall : FMath::Min(Slide, -Wall); }
	};

	/**
	 * O que o pé precisa para acompanhar o piso, antes de qualquer suavização. Com o pé apoiado, a sola encosta no piso; em balanço,
	 * passa das quinas com folga. Só a ponta ou só o calcanhar dentro de um degrau: em balanço o pé inclina e sobe; apoiado, sai da
	 * quina andando poucos centímetros, porque erguê-lo o deixaria no ar.
	 *
	 * @param Contact	1 = apoiado.
	 * @param Speed		cm/s. Parado não há quina a cruzar, mesmo que a curva de contato diga que o pé está livre.
	 * @param Slid		Quanto o pé já está fora do lugar por causa disto. Quem começou a sair da quina continua, em vez de mudar de ideia a cada quadro.
	 */
	HUMANMOTION_API FFootAdjustment GetFootAdjustment(const FSolePoints& Sole, const FHMFootGround& Ground, double Contact, double Speed, const FHMFootContactSettings& Settings, double Slid = 0.0);

	/** Elevação de um pé apoiado que se desloca pelo chão a Speed cm/s. Zero no apoio comum, em que ele quase não anda. */
	HUMANMOTION_API double GetStepOutLift(double Speed, double Contact, const FHMFootContactSettings& Settings);

	/**
	 * Quanto a elevação cede quando a pose recebida sobe sozinha Rise cm com o pé apoiado. A sola fica onde estava, em vez de subir com
	 * as duas correções somadas ou, num degrau abaixo do corpo, de saltar e voltar aos poucos. Nunca passa do que o piso exige.
	 */
	HUMANMOTION_API double GetYieldedLift(double Lift, double Needed, double Rise, double Contact);

	/**
	 * Um pé que não sai do lugar enquanto o corpo alcança alguma coisa. Parado, o clipe ainda pode trocar, do fim de um giro para o repouso
	 * por exemplo, e o pé giraria em torno da ponta debaixo de quem está inclinado sobre ele.
	 */
	struct HUMANMOTION_API FFootPlant
	{
		/**
		 * Onde o pé fica neste quadro, no mundo. Received é o da pose recebida. Preso, ele fica onde apareceu por último; solto, volta à pose
		 * em ReleaseTime. Uma pose que se afasta demais dele é outro movimento, e o pé vai com ela.
		 */
		FTransform Update(const FTransform& Received, bool bWanted, double ReleaseTime, double DeltaTime);

		bool IsActive() const { return Alpha > 0.0; }
		/** 1 = preso, 0 = na pose recebida. */
		double GetWeight() const { return FMath::SmoothStep(0.0, 1.0, Alpha); }

	private:
		FTransform Blend(const FTransform& Received) const;

		FTransform Held = FTransform::Identity;
		/** Do pé recebido ao preso, no último quadro em que ele esteve preso. */
		FVector Offset = FVector::ZeroVector;
		FQuat Turn = FQuat::Identity;
		/** 1 = preso. Desce em linha reta; quem suaviza é GetWeight. */
		double Alpha = 0.0;
		bool bHeld = false;
		bool bWasWanted = false;
	};
}
