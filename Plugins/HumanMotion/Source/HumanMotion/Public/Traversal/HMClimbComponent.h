// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "BodyControl/HMBodyControlTypes.h"
#include "Components/ActorComponent.h"
#include "Traversal/HMClimbPlan.h"
#include "HMClimbComponent.generated.h"

class ACharacter;
class UAnimMontage;
class UAnimSequenceBase;
class UHMBodyControlComponent;
class UHMLadderComponent;
class UHMLocomotionComponent;
class UHMReachComponent;
class USkeletalMeshComponent;

UENUM(BlueprintType)
enum class EHMClimbState : uint8
{
	Idle,
	/** Andando até onde se começa. */
	Approaching,
	Climbing
};

UENUM(BlueprintType)
enum class EHMClimbResult : uint8
{
	None,
	Completed,
	/** O jogador andou para outro lado durante a aproximação. */
	Cancelled,
	/** Sem caminho até a escada, ou alguma coisa ocupa o lugar do corpo. */
	Blocked,
	/** Outro sistema interrompeu. */
	Interrupted,
	/** Escada, corpo ou componentes não servem. */
	Unsupported
};

/** Uma passagem pela escada. O contato é medido na pose final, não no alvo dado aos membros. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMClimbReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	EHMClimbResult Result = EHMClimbResult::None;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	bool bFromTop = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	bool bToTop = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	float Time = 0.0f;

	/** Trocas de degrau feitas. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	int32 NumSteps = 0;

	/** Erro dos membros apoiados, contado depois de a transição de entrada acabar. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	float MeanHandError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	float MaxHandError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	float MeanFootError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	float MaxFootError = 0.0f;

	/** Quadros com menos de dois apoios, e tempo em que algo impediu a cápsula de acompanhar o corpo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	int32 NumLooseFrames = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Climb")
	float BlockedTime = 0.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMClimbSignature, const FHMClimbReport&, Report);

/**
 * Sobe e desce escadas de mão com o corpo inteiro: anda até a borda, abaixa-se, passa as pernas, gira e alterna mãos e pés nos degraus
 * de verdade. O ritmo é do jogador (SetInput); entrar e sair seguem sozinhos.
 *
 * A pose é montada por cinemática inversa sobre BasePose. A cápsula acompanha a pelve com varredura, sem desligar colisões.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Climb"))
class HUMANMOTION_API UHMClimbComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMClimbComponent();

	/** Pose em pé e quieta, tocada por baixo enquanto os membros são conduzidos. Sem ela, a coluna fica como a locomoção a deixar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Climb")
	TObjectPtr<UAnimSequenceBase> BasePose;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Climb")
	FName SlotName = TEXT("DefaultSlot");

	/** Ritmo com o comando de correr. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Climb", meta = (ClampMin = "1"))
	float FastRate = 1.4f;

	/** Subir cansa: ritmo em relação ao de descer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Climb", meta = (ClampMin = "0.2"))
	float AscendRate = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Climb")
	int32 BodyPriority = 200;

	/** Distância até onde se começa em que a escada pode ser pedida. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Climb", meta = (Units = "cm"))
	float MaxApproach = 170.0f;

	/** Daqui dá para começar? bOutFromTop diz por qual ponta. */
	bool CanStart(const UHMLadderComponent* Ladder, bool& bOutFromTop) const;
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Climb")
	bool Start(UHMLadderComponent* Ladder);
	/** Vertical: +1 sobe, -1 desce. A cada quadro. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Climb")
	void SetInput(float Vertical, bool bFast);
	/** Solta tudo já. No meio da escada, o personagem cai. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Climb")
	void Abort();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Climb")
	EHMClimbState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Climb")
	bool IsClimbing() const { return State != EHMClimbState::Idle; }
	/** Parado nos degraus, à espera do jogador. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Climb")
	bool IsWaiting() const { return State == EHMClimbState::Climbing && Direction == 0; }
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Climb")
	const FHMClimbReport& GetReport() const { return Report; }
	/** Onde está o corpo de verdade, para a câmera: a cápsula sobe e desce para vencer a borda. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Climb")
	FVector GetPelvisLocation() const;
	/** Para longe da parede, no mundo: de onde a câmera vê quem escala. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Climb")
	FVector GetOutward() const { return Frame.GetUnitAxis(EAxis::X); }

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Climb")
	FHMClimbSignature OnStarted;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Climb")
	FHMClimbSignature OnFinished;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool Resolve();
	void BeginClimb();
	void Advance(float DeltaTime);
	void MoveCapsule(float DeltaTime);
	void ApplyPose();
	void MeasureContacts();
	/** A pose em que o corpo está agora, no referencial da escada. */
	FHMClimbPose CapturePose(const FHMClimbPose& Model) const;
	void MeasureFeet();
	bool GetSole(int32 Side, FTransform& Out) const;
	void Finish(EHMClimbResult Result);

	TWeakObjectPtr<ACharacter> Character;
	TWeakObjectPtr<USkeletalMeshComponent> Mesh;
	TWeakObjectPtr<UHMBodyControlComponent> BodyControl;
	TWeakObjectPtr<UHMReachComponent> Reach;
	TWeakObjectPtr<UHMLocomotionComponent> Locomotion;
	TWeakObjectPtr<UHMLadderComponent> Ladder;
	TWeakObjectPtr<UAnimMontage> Montage;

	EHMClimbState State = EHMClimbState::Idle;
	FHMClimbReport Report;
	FHMLadderShape Shape;
	FHMClimberBody Body;
	FTransform Frame = FTransform::Identity;
	TArray<FHMClimbPose> Plan;
	FHMClimbPose Pose;
	/** Pelve seguida com um pouco de inércia, no referencial da escada. */
	FVector Pelvis = FVector::ZeroVector;
	FVector PelvisVelocity = FVector::ZeroVector;
	int32 Index = 0;
	/** +1 desce, -1 sobe, 0 parado num degrau. */
	int32 Direction = 0;
	double Alpha = 0.0;
	float Vertical = 0.0f;
	bool bFast = false;
	float StateTime = 0.0f;
	double HandErrorSum = 0.0;
	double FootErrorSum = 0.0;
	int32 NumHandSamples = 0;
	int32 NumFootSamples = 0;
	/** Alvos dados no quadro anterior, no mundo: é com eles que a pose final deste quadro se compara. */
	FTransform GivenTargets[4];
	bool bGivenHeld[4] = {};
	FHMBodyControlHandle Handles[7];

	/** Sola vista do osso do pé, da pose de referência. */
	FTransform SoleInFoot[2];
	bool bSolesValid = false;
};
