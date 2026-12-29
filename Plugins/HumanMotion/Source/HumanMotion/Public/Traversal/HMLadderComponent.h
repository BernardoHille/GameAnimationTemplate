// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Traversal/HMClimbPlan.h"
#include "HMLadderComponent.generated.h"

/**
 * Uma escada de mão no cenário. Só descreve: quem escala é o UHMClimbComponent do personagem.
 *
 * O componente fica no plano dos degraus: +X sai da parede para o lado de quem escala, +Y corre ao longo dos degraus, +Z para cima.
 * Todas as medidas são dele, então a escada pode ser posta em qualquer lugar e direção.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Ladder"))
class HUMANMOTION_API UHMLadderComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Centro de cada degrau. Vazio = NumRungs igualmente espaçados a partir de FirstRung. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder", meta = (MakeEditWidget = "true"))
	TArray<FVector> Rungs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder", meta = (ClampMin = "0"))
	int32 NumRungs = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder", meta = (Units = "cm"))
	float FirstRung = -30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder", meta = (ClampMin = "15", Units = "cm"))
	float RungSpacing = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder", meta = (ClampMin = "0.5", Units = "cm"))
	float RungRadius = 1.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder", meta = (ClampMin = "12", Units = "cm"))
	float RungHalfWidth = 19.0f;

	/** Mureta em volta da entrada de cima. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder|Top")
	bool bHasEdge = false;

	/** Faces de fora e de dentro da mureta, em X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder|Top", meta = (EditCondition = "bHasEdge"))
	FVector2D EdgeSpan = FVector2D(-17.0, -9.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder|Top", meta = (EditCondition = "bHasEdge", Units = "cm"))
	float EdgeTop = 40.0f;

	/** Pés de quem está em pé, prestes a entrar por cima. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder|Top", meta = (MakeEditWidget = "true"))
	FVector TopStand = FVector(-52.0, 0.0, 0.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder", meta = (Units = "cm"))
	float WallX = -14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder|Bottom", meta = (Units = "cm"))
	float BottomFloor = -400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder")
	bool bCanDescend = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Ladder")
	bool bCanAscend = true;

	FHMLadderShape MakeShape() const;
	/** O transform sem escala: as medidas são cm do mundo. */
	FTransform GetFrame() const { return FTransform(GetComponentQuat(), GetComponentLocation()); }
};
