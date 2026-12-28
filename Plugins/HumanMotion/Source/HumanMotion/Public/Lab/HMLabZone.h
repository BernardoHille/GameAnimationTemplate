// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HMLabZone.generated.h"

class UArrowComponent;
class UBoxComponent;

/**
 * Uma área do laboratório: identificação, ponto de entrada e câmera fixa de observação.
 * O volume serve apenas para saber em que zona o personagem está; não colide com nada.
 */
UCLASS()
class HUMANMOTION_API AHMLabZone : public AActor
{
	GENERATED_BODY()

public:
	AHMLabZone();

	/** 1 a 9. Também é a tecla de teleporte. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab", meta = (ClampMin = "1", ClampMax = "9"))
	int32 ZoneNumber = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab")
	FText DisplayName;

	/** Posição do olho e do alvo da câmera fixa, no espaço local da zona. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab", meta = (MakeEditWidget = "true"))
	FVector ObservationCamera = FVector(-600.0, -900.0, 350.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab", meta = (MakeEditWidget = "true"))
	FVector ObservationTarget = FVector(0.0, 0.0, 90.0);

	/** Pés do personagem ao entrar na zona, em mundo. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	FTransform GetEntryTransform() const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	bool ContainsPoint(const FVector& WorldPoint) const;

	UBoxComponent* GetBounds() const { return Bounds; }

private:
	UPROPERTY(VisibleAnywhere, Category = "HumanMotion|Lab")
	TObjectPtr<UBoxComponent> Bounds;

	/** Onde o personagem aparece e para onde olha. */
	UPROPERTY(VisibleAnywhere, Category = "HumanMotion|Lab")
	TObjectPtr<UArrowComponent> Entry;
};

/** Ponto de partida de um teste, identificado por nome. A frente do ator é a direção "para a frente" do teste. */
UCLASS()
class HUMANMOTION_API AHMLabMarker : public AActor
{
	GENERATED_BODY()

public:
	AHMLabMarker();

	/** Único no mapa. Ex.: Track.Start, Ramp15.Bottom. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab")
	FName MarkerId;

	/** nullptr se não existir. */
	static AHMLabMarker* Find(const UWorld* World, FName MarkerId);

private:
	UPROPERTY(VisibleAnywhere, Category = "HumanMotion|Lab")
	TObjectPtr<UArrowComponent> Arrow;
};
