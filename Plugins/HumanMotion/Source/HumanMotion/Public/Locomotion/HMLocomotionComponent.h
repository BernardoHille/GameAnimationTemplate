// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "Components/ActorComponent.h"
#include "Locomotion/HMAnimPropertyOverrides.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"
#include "Locomotion/HMLocomotionMath.h"
#include "Locomotion/HMLocomotionTypes.h"
#include "Locomotion/HMPreciseMove.h"
#include "HMLocomotionComponent.generated.h"

class AController;
class ACharacter;
class FNumericProperty;
class FObjectProperty;
class FProperty;
class FStructProperty;
class UAnimInstance;
class UCharacterMovementComponent;
class UHMBodyControlComponent;
class UHMInputProfile;
struct FAnimNode_HMBodyMechanics;
struct FAnimNode_MotionMatching;
class UHMSkeletonProfile;
class USkeletalMesh;
class USkeletalMeshComponent;
struct FHitResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMProfileChangedSignature, UHMCharacterLocomotionProfile*, Profile);

/**
 * Conduz a locomoção de um ACharacter segundo um perfil. Não substitui o CharacterMovement nem o Animation Blueprint: escreve
 * os parâmetros deles depois do dono e antes de serem usados. Com um perfil passthrough não escreve nada e devolve tudo.
 *
 * Ordem no quadro: tudo de que o CharacterMovement depende -> este componente -> CharacterMovement -> malha.
 * O nó HM Body Mechanics, no pós-processo da malha, lê GetBodyMechanicsInput() e aplica a pose.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Locomotion"))
class HUMANMOTION_API UHMLocomotionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMLocomotionComponent();

	// --- Configuração ---

	/** Perfis disponíveis em jogo, na ordem em que CycleProfile os percorre. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	TArray<TObjectPtr<UHMCharacterLocomotionProfile>> Profiles;

	/** Perfil inicial. Vazio = o primeiro da lista. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	TObjectPtr<UHMCharacterLocomotionProfile> InitialProfile;

	/** Ação de movimento (para ler a deflexão da alavanca) e velocidades de referência do personagem original. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	TObjectPtr<UHMInputProfile> InputProfile;

	/** Ossos, curvas de contato e variável de marcha do personagem. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	TObjectPtr<UHMSkeletonProfile> SkeletonProfile;

	/** Animation Blueprint que aplica a pose (contém o nó HM Body Mechanics). Substitui o pós-processo da malha. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	TSubclassOf<UAnimInstance> PostProcessAnimClass;

	/** Variáveis do Animation Blueprint principal que recebem o conjunto de bancos, os tempos de mistura e o giro da trajetória. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName MotionSetVariable = TEXT("HM_MotionSet");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName TuningVariable = TEXT("HM_Tuning");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName TrajectoryTurnRateVariable = TEXT("HM_TrajectoryTurnRate");

	/** Parada planejada por MoveTo: o que falta andar, em cm, e em quanto tempo, em s. Tempo zero = nenhuma. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName TrajectoryStopDistanceVariable = TEXT("HM_TrajectoryStopDistance");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName TrajectoryStopTimeVariable = TEXT("HM_TrajectoryStopTime");

	/** Giro parado pedido por MoveTo: a booleana que o liga, quanto a cápsula ainda vai girar, em graus, e em quanto tempo, em s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName TurnInPlaceVariable = TEXT("HM_TurnInPlace");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName TrajectoryFacingVariable = TEXT("HM_TrajectoryFacing");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName TrajectoryFacingTimeVariable = TEXT("HM_TrajectoryFacingTime");

	/** Booleana. Fica verdadeira por alguns quadros quando o conjunto de bancos muda, para a busca recomeçar no estilo novo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	FName RestartSearchVariable = TEXT("HM_RestartSearch");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	TEnumAsByte<ECollisionChannel> GroundTraceChannel = ECC_Visibility;

	/** Intervalo entre as medições do piso à frente. Zero mede em todo quadro, que é o que o jogador precisa; para figurantes, 0,1 basta. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Locomotion", meta = (ClampMin = "0", ClampMax = "0.2", Units = "s"))
	float GroundQueryInterval = 0.0f;

	/** Semente das variações de repouso, para execuções repetíveis. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Locomotion")
	int32 VariationSeed = 7;

	// --- Controle ---

	/** Troca o perfil sem reiniciar movimento nem animação. nullptr = nenhum, equivalente a passthrough. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	void SetProfile(UHMCharacterLocomotionProfile* NewProfile);

	/** Procura em Profiles pelo ProfileName. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	bool SetProfileByName(FName Name);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	void CycleProfile();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	UHMCharacterLocomotionProfile* GetProfile() const { return Profile; }

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	void SetFeatureEnabled(EHMLocomotionFeature Feature, bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	bool IsFeatureEnabled(EHMLocomotionFeature Feature) const;

	/** Uma linha por funcionalidade. Bit = valor de EHMLocomotionFeature. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	void SetFeatureMask(int32 Mask);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	int32 GetFeatureMask() const { return FeatureMask; }

	/** Reaplica o perfil atual depois de uma edição do asset. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	void RefreshProfile();

	/** Zera cansaço, molas e relógios. Chamado nos teleportes e no início dos testes. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	void ResetDynamics();

	/** Impõe o cansaço, para testar a respiração sem correr. 0..1. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	void SetEffort(float NewEffort);

	// --- Deslocamento curto e preciso ---

	/**
	 * Leva o personagem a um ponto próximo, com a entrada de movimento e um giro limitado. Quem move a cápsula continua sendo o
	 * CharacterMovement. Funciona em qualquer perfil, também no original. CancelInput é a deflexão do jogador que retoma o controle
	 * no mesmo quadro. Falso se o pedido não serve ou se o personagem não está em pé no chão.
	 */
	bool MoveTo(const FHMPreciseMoveRequest& Request, float CancelInput = 0.3f);
	/** Devolve o controle. bImmediate = já neste quadro, para quem vai mover o personagem de outra forma. */
	void CancelMoveTo(bool bImmediate = false);

	/**
	 * MoveTo com os limites padrão, para Blueprint e scripts. Yaw é a frente do corpo ao chegar, no mundo; sem bFaceYaw, fica a do caminho.
	 * Location em qualquer altura: só a posição no plano conta.
	 */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Locomotion")
	bool MoveToPoint(const FVector& Location, float Yaw, bool bFaceYaw = true);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	bool IsMovingTo() const { return MoveOrder.bActive; }

	/** Deflexão que o jogador pede neste quadro, 0..1. Só vale entre o tick do Controller e o deste componente. */
	float GetPlayerInput() const;

	/** Do deslocamento em andamento ou do último. */
	const FHMPreciseMoveResult& GetMoveToResult() const { return MoveOrder.Move.GetResult(); }
	const FHMPreciseMoveOutput& GetMoveToOutput() const { return MoveOrder.Move.GetOutput(); }

	// --- Leitura ---

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	const FHMLocomotionState& GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	const FHMBodyMechanicsOutput& GetBodyOutput() const { return BodyOutput; }

	/** Liga a cópia das articulações. Chega em GetBodyPose um quadro depois. */
	void SetPoseSampling(bool bEnabled) { BodyInput.bSamplePose = bEnabled; }
	/** Pose do último quadro avaliado, sem os controles de região. bValid falso se a cópia está desligada ou o nó não rodou. */
	const FHMBodyPoseSample& GetBodyPose() const { return BodyPose; }
	/** Frente do corpo no mundo: a da raiz animada, que numa virada chega depois da cápsula. */
	const FVector& GetBodyForward() const { return BodyForward; }

	/** O corpo, parado, está dando passos para ficar de frente para onde MoveTo pediu. Pode durar mais que o próprio MoveTo. */
	bool IsTurningInPlace() const { return BodyTurn.bActive; }

	/** Quem usa o corpo parado não quer uma variação de repouso no meio. Interrompe a que estiver tocando. */
	void SetIdleBreaksHeld(bool bHeld) { bIdleBreaksHeld = bHeld; }
	/** Ignora a entrada de movimento do jogador. MoveTo continua a valer. */
	void SetPlayerInputHeld(bool bHeld) { bPlayerInputHeld = bHeld; }

	/** Velocidade para a frente que o perfil atual declara para a marcha. Zero se passthrough: vale a do InputProfile. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	float GetDeclaredSpeed(EHMGait Gait) const;

	/** Custo do último tick na game thread. ms. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	float GetLastTickCostMs() const { return LastTickCostMs; }

	/** Verdadeiro se o pós-processo com o nó de pose está instalado na malha. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Locomotion")
	bool IsPoseLayerInstalled() const;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Locomotion")
	FHMProfileChangedSignature OnProfileChanged;

	// --- Nó de pose (game thread, em PreUpdate) ---

	const FHMBodyMechanicsInput& GetBodyMechanicsInput() const { return BodyInput; }
	/** O nó se apresenta: enquanto Instance existir, o resultado da última avaliação é lido direto dele. */
	void AttachBodyMechanicsNode(const UAnimInstance* Instance, const FAnimNode_HMBodyMechanics* Node)
	{
		BodyNodeInstance = Instance;
		BodyNode = Node;
	}

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/**
	 * Valor do CharacterMovement que o dono também escreve, em todo quadro ou uma vez só. Distingue o que é dele do que é nosso:
	 * sem isso, um fator aplicado sobre o próprio resultado se acumularia, e não haveria o que devolver.
	 */
	struct FOwnedValue
	{
		/** Último valor escrito pelo dono. */
		float Read(float Current);
		void Override(float& Field, float Value);
		void Release(float& Field);
		bool IsOverridden() const { return bWritten; }

	private:
		float Owner = 0.0f;
		float Written = 0.0f;
		bool bWritten = false;
	};

	struct FOwnedMovement
	{
		FOwnedValue MaxWalkSpeed;
		FOwnedValue MinAnalogWalkSpeed;
		FOwnedValue MaxAcceleration;
		FOwnedValue BrakingDeceleration;
		FOwnedValue BrakingFrictionFactor;
		FOwnedValue GroundFriction;
	};

	/** Frenagem em andamento, da soltura da entrada até parar. */
	struct FStopTracker
	{
		bool bActive = false;
		bool bMatched = false;
		/** O pé ainda está pousando: nem a parada nem a frenagem começaram. */
		bool bWaiting = false;
		/** Fixada na soltura. Zero = ainda não fixada. */
		float BaseDeceleration = 0.0f;
		/** Em vigor: a da soltura ou a casada com a animação. */
		float Deceleration = 0.0f;
		double StartTime = 0.0;
		/** Caminho andado sobre a base desde a soltura. cm. */
		float Traveled = 0.0f;
		/** Fração da passada já dada na soltura. 0..1. */
		float Commitment = 0.0f;
		TWeakObjectPtr<const UObject> MatchedAnimation;
		HumanMotion::Locomotion::FStopFollower Follower;
		bool bFollowing = false;
		/** Traveled ao começar a seguir a animação. */
		float FollowStart = 0.0f;
		/** Velocidade que a cápsula deve ter no fim deste quadro. Só vale seguindo a animação. */
		float FollowSpeed = 0.0f;
	};

	/** Virada em ângulo fechado em andamento. O CharacterMovement só executa a velocidade calculada aqui. */
	struct FPivot
	{
		bool bActive = false;
		/** Quanto falta do caminho até TurnPoint. Sempre zero quando o perfil não aprofunda a virada. s. */
		float SlowingTime = 0.0f;
		/** A velocidade mais lenta da virada e a pedida quando ela foi calculada. */
		FVector2D TurnPoint = FVector2D::ZeroVector;
		FVector2D Target = FVector2D::ZeroVector;
		/** Frenagem decidida ao entrar na virada: reduzir a marcha no meio dela não a enfraquece. cm/s². */
		float Deceleration = 0.0f;
		/** Quanto falta para a cápsula terminar a virada. s. */
		float Remaining = 0.0f;
		/** O que a previsão de trajetória deve ler depois do movimento. */
		float PredictedFriction = 0.0f;
		float PredictedBraking = 0.0f;
	};

	/**
	 * Virada em andamento. A busca a cada quadro trocaria de animação no meio dela, com o pé no chão, porque o fim da virada nunca
	 * se parece por completo com a trajetória prevista. Enquanto o pedido é o mesmo, vale a primeira escolha.
	 *
	 * A partida fica de fora: a aceleração da cápsula varia com o perfil, e sem busca a taxa de reprodução não a acompanha.
	 */
	struct FSearchHold
	{
		TWeakObjectPtr<const UObject> Animation;
		FVector Direction = FVector::ZeroVector;
		EHMGait Gait = EHMGait::Walk;
		float Time = 0.0f;
		/** Instante da animação em que ela retoma a velocidade de cruzeiro. s. */
		float ClipEnd = 0.0f;
		/** Taxa em que a animação termina a virada junto com a cápsula. */
		float Rate = 1.0f;
		/** Quadros em que a busca ainda fica livre depois de um pedido novo. */
		int32 OpenFrames = 0;
		bool bDone = false;
	};

	/** Troca de marcha à espera de um pé. */
	struct FGaitWait
	{
		EHMGait Gait = EHMGait::Walk;
		bool bActive = false;
		double StartTime = 0.0;
		/** Velocidade na troca: a passada que continua acompanha a da cápsula. */
		float Speed = 0.0f;
	};

	/** Deslocamento curto pedido por MoveTo. Enquanto dura, velocidade, aceleração, frenagem e giro são dele. */
	struct FMoveOrder
	{
		FHMPreciseMove Move;
		bool bActive = false;
		float CancelInput = 0.3f;
		/** Os mesmos números informados à conta e escritos no CharacterMovement. */
		float MaxSpeed = 0.0f;
		float Acceleration = 0.0f;
		float Braking = 0.0f;
		/** Giros automáticos que o dono tinha ligados. */
		bool bOrientToMovement = false;
		bool bFollowController = false;
		bool bUseControllerYaw = false;
	};

	/** O que a animação de parada em reprodução ainda anda, em cm. */
	struct FStopClip
	{
		const UObject* Animation = nullptr;
		float Remaining = 0.0f;
		/** No próximo quadro. */
		float Step = 0.0f;
	};

	/** Pontos da sola, medidos na pose de referência. */
	struct FFootRig
	{
		int32 FootBone = INDEX_NONE;
		int32 BallBone = INDEX_NONE;
		FVector HeelInFoot = FVector::ZeroVector;
		FVector BallInBall = FVector::ZeroVector;
		FVector ToeInBall = FVector::ZeroVector;

		bool IsValid() const { return FootBone != INDEX_NONE && BallBone != INDEX_NONE; }
	};

	/** Posição do pé no quadro anterior, para medir a velocidade dele. */
	struct FFootTrack
	{
		bool bValid = false;
		FVector Location = FVector::ZeroVector;
	};

	/** Variáveis do Animation Blueprint principal que o perfil preenche, e o que havia nelas. */
	struct FPublishedVariables
	{
		const FObjectProperty* MotionSet = nullptr;
		const FStructProperty* Tuning = nullptr;
		const FNumericProperty* TurnRate = nullptr;
		const FNumericProperty* StopDistance = nullptr;
		const FNumericProperty* StopTime = nullptr;
		const FBoolProperty* RestartSearch = nullptr;
		const FBoolProperty* TurnInPlace = nullptr;
		const FNumericProperty* Facing = nullptr;
		const FNumericProperty* FacingTime = nullptr;
		TWeakObjectPtr<UObject> OriginalMotionSet;
		FHMMotionMatchingTuning OriginalTuning;
		double OriginalTurnRate = 0.0;
		/** Quadros que faltam com a busca reiniciada. */
		int32 RestartFrames = 0;
		bool bWritten = false;
	};

	/** Giro do corpo parado até a orientação pedida por MoveTo. */
	struct FBodyTurn
	{
		bool bWanted = false;
		bool bActive = false;
		/** Yaw no mundo. */
		double Goal = 0.0;
		float Time = 0.0f;
	};

	/** Garante que o CharacterMovement espere este componente, e que ele espere tudo de que o CharacterMovement depende. */
	void SyncTickOrder();
	void ReleaseTickOrder();
	void InstallPoseLayer();
	/** Troca o conjunto de bancos da instância e, se ele mudou mesmo, pede uma busca nova. */
	void WriteMotionSet(UObject* MotionSet);
	void BuildRig();
	/** Espera a avaliação paralela da malha: até ela terminar, a memória dos nós e das variáveis é da thread de animação. */
	void FinishAnimationWork() const;
	void ApplyAnimationSettings();
	void BindVariables(UAnimInstance* Instance);
	void RestoreVariables();
	void RestoreMovement();
	/** Zera o que depende do quadro anterior. */
	void ResetFilters();
	bool IsActiveProfile() const { return Profile && !Profile->bPassthrough; }

	/** Liga e desliga o giro parado que leva o corpo até a cápsula. */
	void UpdateTurnInPlace(float DeltaTime);
	/** Um passo de MoveTo, antes de a entrada deste quadro ser lida. */
	void UpdateMoveTo(float DeltaTime);
	/** Desliga os giros automáticos do dono, guardando o que ele tinha. */
	void HoldRotation();
	void EndMoveTo();
	void UpdateInput(float DeltaTime);
	void UpdateKinematics();
	void UpdateGround(float DeltaTime);
	void ForgetPath();
	void UpdateMovement(float DeltaTime);
	void UpdateStop(float DeltaTime);
	void UpdateEffort(float DeltaTime);
	void UpdateIdle(float DeltaTime);
	void UpdateFeet(float DeltaTime);
	/** Slide é o quanto o nó já moveu o pé: a pose lida o inclui, e medir sobre ela desfaria o ajuste a cada quadro. */
	void TraceFoot(const FFootRig& Rig, FFootTrack& Track, FHMFootGround& Ground, float Slide, float Tilt, bool bFloor, float DeltaTime) const;
	/** Quanto a ponta do pé passa da primeira parede entre o corpo e ela. cm; zero sem parede. */
	double GetWallOverlap(const FVector& Toe, const FVector& FootForward) const;
	void PublishAnimationVariables();
	void BuildBodyInput(float DeltaTime);
	/** Partes do retrato que dependem de onde a malha está. */
	void UpdateComponentSpaceInput();

	/**
	 * O CharacterMovement acabou de mover a malha: leva o retrato para o lugar novo, antes de ela animar. Numa montagem com movimento de
	 * raiz a ordem é a inversa, e a pose já saiu com o retrato anterior.
	 */
	UFUNCTION()
	void HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	/** Deflexão da ação de movimento, 0..1. Falso se não houver como ler ou se a entrada vier de outro lugar. */
	bool ReadMoveAction(float& OutMagnitude) const;
	/** Atualiza OwnerGait e devolve o valor que está na variável. Falso se ela não existir. */
	bool UpdateOwnerGait(EHMGait& OutStored);
	/** Velocidade que o personagem original declara para a marcha. Zero = desconhecida. */
	float GetReferenceSpeed(EHMGait Gait) const;
	/** Superfície na vertical de Point, entre Above e Below. Falso sem superfície ou dentro de um obstáculo. */
	bool TraceFloor(const FVector& Point, double Above, double Below, FHitResult& OutHit) const;
	/** Se a superfície em Top é uma tábua com vão embaixo, e não um degrau. */
	bool IsOverhang(const FVector& Top) const;

	/** Marcha declarada pelo personagem. Falso se a variável não existir. */
	bool ReadGait(EHMGait& OutGait) const;
	void WriteGait(EHMGait Gait) const;
	/** Distância no plano que falta à raiz da animação de parada em execução. Negativo = não há parada tocando. cm. */
	FStopClip ReadStopClip(float DeltaTime) const;
	/** Nó de Motion Matching que mais pesa na pose e já está tocando algo. */
	FAnimNode_MotionMatching* FindMotionMatchingNode() const;
	void UpdateSearchHold(float DeltaTime);
	/** Suspende a busca enquanto a passada interrompida pousa o pé. Devolve se está esperando. */
	bool WaitForStep();
	/** O mesmo na troca entre caminhada e corrida. Ver FHMBrakingSettings::GaitStepSettle. */
	bool WaitForGaitStep(FAnimNode_MotionMatching* Node);
	void HoldSearch(FAnimNode_MotionMatching* Node, float Rate = 1.0f);
	void StopIdleBreak(float BlendTime);

	UPROPERTY(Transient)
	TObjectPtr<UHMCharacterLocomotionProfile> Profile;

	/** Pós-processo que a malha usava antes do nosso, para devolver. */
	UPROPERTY(Transient)
	TSubclassOf<UAnimInstance> PreviousPostProcessClass;

	TWeakObjectPtr<ACharacter> Character;
	TWeakObjectPtr<UCharacterMovementComponent> Movement;
	TWeakObjectPtr<USkeletalMeshComponent> Mesh;
	TWeakObjectPtr<UHMBodyControlComponent> BodyControl;
	TWeakObjectPtr<UAnimInstance> ConfiguredInstance;

	int32 FeatureMask = MAX_int32;
	FHMLocomotionState State;
	FHMBodyMechanicsInput BodyInput;
	FHMBodyMechanicsOutput BodyOutput;
	FHMBodyPoseSample BodyPose;
	TWeakObjectPtr<const UAnimInstance> BodyNodeInstance;
	/** Só vale enquanto BodyNodeInstance existir. */
	const FAnimNode_HMBodyMechanics* BodyNode = nullptr;
	FHMAnimPropertyOverrides AnimOverrides;
	FPublishedVariables Published;
	FOwnedMovement Owned;
	FStopTracker Stop;
	FMoveOrder MoveOrder;
	FBodyTurn BodyTurn;
	/** Caminho andado desde o último repouso, com ou sem entrada. cm. */
	float StrideTraveled = 0.0f;
	FPivot Pivot;
	FSearchHold SearchHold;
	FGaitWait GaitWait;
	/** Nó com a busca suspensa por nós. Só vale enquanto ConfiguredInstance for a mesma. */
	FAnimNode_MotionMatching* HeldNode = nullptr;
	/** Multiplicador de taxa que o nó tinha antes da suspensão. */
	float HeldRateMultiplier = 1.0f;
	HumanMotion::Locomotion::FGaitSelector GaitSelector;

	/** Lista do CharacterMovement já copiada, para só refazer a ordem quando ela mudar, e o que foi acrescentado à nossa. */
	TArray<FTickPrerequisite> KnownPrerequisites;
	TArray<FTickPrerequisite> AddedPrerequisites;
	TWeakObjectPtr<AController> KnownController;

	/** Marcha escolhida pelo personagem antes da nossa correção. */
	EHMGait OwnerGait = EHMGait::Run;
	EHMGait WrittenGait = EHMGait::Run;
	bool bGaitWritten = false;
	/** Quadros seguidos em que o dono desfez a nossa escrita: prova de que ele reescreve a marcha sempre. */
	int32 NumGaitRewrites = 0;
	const FProperty* GaitProperty = nullptr;
	TWeakObjectPtr<const UClass> GaitClass;

	/** Direção pedida, no plano, e quanto do vetor de entrada o CharacterMovement vai receber. */
	FVector RequestedDirection = FVector::ZeroVector;
	float MovementInputScale = 1.0f;
	float InputResponse = 0.0f;
	/** Frenagem que o dono usa sem entrada, para prever a parada quando a frenagem não é nossa. */
	float OwnerReleaseDeceleration = 0.0f;
	/** Pesos suavizados das funcionalidades, para nada saltar ao ligar e desligar. */
	float FeatureWeights[static_cast<int32>(EHMLocomotionFeature::Count)] = {};
	float ProfileWeight = 0.0f;
	float GroundWeight = 0.0f;
	float UprightWeight = 0.0f;
	float StillWeight = 0.0f;
	/** Relógio do repouso para a pose: só zera depois que o peso some, senão o balanço saltaria na partida. */
	float StillClock = 0.0f;

	TWeakObjectPtr<const USkeletalMesh> RigAsset;
	FFootRig FootRigs[2];
	FFootTrack FootTracks[2];
	int32 RootBoneIndex = 0;
	FQuat RootToFacing = FQuat::Identity;
	/** Frente do corpo no mundo, no plano. */
	FVector BodyForward = FVector::ForwardVector;

	FCollisionQueryParams GroundQuery;
	double NextGroundQueryRefresh = 0.0;
	double NextPathQuery = 0.0;
	/** O que os traços mediram por último. Parado não há traço novo, e a medida continua valendo até o salto ou o teleporte. */
	bool bPathKnown = false;
	bool bPathUneven = false;
	/** Há algo que o pé pode atravessar perto do corpo, em qualquer direção. */
	bool bWallNear = false;
	float PathStairs = 0.0f;
	double PathIncline = 0.0;
	/** Altura da malha em que as alturas dos pés foram convertidas. */
	double FootReferenceHeight = 0.0;

	/** Tempo do componente: acompanha a dilatação de tempo do ator, ao contrário do relógio do mundo. */
	double Clock = 0.0;
	/** Duração do quadro que produziu a velocidade e a pose lidas neste. */
	float LastDeltaTime = 0.0f;
	bool bHasLastState = false;
	bool bResetPending = false;

	FVector LastVelocity = FVector::ZeroVector;
	FVector LastLocation = FVector::ZeroVector;
	FVector SmoothedAcceleration = FVector::ZeroVector;
	double SmoothedTurnRate = 0.0;
	double BreathPhase = 0.0;
	/** IdleTime em que a próxima quebra toca. Negativo = a sortear. */
	double NextIdleBreak = -1.0;
	int32 LastIdleBreak = INDEX_NONE;
	TWeakObjectPtr<const UObject> ActiveIdleBreak;
	float IdleBreakInterruptTime = 0.0f;
	bool bIdleBreaksHeld = false;
	bool bPlayerInputHeld = false;
	FRandomStream Random;
	bool bTeleported = false;
	bool bPoseLayerInstalled = false;
	bool bWarnedVariables = false;
	bool bWarnedIdleBreak = false;
	float LastTickCostMs = 0.0f;
};
