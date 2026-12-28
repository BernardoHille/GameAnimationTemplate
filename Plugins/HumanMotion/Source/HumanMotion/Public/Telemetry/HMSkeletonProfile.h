// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "HMSkeletonProfile.generated.h"

class UAnimInstance;

/** Como o valor da curva de contato chega ao game thread depois do AnimGraph. */
UENUM(BlueprintType)
enum class EHMContactCurveEncoding : uint8
{
	/** 0..1, com 1 = pé apoiado. É assim que as animações do template são autoradas. */
	PlantedIsOne,
	/** (1 - contato) * 100. O ABP do SandboxCharacter_CMC faz esse remapeamento para o nó Foot Placement. */
	InvertedPercent
};

/** Descrição de uma perna do esqueleto. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMLegProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName FootBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName BallBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Curves")
	FName ContactCurve;
};

/**
 * Tudo que a telemetria precisa saber sobre um esqueleto. Mantém o módulo Runtime independente de um personagem.
 * Os pontos da sola são calculados a partir da pose de referência, então valem para qualquer proporção.
 */
UCLASS(BlueprintType)
class HUMANMOTION_API UHMSkeletonProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UHMSkeletonProfile();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones")
	FName RootBone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones")
	FName PelvisBone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones")
	FName LeftHandBone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones")
	FName RightHandBone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Legs")
	FHMLegProfile LeftLeg;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Legs")
	FHMLegProfile RightLeg;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Curves")
	EHMContactCurveEncoding ContactCurveEncoding = EHMContactCurveEncoding::PlantedIsOne;

	/**
	 * AnimBlueprints cujas curvas chegam em ContactCurveEncoding. Vazio = qualquer um. Em outro AnimBlueprint a curva é
	 * tratada como indisponível: lida com a convenção errada, ela diria que o pé está sempre apoiado.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Curves")
	TArray<TSoftClassPtr<UAnimInstance>> ContactCurveAnimClasses;

	/** Distância do tornozelo até o fundo do calcanhar, para trás, ao longo do pé. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sole", meta = (ClampMin = "0", Units = "cm"))
	float HeelBackOffset = 4.0f;

	/** Distância do ball até a ponta do calçado, para a frente. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sole", meta = (ClampMin = "0", Units = "cm"))
	float ToeForwardOffset = 6.0f;

	/** Variável opcional (enum ou nome) do personagem ou do AnimInstance que declara a marcha. None = não ler. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings")
	FName GaitVariable;

	/** Variável opcional do AnimInstance, do tipo FTransformTrajectory, com a trajetória prevista. None = não ler. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings")
	FName TrajectoryVariable;

	/** Converte o valor bruto da curva para 0..1, com 1 = apoiado. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	float NormalizeContact(float RawValue) const;
};
