// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "BodyControl/HMBodyControlTypes.h"
#include "HMLocomotionTypes.generated.h"

/** Na mesma ordem em que os personagens costumam declarar a marcha. */
UENUM(BlueprintType)
enum class EHMGait : uint8
{
	Walk,
	Run,
	Sprint
};

/** Partes da locomoção que podem ser ligadas e desligadas durante o jogo, para comparar o efeito de cada uma. */
UENUM(BlueprintType)
enum class EHMLocomotionFeature : uint8
{
	/** Aceleração, velocidades e entrada analógica do perfil. */
	Inertia,
	/** Frenagem do perfil, inclusive o casamento com a animação de parada. */
	Braking,
	/** Atrito por ângulo, perda de velocidade nas viradas e trajetória curva. */
	CurveCorrections,
	/** Trava dos pés e desvio de degraus. */
	FootStabilization,
	PelvisAdjustment,
	ProceduralLean,
	/** Contrarrotação de quadril e tórax, cabeça e ombros. */
	SecondaryMotion,
	Breathing,
	IdleVariations,
	BodyControl,
	/** Bancos de animação e tempos de mistura do perfil. */
	MotionMatching,
	Count UMETA(Hidden)
};

/** O que a locomoção está fazendo. Lido pelo HUD, pela telemetria e pelos testes. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMLocomotionState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName Profile;

	/** Verdadeiro se o perfil atual não altera nada (personagem original). */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	bool bPassthrough = true;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	EHMGait Gait = EHMGait::Run;

	/** Deflexão da entrada, 0..1, depois da zona morta. Teclado = 1. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float InputMagnitude = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	bool bHasInput = false;

	/** Velocidade que a entrada pede agora. cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float DesiredSpeed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float CurrentSpeed = 0.0f;

	/** Aceleração medida e filtrada, no referencial da malha: X = frente do corpo, Y = direita. cm/s². */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FVector LocalAcceleration = FVector::ZeroVector;

	/** Giro da direção do movimento, filtrado. graus/s. Positivo = para a direita. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float TurnRate = 0.0f;

	/** Ângulo entre o que a entrada pede e a velocidade atual. graus, com sinal. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float TurnAngle = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	bool bGrounded = true;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	bool bBraking = false;

	/** Distância que o personagem percorrerá se a entrada for solta agora. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float PredictedStopDistance = 0.0f;

	/** Desaceleração em vigor na frenagem. cm/s². */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float BrakingDeceleration = 0.0f;

	/** A frenagem em curso foi ajustada à distância que falta na animação de parada. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	bool bStopMatched = false;

	/** Última parada completa: distância e duração, da soltura até a velocidade zero. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LastStopDistance = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LastStopTime = 0.0f;

	/** O piso à frente foi medido. Não é, no ar, com o perfil Original ou sem funcionalidade que use a medida. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	bool bPathMeasured = false;

	/** 0 = piso liso, 1 = escada. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float StairAlpha = 0.0f;

	/** Inclinação do caminho à frente. graus. Positivo = subindo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float PathSlope = 0.0f;

	/** Cansaço acumulado, 0..1. Conduz a respiração. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float Effort = 0.0f;

	/** Volume do pulmão, 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float Breath = 0.0f;

	/** Duração do ciclo respiratório atual. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float BreathPeriod = 0.0f;

	/** Tempo parado, sem entrada. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float IdleTime = 0.0f;
};

/** Piso sob um pé, no referencial do componente da malha (Z em cm a partir da origem da malha). */
struct HUMANMOTION_API FHMFootGround
{
	/** Falso = piso liso ou desconhecido: o nó não mexe no pé. */
	bool bValid = false;
	float HeelHeight = 0.0f;
	float BallHeight = 0.0f;
	float ToeHeight = 0.0f;
	/** Maior altura no caminho da ponta do pé, um pouco à frente: a quina que ela vai cruzar. */
	float AheadHeight = 0.0f;
	/** Maior desnível entre pontos vizinhos que a inclinação do piso não explica: a quina de um degrau. Zero numa rampa lisa. */
	float EdgeHeight = 0.0f;
	/** Quanto a ponta avança sobre um degrau mais alto que o da bola do pé. cm, na horizontal. */
	float ToeOverlap = 0.0f;
	/** Quanto o calcanhar fica sobre um degrau mais alto que o da bola do pé. cm, na horizontal. */
	float HeelOverlap = 0.0f;
	/** Quanto a ponta entraria numa parede à frente do corpo. cm, na horizontal. Vale mesmo com bValid falso: o piso junto dela é liso. */
	float WallOverlap = 0.0f;
};

/** Leve o corpo do personagem a este estado: tudo o que o nó de pose precisa, por valor. Montado na game thread. */
struct HUMANMOTION_API FHMBodyMechanicsInput
{
	/** Identifica o quadro em que foi montado. */
	uint64 Frame = 0;
	/** 0 = devolver a pose recebida. Suavizado na troca de perfil. */
	float Weight = 0.0f;
	bool bGrounded = true;
	bool bTeleported = false;

	/** Frente do corpo no referencial do componente da malha (personagens da Epic: +Y). */
	FVector Forward = FVector::YAxisVector;

	/** No referencial do corpo: X = frente, Y = direita. */
	FVector LocalVelocity = FVector::ZeroVector;
	FVector LocalAcceleration = FVector::ZeroVector;
	float Speed = 0.0f;
	/** graus/s. Positivo = para a direita. */
	float TurnRate = 0.0f;
	/** Direção pedida pela entrada em relação ao corpo. graus, positivo = direita. Zero sem entrada. */
	float DesiredFacingDelta = 0.0f;

	/** Cada peso já inclui o liga/desliga da funcionalidade. */
	float LeanWeight = 0.0f;
	float PostureWeight = 0.0f;
	float SecondaryWeight = 0.0f;
	float BreathingWeight = 0.0f;
	float IdleWeight = 0.0f;
	float FootWeight = 0.0f;
	float PelvisWeight = 0.0f;

	float Breath = 0.0f;
	float Effort = 0.0f;
	/** Relógio das variações de repouso. s. */
	float IdleTime = 0.0f;

	FHMFootGround LeftFoot;
	FHMFootGround RightFoot;

	FHMBodyControlSnapshot Controls;
	/** Alguém precisa das articulações: o nó as copia em FHMBodyPoseSample. */
	bool bSamplePose = false;
};

/**
 * Articulações da pose antes de qualquer controle de região, no referencial do componente da malha. Quem planeja um movimento parte
 * daqui: medir a pose já alterada por ele mesmo faria o plano perseguir o próprio efeito.
 */
struct HUMANMOTION_API FHMBodyPoseSample
{
	struct FArm
	{
		bool bValid = false;
		FVector Clavicle = FVector::ZeroVector;
		FVector Shoulder = FVector::ZeroVector;
		FVector Elbow = FVector::ZeroVector;
		FTransform Hand = FTransform::Identity;
	};

	struct FLeg
	{
		FVector Hip = FVector::ZeroVector;
		FVector Knee = FVector::ZeroVector;
		FVector Ankle = FVector::ZeroVector;
		/** Pontas da sola. Iguais ao tornozelo se o esqueleto não tem a ponta do pé. */
		FVector Heel = FVector::ZeroVector;
		FVector Toe = FVector::ZeroVector;
	};

	bool bValid = false;
	/** Frente do corpo com que a pose foi montada. */
	FVector Forward = FVector::YAxisVector;
	FVector Pelvis = FVector::ZeroVector;
	TArray<FVector, TInlineAllocator<8>> Spine;
	FVector Neck = FVector::ZeroVector;
	FVector Head = FVector::ZeroVector;
	/** Para onde o rosto está voltado. */
	FVector Facing = FVector::YAxisVector;
	/** 0 = esquerdo, 1 = direito. */
	FArm Arms[2];
	FLeg Legs[2];
};

/** O que o nó de pose fez no último quadro avaliado. Só para HUD, telemetria e testes. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBodyMechanicsOutput
{
	GENERATED_BODY()

	/** graus. Positivo = para a direita. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LeanLateral = 0.0f;

	/** graus. Positivo = para a frente. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LeanForward = 0.0f;

	/** Correção aplicada ao tronco dobrado demais. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float PostureCorrection = 0.0f;

	/** Deslocamento da pelve no referencial do corpo. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FVector PelvisOffset = FVector::ZeroVector;

	/** Quanto cada pé foi erguido (positivo) ou descido (negativo) para acompanhar o piso. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LeftFootLift = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float RightFootLift = 0.0f;

	/** Quanto cada pé apoiado avançou (positivo) ou recuou (negativo) para sair da quina de um degrau. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LeftFootSlide = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float RightFootSlide = 0.0f;

	/** Quanto a ponta de cada pé foi erguida em torno do calcanhar. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LeftFootTilt = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float RightFootTilt = 0.0f;

	/** Contato normalizado recebido da animação, 1 = apoiado. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float LeftContact = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float RightContact = 0.0f;

	/** Amplitude atual da respiração no tórax. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float BreathingAngle = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	int32 ActiveControls = 0;

	/** Custo da avaliação do nó. ms. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	float CostMs = 0.0f;
};
