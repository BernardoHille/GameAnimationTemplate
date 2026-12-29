// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "Traversal/HMObstacle.h"
#include "HMTraversalComponent.generated.h"

class ACharacter;
class UAnimMontage;
class UMotionWarpingComponent;

/** Uma animação de travessia e para que obstáculos serve. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMTraversalAnimation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	TObjectPtr<UAnimMontage> Montage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	EHMTraversalKind Kind = EHMTraversalKind::Hurdle;

	/** Altura do obstáculo, do piso de cá ao topo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	FVector2D Height = FVector2D(50.0, 125.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	FVector2D Depth = FVector2D(0.0, 70.0);

	/** Velocidade do personagem ao começar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	FVector2D Speed = FVector2D(0.0, 120.0);

	/** Altura livre acima do topo que o corpo ocupa nesta animação. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal", meta = (Units = "cm"))
	float Clearance = 102.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	float PlayRate = 1.0f;
};

/** As animações de travessia de um esqueleto. Fica do lado de quem conhece os assets. */
UCLASS(BlueprintType)
class HUMANMOTION_API UHMTraversalSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	TArray<FHMTraversalAnimation> Animations;

	/** Alvos de Motion Warping que as montages usam. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	FName FrontLedgeTarget = TEXT("FrontLedge");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	FName BackLedgeTarget = TEXT("BackLedge");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	FName BackFloorTarget = TEXT("BackFloor");

	/** Curva da montage com a distância da raiz à borda, para ajustar a espessura. Pode não existir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
	FName LedgeDistanceCurve = TEXT("Distance_From_Ledge");
};

/** Uma travessia feita ou recusada. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMTraversalReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	FHMObstacle Obstacle;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	FName Animation;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	bool bCompleted = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float Time = 0.0f;

	/** Dos pés ao pouso previsto, no fim. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float LandingError = 0.0f;

	/** Menor distância de cada mão à borda enquanto o corpo passa, e o quanto a cabeça chegou perto do teto. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float HandDistance = 1.0e3f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Traversal")
	float HeadClearance = 1.0e3f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMTraversalSignature, const FHMTraversalReport&, Report);

/**
 * Transpõe balcões, muretas e aberturas: mede o obstáculo, confere vão e pouso, escolhe a animação e a ajusta com Motion Warping.
 *
 * Enquanto o corpo passa encolhido, a cápsula em pé não caberia num vão baixo. Ela então ignora só os objetos que o próprio obstáculo e o
 * vão põem no caminho dela, e só depois de o corpo encolhido ter sido testado contra todos. No fim tudo volta ao que era.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Traversal"))
class HUMANMOTION_API UHMTraversalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMTraversalComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Traversal")
	TObjectPtr<UHMTraversalSet> Set;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Traversal")
	FHMObstacleLimits Limits;

	/** O que está à frente, e se dá para passar. Direction zero = a frente do corpo. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Traversal")
	FHMObstacle Look(FVector Direction) const;

	/** Transpõe o que estiver à frente. Falso = nada começou; o motivo fica em GetReport().Obstacle.Refusal. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Traversal")
	bool TryTraverse(FVector Direction);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Traversal")
	bool IsTraversing() const { return Montage.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Traversal")
	const FHMTraversalReport& GetReport() const { return Report; }

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Traversal")
	FHMTraversalSignature OnStarted;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Traversal")
	FHMTraversalSignature OnFinished;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	const FHMTraversalAnimation* Choose(const FHMObstacle& Obstacle, float Speed) const;
	void SetWarpTargets(UMotionWarpingComponent& Warping, const FHMTraversalAnimation& Animation) const;
	/** Os objetos que a cápsula em pé tocaria no caminho do corpo encolhido. */
	void IgnoreObstacles();
	void RestoreCollision();
	void HandleBlendingOut(UAnimMontage* Ended, bool bInterrupted);

	TWeakObjectPtr<UAnimMontage> Montage;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> IgnoredComponents;
	FHMTraversalReport Report;
};
