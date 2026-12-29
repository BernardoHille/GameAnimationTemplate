// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMMechanismMotion.generated.h"

UENUM(BlueprintType)
enum class EHMMechanismKind : uint8
{
	/** Porta, tampa ou alavanca: gira em torno de um eixo. O curso é em graus. */
	Hinge,
	/** Gaveta, trava ou janela de correr: desliza. O curso é em cm. */
	Slide
};

/** Como a peça responde à mão e ao próprio peso. Velocidades e acelerações na unidade do curso: graus ou cm. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMMechanismSettings
{
	GENERATED_BODY()

	/** Velocidade que a mão procura dar à peça. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "1"))
	float DriveSpeed = 65.0f;

	/** Massa aparente: aceleração máxima que a mão consegue. Menor = mais pesada. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "1"))
	float DriveAcceleration = 150.0f;

	/** Maior velocidade do ponto tocado enquanto a mão o conduz. cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "5", Units = "CentimetersPerSecond"))
	float MaxHandSpeed = 52.0f;

	/** Desaceleração de quem foi solto. A peça só chega ao fim do curso se foi solta com velocidade para isso. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "0"))
	float Friction = 24.0f;

	/** Desaceleração máxima ao se aproximar do batente. Acima dela a peça bate e volta um pouco. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "0"))
	float EndBraking = 160.0f;

	/** Fração da velocidade que sobra, invertida, ao bater no batente. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "0", ClampMax = "0.6"))
	float Bounce = 0.12f;

	/** Fração do curso em que a mão larga por conta própria. 1 = conduz até o fim, como uma gaveta. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "0.05", ClampMax = "1"))
	float ReleaseFraction = 0.55f;

	/** Até onde o impulso final, de quem larga a peça de propósito, tenta levá-la. Zero = só solta. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "0", ClampMax = "1"))
	float PushFraction = 0.94f;

	/** Fração mínima do curso para a manipulação contar como feita, se a mão precisar soltar antes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mechanism", meta = (ClampMin = "0", ClampMax = "1"))
	float MinUsefulFraction = 0.05f;
};

/** Como pegar uma peça cuja forma não basta para decidir. No referencial dela. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMContactHint
{
	GENERATED_BODY()

	/** Desvio do lugar que a forma escolheria. cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contact")
	FVector Offset = FVector::ZeroVector;

	/** Normal da face a tocar. Zero = a que a forma sugere, dos dois lados. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contact")
	FVector Face = FVector::ZeroVector;

	/** Para onde os dedos apontam. Só com Face. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contact")
	FVector Fingers = FVector::ZeroVector;
};

/**
 * Posição e velocidade de uma peça com um grau de liberdade, sem mundo nem componente.
 * Position vai de 0 a Range. O passo é o mesmo a qualquer taxa de quadros, a menos de um erro de integração pequeno.
 */
struct HUMANMOTION_API FHMMechanismMotion
{
	double Position = 0.0;
	double Velocity = 0.0;

	/** Conduzida: vai para Goal com velocidade até Speed, limitada pela aceleração. Freia para chegar parada se bStopAtGoal. */
	void Drive(double Goal, double Speed, double Acceleration, bool bStopAtGoal, double Range, double DeltaTime);
	/** Impulso de quem larga: acelera até a velocidade que o atrito gastaria até Goal. Falso = já a tem, e a mão terminou. */
	bool Push(const FHMMechanismSettings& Settings, double Goal, double DeltaTime);
	/** Solta: atrito e, perto do batente, frenagem. */
	void Coast(const FHMMechanismSettings& Settings, double Range, double DeltaTime);
	bool IsMoving() const { return Velocity != 0.0; }
};
