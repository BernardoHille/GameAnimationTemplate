// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMInteractionTestTypes.h"
#include "HMInteractionTestDriver.generated.h"

class ACharacter;
class AHMTouchTarget;
class APawn;
class AStaticMeshActor;
class FJsonObject;
class UHMBodyControlComponent;
class UHMCharacterTelemetryComponent;
class UHMLocomotionComponent;
class UHMReachComponent;
class UHMReachProfile;
class UHMSkeletonProfile;
class UHMSpatialAwarenessComponent;
class UStaticMesh;
struct FHMFrameSample;
struct FHMTestDefinition;
struct FHMTestStep;

/**
 * A parte do executor que pede toques, mexe nos alvos e anota o que acontece. O executor conduz os passos; aqui não há relógio próprio nem
 * decisão sobre o resultado. Vive um teste, e Release desfaz tudo que ele mudou no personagem e no laboratório.
 */
UCLASS(Transient)
class UHMInteractionTestDriver : public UObject
{
	GENERATED_BODY()

public:
	/** O que a definição pede e o mapa não tem: marcadores e alvos. */
	static TArray<FString> FindMissing(const UWorld* World, const FHMTestDefinition& Definition);

	/** Falso se o personagem não tem percepção, alcance, interação e controle corporal. */
	bool Attach(APawn& Pawn, const UHMSkeletonProfile& Skeleton);

	/** Com a sessão de telemetria já iniciada: é dela o relógio, e é ela que diz quando a pose está pronta. */
	void BeginSession(UHMCharacterTelemetryComponent& InTelemetry, const FHMTestDefinition& InDefinition);

	/** Antes de reposicionar o personagem. O teleporte solta o corpo à força e esconderia o que não foi devolvido. */
	void PrepareReposition(FName Step);

	/** Placement: pés e frente do personagem no último posicionamento. É o referencial das cópias. */
	void BeginStep(const FHMTestStep& InStep, const FTransform& Placement);

	/** Depois das entradas do passo, uma vez por quadro. */
	void Tick(double StepTime);

	/** O passo pode acabar antes da duração dele. */
	bool IsStepOver() const;

	/** Fim da medição: confere o que foi devolvido. */
	void EndSession();

	/** Desfaz tudo. Seguro em qualquer momento, e mais de uma vez. */
	void Release();

	/** As funcionalidades da locomoção, se o próprio teste já as trocou. Quem vigia trocas por fora precisa contar com isto. */
	TOptional<int32> GetChangedFeatures() const { return ChangedFeatures; }

	const FHMInteractionObservation& GetObservation() const { return Observation; }
	const TArray<FString>& GetAnomalies() const { return Anomalies; }

	/** Uma ação como foi definida, para o campo "inputs" do resultado. */
	static TSharedRef<FJsonObject> Describe(const FHMInteractionTestStep& Action);

	/** Resumo no resultado e, com uma pasta de sessão, um quadro por linha em reach.csv. */
	void WriteEvidence(FJsonObject& Result, const FString& SessionDirectory) const;

private:
	/** Uma ação do passo atual à espera do instante dela. */
	struct FScheduled
	{
		FHMInteractionTestStep Action;
		/** Tempo no passo em que a etapa esperada chegou. Negativo = ainda não. */
		double ReachedAt = -1.0;
		bool bDone = false;
	};

	/** Os ossos lidos a cada quadro. Índice 0 = esquerda, 1 = direita. */
	struct FBones
	{
		FName Shoulder[2];
		FName Elbow[2];
		FName Wrist[2];
		FName Hip[2];
		FName Knee[2];
		FName Foot[2];
		FName Ball[2];
		FName Pelvis;
	};

	double GetTime() const;
	void RecordSample(const FHMFrameSample& Frame);
	void ReadStandingBody();
	FHMMovementSettings ReadMovement() const;
	int32 CountControls() const;
	void FireDueActions(double StepTime);
	/** Anota os candidatos e as ações que ficaram sem hora. */
	void CloseStep();
	bool Execute(const FHMInteractionTestStep& Action);
	bool Request(const FHMInteractionTestStep& Action);
	bool CopyTarget(const FHMInteractionTestStep& Action);
	bool PlaceObstacle(const FHMInteractionTestStep& Action);
	void RemoveObstacles();
	/** O alvo de uma ação; sem nome, o selecionado. Fica anotado para ser devolvido ao que era. */
	AHMTouchTarget* UseTarget(FName Id);
	void RecordCandidates();
	void RecordEvent(FName Name, const FHMInteractionRecord& Record);
	/** Copia o registro em andamento para o pedido dele. */
	void RefreshAttempt();
	/** O pedido a que um registro pertence, ligando-o a quem ainda não tinha número. */
	FHMInteractionAttempt* FindAttempt(const FHMInteractionRecord& Record);
	/** Confere a devolução dos pedidos encerrados. Com bForce, também dos que ainda não devolveram o corpo. */
	void CloseAttempts(bool bForce);
	bool HasPendingRequest() const;

	UFUNCTION()
	void HandleTargetSelected(const FHMInteractionPointRef& Target);

	UFUNCTION()
	void HandleStarted(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleApproachStarted(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleReachStarted(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleContact(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleContactLost(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleCancelled(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleFailed(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleCompleted(const FHMInteractionRecord& Record);

	UPROPERTY()
	TObjectPtr<UStaticMesh> ObstacleMesh;

	UPROPERTY()
	TObjectPtr<UHMReachProfile> SavedStyle;

	TWeakObjectPtr<ACharacter> Character;
	TWeakObjectPtr<UHMInteractionComponent> Interaction;
	TWeakObjectPtr<UHMReachComponent> Reach;
	TWeakObjectPtr<UHMSpatialAwarenessComponent> Awareness;
	TWeakObjectPtr<UHMBodyControlComponent> BodyControl;
	TWeakObjectPtr<UHMLocomotionComponent> Locomotion;
	TWeakObjectPtr<UHMCharacterTelemetryComponent> Telemetry;
	FDelegateHandle SampleHandle;

	FHMInteractionOptions SavedDefaults;
	bool bSavedPerception = true;
	bool bSavedBodyControl = true;
	TOptional<int32> ChangedFeatures;
	/** Etapa em que um reposicionamento pedido pelo teste pegou a interação. */
	TOptional<EHMInteractionState> RepositionedIn;
	/** Alvos usados e a velocidade que traziam do mapa. */
	TMap<TWeakObjectPtr<AHMTouchTarget>, float> UsedTargets;
	TArray<TWeakObjectPtr<AHMTouchTarget>> TargetCopies;
	TArray<TWeakObjectPtr<AStaticMeshActor>> Obstacles;
	/** Rótulos dos pedidos de controle corporal feitos pelo próprio teste. */
	TSet<FName> OwnControls;

	FBones Bones;
	FHMStandingBody Standing;
	double SessionStart = 0.0;
	bool bReleased = false;

	const FHMTestStep* Step = nullptr;
	FTransform Frame = FTransform::Identity;
	TArray<FScheduled> Schedule;
	/** Pedido feito pelo passo atual. */
	int32 StepAttempt = INDEX_NONE;
	/** Pedido sendo feito agora: os eventos saem antes de InteractWith responder. */
	int32 RequestingAttempt = INDEX_NONE;
	int32 NumStepSamples = 0;
	/** Há quanto tempo não há interação, e há quanto tempo nem controle corporal. s. */
	double IdleTime = 0.0;
	double FreeTime = 0.0;
	double LastTickTime = 0.0;

	FHMInteractionObservation Observation;
	TArray<FString> Anomalies;
};
