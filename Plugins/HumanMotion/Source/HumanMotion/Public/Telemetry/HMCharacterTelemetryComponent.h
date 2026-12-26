// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Telemetry/HMAnimationProbe.h"
#include "Telemetry/HMFootSlideAnalyzer.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "HMCharacterTelemetryComponent.generated.h"

class UAnimInstance;
class UHMLocomotionComponent;
class UHMSkeletonProfile;
class USkeletalMesh;
class USkeletalMeshComponent;
struct FHMSessionData;

DECLARE_MULTICAST_DELEGATE_OneParam(FHMSampleDelegate, const FHMFrameSample&);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMSessionEndedSignature, const FHMSessionSummary&, Summary);

/**
 * Observa um personagem e mede o que ele realmente fez. Somente leitura: não altera movimento, pose nem entrada.
 *
 * Momento da amostra: a pose é carimbada em OnBoneTransformsFinalized (depois do AnimGraph e do IK) e lida ao fim do tick
 * dos atores do mesmo frame, quando a cápsula também já terminou de se mover. Frame sem carimbo não gera velocidade.
 *
 * Com Level == Off nada é registrado: sem tick, sem delegate, sem custo por frame.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Character Telemetry"))
class HUMANMOTION_API UHMCharacterTelemetryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMCharacterTelemetryComponent();

	// --- Configuração ---

	/** Esqueleto observado. Vazio usa os nomes padrão do UE Mannequin e curvas 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Telemetry")
	TObjectPtr<UHMSkeletonProfile> SkeletonProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Telemetry")
	FHMFootSlideSettings FootSlideSettings;

	/** Intervalo mínimo entre amostras, em tempo de jogo. 0 = todo frame (necessário para medir deslizamento). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Telemetry", meta = (ClampMin = "0", Units = "s"))
	float SampleInterval = 0.0f;

	/** Canal usado para encontrar o piso sob cada pé (nível Advanced). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Telemetry")
	TEnumAsByte<ECollisionChannel> GroundTraceChannel = ECC_Visibility;

	/** Limite de amostras por sessão; ao atingir, a sessão continua medindo, mas para de guardar e avisa no log. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Telemetry", meta = (ClampMin = "60"))
	int32 MaxBufferedSamples = 36000;

	/** Salto de posição do ator, em um frame, tratado como teleporte. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Telemetry", meta = (ClampMin = "1", Units = "cm"))
	float TeleportDistance = 150.0f;

	// --- Controle ---

	/** Liga, desliga ou muda a profundidade da coleta. Off encerra a sessão em andamento, exportando-a. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	void SetTelemetryLevel(EHMTelemetryLevel NewLevel);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	EHMTelemetryLevel GetTelemetryLevel() const { return Level; }

	/** Observa outro ator em vez do dono. Permite medir um personagem original sem modificá-lo. nullptr = dono. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	void SetObservedActor(AActor* NewActor);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	AActor* GetObservedActor() const;

	/** Troca o perfil em tempo de execução e reinicia os analisadores. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	void SetSkeletonProfile(UHMSkeletonProfile* NewProfile);

	/** Começa a gravar. Se o nível for Off, passa a Basic. Devolve o identificador único da sessão. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	FString StartSession(FName TestId);

	/** Encerra, calcula o resumo e, se pedido, exporta em segundo plano. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	FHMSessionSummary EndSession(bool bExport = true);

	/** Descarta a sessão atual sem exportar e zera os analisadores. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	void ResetSession();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	bool IsRecording() const { return bRecording; }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	FString GetSessionId() const { return SessionId; }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	FName GetTestId() const { return CurrentTestId; }

	/** Marca um instante na sessão. Ver HumanMotion::Events. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	void AddEvent(FName EventName, const FString& Detail);

	/** Acrescenta uma informação ao session.json da sessão atual. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	void AddMetadata(const FString& Key, const FString& Value);

	/** Avisa que o próximo deslocamento é um teleporte. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	void NotifyTeleport();

	// --- Leitura ---

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	bool HasSample() const { return bHasLatest; }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	const FHMFrameSample& GetLatestSample() const { return Latest; }

	/** Resumo parcial da sessão em andamento. Percorre todas as amostras: não chamar todo frame. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Telemetry")
	FHMSessionSummary BuildSummary() const;

	/** Custo da última coleta na game thread. ms. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Telemetry")
	float GetLastCollectionCostMs() const { return static_cast<float>(LastCostMs); }

	/** Sessão em andamento ou, depois de EndSession, a última encerrada (até a próxima StartSession/ResetSession). */
	TConstArrayView<FHMFrameSample> GetSamples() const;
	TConstArrayView<FHMTelemetryEvent> GetEvents() const;
	/** Unir a GetSamples() por FrameNumber. Vazia se o ator observado não tem UHMLocomotionComponent. */
	TConstArrayView<FHMProceduralSample> GetProceduralSamples() const;

	/** Disparado após cada amostra, na game thread. */
	FHMSampleDelegate OnSample;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Telemetry")
	FHMSessionEndedSignature OnSessionEnded;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Pontos da sola no espaço local dos ossos, calculados uma vez a partir da pose de referência. */
	struct FFootRig
	{
		int32 FootBone = INDEX_NONE;
		int32 BallBone = INDEX_NONE;
		FVector HeelInFoot = FVector::ZeroVector;
		FVector BallInBall = FVector::ZeroVector;
		FVector ToeInBall = FVector::ZeroVector;
		bool IsValid() const { return FootBone != INDEX_NONE && BallBone != INDEX_NONE; }
	};

	/** Dados de um frame compartilhados pelas etapas da coleta. */
	struct FCollectContext;

	void Bind();
	void Unbind();
	bool ResolveMesh();
	void ReleaseMesh();
	void BuildRig();
	USkeletalMeshComponent* UpdateMesh(const AActor& Actor);
	void HandlePoseFinalized();
	void HandlePostActorTick(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void Collect(double DeltaSeconds, double RealDeltaSeconds);
	bool BuildSample(double DeltaSeconds, double RealDeltaSeconds, FHMFrameSample& Sample);
	void CollectMovement(FCollectContext& Context, FHMFrameSample& Sample) const;
	void CollectBody(const FCollectContext& Context, FHMFrameSample& Sample) const;
	/** Verdadeiro se um traço encontrou a superfície sob este pé. */
	bool CollectFoot(bool bLeft, const FCollectContext& Context, FHMFrameSample& Sample);
	void Record(const FHMFrameSample& Sample);
	void RecordProcedural(const UHMLocomotionComponent& Component, const FHMFrameSample& Sample);
	double GetSessionClock() const;
	void RestartSessionClock();
	void ResetAnalyzers(bool bAccumulate);
	void ClearSession();
	void WriteEnvironmentMetadata();
	void WriteSubjectMetadata();
	const UHMSkeletonProfile& GetProfile() const;
	TSharedRef<FHMSessionData> TakeSessionData();

	/** Nível inicial. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Telemetry", meta = (AllowPrivateAccess = "true"))
	EHMTelemetryLevel Level = EHMTelemetryLevel::Off;

	/** Explicitamente nulo = dono. Um ator observado que foi destruído não volta a ser o dono. */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> ObservedActor;

	TWeakObjectPtr<USkeletalMeshComponent> Mesh;
	TWeakObjectPtr<const USkeletalMesh> RigAsset;
	TWeakObjectPtr<const UAnimInstance> ObservedAnimInstance;
	/** Locomoção do ator observado durante a gravação. Nula no personagem original. */
	TWeakObjectPtr<const UHMLocomotionComponent> Locomotion;
	FDelegateHandle PoseHandle;
	FDelegateHandle PostTickHandle;
	uint64 LastPoseFrame = 0;
	uint64 LastTickFrame = 0;
	double LastTickSeconds = 0.0;
	double NextResolveSeconds = 0.0;
	bool bWarnedMissingMesh = false;
	bool bWarnedPoseRefresh = false;

	FFootRig LeftRig;
	FFootRig RightRig;
	int32 RootBoneIndex = INDEX_NONE;
	int32 PelvisBoneIndex = INDEX_NONE;
	int32 LeftHandBoneIndex = INDEX_NONE;
	int32 RightHandBoneIndex = INDEX_NONE;
	/** Leva a rotação do osso raiz ao referencial do ator: na pose de referência, o resultado é a rotação do ator. */
	FQuat RootToFacing = FQuat::Identity;

	FHMAnimationProbe Probe;
	FHMFootSlideAnalyzer LeftFoot;
	FHMFootSlideAnalyzer RightFoot;

	FHMFrameSample Latest;
	bool bHasLatest = false;
	bool bLatestPosed = false;
	bool bPendingTeleport = false;
	/** Mesh, rig ou AnimInstance trocados desde a última amostra. */
	bool bReinitialized = false;
	double SinceLastSample = 0.0;
	double Distance = 0.0;

	bool bRecording = false;
	bool bBufferFull = false;
	bool bSawTimeDilation = false;
	FString SessionId;
	FString SubjectClass;
	FName CurrentTestId;
	double SessionStartSeconds = 0.0;
	double SessionTime = 0.0;
	int32 NumFrames = 0;
	int32 NumInvalidFrames = 0;
	EHMDataField EverAvailable = EHMDataField::None;
	TArray<FName> AnimationSequence;
	TArray<FName> Montages;
	TArray<FName> MovementModes;
	TMap<FString, FString> Metadata;
	TArray<FHMFrameSample> Samples;
	TArray<FHMProceduralSample> ProceduralSamples;
	TArray<FHMTelemetryEvent> Events;
	TArray<double> CostsMs;
	double LastCostMs = 0.0;

	/** Compartilhada com a exportação em segundo plano; imutável a partir de EndSession. */
	TSharedPtr<const FHMSessionData> FinishedSession;
};
