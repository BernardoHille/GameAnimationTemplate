// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "HMInputProfile.generated.h"

class UInputAction;

/** Como o personagem interpreta uma ação de botão. */
UENUM(BlueprintType)
enum class EHMButtonBehavior : uint8
{
	/** Cada toque alterna o estado. */
	Toggle,
	/** Vale enquanto estiver pressionado. */
	Hold
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMButtonBinding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	EHMButtonBehavior Behavior = EHMButtonBehavior::Toggle;
};

/**
 * Traduz intenções ("andar", "correr") para as Input Actions de um personagem. É o que permite aos testes conduzir um
 * personagem pelo mesmo caminho de entrada do jogador sem conhecer a sua implementação.
 * Bindings vazios significam "não suportado": os testes que dependem deles são relatados assim, não como falha.
 */
UCLASS(BlueprintType)
class HUMANMOTION_API UHMInputProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Axis2D: X = direita, Y = frente, em relação à câmera. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMButtonBinding Walk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMButtonBinding Sprint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMButtonBinding Crouch;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMButtonBinding Jump;

	/** Transposição contextual. No template é a mesma ação do pulo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMButtonBinding Traverse;

	/** Alterna entre orientar o corpo pela câmera (strafe) e pelo movimento. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMButtonBinding Strafe;

	/** O personagem nasce em modo strafe. Só vale para quem não é um ACharacter; dos outros, os testes leem o modo do próprio personagem. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	bool bStartsInStrafe = false;

	/** Velocidades declaradas pelo personagem para a frente, em cm/s. Zero = desconhecida; o teste não a verifica. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reference", meta = (Units = "CentimetersPerSecond"))
	float WalkSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reference", meta = (Units = "CentimetersPerSecond"))
	float RunSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reference", meta = (Units = "CentimetersPerSecond"))
	float SprintSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reference", meta = (Units = "CentimetersPerSecond"))
	float CrouchSpeed = 0.0f;

	/** Velocidade lateral e para trás em corrida, em modo strafe. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reference", meta = (Units = "CentimetersPerSecond"))
	float StrafeRunSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reference", meta = (Units = "CentimetersPerSecond"))
	float BackwardRunSpeed = 0.0f;
};
