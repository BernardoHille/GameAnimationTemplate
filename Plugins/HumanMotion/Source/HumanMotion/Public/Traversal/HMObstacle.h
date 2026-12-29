// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMObstacle.generated.h"

class AActor;
class UWorld;

/** Como se passa. */
UENUM(BlueprintType)
enum class EHMTraversalKind : uint8
{
	/** Por cima, até o piso do outro lado. */
	Hurdle,
	/** Sobe e fica em cima. */
	Mantle,
	/** Por cima, com queda do outro lado. */
	Vault
};

/** Por que não dá para passar. */
UENUM(BlueprintType)
enum class EHMTraversalRefusal : uint8
{
	None,
	/** Nada à frente que se transponha. */
	NoObstacle,
	TooLow,
	TooHigh,
	/** Fundo demais para passar e sem altura para ficar em cima. */
	TooDeep,
	/** O topo é inclinado ou estreito demais para as mãos. */
	BadTop,
	/** O corpo não cabe por cima: um vão baixo ou objetos no caminho. */
	NoClearance,
	/** Sem piso, ou alguma coisa ocupa o pouso. */
	NoLanding,
	/** Nenhuma animação serve. */
	NoAnimation,
	/** Ocupado, no ar ou agachado. */
	Busy
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMObstacleLimits
{
	GENERATED_BODY()

	/** Distância da cápsula à face da frente. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "cm"))
	float Reach = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "cm"))
	float MinHeight = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "cm"))
	float MaxHeight = 145.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "cm"))
	float MaxDepth = 70.0f;

	/** Corpo encolhido por cima do topo: altura livre necessária e largura. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "cm"))
	float Clearance = 102.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "cm"))
	float BodyRadius = 24.0f;

	/** Desnível aceito entre os dois pisos. Mais fundo do que isto é queda. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "cm"))
	float MaxFloorDelta = 45.0f;

	/** Abertura aceita entre a frente do corpo e a face. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Obstacle", meta = (Units = "deg"))
	float MaxAngle = 50.0f;
};

/** O que se mediu do obstáculo à frente. Posições no mundo. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMObstacle
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	EHMTraversalRefusal Refusal = EHMTraversalRefusal::NoObstacle;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	EHMTraversalKind Kind = EHMTraversalKind::Hurdle;

	/** Bordas do topo, a de cá e a de lá, na linha por onde o corpo passa. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	FVector FrontLedge = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	FVector BackLedge = FVector::ZeroVector;

	/** Direção da travessia, no plano. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	FVector Direction = FVector::ForwardVector;

	/** Onde os pés terminam. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	FVector Landing = FVector::ZeroVector;

	/** Do piso de cá ao topo, espessura, e o que se perde ou ganha de piso. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float Height = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float Depth = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float FloorDelta = 0.0f;

	/** Vão livre medido acima do topo, até o limite da busca. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float Headroom = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float Distance = 0.0f;

	/** O que estava no caminho, numa recusa. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	TWeakObjectPtr<AActor> Blocker;

	bool IsUsable() const { return Refusal == EHMTraversalRefusal::None; }
};

namespace HumanMotion::Traversal
{
	/**
	 * Mede o obstáculo em frente a Feet só pela colisão: altura, espessura, topo, vão livre, pouso. Nada é movido.
	 * @param Radius, HalfHeight	Cápsula em pé, para o pouso.
	 */
	HUMANMOTION_API FHMObstacle Measure(const UWorld& World, const AActor* Self, const FVector& Feet, const FVector& Facing, double Radius, double HalfHeight, const FHMObstacleLimits& Limits);
}
