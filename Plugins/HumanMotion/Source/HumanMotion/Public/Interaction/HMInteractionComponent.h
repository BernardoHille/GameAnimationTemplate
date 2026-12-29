// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Interaction/HMInteractionTypes.h"
#include "Interaction/HMReachMotion.h"
#include "Interaction/HMStancePlanner.h"
#include "HMInteractionComponent.generated.h"

class ACharacter;
class AController;
class FHMSpatialQueries;
class UHMLocomotionComponent;
class UHMMechanismComponent;
class UHMReachComponent;
class UHMReachProfile;
class UHMSpatialAwarenessComponent;

/** O que pode interromper uma interação. Queda, destruição do alvo e outro sistema com prioridade maior no corpo sempre podem. */
UENUM(BlueprintType)
enum class EHMInterruptPolicy : uint8
{
	/** O jogador, andando ou cancelando, e um pedido novo de prioridade igual ou maior. */
	Anytime,
	/** O jogador e um pedido de prioridade maior. */
	HigherPriority,
	/** Só um pedido de prioridade maior. */
	Locked
};

/** Como interagir. Os valores padrão deixam a decisão com o ponto e com o perfil. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMInteractionOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	EHMHandRule Hand = EHMHandRule::Any;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	EHMApproachMode Mode = EHMApproachMode::Assisted;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	EHMInterruptPolicy Interrupt = EHMInterruptPolicy::Anytime;

	/** Permanência em contato. Negativo = a do ponto ou, sem ela, a do perfil. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction", meta = (Units = "s"))
	float HoldTime = -1.0f;

	/** Fica em contato até Release, em vez de contar o tempo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	bool bHoldUntilReleased = false;
};

/** Um pedido, do começo ao fim. O contato é medido na pose final, não no alvo dado ao braço. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMInteractionRecord
{
	GENERATED_BODY()

	/** Cresce a cada pedido. Zero = nenhum. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	int32 Id = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	FHMInteractionPointRef Target;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	EHMInteractionState State = EHMInteractionState::Idle;

	/** Decidido no fim do contato ou no cancelamento, enquanto o braço ainda volta. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	EHMInteractionOutcome Outcome = EHMInteractionOutcome::None;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	EHMReachReason Reason = EHMReachReason::None;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	EHMHand Hand = EHMHand::None;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	int32 Priority = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	EHMInterruptPolicy Interrupt = EHMInterruptPolicy::Anytime;

	/** Relógio do mundo no pedido, e quanto passou até o resultado. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	double StartTime = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float Elapsed = 0.0f;

	/** O que o corpo precisava fazer no instante do pedido. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	EHMReachClass FirstClass = EHMReachClass::InvalidTarget;

	/** Vezes em que o personagem saiu do lugar, e o caminho planejado por elas. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	int32 NumApproaches = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float ApproachDistance = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	bool bTouched = false;

	/** Do pedido ao contato. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float TimeToContact = 0.0f;

	/** Erro da mão na permanência: médio e maior. cm e graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float MeanError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float MaxError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float MeanAngle = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float MaxAngle = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	int32 NumContactLosses = 0;

	/** Erro no quadro em que a mão encostou. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float FirstError = 0.0f;

	/** A mão chegou a mover a peça. O que segue é só desse trecho, do começo do movimento até soltar. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	bool bManipulated = false;

	/** Erro da mão enquanto a peça andava com ela: no começo, médio e maior. cm e graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float GripError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float MeanTrackingError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float MaxTrackingError = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float MeanTrackingAngle = 0.0f;

	/** Maior tempo seguido com a mão a mais de 4 cm do ponto. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float SustainedErrorTime = 0.0f;

	/** Quadros conduzindo a peça, e quantos deles com a mão fora da tolerância. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	int32 NumTrackedFrames = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	int32 NumLostFrames = 0;

	/** Duração da manipulação, e a fração do curso em que a peça estava ao começar e ao ser solta. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float ManipulationTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float StartFraction = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Interaction")
	float ReleaseFraction = 0.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMTargetSelectedSignature, const FHMInteractionPointRef&, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMInteractionSignature, const FHMInteractionRecord&, Record);

/**
 * Conduz uma interação: avalia o alvo, reserva o ponto, leva o personagem até onde dá para tocá-lo, pede o alcance e decide quando
 * terminar ou desistir. O corpo é do UHMReachComponent, a escolha do alvo é do UHMSpatialAwarenessComponent e o deslocamento é do
 * UHMLocomotionComponent; aqui ficam só as regras.
 *
 * Uma interação por vez. Todo caminho de saída passa por Finish, que solta o ponto e devolve o corpo. Cada evento sai uma vez por
 * interação; OnContact só se repete depois de OnContactLost. Eles avisam depois de o estado estar pronto, então podem pedir outra
 * interação ou destruir o alvo.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Interaction"))
class HUMANMOTION_API UHMInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMInteractionComponent();

	/** Usadas pelos pedidos do jogador. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Interaction")
	FHMInteractionOptions Defaults;

	/**
	 * Toca o alvo selecionado; em contato, solta. Falso se nada começou. O motivo fica em GetRecord, a menos que nem tenha havido pedido: sem
	 * alvo selecionado, ou com outra interação, ou outro pedido à espera do braço, que não cede a vez.
	 */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	bool Interact();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	bool InteractWith(const FHMInteractionPointRef& Target, const FHMInteractionOptions& Options);

	/** O jogador desiste, em qualquer etapa. Não age sobre uma interação Locked. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void Cancel();

	/** Para já, seja qual for a política: para quem vai teleportar, trocar ou tomar o personagem. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void Interrupt();

	/** Termina bem uma permanência em contato. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void Release();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void SetMode(EHMApproachMode NewMode);

	/** Mão dos próximos pedidos. O alvo ainda pode recusá-la. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void SetHand(EHMHandRule NewHand);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	const FHMInteractionRecord& GetRecord() const { return Record; }

	/** Há um pedido sem resultado ainda. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	bool IsInteracting() const { return Record.Outcome == EHMInteractionOutcome::InProgress; }

	/** Há um pedido esperando o braço anterior voltar. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	bool HasPending() const { return Pending.IsSet(); }

	/** Também enquanto o braço volta. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	bool IsBusy() const { return Record.State != EHMInteractionState::Idle; }

	/** Posição escolhida para a interação em andamento, e as avaliadas, para o debug. */
	const TOptional<HumanMotion::Reach::FStance>& GetStance() const { return Stance; }
	const TArray<HumanMotion::Reach::FStance>& GetStanceCandidates() const { return StanceCandidates; }
	/** Guarda as posições avaliadas. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction|Debug")
	void SetRecordStances(bool bNewRecord) { bRecordStances = bNewRecord; }

	/**
	 * Por que um ponto é ou não alcançável, em texto: a conta para o corpo onde ele está e, com o registro ligado, quantas posições do último
	 * planejamento caíram em cada motivo. Para depurar; faz a conta completa a cada chamada.
	 */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction|Debug")
	FString Explain(const FHMInteractionPointRef& Target) const;
	/** Consultas ao mundo e tempo do último planejamento. */
	int32 GetLastPlanQueries() const { return LastPlanQueries; }
	float GetLastPlanCostMs() const { return LastPlanCostMs; }
	float GetLastTickCostMs() const { return LastTickCostMs; }

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMTargetSelectedSignature OnTargetSelected;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnInteractionStarted;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnApproachStarted;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnReachStarted;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnContact;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnContactLost;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnInteractionCancelled;

	/** Também para um pedido recusado: Outcome distingue os dois. */
	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnInteractionFailed;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMInteractionSignature OnInteractionCompleted;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	const UHMReachProfile& GetProfile() const;
	/** A entrada do jogador deste quadro só existe depois do Controller. */
	void SyncTickOrder();
	void UpdatePerception();

	void Begin(const FHMInteractionPointRef& Target, const FHMInteractionOptions& Options);
	/** Lê o ponto e confere se ainda serve. Preenche State. */
	EHMReachReason ReadTarget(FHMInteractionPointState& OutState) const;
	/** Condições que terminam qualquer etapa. Verdadeiro se terminou. */
	bool CheckInterruptions(const FHMInteractionPointState& Point);
	void Evaluate(const FHMInteractionPointState& Point, float DeltaTime);
	void Approach(const FHMInteractionPointState& Point, float DeltaTime);
	void Align(const FHMInteractionPointState& Point, float DeltaTime);
	void Reach(const FHMInteractionPointState& Seen, float DeltaTime);
	/**
	 * Um quadro conduzindo a peça. Ela anda aqui, antes de a mão ler o alvo: os dois são do mesmo quadro. Atualiza Point. Falso se a
	 * interação terminou.
	 */
	bool Manipulate(FHMInteractionPointState& Point, float DeltaTime);
	/** A mão larga a peça: bem, se já a levou longe o bastante; senão, pelo motivo dado. */
	void LetGo(EHMReachReason Reason);
	/** De Frame, a mão acompanha a peça até onde precisa, e o corpo fica fora do caminho dela? None = sim. */
	EHMReachReason CheckMechanismStance(const FTransform& Frame, const FHMInteractionPointState& Point, double Follow, bool bClear) const;
	bool IsFailedStance(const FVector& Location) const;
	void StepAside(const UHMMechanismComponent& Part);

	/** Algumas vezes por segundo, procura o que surgiu entre o corpo e o alvo. */
	void RecheckPath(float DeltaTime);

	/** Procura de onde alcançar e sai andando. Devolve o motivo se não há de onde. */
	void ResetPlan();
	EHMReachReason PlanApproach(const FHMInteractionPointState& Point, EHMReachReason InPlace = EHMReachReason::NoStance);
	/** Começa a mover o braço com a mão dada. None se começou. */
	EHMReachReason StartReach(const FHMInteractionPointState& Point, const FHMBodyReachSolution& Solution);
	/** Avaliação daqui, ou de onde o corpo vai parar, com os limites do ponto. */
	FHMBodyReachSolution Assess(const FHMInteractionPointState& Point, EHMHandRule Rule, FHMBodyReachSolution* OutOther = nullptr) const;
	/** Pés e frente do corpo quando ele parar. */
	FTransform GetRestingFrame() const;
	bool IsSettled() const;
	bool HasPlayerInput() const;
	float GetHoldTime(const FHMInteractionPointState& Point) const;
	void Accept();
	/** A interação Id ainda está em andamento? Depois de um evento, quem ouviu pode tê-la encerrado e começado outra. */
	bool IsCurrent(int32 Id) const { return IsInteracting() && Record.Id == Id; }
	/** Avisa do fim de um pedido que esperava a vez e não chegou a começar. */
	void ReportDropped(const TPair<FHMInteractionPointRef, FHMInteractionOptions>& Dropped, float Waited, EHMInteractionOutcome Outcome, EHMReachReason Reason);
	/** Desiste do pedido que espera a vez, avisando. */
	void DropPending(EHMReachReason Reason);
	void WarnIfExhausted(const FHMSpatialQueries& Queries) const;
	/** Com HumanMotion.Interaction.LogBlockers: os lugares tentados e por que cada um não serviu. */
	void LogRejections() const;
	void LogBlockers(const FHMInteractionPointState& Point, const FHMSpatialQueries& Queries) const;
	void EndContact();
	/** Único fim de uma interação. */
	void Finish(EHMInteractionOutcome Outcome, EHMReachReason Reason, bool bUrgent = false);
	/** Uma cópia: quem ouve pode mudar o registro. */
	void Broadcast(const FHMInteractionSignature& Event) const;

	UFUNCTION()
	void HandleSelectionChanged(const FHMInteractionPointRef& Previous, const FHMInteractionPointRef& Current);

	TWeakObjectPtr<ACharacter> Character;
	TWeakObjectPtr<UHMReachComponent> Body;
	TWeakObjectPtr<UHMSpatialAwarenessComponent> Awareness;
	TWeakObjectPtr<UHMLocomotionComponent> Locomotion;
	TWeakObjectPtr<AController> KnownController;
	/** O que o alvo move, se move alguma coisa. */
	TWeakObjectPtr<UHMMechanismComponent> Mechanism;

	FHMInteractionRecord Record;
	FHMInteractionOptions Options;
	EHMHandRule HandRule = EHMHandRule::Any;
	int32 LastId = 0;
	/** OnInteractionStarted já saiu: daqui em diante um fim é falha, e não recusa. */
	bool bAccepted = false;
	bool bInContact = false;
	/** Frente do corpo no quadro anterior, e há quanto tempo ela não gira. s. */
	FVector LastFacing = FVector::ZeroVector;
	float TurnlessTime = 0.0f;
	/** O jogador movia o personagem no último quadro. */
	bool bPlayerMoving = false;
	/** Na etapa atual. s. */
	float StateTime = 0.0f;
	float ContactTime = 0.0f;
	float LostTime = 0.0f;
	float UnreachableTime = 0.0f;
	/** Há quanto tempo o alvo está rápido demais para ser seguido. s. */
	float FleeingTime = 0.0f;
	float RecheckTime = 0.0f;
	int32 NumBlockedChecks = 0;
	/** A mão conduz a peça agora. */
	bool bDriving = false;
	/** A peça não quis andar: a mão só confere e volta. */
	bool bRefused = false;
	float ObstructedTime = 0.0f;
	float LargeErrorTime = 0.0f;
	double TrackingSum = 0.0;
	double TrackingAngleSum = 0.0;
	/** Alvo quando a mão partiu, no mundo. Acompanha o movimento que a própria mão causa: longe dele, quem mexeu no alvo foi outra coisa. */
	FVector ReachStart = FVector::ZeroVector;
	double ErrorSum = 0.0;
	double AngleSum = 0.0;
	int32 NumSamples = 0;

	/** Pedido que espera o braço anterior voltar. */
	TOptional<TPair<FHMInteractionPointRef, FHMInteractionOptions>> Pending;
	float PendingTime = 0.0f;
	/** Durante o aviso de um descarte. */
	bool bReportingDrop = false;
	/** O deslocamento em andamento foi pedido daqui. */
	bool bOwnsMove = false;

	TOptional<HumanMotion::Reach::FStance> Stance;
	TArray<HumanMotion::Reach::FStance> StanceCandidates;
	/** Onde o alvo estava ao planejar. */
	FHMReachGoal PlannedGoal;
	int32 NumReplans = 0;
	bool bRecordStances = false;
	int32 LastPlanQueries = 0;
	float LastPlanCostMs = 0.0f;
	/** Próxima maneira de ficar a tentar. Zero = nenhuma procura em andamento. */
	int32 PlanPass = 0;
	/** Por que a procura não achou para onde ir. None = ainda não terminou. */
	EHMReachReason PlanVerdict = EHMReachReason::None;
	/** A procura terminou dizendo que o melhor lugar é onde o corpo já está. */
	bool bStayIsBest = false;
	/** Lugares de onde o braço, na hora, não passou ou perdeu a peça. Valem até se escolher outro alvo. */
	TArray<FVector, TInlineAllocator<4>> FailedStances;
	/** A peça que a mão acabou de perder sem a mover. */
	FHMInteractionPointRef LostTarget;
	float LastTickCostMs = 0.0f;
};
