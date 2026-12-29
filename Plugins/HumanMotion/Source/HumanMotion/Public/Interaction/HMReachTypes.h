// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMReachTypes.generated.h"

/*
 * Vocabulário comum do alcance. Salvo indicação, posições e direções estão no referencial do corpo: origem no piso, entre os pés;
 * X = frente, Y = direita, Z = cima; em cm. Giros do tronco em graus, na convenção de FBodyFrame::MakeTurn:
 * X = inclinar para a direita, Y = para a frente, Z = virar para a direita.
 */

UENUM(BlueprintType)
enum class EHMHand : uint8
{
	None,
	Left,
	Right
};

/** Quais mãos um alvo, ou quem pede, aceita. */
UENUM(BlueprintType)
enum class EHMHandRule : uint8
{
	Any,
	PreferLeft,
	PreferRight,
	OnlyLeft,
	OnlyRight
};

/** Que parte da mão encosta no alvo. */
UENUM(BlueprintType)
enum class EHMHandContact : uint8
{
	Palm,
	Fingertips
};

/** O que o corpo precisa fazer para tocar um alvo, do menor para o maior esforço. */
UENUM(BlueprintType)
enum class EHMReachClass : uint8
{
	/** Só o braço, com ajuda pequena da clavícula. */
	DirectReach,
	/** Também a coluna e o ombro. A pelve quase não sai do lugar. */
	UpperBodyReach,
	/** Também a pelve, os joelhos e a transferência de peso. */
	FullBodyReach,
	/** Ao alcance depois de virar o corpo no lugar. */
	RequiresTurn,
	/** Ao alcance depois de um ou dois passos. */
	RequiresStep,
	/** Ao alcance depois de uma aproximação curta. */
	RequiresApproach,
	/** A geometria impede o movimento. */
	Blocked,
	OutOfReach,
	InvalidTarget
};

/** Por que uma avaliação não resultou em alcance, ou por que uma interação terminou. */
UENUM(BlueprintType)
enum class EHMReachReason : uint8
{
	None,
	/** Posição, normal ou escala que não são números. */
	InvalidData,
	TargetDisabled,
	/** Outro personagem está usando o ponto. */
	TargetReserved,
	TargetDestroyed,
	HandNotAllowed,
	HandBusy,
	TooFar,
	TooClose,
	TooHigh,
	TooLow,
	/** Fora do ângulo que o tronco gira com conforto. */
	BehindBody,
	/** O alvo só aceita ser tocado por outro lado. */
	WrongSide,
	/** O punho não chega à orientação pedida. */
	WristLimit,
	/** O centro de massa sairia da base de apoio. */
	Unbalanced,
	/** Há geometria entre os olhos do personagem e o alvo. */
	Occluded,
	PathObstructed,
	ArmObstructed,
	/** A cabeça bateria em alguma coisa ao se inclinar. */
	BodyObstructed,
	/** Nenhuma posição livre e com piso de onde alcançar. */
	NoStance,
	ApproachFailed,
	/** O alvo saiu do alcance, ou andou depressa demais, durante a ação. */
	TargetMoved,
	/** O jogador voltou a se mover. */
	PlayerMoved,
	PlayerCancelled,
	/** Outro sistema tomou a região do corpo com prioridade maior. */
	Interrupted,
	Falling,
	TimedOut,
	/** O ponto exige uma etiqueta que o personagem não tem. */
	MissingRequirement,
	/** Fora do campo da câmera e do setor à frente do corpo. */
	OutOfView,
	/** A mão chegou, mas a peça está trancada ou presa. */
	TargetLocked,
	/** A peça parou contra alguém ou alguma coisa antes de abrir o bastante. */
	TargetObstructed
};

/** Fases de uma interação, na ordem em que acontecem. As que não são necessárias são puladas. */
UENUM(BlueprintType)
enum class EHMInteractionState : uint8
{
	Idle,
	Evaluating,
	Approaching,
	/** No lugar, terminando de se virar para o alvo e de assentar os pés. */
	Aligning,
	/** Olhar e peso já vão para o alvo; a mão ainda não saiu. */
	Preparing,
	Reaching,
	/** A mão chega pela normal da superfície, devagar. */
	PreContact,
	/** A mão encostou e se acomoda. */
	Contact,
	Holding,
	Retracting,
	/** Tronco, pelve e olhar terminam de voltar à locomoção. */
	Recovering
};

UENUM(BlueprintType)
enum class EHMInteractionOutcome : uint8
{
	None,
	InProgress,
	Completed,
	Cancelled,
	/** Falhou depois de começar. */
	Failed,
	/** Recusada antes de começar. */
	Refused
};

/** Quanto o sistema pode mover o personagem por conta própria. */
UENUM(BlueprintType)
enum class EHMApproachMode : uint8
{
	/** O jogador se posiciona; fora de alcance, o pedido é recusado com o motivo. */
	Manual,
	/** Correções pequenas de posição e orientação, dentro dos limites do perfil. */
	Assisted,
	/** Aproximação curta depois do pedido explícito. */
	Automatic
};

/** Um braço, medido no esqueleto. */
struct HUMANMOTION_API FHMArmGeometry
{
	bool bValid = false;
	FVector Clavicle = FVector::ZeroVector;
	/** Articulação do ombro (osso do braço). */
	FVector Shoulder = FVector::ZeroVector;
	FVector Elbow = FVector::ZeroVector;
	/** Punho (osso da mão), na pose medida. */
	FVector Wrist = FVector::ZeroVector;
	float UpperLength = 0.0f;
	float LowerLength = 0.0f;
	/** Do osso da mão ao ponto de contato, no referencial de contato: X = dedos, Z = para fora da palma. */
	FVector PalmOffset = FVector::ZeroVector;
	FVector FingertipOffset = FVector::ZeroVector;

	/** Do ombro ao punho com o braço reto. */
	float GetLength() const { return UpperLength + LowerLength; }
	const FVector& GetContactOffset(EHMHandContact Contact) const { return Contact == EHMHandContact::Palm ? PalmOffset : FingertipOffset; }
};

struct HUMANMOTION_API FHMLegGeometry
{
	FVector Hip = FVector::ZeroVector;
	FVector Ankle = FVector::ZeroVector;
	float UpperLength = 0.0f;
	float LowerLength = 0.0f;
	/** Para onde o pé aponta, em relação à frente do corpo. graus, positivo = para a direita. */
	float Yaw = 0.0f;

	float GetLength() const { return UpperLength + LowerLength; }
};

/** Proporções e articulações do corpo em pé. Medidas do esqueleto: nada aqui é constante de um personagem. */
struct HUMANMOTION_API FHMBodyGeometry
{
	bool bValid = false;
	/** Do piso ao topo da cabeça. */
	float Height = 0.0f;
	FVector Pelvis = FVector::ZeroVector;
	/** Vértebras, da lombar ao tórax. */
	TArray<FVector, TInlineAllocator<8>> Spine;
	FVector Neck = FVector::ZeroVector;
	FVector Head = FVector::ZeroVector;
	/** 0 = esquerdo, 1 = direito. */
	FHMArmGeometry Arms[2];
	FHMLegGeometry Legs[2];
	/** Do tornozelo ao calcanhar, para trás, e à ponta do pé, para a frente. */
	float HeelLength = 6.0f;
	float ToeLength = 19.0f;
	float FootWidth = 9.0f;

	const FHMArmGeometry& GetArm(EHMHand Hand) const { return Arms[Hand == EHMHand::Left ? 0 : 1]; }
};

/** O ponto a tocar, visto pelo corpo. */
struct HUMANMOTION_API FHMReachGoal
{
	FVector Location = FVector::ZeroVector;
	/** Normal da superfície, para fora dela: a palma encosta olhando para o lado oposto. Zero = qualquer orientação. */
	FVector Normal = FVector::ZeroVector;
	/** Para onde os dedos apontam. Zero = o que for natural para o antebraço. */
	FVector Fingers = FVector::ZeroVector;
	EHMHandContact Contact = EHMHandContact::Palm;
	/** Quanto os dedos se fecham ao chegar. 0..1. Só aparência: o contato continua a ser o mesmo ponto. */
	float Grip = 0.0f;
};

/** Como o corpo inteiro se dispõe para a mão chegar ao alvo. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBodyReachSolution
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	EHMReachClass Class = EHMReachClass::InvalidTarget;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	EHMReachReason Reason = EHMReachReason::InvalidData;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	EHMHand Hand = EHMHand::None;

	/** Giro total do tronco, repartido entre pelve e coluna por HumanMotion::BodyMechanics::GetTrunkShare. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector TrunkTurn = FVector::ZeroVector;

	/** Deslocamento da pelve com os pés no lugar. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector PelvisOffset = FVector::ZeroVector;

	/** Articulações previstas com a mão no alvo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector Shoulder = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector Elbow = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector Wrist = FVector::ZeroVector;

	/** Direção pedida para o cotovelo, a partir da linha ombro-punho. Unitária. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector ElbowDirection = FVector::ZeroVector;

	/** Orientação do referencial de contato da mão: X = dedos, Z = para fora da palma. Já dentro dos limites do punho. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FQuat HandRotation = FQuat::Identity;

	/** O que falta para a orientação pedida, por causa dos limites do punho. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float WristError = 0.0f;

	/** Distância do ombro ao punho, em fração do braço reto. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float Extension = 0.0f;

	/** 0 = braço relaxado, 1 = o máximo que os limites permitem. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float Effort = 0.0f;

	/** Aproximação geométrica, por segmentos com frações de massa da literatura. Não é uma simulação física. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector CenterOfMass = FVector::ZeroVector;

	/** Do centro de massa à borda da base de apoio, no plano. Negativo = fora dela. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float BalanceMargin = 0.0f;

	/** Giro do corpo no lugar que poria o alvo ao alcance. graus, positivo = direita. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float TurnNeeded = 0.0f;

	/** Quanto o corpo precisa andar para o alvo ficar ao alcance. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float StepNeeded = 0.0f;

	/** Pode ser executado sem mover os pés. */
	bool IsReachable() const { return Class <= EHMReachClass::FullBodyReach; }
	/** Pode ser executado depois de reposicionar o corpo. */
	bool IsReachableAfterMoving() const { return Class >= EHMReachClass::RequiresTurn && Class <= EHMReachClass::RequiresApproach; }
};

namespace HumanMotion::Reach
{
	HUMANMOTION_API FString ToString(EHMReachClass Class);
	/** Frase curta em português, para o HUD e os relatórios. */
	HUMANMOTION_API FString ToString(EHMReachReason Reason);
	HUMANMOTION_API FString ToString(EHMInteractionState State);
	HUMANMOTION_API FString ToString(EHMInteractionOutcome Outcome);
	HUMANMOTION_API FString ToString(EHMHand Hand);
	HUMANMOTION_API EHMHand GetOtherHand(EHMHand Hand);
	HUMANMOTION_API bool IsHandAllowed(EHMHandRule Rule, EHMHand Hand);
}
