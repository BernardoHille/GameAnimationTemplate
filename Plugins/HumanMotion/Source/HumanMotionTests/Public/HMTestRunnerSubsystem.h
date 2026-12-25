// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMTestTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "Templates/SubclassOf.h"
#include "HMTestRunnerSubsystem.generated.h"

class AActor;
class APawn;
class APlayerController;
class FHMPerformanceRecorder;
class UEnhancedInputLocalPlayerSubsystem;
class UHMCharacterTelemetryComponent;
class UHMDebugDrawComponent;
class UHMInputProfile;
class UInputAction;
struct FHMButtonBinding;
struct FInputActionValue;
enum class EHMHUDMode : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMTestFinishedSignature, const FHMTestResult&, Result);

/** Uma configuração do comparativo de desempenho. */
USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMBenchmarkArm
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	FName Name;

	/** Vazio = manter o pawn atual (só muda a telemetria). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	TSubclassOf<APawn> PawnClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	EHMTelemetryLevel TelemetryLevel = EHMTelemetryLevel::Off;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	bool bDebugDraw = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	bool bHUD = false;
};

USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMBenchmarkOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	TArray<FHMBenchmarkArm> Arms;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	int32 Blocks = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	int32 FramesPerArm = 90;

	/** Frames descartados após cada troca de telemetria. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	int32 SettleFrames = 10;

	/** Tempo descartado após trocar de personagem, até ele atingir velocidade estável. s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	float RespawnSettleSeconds = 1.5f;

	/** Semente da ordem aleatória das configurações em cada bloco. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	int32 Seed = 1;

	/** Ponto de partida do estímulo (corrida circular contínua). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	FName StartMarker = TEXT("Circle.Start");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	FString Name = TEXT("overhead");
};

/**
 * Executa testes no mundo em PIE, conduzindo o personagem do jogador por injeção de Enhanced Input. A única vez em que a
 * posição é imposta é o teleporte para o ponto de partida. Um teste ou benchmark por vez.
 */
UCLASS()
class HUMANMOTIONTESTS_API UHMTestRunnerSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Obrigatório antes do primeiro teste. Em geral vem do plugin de integração. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Test")
	void Configure(UHMInputProfile* InInputProfile, class UHMSkeletonProfile* InSkeletonProfile);

	/** Usa os perfis indicados em UHMTestSettings. Falso se não puderem ser carregados. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Test")
	bool ConfigureFromSettings();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Test")
	static TArray<FName> GetTestIds();

	/** Falso se já houver algo em execução ou o Id não existir; nesse caso GetLastResult explica. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Test")
	bool StartTest(FName Id, const FHMTestOptions& Options);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Test")
	bool StartBenchmark(const FHMBenchmarkOptions& Options);

	/** Interrompe e restaura entrada, limite de FPS e telemetria. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Test")
	void Abort(const FString& Reason);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Test")
	bool IsRunning() const { return Phase != EPhase::Idle; }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Test")
	const FHMTestResult& GetLastResult() const { return Result; }

	/** CSV do último benchmark. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Test")
	FString GetLastBenchmarkFile() const { return BenchmarkFile; }

	/** Progresso de 0 a 1. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Test")
	float GetProgress() const;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Test")
	FHMTestFinishedSignature OnTestFinished;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EPhase : uint8
	{
		Idle,
		Preparing,
		/** Parado no ponto de partida, com o estado de entrada normalizado. */
		Settling,
		Running,
		/** Entrada solta; mede a parada. */
		Finishing,
		/** Inclui a gravação do CSV: só volta a Idle com os arquivos no disco. */
		Benchmarking
	};

	/** Etapas de Preparing. Cada uma tem limite próprio, em tempo real. */
	enum class EPrepareStage : uint8
	{
		Controller,
		Requirements,
		Indexes,
		Spawn,
		Pawn
	};

	/** O que é preciso para desfazer a alteração de uma variável de console. */
	struct FSavedConsoleVariable
	{
		FString Name;
		FString Value;
		/** Valor aplicado em uma camada temporária: basta removê-la, sem tocar nas prioridades existentes. */
		bool bLayered = false;
	};

	// --- Fluxo comum ---
	void BeginPreparing();
	void EnterStage(EPrepareStage Stage);
	void TickPreparing();
	bool CheckRequirements(EHMExecutionStatus& OutStatus, FString& OutError);
	void Fail(EHMExecutionStatus Status, const FString& Message);
	/** Solta a entrada e desfaz tudo que foi alterado fora deste objeto. */
	void ReleaseRun();
	void HandleWorldTearDown(UWorld* World);
	/** Destrói o personagem atual e cria outro no ponto de partida, para começar de um estado conhecido. */
	bool EnsurePawn(TSubclassOf<APawn> PawnClass, FString& OutError);
	bool IsPawnCurrent() const;
	bool IsPawnReady(FString& OutReason) const;
	double GetDistanceFromStart() const;
	bool PlaceAtStart();
	void ApplyControlRotation() const;
	void EnsureTelemetryHost();

	// --- Teste ---
	void BeginSettling();
	void BeginRunning();
	void TickRunning(float DeltaTime);
	void BeginStep(int32 Index);
	void ApplyStep(const FHMTestStep& Step);
	void BeginFinishing();
	void TickFinishing(float DeltaTime);
	void Finish();
	void CollectAnomalies(TConstArrayView<FHMFrameSample> Samples, TConstArrayView<FHMTelemetryEvent> Events);
	void Conclude(EHMExecutionStatus Status, const FString& Message);
	/** Anota o início no diário: sem o fim correspondente, o teste foi interrompido com o processo. */
	void RecordStart(const FString& Configuration, int32 RunIndex) const;
	void WriteResult();
	void AddEvent(FName EventName, const FString& Detail) const;
	void SetHUDTestName(const FText& Name) const;

	// --- Entrada ---
	UEnhancedInputLocalPlayerSubsystem* GetInputSubsystem() const;
	void Hold(const UInputAction* Action, const FInputActionValue& Value);
	void Release(const UInputAction* Action);
	void Tap(const UInputAction* Action);
	void FlushTaps();
	void SetButton(const FHMButtonBinding& Binding, bool& bCurrent, bool bDesired);
	void ReleaseInput();

	// --- Ambiente ---
	void OverrideConsoleVariable(const TCHAR* Name, const FString& Value);
	void SetFrameRateLimit(float MaxFPS);
	void DisableThrottling();
	void RestoreEnvironment();

	// --- Benchmark ---
	void BeginBenchmark();
	void TickBenchmark(float DeltaTime);
	void ShuffleArms();
	void ApplyArm();
	void ConfigureArm(const FHMBenchmarkArm& Arm);
	bool IsArmApplied(const FHMBenchmarkArm& Arm) const;
	/** O HUD exige coleta: com ele visível, o nível efetivo nunca é Off. */
	EHMTelemetryLevel GetEffectiveLevel(const FHMBenchmarkArm& Arm) const;
	UHMCharacterTelemetryComponent* GetArmTelemetry(const FHMBenchmarkArm& Arm) const;
	void RecordTelemetryCost();
	void AdvanceArm();
	void AddBenchmarkWarning(const FString& Warning);
	FString BuildBenchmarkInfo() const;
	void FinishBenchmark();
	void AbortBenchmark(EHMExecutionStatus Status, const FString& Message);
	void EndBenchmark();
	void CompleteBenchmarkWrite();
	void RecordBenchmarkEnd() const;

	UPROPERTY(Transient)
	TObjectPtr<UHMInputProfile> InputProfile;

	UPROPERTY(Transient)
	TObjectPtr<class UHMSkeletonProfile> SkeletonProfile;

	/** Telemetria externa: mede qualquer pawn, inclusive o original, sem lhe adicionar componentes. */
	UPROPERTY(Transient)
	TObjectPtr<UHMCharacterTelemetryComponent> Telemetry;

	UPROPERTY(Transient)
	TObjectPtr<AActor> TelemetryHost;

	UPROPERTY(Transient)
	TArray<TObjectPtr<const UInputAction>> HeldActions;

	// Propriedades para que o coletor de lixo não descarregue as classes de personagem indicadas.
	UPROPERTY(Transient)
	FHMTestOptions ActiveOptions;
	/** Repete a medição se um engasgo da máquina a contaminou. Verdadeiro se o teste recomeçou ou foi concluído aqui. */
	bool HandleHitch();

	UPROPERTY(Transient)
	FHMBenchmarkOptions ActiveBenchmark;

	UPROPERTY(Transient)
	TSubclassOf<APawn> CurrentPawnClass;

	/** Personagem do jogador antes do benchmark, devolvido ao fim. */
	UPROPERTY(Transient)
	TSubclassOf<APawn> InitialPawnClass;

	EPhase Phase = EPhase::Idle;
	EPrepareStage PrepareStage = EPrepareStage::Controller;
	/** Tempo de jogo na fase atual. */
	double PhaseTime = 0.0;
	/** Relógio real do início da espera atual: os limites não dependem da dilatação do tempo. */
	double WaitStart = 0.0;
	uint64 TickIndex = 0;
	bool bIndexesReady = false;
	FDelegateHandle TearDownHandle;

	const FHMTestDefinition* Definition = nullptr;
	FHMTestResult Result;
	TWeakObjectPtr<APawn> Pawn;
	TWeakObjectPtr<APlayerController> Controller;
	/** Pés do personagem no ponto de partida; só yaw. */
	FTransform StartTransform;
	double ControlYaw = 0.0;

	int32 StepIndex = INDEX_NONE;
	double StepTime = 0.0;
	double StoppedTime = 0.0;
	int32 CrouchAttempts = 0;
	double NextCrouchAttempt = 0.0;
	FVector2D PreviousMove = FVector2D::ZeroVector;
	bool bWalking = false;
	bool bSprinting = false;
	bool bCrouching = false;
	bool bStrafing = false;

	uint64 LastButtonTick = 0;
	TMap<TWeakObjectPtr<const UInputAction>, uint64> LastPressTick;
	TArray<TWeakObjectPtr<const UInputAction>> PendingTaps;

	TArray<FSavedConsoleVariable> SavedConsoleVariables;
	TOptional<FFloatRange> SavedFrameRateRange;
	bool bSavedForceDisableSmoothing = false;
	FDelegateHandle ThrottleHandle;

	bool bBenchmarkRequested = false;
	bool bWaitingForPawn = false;
	/** Dilatação do tempo ao iniciar o benchmark; mudá-la no meio invalidaria a comparação. */
	float BenchmarkTimeDilation = 1.0f;
	bool bMeasuring = false;
	bool bWritingBenchmark = false;
	TSharedPtr<FHMPerformanceRecorder> Recorder;
	FRandomStream ArmRandom;
	TArray<int32> ArmOrder;
	/** Posição de cada configuração dentro de cada bloco: [Bloco * NumArms + Arm]. */
	TArray<int32> ArmPositions;
	/** Paralelo aos frames do gravador; negativo = indisponível. ms. */
	TArray<double> TelemetryCosts;
	TArray<FString> BenchmarkWarnings;
	int32 BlockIndex = 0;
	int32 OrderIndex = 0;
	int32 ArmFrames = 0;
	int32 ArmFirstFrame = 0;
	int32 ArmCorrections = 0;
	double ArmSettle = 0.0;
	/** Componentes do próprio personagem, quando ele os tem, e o estado em que nasceram. */
	TWeakObjectPtr<UHMCharacterTelemetryComponent> PawnTelemetry;
	TWeakObjectPtr<UHMDebugDrawComponent> PawnDebugDraw;
	EHMTelemetryLevel PawnTelemetryLevel = EHMTelemetryLevel::Off;
	bool bPawnDebugDraw = false;
	TOptional<EHMHUDMode> SavedHUDMode;

	/** O que cada configuração mediu de fato, que pode diferir do pedido. */
	struct FAppliedArm
	{
		EHMTelemetryLevel Level = EHMTelemetryLevel::Off;
		bool bHUD = false;
		bool bDebugDraw = false;
	};
	TArray<FAppliedArm> AppliedArms;
	UE::Tasks::TTask<bool> BenchmarkTask;
	FString PendingBenchmarkFile;
	FString BenchmarkFile;
};
