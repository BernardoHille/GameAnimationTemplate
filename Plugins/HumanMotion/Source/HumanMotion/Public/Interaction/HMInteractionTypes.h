// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMReachTypes.h"
#include "HMInteractionTypes.generated.h"

class UHMInteractionTargetComponent;

/** Um lugar de um objeto que pode ser tocado. Um objeto pode ter vários. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMInteractionPoint
{
	GENERATED_BODY()

	/** Único dentro do componente. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Point")
	FName Id = TEXT("Point");

	/** O que se faz ali (Touch, Press, Rest...). Só um rótulo: quem recebe o contato decide o que ele significa. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Point")
	FName Kind = TEXT("Touch");

	/** No referencial do componente: +Z = normal da superfície, para fora dela; +X = para onde os dedos apontam. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Point", meta = (MakeEditWidget = "true"))
	FTransform Transform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hand")
	EHMHandContact Contact = EHMHandContact::Palm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hand")
	EHMHandRule Hand = EHMHandRule::Any;

	/** Falso = serve qualquer orientação da mão. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hand")
	bool bUseNormal = true;

	/** Falso = os dedos apontam para onde o antebraço levar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hand")
	bool bUseFingers = false;

	/** Quanto os dedos se fecham no contato: 0 = palma aberta, 1 = em volta de uma barra ou de um puxador. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hand", meta = (ClampMin = "0", ClampMax = "1"))
	float Grip = 0.0f;

	/** Distância horizontal, do corpo ao ponto, em que o toque é aceito. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "0", Units = "cm"))
	float MinDistance = 0.0f;

	/** Zero = só o alcance do corpo limita. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "0", Units = "cm"))
	float MaxDistance = 0.0f;

	/** Ângulo aceito, no plano, entre a normal e a direção do ponto ao corpo. 180 = por qualquer lado. Ignorado em superfícies horizontais. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float MaxAngle = 80.0f;

	/** 0..1. Uma das parcelas da nota de seleção, com o peso que o perfil lhe dá. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rules", meta = (ClampMin = "0", ClampMax = "1"))
	float Priority = 0.5f;

	/** Erro aceito da mão. Zero = o do perfil. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rules", meta = (ClampMin = "0", Units = "cm"))
	float Tolerance = 0.0f;

	/** Permanência em contato. Negativo = a do perfil. Zero = um toque. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rules", meta = (Units = "s"))
	float HoldTime = -1.0f;

	/** O jogador pode interromper andando ou cancelando. Salto, queda e destruição do alvo sempre interrompem. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rules")
	bool bCancellable = true;

	/** O sistema pode mover o personagem até aqui. Falso = só quando já está ao alcance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rules")
	bool bAllowApproach = true;

	/** Exige que o personagem tenha esta etiqueta de ator. Vazio = qualquer um. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rules")
	FName RequiredTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rules")
	bool bEnabled = true;
};

/** Identifica um ponto de um componente. Continua seguro depois de o objeto ser destruído. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMInteractionPointRef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|Interaction")
	TWeakObjectPtr<UHMInteractionTargetComponent> Target;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|Interaction")
	FName Point;

	bool IsSet() const { return !Point.IsNone(); }
	void Reset() { *this = FHMInteractionPointRef(); }
	/** Ator e ponto, para o HUD e os relatórios. */
	FString Describe() const;

	friend bool operator==(const FHMInteractionPointRef& A, const FHMInteractionPointRef& B) { return A.Target == B.Target && A.Point == B.Point; }
	friend uint32 GetTypeHash(const FHMInteractionPointRef& Ref) { return HashCombine(GetTypeHash(Ref.Target), GetTypeHash(Ref.Point)); }
};

/** Um ponto como o mundo o mostra num instante. */
struct HUMANMOTION_API FHMInteractionPointState
{
	FHMInteractionPoint Point;
	/** Escala 1. */
	FTransform World = FTransform::Identity;
	/** Medida entre quadros. cm/s. */
	FVector Velocity = FVector::ZeroVector;

	FVector GetNormal() const { return World.GetUnitAxis(EAxis::Z); }
	/** O alvo da mão no mundo, com a normal e os dedos que o ponto exige. */
	FHMReachGoal MakeGoal() const;
};

/** O que a percepção sabe de um ponto, e por que ele foi ou não escolhido. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMInteractionCandidate
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	FHMInteractionPointRef Ref;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	FVector Location = FVector::ZeroVector;

	/** Do corpo ao ponto, no plano. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float Distance = 0.0f;

	/** Entre a frente do corpo e o ponto. graus, positivo = direita. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float BodyAngle = 0.0f;

	/** Entre a direção da câmera e o ponto, visto dela ou do corpo, o que for maior. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float CameraAngle = 0.0f;

	/** Avaliação do lugar em que o personagem está. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	FHMBodyReachSolution Reach;

	/** Falso até a primeira conferência no mundo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	bool bVisibilityKnown = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	bool bVisible = false;

	/** 0..1, já com os pesos. Zero se rejeitado. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float Score = 0.0f;

	/** Notas parciais, 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float CameraScore = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float BodyScore = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float DistanceScore = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float ReachScore = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float PriorityScore = 0.0f;

	/** None = pode ser selecionado. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	EHMReachReason Rejection = EHMReachReason::None;

	/** Dentro dos limites por pouco: se já é o alvo, continua; um novo não é escolhido, para o ruído da câmera não o pôr e tirar. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	bool bMarginal = false;
};
