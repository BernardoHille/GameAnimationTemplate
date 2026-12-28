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
class FHMInteractionLoad;
class FHMPerformanceRecorder;
class FJsonObject;
class UEnhancedInputLocalPlayerSubsystem;
class UHMBodyControlComponent;
class UHMCharacterLocomotionProfile;
class UHMCharacterTelemetryComponent;
class UHMDebugDrawComponent;
class UHMInputProfile;
class UHMInteractionTestDriver;
class UHMLocomotionComponent;
class UInputAction;
struct FHMButtonBinding;
struct FInputActionValue;
enum class EHMHUDMode : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHMTestFinishedSignature, const FHMTestResult&, Result);

/** O que a percepção, a interação e o alcance de todos os personagens fazem durante a medição. */
UENUM(BlueprintType)
enum class EHMInteractionLoad : uint8
{
	/** Como o personagem os traz. */
	Unchanged,
	/** Desligados. O que resta é o custo de tê-los. */
	None,
	/** Percepção ligada, sem nenhuma ação. */
	Idle,
	/** Cada personagem toca, em ciclo, um alvo só dele. */
	Reaching
};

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

	/** Perfil de locomoção, pelo ProfileName. Vazio = o que o personagem traz. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	FName LocomotionProfile;

	/** Funcionalidades ligadas (bit = valor de EHMLocomotionFeature). -1 = as que o personagem traz. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	int32 FeatureMask = -1;

	/**
	 * Se alguma configuração mudar a interação, em nenhuma delas os personagens correm: andar cancela um toque, e comparar quem corre com
	 * quem está parado mediria a corrida.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	EHMInteractionLoad InteractionLoad = EHMInteractionLoad::Unchanged;

	/** Estilo de alcance, pelo ProfileName. Vazio = o que o personagem traz. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	FName ReachStyle;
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

	/** Ponto de partida do estímulo: corrida circular contínua, ou parado quando se mede a interação. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	FName StartMarker = TEXT("Circle.Start");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	FString Name = TEXT("overhead");

	/**
	 * Personagens em cena, iguais em todas as configurações: o do jogador e Characters - 1 cópias da mesma classe, conduzidas
	 * por AIController com o mesmo estímulo. O custo por personagem sai da diferença entre benchmarks com totais diferentes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark", meta = (ClampMin = "1", ClampMax = "25"))
	int32 Characters = 1;

	/** Corpo voltado para a câmera em todas as configurações. false = voltado para o movimento. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Benchmark")
	bool bStrafe = false;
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
	/** Leva o personagem, parado, ao marcador de um passo. O ponto de partida passa a ser ele. */
	void Reposition(const FHMTestStep& Step);
	void ApplyControlRotation() const;
	void EnsureTelemetryHost();

	// --- Locomoção e controle corporal do personagem ---
	/** Aplica o perfil e a máscara das opções e confere se o personagem tem os componentes que o teste exige. */
	bool ConfigurePawn(EHMExecutionStatus& OutStatus, FString& OutError);
	/** Perfil vazio e máscara -1 devolvem o que o personagem trazia ao nascer. Falso se ele não tem o que foi pedido. */
	bool ApplyLocomotion(UHMLocomotionComponent* Locomotion, FName Profile, int32 Mask) const;
	bool IsLocomotionApplied(const UHMLocomotionComponent& Locomotion, FName Profile, int32 Mask) const;
	/** Cansaço, molas e pedidos de controle não podem passar de uma medição para a seguinte. */
	void ResetPawnDynamics() const;
	/** Perfil de entrada com as velocidades que o perfil de locomoção em vigor declara. É o próprio InputProfile se ele não as muda. */
	UHMInputProfile* MakeDeclaredInput();

	// --- Teste ---
	void BeginSettling();
	void BeginRunning();
	void TickRunning(float DeltaTime);
	void BeginStep(int32 Index);
	/** Registra a velocidade declarada e a duração do passo que começa e, em percurso fixo, a distância a cobrir. */
	void BeginPace(const FHMTestStep& Step);
	void ApplyStep(const FHMTestStep& Step);
	void ApplyBodyAction(const FHMTestStep& Step);
	/** Entrega ao personagem o deslocamento curto do passo, a partir de onde ele está. */
	void BeginMoveTo(const FHMTestStep& Step);
	/** Guarda os pesos de cada pedido junto com a amostra do mesmo quadro. */
	void RecordBodyControls(const FHMFrameSample& Sample);
	void ReleaseBodyControls();
	/** Duração efetiva dos passos já iniciados e a definida para os demais. */
	double GetPlannedDuration() const;
	/** Verdadeiro se o teste fica parado tempo bastante para o perfil tocar uma variação de repouso. */
	bool ExpectsIdleBreaks() const;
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
	bool IsClockSynthetic() const { return !ActiveOptions.FrameTimes.IsEmpty(); }
	void DisableThrottling();
	void RestoreEnvironment();

	// --- Benchmark ---
	void BeginBenchmark();
	void TickBenchmark(float DeltaTime);
	void ShuffleArms();
	void ApplyArm();
	/** Falso se a configuração é impossível para o personagem; o benchmark já terá sido abortado. */
	bool ConfigureArm(const FHMBenchmarkArm& Arm);
	bool IsArmApplied(const FHMBenchmarkArm& Arm) const;
	/** Cria as cópias que faltam para ActiveBenchmark.Characters, em formação ao redor do ponto de partida. */
	bool SpawnCopies(FString& OutError);
	void DestroyCopies();
	bool PlaceCopies() const;
	void DriveCopies() const;
	/** Leva o personagem e as cópias ao modo de rotação do benchmark: o de nascimento varia entre as classes. Devolve se todos já estão nele. */
	bool AlignBenchmarkFacing(float DeltaTime);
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

	/** Velocidades com que as verificações julgam o teste. É InputProfile ou uma cópia transitória dele. */
	UPROPERTY(Transient)
	TObjectPtr<UHMInputProfile> DeclaredInput;

	/** As do passo atual: só diferem de DeclaredInput depois que um passo troca o perfil. */
	UPROPERTY(Transient)
	TObjectPtr<UHMInputProfile> StepInput;

	/** Perfil com que o personagem nasceu. */
	UPROPERTY(Transient)
	TObjectPtr<UHMCharacterLocomotionProfile> PawnProfile;

	/** Pedidos de toque, alvos e o que se observou deles. Só existe nos testes que exigem Interaction, e dura até o próximo. */
	UPROPERTY(Transient)
	TObjectPtr<UHMInteractionTestDriver> InteractionDriver;

	/** Solicitantes dos pedidos de controle corporal, pelo rótulo do pedido. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<AActor>> BodyRequesters;

	/** Cópias do personagem nos benchmarks com mais de um. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<APawn>> Copies;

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
	double FacingTime = 0.0;
	double FacingWait = 0.0;

	/** Um por passo iniciado. */
	TArray<FHMStepPace> StepPaces;
	FVector StepOrigin = FVector::ZeroVector;
	/** Distância horizontal que encerra o passo atual antes do tempo. 0 = o passo vai até o fim da duração. cm. */
	double StepRoute = 0.0;

	/** O que ficou em vigor no personagem depois de ConfigurePawn. */
	struct FAppliedLocomotion
	{
		bool bPresent = false;
		bool bPassthrough = true;
		FName Profile;
		int32 FeatureMask = -1;
		/** Resumo dos valores do perfil: distingue execuções feitas antes e depois de um ajuste no asset. Só nos testes. */
		FString Digest;
	};
	/** Lê do componente, e não do que foi pedido a ele. */
	static FAppliedLocomotion ReadLocomotion(const UHMLocomotionComponent* Locomotion);
	/** Não escreve nada para um personagem sem o componente: o resultado do original continua com o formato de sempre. */
	static void WriteLocomotion(const FAppliedLocomotion& Locomotion, FJsonObject& Json);

	FAppliedLocomotion AppliedLocomotion;
	TWeakObjectPtr<UHMLocomotionComponent> PawnLocomotion;
	TWeakObjectPtr<UHMBodyControlComponent> PawnBodyControl;
	int32 PawnFeatureMask = -1;
	/** Perfil que o teste pôs em vigor. Vazio = o do personagem. */
	FName ExpectedProfile;

	TMap<FName, FHMBodyControlHandle> BodyHandles;
	TArray<FHMBodyActionRecord> BodyActions;
	TArray<FHMBodyControlSample> BodySamples;
	FDelegateHandle BodySampleHandle;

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
	/** Só existe se alguma configuração mudar a interação. */
	TSharedPtr<FHMInteractionLoad> InteractionLoad;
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
		FAppliedLocomotion Locomotion;
	};
	TArray<FAppliedArm> AppliedArms;
	UE::Tasks::TTask<bool> BenchmarkTask;
	FString PendingBenchmarkFile;
	FString BenchmarkFile;
};
