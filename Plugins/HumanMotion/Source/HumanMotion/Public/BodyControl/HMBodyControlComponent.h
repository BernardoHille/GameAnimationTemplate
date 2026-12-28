// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "BodyControl/HMBodyControlArbiter.h"
#include "Components/ActorComponent.h"
#include "HMBodyControlComponent.generated.h"

class USkeletalMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHMBodyControlEndedSignature, FHMBodyControlHandle, Handle, FName, Label);

/**
 * Porta de entrada do controle corporal: outros sistemas pedem uma região e a devolvem, sem conhecer a animação.
 * Só atua na game thread. A pose recebe uma cópia dos valores (BuildSnapshot), nunca este objeto.
 * Quem aplica a pose é o nó HM Body Mechanics; sem ele no pós-processo da malha, os pedidos são arbitrados mas não aparecem.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Body Control"))
class HUMANMOTION_API UHMBodyControlComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMBodyControlComponent();

	/** Pede uma região. Handle só é válido se o resultado for Accepted ou Queued. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	EHMBodyControlResult RequestControl(const FHMBodyControlRequest& Request, FHMBodyControlHandle& Handle);

	/** Devolve o controle em BlendOutTime. Negativo usa o tempo do pedido. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	bool ReleaseControl(FHMBodyControlHandle Handle, float BlendOutTime = -1.0f);

	/** Interrompe já, com a transição mínima. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	bool CancelControl(FHMBodyControlHandle Handle);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	int32 ReleaseAllFrom(const UObject* Requester);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	void CancelAll();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	bool SetControlPriority(FHMBodyControlHandle Handle, int32 Priority);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	bool SetControlTarget(FHMBodyControlHandle Handle, const FHMBodyControlTarget& Target);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|BodyControl")
	bool IsControlAlive(FHMBodyControlHandle Handle) const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|BodyControl")
	bool GetControlStatus(FHMBodyControlHandle Handle, FHMBodyControlStatus& Status) const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|BodyControl")
	TArray<FHMBodyControlStatus> GetAllControls() const;

	/** Um pedido novo nesta região teria efeito já? Except = um pedido seu que ele substituiria. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|BodyControl")
	bool IsRegionFree(EHMBodyRegion Region, EHMBodyControlMode Mode, int32 Priority, FHMBodyControlHandle Except) const;

	/** Peso com que a região está sendo substituída. 0 = só locomoção. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|BodyControl")
	float GetRegionWeight(EHMBodyRegion Region) const;

	/** Disparado quando um pedido termina, por qualquer motivo, depois de a região ser devolvida por inteiro. */
	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|BodyControl")
	FHMBodyControlEndedSignature OnControlEnded;

	/** Demonstração: ergue o braço direito à frente do corpo, como quem segura uma lanterna. Chamar de novo devolve o braço. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|BodyControl")
	void ToggleRightArmDemo();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|BodyControl")
	bool IsRightArmDemoActive() const;

	/**
	 * Cópia dos controles com peso, no referencial da malha. Chamado pelo componente de locomoção antes da animação.
	 * BodyForward: frente do corpo no mundo. Numa virada a cápsula gira antes dele, e um alvo preso a ela passaria por trás do
	 * tronco. Zero = a frente do ator.
	 */
	void BuildSnapshot(const USkeletalMeshComponent& Mesh, FHMBodyControlSnapshot& Out, const FVector& BodyForward = FVector::ZeroVector) const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Leva as decisões do árbitro ao log. Uma recusa é a última linha e aparece sem ligar o Verbose. */
	void FlushLog(bool bRefused = false);
	void NotifyEnded();

	FHMBodyControlArbiter Arbiter;
	/** Para avisar o término: rótulos dos pedidos ainda não encerrados. Vazio, o tick fica desligado. */
	TMap<FHMBodyControlHandle, FName> KnownControls;
	FHMBodyControlHandle DemoHandle;
};
