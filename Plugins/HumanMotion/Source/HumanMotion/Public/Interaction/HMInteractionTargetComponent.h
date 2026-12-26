// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Interaction/HMInteractionTypes.h"
#include "HMInteractionTargetComponent.generated.h"

class AActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FHMTargetTouchedSignature, FName, Point, AActor*, Character, EHMHand, Hand);

/**
 * Torna um objeto tocável: diz onde, como e por quem. Não conhece o personagem nem a animação.
 * Colocar num ator, sobre a superfície, e descrever os pontos. O UHMInteractionSubsystem o encontra sozinho.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Interaction Target"))
class HUMANMOTION_API UHMInteractionTargetComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UHMInteractionTargetComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Interaction", meta = (TitleProperty = "Id"))
	TArray<FHMInteractionPoint> Points;

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void SetTargetEnabled(bool bNewEnabled);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	bool IsTargetEnabled() const { return bTargetEnabled; }

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	bool SetPointEnabled(FName Point, bool bNewEnabled);

	const FHMInteractionPoint* FindPoint(FName Point) const;

	/** Falso se o ponto não existe ou se o transform dele não é finito. */
	bool GetPointState(FName Point, FHMInteractionPointState& OutState) const;

	/** Um personagem por ponto. Falso se outro já o tem. A reserva de um personagem destruído não vale. */
	bool Reserve(FName Point, const UObject* User);
	void Release(FName Point, const UObject* User);
	bool IsReservedByOther(FName Point, const UObject* User) const;
	/** Para os testes: quantos pontos estão reservados agora. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	int32 GetNumReservations() const;

	/** Velocidade medida entre quadros, com a rotação do objeto. */
	FVector GetPointVelocity(const FVector& WorldLocation) const;

	/** Chamados por quem toca. */
	void NotifyContact(FName Point, AActor* Character, EHMHand Hand);
	void NotifyContactEnded(FName Point, AActor* Character, EHMHand Hand);

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMTargetTouchedSignature OnTouched;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMTargetTouchedSignature OnTouchEnded;

	/** Raio que contém todos os pontos, a partir do componente. cm. */
	float GetPointsRadius() const;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void OnUpdateTransform(EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport) override;

#if WITH_EDITOR
	virtual void CheckForErrors() override;
#endif

private:
	/** A velocidade só é medida quando o objeto se mexe: um alvo parado não custa nada. */
	struct FMotion
	{
		FTransform Previous = FTransform::Identity;
		double PreviousTime = -1.0;
		FVector Linear = FVector::ZeroVector;
		/** rad/s, no mundo. */
		FVector Angular = FVector::ZeroVector;
	};

	struct FReservation
	{
		FName Point;
		TWeakObjectPtr<const UObject> User;
	};

	FMotion Motion;
	TArray<FReservation, TInlineAllocator<2>> Reservations;
	/** O alvo inteiro. Desligado aqui, ele nasce fora de uso até SetTargetEnabled. */
	UPROPERTY(EditAnywhere, Category = "Interaction")
	bool bTargetEnabled = true;
};
