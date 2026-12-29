// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "BodyControl/HMBodyControlTypes.h"
#include "Components/ActorComponent.h"
#include "Interaction/HMReachMotion.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMReachSolver.h"
#include "Interaction/HMReachTypes.h"
#include "Locomotion/HMLocomotionMath.h"
#include "HMReachComponent.generated.h"

class FHMSpatialQueries;
class UHMBodyControlComponent;
class UHMLocomotionComponent;
class USkeletalMeshComponent;

/** Onde fica o contato numa mão. Os eixos do osso saem dos próprios ossos dos dedos, então servem a qualquer esqueleto com esses nomes. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMHandContactSetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand")
	FName HandBone;

	/** Da mão a este osso é para onde os dedos apontam. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand")
	FName MiddleFingerBone;

	/** Deste ao do mínimo é a largura da palma: com a direção dos dedos, dá o lado para onde ela olha. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand")
	FName IndexFingerBone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand")
	FName LittleFingerBone;

	/** Do osso da mão à pele, no referencial de contato: X = dedos, Y = para o lado, Z = para fora da palma. cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand")
	FVector PalmOffset = FVector(7.5, 0.0, 2.3);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand")
	FVector FingertipOffset = FVector(17.0, 0.0, 0.8);
};

/** Um alcance pedido. O alvo está no mundo. */
struct HUMANMOTION_API FHMReachRequest
{
	FHMReachGoal Goal;
	FHMBodyReachSolution Solution;
	/** Desvio do caminho, no referencial do corpo. */
	HumanMotion::Reach::FHandPath Path;
	/** cm. Zero = a do perfil. */
	double Tolerance = 0.0;
};

/** O que a mão está fazendo, medido na pose final do quadro anterior. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMReachStatus
{
	GENERATED_BODY()

	/** Idle, ou de Preparing a Recovering. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	EHMInteractionState Phase = EHMInteractionState::Idle;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	EHMHand Hand = EHMHand::None;

	/** 0 = mão onde a animação a põe, 1 = no alvo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float Progress = 0.0f;

	/** Ponto de contato da mão, no mundo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	FVector ContactPoint = FVector::ZeroVector;

	/** Do ponto de contato ao alvo. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float LocationError = 0.0f;

	/** Entre o lado para onde a palma olha e a superfície. graus. Zero sem normal. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	float AngleError = 0.0f;

	/** A mão está no alvo, dentro da tolerância. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	bool bTouching = false;

	/** O alvo já não pode ser alcançado do lugar. None enquanto pode. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Reach")
	EHMReachReason Lost = EHMReachReason::None;
};

/**
 * O corpo que alcança: mede as proporções no esqueleto, avalia pontos e conduz mão, tronco, pelve e olhar até um deles e de volta. Não
 * sabe o que é um objeto nem por que tocá-lo; isso é do UHMInteractionComponent.
 *
 * A pose passa toda pelo UHMBodyControlComponent, com a prioridade do perfil: braço como substituição, tronco e pelve somados, cabeça como
 * substituição do olhar. Nada aqui move a cápsula.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Reach"))
class HUMANMOTION_API UHMReachComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMReachComponent();

	/** Estilo em vigor. Sem ele, os padrões de UHMReachProfile. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Reach")
	TObjectPtr<UHMReachProfile> Profile;

	/** Estilos oferecidos ao jogador e aos testes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Reach")
	TArray<TObjectPtr<UHMReachProfile>> Profiles;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Reach")
	FHMHandContactSetup LeftHand;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Reach")
	FHMHandContactSetup RightHand;

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Reach")
	void SetProfile(UHMReachProfile* NewProfile);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Reach")
	bool SetProfileByName(FName Name);

	const UHMReachProfile& GetProfile() const { return Profile ? *Profile : *GetDefault<UHMReachProfile>(); }

	// --- Corpo e avaliação ---

	/** Falso até o nó de pose entregar a primeira medida. */
	bool HasBody() const { return Body.bValid; }
	/** Os dois pés pararam. A cápsula para antes deles: quem deu meia passada ainda junta os pés, e alcançar nesse meio-tempo os arrastaria. */
	bool AreFeetStill() const { return FeetStillTime > 0.08f; }
	/** Corpo em pé, no referencial dele. Parado, é o deste instante; andando, o da última vez em que esteve parado. */
	const FHMBodyGeometry& GetBody() const { return Body; }
	/** Referencial do corpo: origem no piso, entre os pés; X = frente. Escala 1. */
	FTransform GetBodyToWorld() const;

	/** Avalia um alvo no mundo a partir do lugar atual. */
	FHMBodyReachSolution Evaluate(const FHMReachGoal& WorldGoal, EHMHandRule Rule, FHMBodyReachSolution* OutOther = nullptr) const;
	/** O mesmo, com o corpo em outro lugar. */
	FHMBodyReachSolution EvaluateFrom(const FTransform& BodyToWorld, const FHMReachGoal& WorldGoal, EHMHandRule Rule, FHMBodyReachSolution* OutOther = nullptr) const;
	HumanMotion::Reach::FHandChoice MakeHandChoice(EHMHandRule Rule) const;
	/** Os do perfil, sem o tronco ou a pelve enquanto outro sistema os tem com exclusividade: contar com eles deixaria a mão no meio do caminho. */
	FHMReachLimits GetLimits() const;

	/** Escolhe um caminho livre para a mão: o natural ou um dos desvios. Devolve o motivo se todos estão obstruídos. */
	EHMReachReason PlanPath(const FHMReachGoal& WorldGoal, const FHMBodyReachSolution& Solution, FHMSpatialQueries& Queries, const AActor* TargetActor,
		HumanMotion::Reach::FHandPath& OutPath) const;
	/** De outro lugar, com o corpo em pé e parado lá. bFingers também procura um caminho em que os dedos não raspem em nada. */
	EHMReachReason PlanPathFrom(const FTransform& BodyToWorld, const FHMReachGoal& WorldGoal, const FHMBodyReachSolution& Solution, FHMSpatialQueries& Queries,
		const AActor* TargetActor, int32 MaxDetours, HumanMotion::Reach::FHandPath& OutPath, bool bFingers = false) const;
	/** A cabeça vai da postura de pé à da solução sem bater em nada? */
	bool IsHeadClear(const FTransform& BodyToWorld, const FHMBodyReachSolution& Solution, FHMSpatialQueries& Queries) const;
	/** Confere o que falta do alcance em andamento. */
	EHMReachReason CheckPath(FHMSpatialQueries& Queries, const AActor* TargetActor) const;

	// --- Ação ---

	/** Falso se o braço ainda está em uso, mesmo voltando, ou se o controle corporal o recusou. */
	bool BeginReach(const FHMReachRequest& Request);
	/** Alvo atualizado, uma vez por quadro. Velocity evita o atraso ao acompanhar quem se move. */
	void SetGoal(const FHMReachGoal& WorldGoal, const FVector& Velocity);
	/** Em vez de SetGoal, quando o alvo foge: a mão perde velocidade e para onde está, sem contato, até o próximo SetGoal ou a volta. */
	void StopFollowing(float DeltaTime);
	/**
	 * Começa a volta, de onde a mão estiver. Urgente = o tempo curto do perfil. Com Queries, uma volta que passaria por dentro de alguma
	 * coisa dá lugar ao caminho da ida.
	 */
	void Retract(bool bUrgent = false, bool bCancelled = false, FHMSpatialQueries* Queries = nullptr, const AActor* TargetActor = nullptr);
	/** Solta tudo já, com a transição mínima do controle corporal. */
	void Abort();
	/** Outro sistema tomou o braço. */
	bool IsInterrupted() const;

	bool IsActive() const { return Status.Phase != EHMInteractionState::Idle; }
	const FHMReachStatus& GetStatus() const { return Status; }
	const FHMBodyReachSolution& GetSolution() const { return Solution; }
	double GetReachDuration() const { return Duration; }

	/** Volta o rosto para um ponto, antes e durante a ação. Chamar a cada quadro acompanha um ponto que se move. */
	void LookAt(const FVector& WorldLocation);
	/** BlendTime negativo = o tempo de recuperação do perfil. */
	void StopLooking(double BlendTime = -1.0);

	// --- Leitura para o debug, a telemetria e os testes ---

	/** Transform de contato de uma mão na pose final: X = dedos, Z = para fora da palma. */
	bool GetContactTransform(EHMHand Hand, EHMHandContact Contact, FTransform& OutTransform) const;
	/**
	 * Preenche em Out o pedido que põe a mão com o contato em World (X = dedos, Z = para fora da palma), para quem conduz os braços por conta
	 * própria. Falso se o esqueleto não tem essa mão.
	 */
	bool MakeHandTarget(EHMHand Hand, EHMHandContact Contact, const FTransform& World, FHMBodyControlTarget& Out) const;
	/** Onde a mão deveria estar agora, e o caminho até o alvo em amostras. No mundo. */
	void GetPlannedPath(TArray<FVector>& OutPoints, int32 NumSamples = 16) const;
	/** Por onde o ponto de contato passou desde o começo, no mundo. */
	const TArray<FVector>& GetTrace() const { return Trace; }
	float GetLastTickCostMs() const { return LastTickCostMs; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Uma mão no esqueleto atual: o referencial de contato visto do osso. */
	struct FHandFrame
	{
		int32 BoneIndex = INDEX_NONE;
		FQuat ContactInBone = FQuat::Identity;
	};

	/** Um vetor que acompanha um alvo com mola, para a solução nunca saltar na pose. */
	struct FSpringVector
	{
		HumanMotion::Locomotion::FCriticalSpring Axes[3];

		void Reset(const FVector& Value);
		void Update(const FVector& Target, double Frequency, double DeltaTime);
		FVector Get() const { return FVector(Axes[0].Value, Axes[1].Value, Axes[2].Value); }
	};

	void MeasureHands();
	void UpdateFeet(float DeltaTime);
	void UpdateBody();
	void UpdateGaze(double DeltaTime);
	void AdvanceReach(double DeltaTime);
	/** Leva o alvo suavizado para junto do real sem atrasar quem se move em velocidade constante. */
	void FollowGoal(double DeltaTime);
	void ApplyReach();
	/** Os pés podem ficar presos: o corpo está parado, sobre um piso parado, e ninguém mandou andar. */
	bool CanPlantFeet() const;
	/** Somados: não tiram a coluna de quem já a controla, e o braço livre continua com a locomoção. Só pede o que ainda não tem. */
	void RequestTrunk();
	void ReleaseBody(double BlendTime);
	/** Verdadeiro se outro sistema ocupa o braço com precedência sobre o nosso pedido. */
	bool IsArmTaken(EHMHand Hand) const;
	EHMInteractionState FindPhase() const;
	const FHMHandContactSetup& GetSetup(EHMHand Hand) const { return Hand == EHMHand::Left ? LeftHand : RightHand; }
	const FHandFrame& GetFrame(EHMHand Hand) const { return Hands[Hand == EHMHand::Left ? 0 : 1]; }
	FHMReachGoal ToBody(const FHMReachGoal& WorldGoal) const;
	/** Punho para o contato ficar no alvo com esta orientação, com a folga da pele. */
	FVector GetWrist(const FVector& ContactPoint, const FVector& Normal, const FQuat& ContactRotation) const;
	FVector GetPathOffset(double S) const;
	/** Caminho da volta, visto do corpo, de onde a mão e o ombro estão. */
	HumanMotion::Reach::FHandPath PlanReturn(const FVector& ShoulderNow, const FVector& HandNow, FHMSpatialQueries* Queries, const AActor* TargetActor) const;
	/** Troca o caminho com a mão em movimento, sem salto de posição nem de velocidade. */
	void SwapPath(const HumanMotion::Reach::FHandPath& NewPath, double BlendTime);
	/** Compara a mão que a pose final deixou com o alvo. */
	void HandlePoseFinalized();

	TWeakObjectPtr<USkeletalMeshComponent> Mesh;
	TWeakObjectPtr<UHMLocomotionComponent> Locomotion;
	TWeakObjectPtr<UHMBodyControlComponent> BodyControl;
	TWeakObjectPtr<const UObject> MeasuredMesh;
	FDelegateHandle PoseHandle;
	FHandFrame Hands[2];
	FHMBodyGeometry Body;
	/** Body na última vez em que o personagem esteve em pé e parado. */
	FHMBodyGeometry StandingBody;
	/** Rosto e cabeça na última pose, no referencial do corpo. Ao contrário de Body, também andando. */
	FVector Facing = FVector::ForwardVector;
	FVector FaceLocation = FVector::ZeroVector;
	bool bBodyStill = false;
	/** Tornozelos na última pose, no referencial do corpo e na escala da malha. cm. */
	FVector LastAnkles[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float FeetStillTime = 0.0f;

	FHMReachStatus Status;
	FHMBodyReachSolution Solution;
	EHMHandContact Contact = EHMHandContact::Palm;
	/** Orientação da mão no mundo quando o alcance começou. */
	FQuat HandAtStart = FQuat::Identity;
	/** O alvo de verdade já não é Goal. */
	bool bGoalLeft = false;
	double Tolerance = 0.0;
	double Duration = 0.0;
	double Elapsed = 0.0;
	double HandDelay = 0.0;
	double TrunkDelay = 0.0;
	/** Desde que a mão chegou ao fim do caminho. */
	double ArrivedTime = 0.0;
	bool bHandStarted = false;
	bool bTrunkStarted = false;
	bool bRetracting = false;

	/** Alvo e corpo da última avaliação, para não refazê-la quando nada mudou. */
	FHMReachGoal SolvedGoal;
	FVector SolvedShoulder = FVector::ZeroVector;
	float SolvedTwist = 0.0f;
	float SolvedShift = 0.0f;

	/** Alvo como foi dado, o do quadro anterior e o quanto a mão ainda está longe dele por causa de um salto. */
	FHMReachGoal Goal;
	FVector PreviousGoal = FVector::ZeroVector;
	FVector GoalVelocity = FVector::ZeroVector;
	FSpringVector GoalLag;

	HumanMotion::Reach::FTransition HandMove;
	HumanMotion::Reach::FTransition TrunkMove;
	FSpringVector TrunkTurn;
	FSpringVector PelvisOffset;
	FSpringVector ShoulderOffset;
	FSpringVector ElbowDirection;
	/** Referencial de contato e alvo do punho: no mundo durante a ida, no corpo durante a volta. */
	FQuat HandRotation = FQuat::Identity;
	FVector WristGoal = FVector::ZeroVector;
	/** Ombro da animação na última vez em que WristGoal, já solto do alvo, o acompanhou. */
	FVector RetractShoulder = FVector::ZeroVector;

	HumanMotion::Reach::FHandPath Path;
	/** O que a mão ainda faz do caminho que seguia quando ele foi trocado. No corpo, cm. */
	FSpringVector PathCarry;
	double PathCarryFrequency = 0.0;

	bool bGazing = false;
	/** Tempo do mundo antes do qual não vale pedir a cabeça de novo. */
	double NextGazeTry = 0.0;
	FVector GazeLocation = FVector::ZeroVector;
	HumanMotion::Locomotion::FCriticalSpring GazeYaw;
	HumanMotion::Locomotion::FCriticalSpring GazePitch;

	FHMBodyControlHandle ArmHandle;
	FHMBodyControlHandle TrunkHandle;
	FHMBodyControlHandle PelvisHandle;
	FHMBodyControlHandle HeadHandle;

	TArray<FVector> Trace;
	float LastTickCostMs = 0.0f;
};
