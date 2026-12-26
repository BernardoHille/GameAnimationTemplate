// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMTestRunnerSubsystem.h"

#include "Animation/AnimInstance.h"
#include "Animation/HMMotionSet.h"
#include "BodyControl/HMBodyControlComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Debug/HMDebugDrawComponent.h"
#include "Debug/HMDebugHUDWidget.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/NavMovementComponent.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HMInteractionLoad.h"
#include "HMInteractionTestDriver.h"
#include "HMPerformanceRecorder.h"
#include "HMPoseSearchWarmup.h"
#include "HMRunJournal.h"
#include "HMSyntheticTimeStep.h"
#include "HMTestLibrary.h"
#include "HMTestSettings.h"
#include "HumanMotionLog.h"
#include "Input/HMInputProfile.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "Lab/HMComparisonController.h"
#include "Lab/HMLabDirector.h"
#include "Lab/HMLabZone.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "Misc/Crc.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "Misc/Paths.h"
#include "RHIGlobals.h"
#include "Telemetry/HMCharacterTelemetryComponent.h"
#include "Telemetry/HMSkeletonProfile.h"
#include "Telemetry/HMTelemetryExporter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMTestRunnerSubsystem)

namespace HumanMotion::TestRunnerPrivate
{
	// Tempos reais, em segundos.
	constexpr double ControllerTimeout = 15.0;
	constexpr double IndexTimeout = 90.0;
	constexpr double PawnReadyTimeout = 10.0;

	// Tempos de jogo, em segundos.
	constexpr double SettleSeconds = 1.0;
	/** Tempo dado ao personagem para mostrar em que modo de rotação ele começa. */
	constexpr double ModeReadSeconds = 0.1;
	/** Intervalo entre os toques que acertam o modo de rotação no benchmark, e quanto esperar por ele ao todo. */
	constexpr double FacingRetrySeconds = 0.3;
	constexpr double MaxFacingSeconds = 5.0;
	constexpr double StopHoldSeconds = 0.5;
	constexpr double MaxStopSeconds = 3.0;
	constexpr double CrouchRetrySeconds = 0.5;
	/** Tempo mínimo de vida antes de confiar em um personagem sem UNavMovementComponent. */
	constexpr double MinPawnAge = 0.25;

	constexpr double StopSpeed = 5.0;
	/** Folga acima do piso ao criar o personagem, para não nascer interpenetrado. cm. */
	constexpr double SpawnClearance = 5.0;
	constexpr double StartTolerance = 1.0;
	constexpr double SettleDriftTolerance = 5.0;
	constexpr double HitchSeconds = 0.1;
	/** Os primeiros quadros de uma sessão ainda pagam o início da gravação e não entram nas métricas dos pés. s. */
	constexpr double HitchWarmupSeconds = 0.25;
	constexpr int32 MaxAttempts = 3;
	constexpr int32 MaxCrouchAttempts = 3;

	/** A coleta periódica do motor vem 60 s depois da que o executor força. Um teste mais longo que isto a afasta. s. */
	constexpr double MaxSecondsBeforeCollection = 45.0;

	/**
	 * Um toque emitido no tick N é avaliado em N+1; só em N+2 a ação volta a ser avaliada solta. Com menos que isso dois
	 * toques virariam uma única pressão.
	 */
	constexpr uint64 MinTicksBetweenPresses = 2;

	constexpr double CircleYawRate = 90.0;
	/** Afastamento a partir do qual a corrida circular recomeça do marcador, para não sair da área livre. cm. */
	constexpr double MaxCircleDrift = 1500.0;
	constexpr int32 MaxArmCorrections = 5;

	/** Percurso fixo: tempo além do previsto pela velocidade declarada, para a arrancada e a perda de velocidade na escada. */
	constexpr double RouteTimeMargin = 1.25;

	constexpr int32 MaxCharacters = 25;
	constexpr int32 CopiesPerRow = 5;
	/** Distância entre personagens: todos fazem o mesmo movimento, então ela se mantém durante a corrida. cm. */
	constexpr double CopySpacing = 200.0;

	const TCHAR* const BodyControlEvent = TEXT("BodyControl");
	const TCHAR* const StepEvent = TEXT("Step");
	const TCHAR* const RepositionEvent = TEXT("Reposition");
	/** Fecha o último passo: sem isto as amostras da parada contariam como parte dele. */
	const TCHAR* const FinishingLabel = TEXT("Finishing");
	const TCHAR* const ConsoleTag = TEXT("HumanMotionTests");

	template <typename EnumType>
	FString NameOf(const EnumType Value)
	{
		return StaticEnum<EnumType>()->GetNameStringByValue(static_cast<int64>(Value));
	}

	/** O corpo se volta para a câmera, e não para o movimento? Unknown = resposta para quem não informa. */
	bool IsFacingCamera(const APawn* Pawn, const bool bUnknown)
	{
		const ACharacter* Character = Cast<ACharacter>(Pawn);
		const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
		return Movement ? !Movement->bOrientRotationToMovement : bUnknown;
	}

	uint32 HashValues(const UObject& Object, uint32 Hash)
	{
		for (TFieldIterator<FProperty> It(Object.GetClass()); It; ++It)
		{
			if (It->HasAnyPropertyFlags(CPF_Edit))
			{
				FString Text;
				It->ExportText_InContainer(0, Text, &Object, &Object, nullptr, PPF_None);
				Hash = FCrc::StrCrc32(*Text, Hash);
			}
		}
		return Hash;
	}

	/** Muda quando qualquer valor do perfil ou da lista de bancos dele muda. Vazio sem perfil. */
	FString GetProfileDigest(const UHMCharacterLocomotionProfile* Profile)
	{
		if (!Profile)
		{
			return FString();
		}
		const uint32 Hash = HashValues(*Profile, 0);
		return FString::Printf(TEXT("%08x"), Profile->MotionSet ? HashValues(*Profile->MotionSet, Hash) : Hash);
	}

	/** O JSON distingue "não há" (null) de texto vazio. */
	TSharedPtr<FJsonValue> TextOrNull(const FString& Text)
	{
		if (Text.IsEmpty())
		{
			return MakeShared<FJsonValueNull>();
		}
		return MakeShared<FJsonValueString>(Text);
	}

	TArray<TSharedPtr<FJsonValue>> ToJsonArray(const TArray<FString>& Texts)
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		Values.Reserve(Texts.Num());
		for (const FString& Text : Texts)
		{
			Values.Add(MakeShared<FJsonValueString>(Text));
		}
		return Values;
	}

	FString GetMapName(const UWorld* World)
	{
		return World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
	}

	/** Verdadeiro se há um componente com um perfil que altera o personagem. */
	bool IsLocomotionActive(const UHMLocomotionComponent* Locomotion)
	{
		const UHMCharacterLocomotionProfile* Profile = Locomotion ? Locomotion->GetProfile() : nullptr;
		return Profile && !Profile->bPassthrough;
	}

	bool HasProfile(const UHMLocomotionComponent& Locomotion, const FName Name)
	{
		return Locomotion.Profiles.ContainsByPredicate([Name](const TObjectPtr<UHMCharacterLocomotionProfile>& Profile)
		{
			return Profile && Profile->ProfileName == Name;
		});
	}

	/** Velocidade para a frente na marcha do passo. */
	double GetForwardSpeed(const UHMInputProfile& Input, const FHMTestStep& Step)
	{
		if (Step.bCrouch)
		{
			return Input.CrouchSpeed;
		}
		if (Step.bSprint)
		{
			return Input.SprintSpeed;
		}
		return Step.bWalk ? Input.WalkSpeed : Input.RunSpeed;
	}

	bool IsRequest(const EHMBodyTestAction Action)
	{
		return Action == EHMBodyTestAction::Request || Action == EHMBodyTestAction::RequestWithoutRequester;
	}

	/** O personagem está apoiado e a animação dele já foi avaliada ao menos uma vez. */
	bool IsCharacterReady(const APawn& Subject, FString& OutReason)
	{
		if (const UNavMovementComponent* Movement = Cast<UNavMovementComponent>(Subject.GetMovementComponent()))
		{
			if (!Movement->IsMovingOnGround())
			{
				OutReason = TEXT("ele não está apoiado no piso");
				return false;
			}
		}
		else if (Subject.GetGameTimeSinceCreation() < MinPawnAge || FMath::Abs(Subject.GetVelocity().Z) > StopSpeed)
		{
			OutReason = TEXT("ele ainda está em movimento vertical");
			return false;
		}

		TArray<USkeletalMeshComponent*> Meshes;
		Subject.GetComponents(Meshes);
		for (const USkeletalMeshComponent* Mesh : Meshes)
		{
			const UAnimInstance* AnimInstance = Mesh->GetAnimInstance();
			if (AnimInstance && AnimInstance->GetUpdateCounter().HasEverBeenUpdated())
			{
				return true;
			}
		}
		OutReason = TEXT("a animação ainda não foi avaliada");
		return false;
	}

	/** Dados de um benchmark sem nenhuma referência a UObject: atravessam para a thread que grava. */
	struct FBenchmarkRows
	{
		TArray<FString> ArmNames;
		TArray<int32> ArmPositions;
		TArray<FHMPerfFrame> Frames;
		TArray<double> TelemetryCosts;
		/** Vazio quando o benchmark não muda a interação: o arquivo continua com as colunas de sempre. */
		TArray<FHMInteractionCosts> InteractionCosts;
	};

	FString BuildBenchmarkCsv(const FBenchmarkRows& Rows)
	{
		// O motor devolve 0 para um tempo que não mediu (GPU sem consulta, RHI sem thread própria).
		const auto Cell = [](const double Milliseconds)
		{
			return Milliseconds > 0.0 ? FString::Printf(TEXT("%.4f"), Milliseconds) : FString();
		};

		// Aqui zero é medida; indisponível é negativo.
		const auto Counter = [](const double Value)
		{
			return Value >= 0.0 ? FString::Printf(TEXT(",%.4f"), Value) : FString(TEXT(","));
		};

		const bool bInteraction = !Rows.InteractionCosts.IsEmpty();
		FString Csv;
		Csv.Reserve(128 * (Rows.Frames.Num() + 1));
		Csv += TEXT("arm,block,order,frame_ms,game_ms,render_ms,rhi_ms,gpu_ms,gc,telemetry_ms");
		// counter_: contador interno dos componentes, em média por personagem. As outras colunas são do quadro inteiro.
		Csv += bInteraction ? TEXT(",counter_interaction_ms,counter_reach_ms,counter_perception_ms,counter_perception_queries,counter_busy_share\n") : TEXT("\n");
		for (int32 Index = 0; Index < Rows.Frames.Num(); ++Index)
		{
			const FHMPerfFrame& Frame = Rows.Frames[Index];
			const double Cost = Rows.TelemetryCosts.IsValidIndex(Index) ? Rows.TelemetryCosts[Index] : -1.0;
			const FString CostCell = Cost >= 0.0 ? FString::Printf(TEXT("%.4f"), Cost) : FString();
			Csv += FString::Printf(TEXT("%s,%d,%d,%s,%s,%s,%s,%s,%d,%s"),
				*Rows.ArmNames[Frame.Arm], Frame.Block, Rows.ArmPositions[Frame.Block * Rows.ArmNames.Num() + Frame.Arm],
				*Cell(Frame.Frame), *Cell(Frame.GameThread), *Cell(Frame.RenderThread), *Cell(Frame.RHIThread), *Cell(Frame.GPU),
				Frame.bGarbageCollected ? 1 : 0, *CostCell);
			if (bInteraction)
			{
				const FHMInteractionCosts Costs = Rows.InteractionCosts.IsValidIndex(Index) ? Rows.InteractionCosts[Index] : FHMInteractionCosts();
				Csv += Counter(Costs.Interaction) + Counter(Costs.Reach) + Counter(Costs.Perception) + Counter(Costs.Queries) + Counter(Costs.Busy);
			}
			Csv += TEXT("\n");
		}
		return Csv;
	}
}

// --- API pública ---

void UHMTestRunnerSubsystem::Configure(UHMInputProfile* InInputProfile, UHMSkeletonProfile* InSkeletonProfile)
{
	if (IsRunning())
	{
		UE_LOG(LogHumanMotionTest, Warning, TEXT("Os perfis não podem mudar com um teste em execução."));
		return;
	}
	InputProfile = InInputProfile;
	SkeletonProfile = InSkeletonProfile;
}

bool UHMTestRunnerSubsystem::ConfigureFromSettings()
{
	const UHMTestSettings* Settings = GetDefault<UHMTestSettings>();
	UHMInputProfile* LoadedInput = Settings->InputProfile.LoadSynchronous();
	UHMSkeletonProfile* LoadedSkeleton = Settings->SkeletonProfile.LoadSynchronous();
	if (!LoadedInput || !LoadedSkeleton)
	{
		UE_LOG(LogHumanMotionTest, Warning, TEXT("Perfis das configurações não carregados: entrada \"%s\", esqueleto \"%s\"."),
			*Settings->InputProfile.ToString(), *Settings->SkeletonProfile.ToString());
		return false;
	}
	InputProfile = LoadedInput;
	SkeletonProfile = LoadedSkeleton;
	return true;
}

TArray<FName> UHMTestRunnerSubsystem::GetTestIds()
{
	TArray<FName> Ids;
	for (const FHMTestDefinition& Test : FHMTestLibrary::GetAll())
	{
		Ids.Add(Test.Id);
	}
	return Ids;
}

bool UHMTestRunnerSubsystem::StartTest(const FName Id, const FHMTestOptions& Options)
{
	const UWorld* World = GetWorld();
	if (IsRunning() || !World || World->bIsTearingDown)
	{
		Result.Message = FString::Printf(TEXT("%s não iniciado: %s."), *Id.ToString(),
			IsRunning() ? TEXT("já há um teste ou benchmark em execução") : TEXT("o mundo está sendo encerrado"));
		UE_LOG(LogHumanMotionTest, Warning, TEXT("%s"), *Result.Message);
		return false;
	}

	Result = FHMTestResult();
	Result.Id = Id;
	const FHMTestDefinition* Found = FHMTestLibrary::Find(Id);
	if (!Found)
	{
		Result.Message = FString::Printf(TEXT("Teste desconhecido: %s."), *Id.ToString());
		UE_LOG(LogHumanMotionTest, Warning, TEXT("%s"), *Result.Message);
		return false;
	}
	Result.Title = Found->Title;
	// A pasta é relativa a Saved/HumanMotion; nada pode ser gravado fora dela.
	if (Options.OutputSubfolder.Contains(TEXT("..")) || !FPaths::IsRelative(Options.OutputSubfolder))
	{
		Result.Message = FString::Printf(TEXT("Pasta de saída inválida: \"%s\"."), *Options.OutputSubfolder);
		UE_LOG(LogHumanMotionTest, Warning, TEXT("%s"), *Result.Message);
		return false;
	}

	if (Options.FrameTimes.ContainsByPredicate([](const float Seconds) { return !UHMSyntheticTimeStep::IsValidFrameTime(Seconds); }))
	{
		Result.Message = TEXT("Há uma duração de quadro inválida em FrameTimes.");
		UE_LOG(LogHumanMotionTest, Warning, TEXT("%s"), *Result.Message);
		return false;
	}

	Definition = Found;
	ActiveOptions = Options;
	if (ActiveOptions.StudyProfile)
	{
		ActiveOptions.LocomotionProfile = ActiveOptions.StudyProfile->ProfileName;
	}
	bBenchmarkRequested = false;
	RecordStart(ActiveOptions.Configuration.ToString(), ActiveOptions.RunIndex);
	BeginPreparing();
	return true;
}

bool UHMTestRunnerSubsystem::StartBenchmark(const FHMBenchmarkOptions& Options)
{
	const UWorld* World = GetWorld();
	FString Error;
	TSet<FName> Names;
	if (IsRunning())
	{
		Error = TEXT("já há um teste ou benchmark em execução");
	}
	else if (!World || World->bIsTearingDown)
	{
		Error = TEXT("o mundo está sendo encerrado");
	}
	else if (Options.Arms.IsEmpty() || Options.Blocks <= 0 || Options.FramesPerArm <= 0)
	{
		Error = TEXT("são necessários ao menos uma configuração, um bloco e um frame");
	}
	else if (Options.Characters < 1 || Options.Characters > HumanMotion::TestRunnerPrivate::MaxCharacters)
	{
		Error = FString::Printf(TEXT("o número de personagens vai de 1 a %d"), HumanMotion::TestRunnerPrivate::MaxCharacters);
	}
	else
	{
		for (const FHMBenchmarkArm& Arm : Options.Arms)
		{
			// O nome identifica as linhas no CSV: repetido, misturaria duas configurações sem aviso.
			if (Arm.Name.IsNone() || Names.Contains(Arm.Name))
			{
				Error = FString::Printf(TEXT("nome de configuração vazio ou repetido (%s)"), *Arm.Name.ToString());
				break;
			}
			Names.Add(Arm.Name);
		}
	}
	if (!Error.IsEmpty())
	{
		Result.Message = FString::Printf(TEXT("Benchmark não iniciado: %s."), *Error);
		UE_LOG(LogHumanMotionTest, Warning, TEXT("%s"), *Result.Message);
		return false;
	}

	Result = FHMTestResult();
	Result.Id = FName(*Options.Name);
	Result.Title = TEXT("Benchmark");
	BenchmarkFile.Reset();
	Definition = nullptr;
	ActiveBenchmark = Options;
	bBenchmarkRequested = true;
	RecordStart(TEXT("Benchmark"), 0);
	BeginPreparing();
	return true;
}

void UHMTestRunnerSubsystem::Abort(const FString& Reason)
{
	if (IsRunning())
	{
		Fail(EHMExecutionStatus::InfrastructureFailure, FString::Printf(TEXT("Interrompido: %s"), *Reason));
	}
}

float UHMTestRunnerSubsystem::GetProgress() const
{
	using namespace HumanMotion::TestRunnerPrivate;

	double Progress = 0.0;
	switch (Phase)
	{
	case EPhase::Idle:
		return Result.Execution == EHMExecutionStatus::NotRun ? 0.0f : 1.0f;
	case EPhase::Preparing:
		return 0.0f;
	case EPhase::Benchmarking:
		{
			const double Total = static_cast<double>(ActiveBenchmark.Blocks) * ActiveBenchmark.Arms.Num();
			Progress = bWritingBenchmark ? 1.0 : (static_cast<double>(BlockIndex) * ActiveBenchmark.Arms.Num() + OrderIndex) / Total;
			break;
		}
	default:
		{
			double Elapsed = PhaseTime;
			if (Phase == EPhase::Running)
			{
				Elapsed = SettleSeconds + StepTime;
				for (int32 Index = 0; Index < StepIndex; ++Index)
				{
					Elapsed += StepPaces[Index].Duration;
				}
			}
			else if (Phase == EPhase::Finishing)
			{
				Elapsed = SettleSeconds + GetPlannedDuration() + PhaseTime;
			}
			Progress = Elapsed / (SettleSeconds + GetPlannedDuration() + MaxStopSeconds);
			break;
		}
	}
	return static_cast<float>(FMath::Clamp(Progress, 0.0, 1.0));
}

TStatId UHMTestRunnerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHMTestRunnerSubsystem, STATGROUP_Tickables);
}

bool UHMTestRunnerSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::PIE || WorldType == EWorldType::Game;
}

void UHMTestRunnerSubsystem::Deinitialize()
{
	Abort(TEXT("o mundo foi encerrado"));
	Super::Deinitialize();
}

void UHMTestRunnerSubsystem::HandleWorldTearDown(UWorld* World)
{
	if (World == GetWorld())
	{
		// Aqui os atores ainda estão vivos; em Deinitialize já não estariam.
		Abort(TEXT("a sessão de jogo terminou"));
	}
}

void UHMTestRunnerSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Phase == EPhase::Idle)
	{
		return;
	}

	++TickIndex;
	FlushTaps();
	if (Phase != EPhase::Preparing && Phase != EPhase::Benchmarking && !IsPawnCurrent())
	{
		Fail(EHMExecutionStatus::InfrastructureFailure, TEXT("O personagem foi destruído ou trocado durante o teste."));
		return;
	}

	if (Phase == EPhase::Running || Phase == EPhase::Finishing)
	{
		// Teclas e comandos do laboratório continuam valendo durante o teste.
		if (FApp::UseFixedTimeStep())
		{
			Fail(EHMExecutionStatus::Blocked, TEXT("Uma gravação de imagens começou durante o teste e fixou o passo de tempo. Encerre a gravação e repita."));
			return;
		}
		if (IsClockSynthetic() && !UHMSyntheticTimeStep::IsInstalled())
		{
			Fail(EHMExecutionStatus::Blocked, TEXT("O relógio sintético foi retirado por outro sistema durante o teste."));
			return;
		}
		const int32 ExpectedMask = InteractionDriver ? InteractionDriver->GetChangedFeatures().Get(ActiveOptions.FeatureMask) : ActiveOptions.FeatureMask;
		if (PawnLocomotion.IsValid() && !IsLocomotionApplied(*PawnLocomotion, ExpectedProfile, ExpectedMask))
		{
			Fail(EHMExecutionStatus::Blocked, TEXT("O perfil ou as funcionalidades de locomoção foram trocados por fora durante o teste."));
			return;
		}
	}

	switch (Phase)
	{
	case EPhase::Preparing:
		TickPreparing();
		break;
	case EPhase::Settling:
		// O personagem decide o modo de rotação a cada quadro, e o padrão varia entre as classes: vale o que ele mostra antes do
		// primeiro toque, que leva alguns quadros para fazer efeito.
		if (PhaseTime < HumanMotion::TestRunnerPrivate::ModeReadSeconds)
		{
			bStrafing = HumanMotion::TestRunnerPrivate::IsFacingCamera(Pawn.Get(), bStrafing);
		}
		else
		{
			SetButton(InputProfile->Strafe, bStrafing, Definition->bStrafe);
		}
		PhaseTime += DeltaTime;
		ApplyControlRotation();
		if (PhaseTime >= HumanMotion::TestRunnerPrivate::SettleSeconds)
		{
			BeginRunning();
		}
		break;
	case EPhase::Running:
		TickRunning(DeltaTime);
		break;
	case EPhase::Finishing:
		TickFinishing(DeltaTime);
		break;
	case EPhase::Benchmarking:
		TickBenchmark(DeltaTime);
		break;
	default:
		break;
	}
}

// --- Preparação ---

void UHMTestRunnerSubsystem::BeginPreparing()
{
	TickIndex = 0;
	LastButtonTick = 0;
	LastPressTick.Reset();
	PendingTaps.Reset();
	Pawn.Reset();
	Controller.Reset();
	CurrentPawnClass = nullptr;
	PawnTelemetry.Reset();
	PawnDebugDraw.Reset();
	PawnLocomotion.Reset();
	PawnBodyControl.Reset();
	PawnProfile = nullptr;
	PawnFeatureMask = INDEX_NONE;
	AppliedLocomotion = FAppliedLocomotion();
	StepIndex = INDEX_NONE;
	StepPaces.Reset();
	StepRoute = 0.0;
	DeclaredInput = nullptr;
	StepInput = nullptr;
	BodyActions.Reset();
	BodySamples.Reset();
	InteractionDriver = nullptr;

	Phase = EPhase::Preparing;
	EnterStage(EPrepareStage::Controller);
	TearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UHMTestRunnerSubsystem::HandleWorldTearDown);
	DisableThrottling();
}

void UHMTestRunnerSubsystem::EnterStage(const EPrepareStage Stage)
{
	PrepareStage = Stage;
	WaitStart = FPlatformTime::Seconds();
}

void UHMTestRunnerSubsystem::TickPreparing()
{
	using namespace HumanMotion::TestRunnerPrivate;

	const double Waited = FPlatformTime::Seconds() - WaitStart;
	FString Error;
	switch (PrepareStage)
	{
	case EPrepareStage::Controller:
		{
			const UWorld* World = GetWorld();
			APlayerController* Player = World->HasBegunPlay() ? World->GetFirstPlayerController() : nullptr;
			if (Player && Player->GetLocalPlayer() && Player->GetPawn())
			{
				Controller = Player;
				InitialPawnClass = Player->GetPawn()->GetClass();
				// Resolvido uma vez: "o pawn atual" passaria a depender de qual configuração rodou antes.
				for (FHMBenchmarkArm& Arm : ActiveBenchmark.Arms)
				{
					if (bBenchmarkRequested && !Arm.PawnClass)
					{
						Arm.PawnClass = Player->GetPawn()->GetClass();
					}
				}
				EnterStage(EPrepareStage::Requirements);
			}
			else if (Waited > ControllerTimeout)
			{
				Fail(EHMExecutionStatus::Blocked, TEXT("Não há jogador local com personagem neste mundo."));
			}
			break;
		}

	case EPrepareStage::Requirements:
		{
			EHMExecutionStatus Status = EHMExecutionStatus::Blocked;
			if (!CheckRequirements(Status, Error))
			{
				Fail(Status, Error);
				return;
			}
			EnterStage(bIndexesReady ? EPrepareStage::Spawn : EPrepareStage::Indexes);
			break;
		}

	case EPrepareStage::Indexes:
		{
			int32 Pending = 0;
			int32 Total = 0;
			const EHMIndexStatus Status = UHMPoseSearchWarmup::RequestIndexes(GetDefault<UHMTestSettings>()->PoseSearchDatabaseFolders, Pending, Total);
			if (Status == EHMIndexStatus::Ready)
			{
				bIndexesReady = true;
				EnterStage(EPrepareStage::Spawn);
			}
			else if (Status == EHMIndexStatus::Failed || Waited > IndexTimeout)
			{
				Fail(EHMExecutionStatus::Blocked, FString::Printf(TEXT("Índices de Pose Search %s: %d de %d pendentes após %.0f s."),
					Status == EHMIndexStatus::Failed ? TEXT("com falha") : TEXT("não ficaram prontos"), Pending, Total, Waited));
			}
			break;
		}

	case EPrepareStage::Spawn:
		if (!EnsurePawn(bBenchmarkRequested ? ActiveBenchmark.Arms[0].PawnClass : ActiveOptions.PawnClass, Error)
			|| (bBenchmarkRequested && !SpawnCopies(Error)))
		{
			Fail(EHMExecutionStatus::Blocked, Error);
			return;
		}
		EnterStage(EPrepareStage::Pawn);
		break;

	case EPrepareStage::Pawn:
		if (!IsPawnCurrent())
		{
			Fail(EHMExecutionStatus::InfrastructureFailure, TEXT("O personagem foi destruído ou trocado durante a preparação."));
		}
		else if (IsPawnReady(Error))
		{
			EHMExecutionStatus Status = EHMExecutionStatus::Blocked;
			if (bBenchmarkRequested)
			{
				BeginBenchmark();
			}
			else if (!ConfigurePawn(Status, Error))
			{
				Fail(Status, Error);
			}
			else
			{
				BeginSettling();
			}
		}
		else if (Waited > PawnReadyTimeout)
		{
			Fail(EHMExecutionStatus::Blocked, FString::Printf(TEXT("O personagem não ficou pronto em %.0f s: %s."), PawnReadyTimeout, *Error));
		}
		break;
	}
}

bool UHMTestRunnerSubsystem::CheckRequirements(EHMExecutionStatus& OutStatus, FString& OutError)
{
	OutStatus = EHMExecutionStatus::Blocked;
	if ((!InputProfile || !SkeletonProfile) && !ConfigureFromSettings())
	{
		OutError = TEXT("Os perfis de entrada e de esqueleto não foram configurados nem puderam ser carregados das configurações.");
		return false;
	}

	const UWorld* World = GetWorld();
	const FName MarkerId = bBenchmarkRequested ? ActiveBenchmark.StartMarker : Definition->StartMarker;
	const AHMLabMarker* Marker = AHMLabMarker::Find(World, MarkerId);
	if (!Marker)
	{
		OutError = FString::Printf(TEXT("O marcador %s não existe no mapa %s."), *MarkerId.ToString(),
			*HumanMotion::TestRunnerPrivate::GetMapName(World));
		return false;
	}
	StartTransform = FTransform(FRotator(0.0, Marker->GetActorRotation().Yaw, 0.0), Marker->GetActorLocation());
	if (!bBenchmarkRequested && !Definition->StartOffset.Equals(FTransform::Identity, 0.0))
	{
		StartTransform = Definition->StartOffset * StartTransform;
	}
	if (!bBenchmarkRequested)
	{
		const TArray<FString> Absent = UHMInteractionTestDriver::FindMissing(World, *Definition);
		if (!Absent.IsEmpty())
		{
			OutError = FString::Printf(TEXT("O mapa %s não tem: %s."), *HumanMotion::TestRunnerPrivate::GetMapName(World), *FString::Join(Absent, TEXT(", ")));
			return false;
		}
	}

	TArray<FString> Missing;
	const auto Require = [&Missing](const bool bNeeded, const UInputAction* Action, const TCHAR* Description)
	{
		if (bNeeded && !Action)
		{
			Missing.Add(Description);
		}
	};
	if (bBenchmarkRequested)
	{
		Require(true, InputProfile->MoveAction, TEXT("mover"));
	}
	else
	{
		bool bNeedsMove = false;
		bool bNeedsWalk = EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Walk);
		bool bNeedsSprint = EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Sprint);
		bool bNeedsCrouch = EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Crouch);
		bool bNeedsJump = EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Jump);
		bool bNeedsTraverse = EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Traverse);
		for (const FHMTestStep& Step : Definition->Steps)
		{
			bNeedsMove |= !Step.Move.IsNearlyZero();
			bNeedsWalk |= Step.bWalk;
			bNeedsSprint |= Step.bSprint;
			bNeedsCrouch |= Step.bCrouch;
			bNeedsJump |= Step.bJump;
			bNeedsTraverse |= Step.bTraverse;
		}
		Require(bNeedsMove, InputProfile->MoveAction, TEXT("mover"));
		Require(bNeedsWalk, InputProfile->Walk.Action, TEXT("andar"));
		Require(bNeedsSprint, InputProfile->Sprint.Action, TEXT("sprint"));
		Require(bNeedsCrouch, InputProfile->Crouch.Action, TEXT("agachar"));
		Require(bNeedsJump, InputProfile->Jump.Action, TEXT("pular"));
		Require(bNeedsTraverse, InputProfile->Traverse.Action, TEXT("transpor"));
		Require(Definition->bStrafe != InputProfile->bStartsInStrafe, InputProfile->Strafe.Action, TEXT("alternar strafe"));
	}
	if (!Missing.IsEmpty())
	{
		OutStatus = EHMExecutionStatus::Unsupported;
		OutError = FString::Printf(TEXT("O perfil de entrada não oferece: %s."), *FString::Join(Missing, TEXT(", ")));
		return false;
	}
	return true;
}

bool UHMTestRunnerSubsystem::EnsurePawn(const TSubclassOf<APawn> PawnClass, FString& OutError)
{
	using namespace HumanMotion::TestRunnerPrivate;

	const UWorld* World = GetWorld();
	AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	APlayerController* Player = Controller.Get();
	if (!GameMode || !Player)
	{
		OutError = TEXT("Sem GameMode ou controlador para criar o personagem.");
		return false;
	}

	ReleaseInput();
	// Antes de criar o novo: uma cópia parada no ponto de partida o empurraria para o lado.
	DestroyCopies();
	APawn* OldPawn = Player->GetPawn();
	const TSubclassOf<APawn> DesiredClass = PawnClass ? PawnClass : TSubclassOf<APawn>(OldPawn ? OldPawn->GetClass() : nullptr);
	if (!DesiredClass)
	{
		OutError = TEXT("O jogador ficou sem personagem e nenhuma classe foi indicada.");
		return false;
	}

	const double HalfHeight = DesiredClass.GetDefaultObject()->GetDefaultHalfHeight();
	FTransform SpawnTransform = StartTransform;
	SpawnTransform.AddToTranslation(FVector(0.0, 0.0, HalfHeight + SpawnClearance));

	// O GameMode reaproveita um personagem existente; para um estado realmente novo, o antigo precisa sair antes.
	if (OldPawn && !OldPawn->Destroy())
	{
		OutError = FString::Printf(TEXT("O personagem %s não pôde ser destruído."), *OldPawn->GetName());
		return false;
	}
	{
		const TGuardValue<TSubclassOf<APawn>> ClassGuard(GameMode->DefaultPawnClass, DesiredClass);
		GameMode->RestartPlayerAtTransform(Player, SpawnTransform);
	}

	APawn* NewPawn = Player->GetPawn();
	if (!NewPawn)
	{
		OutError = FString::Printf(TEXT("%s não criou o personagem %s em %s."), *GameMode->GetClass()->GetName(), *DesiredClass->GetName(),
			*StartTransform.GetLocation().ToCompactString());
		return false;
	}
	if (NewPawn->GetClass() != DesiredClass.Get())
	{
		// O GameMode pode escolher a classe por conta própria. Medir outro personagem seria pior do que não medir.
		OutError = FString::Printf(TEXT("%s criou %s em vez de %s: ele escolhe a classe do personagem por conta própria."),
			*GameMode->GetClass()->GetName(), *NewPawn->GetClass()->GetName(), *DesiredClass->GetName());
		return false;
	}

	Pawn = NewPawn;
	CurrentPawnClass = DesiredClass;
	bWalking = false;
	bSprinting = false;
	bCrouching = false;
	bStrafing = InputProfile->bStartsInStrafe;
	LastPressTick.Reset();

	// Lidos agora, antes que o diretor do laboratório configure o personagem novo.
	PawnTelemetry = NewPawn->FindComponentByClass<UHMCharacterTelemetryComponent>();
	PawnTelemetryLevel = PawnTelemetry.IsValid() ? PawnTelemetry->GetTelemetryLevel() : EHMTelemetryLevel::Off;
	PawnDebugDraw = NewPawn->FindComponentByClass<UHMDebugDrawComponent>();
	bPawnDebugDraw = PawnDebugDraw.IsValid() && PawnDebugDraw->IsDrawEnabled();
	PawnLocomotion = NewPawn->FindComponentByClass<UHMLocomotionComponent>();
	PawnProfile = PawnLocomotion.IsValid() ? PawnLocomotion->GetProfile() : nullptr;
	PawnFeatureMask = PawnLocomotion.IsValid() ? PawnLocomotion->GetFeatureMask() : INDEX_NONE;
	PawnBodyControl = NewPawn->FindComponentByClass<UHMBodyControlComponent>();

	// A altura padrão vem da classe e pode não conhecer uma colisão criada por Blueprint; o ator criado conhece.
	const double ActualHalfHeight = NewPawn->GetSimpleCollisionHalfHeight();
	if (GetDistanceFromStart() > StartTolerance || FMath::Abs(ActualHalfHeight - HalfHeight) > StartTolerance)
	{
		if (!PlaceAtStart())
		{
			OutError = FString::Printf(TEXT("%s não cabe no ponto de partida %s."), *DesiredClass->GetName(),
				*StartTransform.GetLocation().ToCompactString());
			return false;
		}
	}
	else
	{
		ControlYaw = StartTransform.Rotator().Yaw;
		ApplyControlRotation();
	}
	return true;
}

bool UHMTestRunnerSubsystem::IsPawnCurrent() const
{
	const APawn* Subject = Pawn.Get();
	const APlayerController* Player = Controller.Get();
	return Subject && Player && !Subject->IsActorBeingDestroyed() && Player->GetPawn() == Subject;
}

bool UHMTestRunnerSubsystem::IsPawnReady(FString& OutReason) const
{
	using namespace HumanMotion::TestRunnerPrivate;

	const APawn* Subject = Pawn.Get();
	if (!Subject || !Subject->HasActorBegunPlay() || !GetInputSubsystem())
	{
		OutReason = TEXT("o personagem ainda não iniciou ou não há Enhanced Input");
		return false;
	}
	if (!IsCharacterReady(*Subject, OutReason))
	{
		return false;
	}
	for (const APawn* Copy : Copies)
	{
		if (IsValid(Copy) && !IsCharacterReady(*Copy, OutReason))
		{
			OutReason = FString::Printf(TEXT("na cópia %s, %s"), *Copy->GetName(), *OutReason);
			return false;
		}
	}
	return true;
}

double UHMTestRunnerSubsystem::GetDistanceFromStart() const
{
	const APawn* Subject = Pawn.Get();
	return Subject ? FVector::Dist2D(Subject->GetActorLocation(), StartTransform.GetLocation()) : 0.0;
}

bool UHMTestRunnerSubsystem::PlaceAtStart()
{
	APawn* Subject = Pawn.Get();
	if (!Subject)
	{
		return false;
	}
	const FRotator Rotation = StartTransform.Rotator();
	const FVector Location = StartTransform.GetLocation()
		+ FVector(0.0, 0.0, Subject->GetSimpleCollisionHalfHeight() + HumanMotion::TestRunnerPrivate::SpawnClearance);
	const bool bPlaced = Subject->TeleportTo(Location, Rotation, false, false);
	if (UPawnMovementComponent* Movement = Subject->GetMovementComponent())
	{
		Movement->StopMovementImmediately();
	}
	// Sem isto o teste começaria com a torção que o anterior deixou, e o resultado dependeria da ordem.
	AHMLabDirector::AlignBody(*Subject);
	for (UHMCharacterTelemetryComponent* Observer : { Telemetry.Get(), PawnTelemetry.Get() })
	{
		if (Observer && Observer->GetTelemetryLevel() != EHMTelemetryLevel::Off)
		{
			Observer->NotifyTeleport();
		}
	}
	ResetPawnDynamics();
	ControlYaw = Rotation.Yaw;
	ApplyControlRotation();
	return bPlaced;
}

void UHMTestRunnerSubsystem::ApplyControlRotation() const
{
	if (APlayerController* Player = Controller.Get())
	{
		Player->SetControlRotation(FRotator(0.0, FRotator::NormalizeAxis(ControlYaw), 0.0));
	}
}

void UHMTestRunnerSubsystem::EnsureTelemetryHost()
{
	if (!Telemetry || !IsValid(TelemetryHost))
	{
		FActorSpawnParameters Parameters;
		Parameters.ObjectFlags |= RF_Transient;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		TelemetryHost = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Parameters);
		if (!TelemetryHost)
		{
			Telemetry = nullptr;
			return;
		}
		Telemetry = NewObject<UHMCharacterTelemetryComponent>(TelemetryHost, TEXT("Telemetry"), RF_Transient);
		Telemetry->RegisterComponent();
	}
	Telemetry->SetSkeletonProfile(SkeletonProfile);
	Telemetry->SetObservedActor(Pawn.Get());
}

// --- Locomoção e controle corporal do personagem ---

bool UHMTestRunnerSubsystem::ConfigurePawn(EHMExecutionStatus& OutStatus, FString& OutError)
{
	using namespace HumanMotion::TestRunnerPrivate;

	UHMLocomotionComponent* Locomotion = PawnLocomotion.Get();
	OutStatus = EHMExecutionStatus::Blocked;
	if (!ApplyLocomotion(Locomotion, ActiveOptions.LocomotionProfile, ActiveOptions.FeatureMask))
	{
		OutError = FString::Printf(TEXT("A configuração pede o perfil de locomoção \"%s\" (máscara %d), mas o personagem %s não tem %s."),
			*ActiveOptions.LocomotionProfile.ToString(), ActiveOptions.FeatureMask, *GetNameSafe(Pawn.Get()),
			Locomotion ? TEXT("esse perfil") : TEXT("componente de locomoção"));
		return false;
	}
	AppliedLocomotion = ReadLocomotion(Locomotion);
	AppliedLocomotion.Digest = GetProfileDigest(Locomotion ? Locomotion->GetProfile() : nullptr);

	const bool bActive = IsLocomotionActive(Locomotion);
	TArray<FString> Missing;
	if (EnumHasAnyFlags(Definition->Requires, EHMTestCapability::LocomotionProfile))
	{
		if (Locomotion && Locomotion->GetFeatureMask() == 0)
		{
			// Trocar de perfil com tudo desligado não muda nada, e o teste passaria sem ter exercitado a troca.
			Missing.Add(TEXT("funcionalidades de locomoção ligadas"));
		}
		bool bStepsChoose = false;
		for (const FHMTestStep& Step : Definition->Steps)
		{
			if (!Step.Profile.IsNone())
			{
				bStepsChoose = true;
				if (!Locomotion || !HasProfile(*Locomotion, Step.Profile))
				{
					Missing.AddUnique(FString::Printf(TEXT("o perfil de locomoção %s"), *Step.Profile.ToString()));
				}
			}
		}
		if (!bStepsChoose && !bActive)
		{
			Missing.Add(TEXT("um perfil de locomoção que atue"));
		}
	}
	if (EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Analog)
		&& !(bActive && Locomotion->GetProfile()->Analog.bEnabled && Locomotion->IsFeatureEnabled(EHMLocomotionFeature::Inertia)))
	{
		Missing.Add(TEXT("velocidade conforme a deflexão da alavanca"));
	}
	// Quem leva os pedidos à pose é o componente de locomoção: sem perfil ativo eles seriam arbitrados sem efeito visível.
	if (EnumHasAnyFlags(Definition->Requires, EHMTestCapability::BodyControl)
		&& !(PawnBodyControl.IsValid() && bActive && Locomotion->IsFeatureEnabled(EHMLocomotionFeature::BodyControl)))
	{
		Missing.Add(TEXT("controle corporal"));
	}
	if (EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Interaction))
	{
		InteractionDriver = NewObject<UHMInteractionTestDriver>(this);
		// O alcance chega à pose pelo mesmo caminho do controle corporal.
		if (!bActive || !Locomotion->IsFeatureEnabled(EHMLocomotionFeature::BodyControl) || !InteractionDriver->Attach(*Pawn, *SkeletonProfile))
		{
			Missing.Add(TEXT("percepção, alcance e interação"));
		}
	}
	if (!Missing.IsEmpty())
	{
		InteractionDriver = nullptr;
		OutStatus = EHMExecutionStatus::Unsupported;
		OutError = FString::Printf(TEXT("O personagem, nesta configuração, não oferece: %s."), *FString::Join(Missing, TEXT(", ")));
		return false;
	}
	return true;
}

bool UHMTestRunnerSubsystem::ApplyLocomotion(UHMLocomotionComponent* Locomotion, const FName Profile, const int32 Mask) const
{
	if (!Locomotion)
	{
		return Profile.IsNone() && Mask == INDEX_NONE;
	}
	// Reaplicar o que já vale recomeçaria a transição entre perfis.
	if (IsLocomotionApplied(*Locomotion, Profile, Mask))
	{
		return true;
	}
	if (Profile.IsNone())
	{
		Locomotion->SetProfile(PawnProfile);
	}
	else if (ActiveOptions.StudyProfile && ActiveOptions.StudyProfile->ProfileName == Profile)
	{
		Locomotion->SetProfile(ActiveOptions.StudyProfile);
	}
	else if (!Locomotion->SetProfileByName(Profile))
	{
		return false;
	}
	Locomotion->SetFeatureMask(Mask == INDEX_NONE ? PawnFeatureMask : Mask);
	return true;
}

bool UHMTestRunnerSubsystem::IsLocomotionApplied(const UHMLocomotionComponent& Locomotion, const FName Profile, const int32 Mask) const
{
	const UHMCharacterLocomotionProfile* Current = Locomotion.GetProfile();
	const bool bProfileMatches = Profile.IsNone() ? Current == PawnProfile.Get() : Current && Current->ProfileName == Profile;
	return bProfileMatches && Locomotion.GetFeatureMask() == (Mask == INDEX_NONE ? PawnFeatureMask : Mask);
}

UHMTestRunnerSubsystem::FAppliedLocomotion UHMTestRunnerSubsystem::ReadLocomotion(const UHMLocomotionComponent* Locomotion)
{
	FAppliedLocomotion Out;
	if (Locomotion)
	{
		const UHMCharacterLocomotionProfile* Profile = Locomotion->GetProfile();
		Out.bPresent = true;
		Out.bPassthrough = !HumanMotion::TestRunnerPrivate::IsLocomotionActive(Locomotion);
		Out.Profile = Profile ? Profile->ProfileName : FName();
		Out.FeatureMask = Locomotion->GetFeatureMask();
	}
	return Out;
}

void UHMTestRunnerSubsystem::WriteLocomotion(const FAppliedLocomotion& Locomotion, FJsonObject& Json)
{
	if (Locomotion.bPresent)
	{
		Json.SetField(TEXT("locomotionProfile"), HumanMotion::TestRunnerPrivate::TextOrNull(Locomotion.Profile.IsNone() ? FString() : Locomotion.Profile.ToString()));
		Json.SetBoolField(TEXT("locomotionPassthrough"), Locomotion.bPassthrough);
		Json.SetNumberField(TEXT("featureMask"), Locomotion.FeatureMask);
		if (!Locomotion.Digest.IsEmpty())
		{
			Json.SetStringField(TEXT("locomotionDigest"), Locomotion.Digest);
		}
	}
}

void UHMTestRunnerSubsystem::ResetPawnDynamics() const
{
	if (UHMLocomotionComponent* Locomotion = PawnLocomotion.Get())
	{
		Locomotion->ResetDynamics();
	}
	if (UHMBodyControlComponent* BodyControl = PawnBodyControl.Get())
	{
		BodyControl->CancelAll();
	}
}

UHMInputProfile* UHMTestRunnerSubsystem::MakeDeclaredInput()
{
	const UHMLocomotionComponent* Locomotion = PawnLocomotion.Get();
	if (!HumanMotion::TestRunnerPrivate::IsLocomotionActive(Locomotion) || !Locomotion->IsFeatureEnabled(EHMLocomotionFeature::Inertia))
	{
		return InputProfile;
	}

	// Cópia transitória: o asset descreve o personagem original e continua descrevendo.
	UHMInputProfile* Declared = NewObject<UHMInputProfile>(this, NAME_None, RF_Transient, InputProfile.Get());
	const auto Declare = [Locomotion](float& Speed, const EHMGait Gait)
	{
		const float ProfileSpeed = Locomotion->GetDeclaredSpeed(Gait);
		Speed = ProfileSpeed > 0.0f ? ProfileSpeed : Speed;
	};
	Declare(Declared->WalkSpeed, EHMGait::Walk);
	Declare(Declared->RunSpeed, EHMGait::Run);
	Declare(Declared->SprintSpeed, EHMGait::Sprint);
	const FHMGaitSettings& Run = Locomotion->GetProfile()->GetGait(EHMGait::Run);
	if (Run.LateralSpeedScale > 0.0f && Run.BackwardSpeedScale > 0.0f)
	{
		Declared->StrafeRunSpeed = Declared->RunSpeed * Run.LateralSpeedScale;
		Declared->BackwardRunSpeed = Declared->RunSpeed * Run.BackwardSpeedScale;
	}
	else if (InputProfile->RunSpeed > 0.0f)
	{
		// Sem declaração no perfil, a lateral e a de costas mantêm a proporção do original com a corrida.
		const float Ratio = Declared->RunSpeed / InputProfile->RunSpeed;
		Declared->StrafeRunSpeed *= Ratio;
		Declared->BackwardRunSpeed *= Ratio;
	}
	return Declared;
}

// --- Execução do teste ---

void UHMTestRunnerSubsystem::BeginSettling()
{
	using namespace HumanMotion::TestRunnerPrivate;

	// A coleta de lixo periódica do motor (61 s) custa cerca de 100 ms e cairia no meio de algum teste. Pedida aqui, ela
	// acontece com o personagem parado, antes da sessão, e o contador recomeça.
	if (GEngine)
	{
		GEngine->ForceGarbageCollection(true);
	}
	if (Definition->GetDuration() > MaxSecondsBeforeCollection)
	{
		OverrideConsoleVariable(TEXT("gc.TimeBetweenPurgingPendingKillObjects"), FString::SanitizeFloat(2.0 * Definition->GetDuration() + MaxSecondsBeforeCollection));
	}
	if (!IsClockSynthetic())
	{
		SetFrameRateLimit(ActiveOptions.MaxFPS);
	}
	else if (!UHMSyntheticTimeStep::Install(ActiveOptions.FrameTimes))
	{
		Fail(EHMExecutionStatus::Blocked, TEXT("O motor já está sob outro relógio: o sintético não pôde ser instalado."));
		return;
	}
	if (ActiveOptions.TelemetryLevel != EHMTelemetryLevel::Off)
	{
		EnsureTelemetryHost();
		if (!Telemetry)
		{
			Fail(EHMExecutionStatus::InfrastructureFailure, TEXT("O observador da telemetria não pôde ser criado."));
			return;
		}
		Telemetry->SetTelemetryLevel(ActiveOptions.TelemetryLevel);
	}
	if (GetDistanceFromStart() > StartTolerance && !PlaceAtStart())
	{
		Fail(EHMExecutionStatus::Blocked, TEXT("O personagem não coube no ponto de partida."));
		return;
	}
	// Também quando ele já nasceu no lugar certo e não foi reposicionado: o cansaço e as molas contam desde o nascimento.
	ResetPawnDynamics();
	SetHUDTestName(FText::FromString(FString::Printf(TEXT("%s %s"), *Definition->Id.ToString(), *Definition->Title)));
	Phase = EPhase::Settling;
	PhaseTime = 0.0;
}

void UHMTestRunnerSubsystem::BeginRunning()
{
	using namespace HumanMotion::TestRunnerPrivate;

	if (FApp::UseFixedTimeStep())
	{
		// O limite de quadros não vale nesse modo, e o jogo corre mais depressa ou mais devagar que o relógio.
		Fail(EHMExecutionStatus::Blocked, TEXT("O editor está com passo de tempo fixo. Encerre a gravação de imagens antes de testar."));
		return;
	}
	if (IsFacingCamera(Pawn.Get(), Definition->bStrafe) != Definition->bStrafe)
	{
		Fail(EHMExecutionStatus::Blocked, FString::Printf(TEXT("O personagem não assumiu a orientação %s antes do teste."),
			Definition->bStrafe ? TEXT("pela câmera") : TEXT("pelo movimento")));
		return;
	}

	const double Drift = GetDistanceFromStart();
	if (Drift > SettleDriftTolerance)
	{
		Result.Anomalies.Add(FString::Printf(TEXT("Sem entrada, o personagem se afastou %.1f cm do ponto de partida."), Drift));
	}

	if (Telemetry && ActiveOptions.TelemetryLevel != EHMTelemetryLevel::Off)
	{
		Telemetry->StartSession(Definition->Id);
		Telemetry->AddMetadata(TEXT("testConfiguration"), ActiveOptions.Configuration.ToString());
		Telemetry->AddMetadata(TEXT("testRunIndex"), FString::FromInt(ActiveOptions.RunIndex));
		Telemetry->AddMetadata(TEXT("testClock"), IsClockSynthetic() ? TEXT("synthetic") : TEXT("real"));
		Telemetry->AddMetadata(TEXT("testMaxFps"), FString::SanitizeFloat(ActiveOptions.MaxFPS));
		Telemetry->AddMetadata(TEXT("testStartMarker"), Definition->StartMarker.ToString());
		Telemetry->AddMetadata(TEXT("testStrafe"), Definition->bStrafe ? TEXT("true") : TEXT("false"));
		if (PawnBodyControl.IsValid() && EnumHasAnyFlags(Definition->Requires, EHMTestCapability::BodyControl))
		{
			BodySampleHandle = Telemetry->OnSample.AddUObject(this, &UHMTestRunnerSubsystem::RecordBodyControls);
		}
		if (InteractionDriver)
		{
			InteractionDriver->BeginSession(*Telemetry, *Definition);
		}
	}
	DeclaredInput = MakeDeclaredInput();
	StepInput = DeclaredInput;

	Phase = EPhase::Running;
	PhaseTime = 0.0;
	PreviousMove = FVector2D::ZeroVector;
	if (Definition->Steps.IsEmpty())
	{
		BeginFinishing();
		return;
	}
	ExpectedProfile = ActiveOptions.LocomotionProfile;
	BeginStep(0);
	ApplyStep(Definition->Steps[0]);
}

void UHMTestRunnerSubsystem::TickRunning(const float DeltaTime)
{
	PhaseTime += DeltaTime;
	if (StepRoute > 0.0 && FVector::Dist2D(Pawn->GetActorLocation(), StepOrigin) >= StepRoute)
	{
		// Percurso cumprido: a duração passa a ser a que ele levou.
		StepPaces[StepIndex].Duration = StepTime;
	}
	if (InteractionDriver && InteractionDriver->IsStepOver())
	{
		StepPaces[StepIndex].Duration = FMath::Min(StepPaces[StepIndex].Duration, StepTime);
	}
	// O excedente de um passo pertence ao seguinte; sem isto a duração do teste dependeria da taxa de quadros.
	double Remaining = DeltaTime;
	for (;;)
	{
		const FHMTestStep& Step = Definition->Steps[StepIndex];
		const double Duration = StepPaces[StepIndex].Duration;
		const double Slice = FMath::Min(Remaining, FMath::Max(0.0, Duration - StepTime));
		ControlYaw += Step.ControlYawRate * Slice;
		StepTime += Slice;
		Remaining -= Slice;
		if (StepTime < Duration)
		{
			break;
		}
		if (StepIndex + 1 >= Definition->Steps.Num())
		{
			ApplyControlRotation();
			BeginFinishing();
			return;
		}
		BeginStep(StepIndex + 1);
	}
	ApplyStep(Definition->Steps[StepIndex]);
	if (InteractionDriver)
	{
		InteractionDriver->Tick(StepTime);
	}
}

void UHMTestRunnerSubsystem::BeginStep(const int32 Index)
{
	using namespace HumanMotion::TestRunnerPrivate;

	StepIndex = Index;
	StepTime = 0.0;
	CrouchAttempts = 0;
	NextCrouchAttempt = 0.0;

	const FHMTestStep& Step = Definition->Steps[Index];
	const FString Label = Step.Label.ToString();
	AddEvent(StepEvent, Label);
	if (!Step.Marker.IsNone())
	{
		Reposition(Step);
	}
	if (InteractionDriver)
	{
		InteractionDriver->BeginStep(Step, StartTransform);
	}

	if (!Step.Profile.IsNone())
	{
		if (ApplyLocomotion(PawnLocomotion.Get(), Step.Profile, ActiveOptions.FeatureMask))
		{
			ExpectedProfile = Step.Profile;
		}
		else
		{
			Result.Anomalies.Add(FString::Printf(TEXT("O perfil de locomoção %s não pôde ser aplicado no passo %s."), *Step.Profile.ToString(), *Label));
		}
		StepInput = MakeDeclaredInput();
	}
	BeginPace(Step);
	ApplyBodyAction(Step);
	if (Step.bMoveTo)
	{
		BeginMoveTo(Step);
	}

	const bool bHadMove = !PreviousMove.IsNearlyZero();
	const bool bHasMove = !Step.Move.IsNearlyZero();
	if (bHasMove && !bHadMove)
	{
		AddEvent(HumanMotion::Events::InputStart, Label);
	}
	else if (!bHasMove && bHadMove)
	{
		AddEvent(HumanMotion::Events::InputRelease, Label);
	}
	else if (bHasMove && FVector2D::DotProduct(PreviousMove.GetSafeNormal(), Step.Move.GetSafeNormal()) < 0.999)
	{
		AddEvent(HumanMotion::Events::DirectionChange, Label);
	}
	PreviousMove = Step.Move;

	const UInputAction* JumpAction = InputProfile->Jump.Action;
	const UInputAction* TraverseAction = InputProfile->Traverse.Action;
	if (Step.bJump)
	{
		Tap(JumpAction);
	}
	if (Step.bTraverse && !(Step.bJump && JumpAction == TraverseAction))
	{
		Tap(TraverseAction);
	}
}

void UHMTestRunnerSubsystem::Reposition(const FHMTestStep& Step)
{
	using namespace HumanMotion::TestRunnerPrivate;

	const AHMLabMarker* Marker = AHMLabMarker::Find(GetWorld(), Step.Marker);
	if (!Marker)
	{
		Result.Anomalies.Add(FString::Printf(TEXT("O marcador %s do passo %s deixou de existir."), *Step.Marker.ToString(), *Step.Label.ToString()));
		return;
	}
	if (InteractionDriver)
	{
		InteractionDriver->PrepareReposition(Step.Label);
	}
	StartTransform = Step.MarkerOffset * FTransform(FRotator(0.0, Marker->GetActorRotation().Yaw, 0.0), Marker->GetActorLocation());
	// Antes do teleporte: é este evento que o declara para a verificação da coleta.
	AddEvent(RepositionEvent, Step.Marker.ToString());
	if (!PlaceAtStart())
	{
		Result.Anomalies.Add(FString::Printf(TEXT("O personagem não coube no marcador %s, no passo %s."), *Step.Marker.ToString(), *Step.Label.ToString()));
	}
}

void UHMTestRunnerSubsystem::BeginPace(const FHMTestStep& Step)
{
	using namespace HumanMotion::TestRunnerPrivate;

	FHMStepPace& Pace = StepPaces.AddDefaulted_GetRef();
	Pace.Label = Step.Label;
	Pace.Duration = Step.Duration;
	StepRoute = 0.0;
	StepOrigin = Pawn->GetActorLocation();
	if (Step.Move.IsNearlyZero())
	{
		return;
	}

	const double Original = GetForwardSpeed(*InputProfile, Step);
	Pace.DeclaredSpeed = GetForwardSpeed(*StepInput, Step);
	if (Definition->bFixedRoute && Original > 0.0 && Pace.DeclaredSpeed > 0.0 && (Pace.DeclaredSpeed != Original || Definition->bRouteForAll))
	{
		StepRoute = Original * Step.Duration;
		// Limite para quem não chega, como na corrida contra a parede.
		Pace.Duration = RouteTimeMargin * StepRoute / Pace.DeclaredSpeed;
	}
}

double UHMTestRunnerSubsystem::GetPlannedDuration() const
{
	double Total = 0.0;
	for (int32 Index = 0; Index < Definition->Steps.Num(); ++Index)
	{
		Total += StepPaces.IsValidIndex(Index) ? StepPaces[Index].Duration : static_cast<double>(Definition->Steps[Index].Duration);
	}
	return Total;
}

bool UHMTestRunnerSubsystem::ExpectsIdleBreaks() const
{
	const UHMLocomotionComponent* Locomotion = PawnLocomotion.Get();
	if (!HumanMotion::TestRunnerPrivate::IsLocomotionActive(Locomotion) || !Locomotion->IsFeatureEnabled(EHMLocomotionFeature::IdleVariations))
	{
		return false;
	}
	const FHMIdleSettings& Idle = Locomotion->GetProfile()->Idle;
	const float Delay = Idle.BreakMinDelay;
	return !Idle.Breaks.IsEmpty() && Definition->Steps.ContainsByPredicate([Delay](const FHMTestStep& Step) { return Step.Move.IsNearlyZero() && Step.Duration > Delay; });
}

void UHMTestRunnerSubsystem::ApplyBodyAction(const FHMTestStep& Step)
{
	using namespace HumanMotion::TestRunnerPrivate;

	UHMBodyControlComponent* BodyControl = PawnBodyControl.Get();
	if (Step.BodyAction == EHMBodyTestAction::None || !BodyControl)
	{
		return;
	}

	const FName Label = Step.Body.Label;
	FHMBodyActionRecord& Record = BodyActions.AddDefaulted_GetRef();
	Record.Step = Step.Label;
	Record.Action = Step.BodyAction;
	Record.Label = Label;
	switch (Step.BodyAction)
	{
	case EHMBodyTestAction::Request:
	case EHMBodyTestAction::RequestWithoutRequester:
		{
			FHMBodyControlRequest Request = Step.Body;
			if (Step.BodyAction == EHMBodyTestAction::Request)
			{
				FActorSpawnParameters Parameters;
				Parameters.ObjectFlags |= RF_Transient;
				Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				AActor* Requester = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Parameters);
				BodyRequesters.Add(Label, Requester);
				Request.Requester = Requester;
			}
			FHMBodyControlHandle Handle;
			Record.Result = BodyControl->RequestControl(Request, Handle);
			Record.bSucceeded = Handle.IsValid();
			BodyHandles.Add(Label, Handle);
			break;
		}
	case EHMBodyTestAction::Release:
		Record.bSucceeded = BodyControl->ReleaseControl(BodyHandles.FindRef(Label));
		break;
	case EHMBodyTestAction::SetPriority:
		Record.bSucceeded = BodyControl->SetControlPriority(BodyHandles.FindRef(Label), Step.Body.Priority);
		break;
	case EHMBodyTestAction::DestroyRequester:
		{
			AActor* Requester = BodyRequesters.FindRef(Label);
			Record.bSucceeded = IsValid(Requester) && Requester->Destroy();
			break;
		}
	case EHMBodyTestAction::CancelAll:
		BodyControl->CancelAll();
		Record.bSucceeded = true;
		break;
	case EHMBodyTestAction::None:
		break;
	}
	const FString Answer = IsRequest(Step.BodyAction) ? NameOf(Record.Result) : FString(Record.bSucceeded ? TEXT("atendido") : TEXT("recusado"));
	AddEvent(BodyControlEvent, FString::Printf(TEXT("%s %s: %s"), *NameOf(Record.Action), Label.IsNone() ? TEXT("(todos)") : *Label.ToString(), *Answer));
}

void UHMTestRunnerSubsystem::RecordBodyControls(const FHMFrameSample& Sample)
{
	const UHMBodyControlComponent* BodyControl = PawnBodyControl.Get();
	if (BodyControl && Telemetry && Telemetry->IsRecording())
	{
		FHMBodyControlSample& Entry = BodySamples.AddDefaulted_GetRef();
		Entry.Time = Sample.Time;
		Entry.Controls.Append(BodyControl->GetAllControls());
	}
}

void UHMTestRunnerSubsystem::ReleaseBodyControls()
{
	if (Telemetry && BodySampleHandle.IsValid())
	{
		Telemetry->OnSample.Remove(BodySampleHandle);
	}
	BodySampleHandle.Reset();
	const UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown)
	{
		UHMBodyControlComponent* BodyControl = PawnBodyControl.Get();
		if (BodyControl && !BodyHandles.IsEmpty())
		{
			BodyControl->CancelAll();
		}
		for (const TPair<FName, TObjectPtr<AActor>>& Requester : BodyRequesters)
		{
			if (IsValid(Requester.Value))
			{
				Requester.Value->Destroy();
			}
		}
	}
	BodyRequesters.Reset();
	BodyHandles.Reset();
}

void UHMTestRunnerSubsystem::BeginMoveTo(const FHMTestStep& Step)
{
	const AActor* Actor = Pawn.Get();
	UHMLocomotionComponent* Locomotion = PawnLocomotion.Get();
	FHMPreciseMoveRequest Request;
	const double Yaw = Actor->GetActorRotation().Yaw;
	Request.Location = FVector2D(Actor->GetActorLocation()) + Step.MoveOffset.GetRotated(Yaw);
	Request.Yaw = FRotator::NormalizeAxis(Yaw + Step.MoveYaw);
	if (!Locomotion || !Locomotion->MoveTo(Request))
	{
		Result.Anomalies.Add(FString::Printf(TEXT("O deslocamento preciso do passo %s foi recusado."), *Step.Label.ToString()));
	}
}

void UHMTestRunnerSubsystem::ApplyStep(const FHMTestStep& Step)
{
	using namespace HumanMotion::TestRunnerPrivate;

	ApplyControlRotation();
	if (Step.Move.IsNearlyZero())
	{
		Release(InputProfile->MoveAction);
	}
	else
	{
		const double Duration = StepPaces[StepIndex].Duration;
		const double Progress = Duration > 0.0 ? FMath::Clamp(StepTime / Duration, 0.0, 1.0) : 1.0;
		Hold(InputProfile->MoveAction, FInputActionValue(Step.Move * FMath::Lerp(Step.InputScale.X, Step.InputScale.Y, Progress)));
	}

	// O estado real do agachamento é visível; os demais só existem dentro do personagem e são contados a partir do
	// estado conhecido em que ele nasceu.
	const ACharacter* Character = Cast<ACharacter>(Pawn.Get());
	const bool bCrouchObservable = Character && InputProfile->Crouch.Action && InputProfile->Crouch.Behavior == EHMButtonBehavior::Toggle;
	if (bCrouchObservable)
	{
		bCrouching = Character->IsCrouched();
		if (bCrouching != Step.bCrouch && CrouchAttempts == MaxCrouchAttempts && StepTime >= NextCrouchAttempt)
		{
			Result.Anomalies.Add(FString::Printf(TEXT("Agachar não obteve resposta após %d toques no passo %s."), MaxCrouchAttempts, *Step.Label.ToString()));
			++CrouchAttempts;
		}
	}
	const bool bMayCrouch = !bCrouchObservable || (CrouchAttempts < MaxCrouchAttempts && StepTime >= NextCrouchAttempt);

	// Um comando por vez, saindo dos estados antigos antes de entrar nos novos: um personagem pode ignorar ou limpar uma
	// marcha ao mudar outra, e a ordem entre ações do mesmo frame não é definida.
	if (TickIndex < LastButtonTick + MinTicksBetweenPresses)
	{
		return;
	}
	struct FChange
	{
		const FHMButtonBinding& Binding;
		bool& bCurrent;
		bool bDesired;
		bool bAllowed;
	};
	const FChange Changes[] =
	{
		{ InputProfile->Walk, bWalking, Step.bWalk, true },
		{ InputProfile->Sprint, bSprinting, Step.bSprint, true },
		{ InputProfile->Crouch, bCrouching, Step.bCrouch, bMayCrouch },
	};
	for (const bool bEntering : { false, true })
	{
		for (const FChange& Change : Changes)
		{
			if (!Change.bAllowed || !Change.Binding.Action || Change.bDesired != bEntering || Change.bCurrent == Change.bDesired)
			{
				continue;
			}
			SetButton(Change.Binding, Change.bCurrent, Change.bDesired);
			if (&Change.bCurrent == &bCrouching)
			{
				++CrouchAttempts;
				NextCrouchAttempt = StepTime + CrouchRetrySeconds;
			}
			return;
		}
	}
}

void UHMTestRunnerSubsystem::BeginFinishing()
{
	using namespace HumanMotion::TestRunnerPrivate;

	AddEvent(StepEvent, FinishingLabel);
	if (!PreviousMove.IsNearlyZero())
	{
		AddEvent(HumanMotion::Events::InputRelease, FinishingLabel);
	}
	PreviousMove = FVector2D::ZeroVector;

	PendingTaps.Reset();
	const TArray<TObjectPtr<const UInputAction>> Held = HeldActions;
	for (const TObjectPtr<const UInputAction>& Action : Held)
	{
		// Strafe é a condição do teste, não uma entrada do passo: mudá-lo giraria o corpo durante a medição da parada.
		if (Action.Get() != InputProfile->Strafe.Action.Get())
		{
			Release(Action);
		}
	}
	bSprinting = false;

	Phase = EPhase::Finishing;
	PhaseTime = 0.0;
	StoppedTime = 0.0;
}

void UHMTestRunnerSubsystem::TickFinishing(const float DeltaTime)
{
	using namespace HumanMotion::TestRunnerPrivate;

	PhaseTime += DeltaTime;
	ApplyControlRotation();

	double Speed = Pawn->GetVelocity().Size();
	if (Telemetry && Telemetry->IsRecording() && Telemetry->HasSample())
	{
		// Nem todo sistema de movimento preenche a velocidade do ator; a telemetria a obtém também do deslocamento.
		Speed = FMath::Max(Speed, Telemetry->GetLatestSample().HorizontalSpeed);
	}
	StoppedTime = Speed < StopSpeed ? StoppedTime + DeltaTime : 0.0;
	if (StoppedTime >= StopHoldSeconds || PhaseTime >= MaxStopSeconds)
	{
		Finish();
	}
}

void UHMTestRunnerSubsystem::Finish()
{
	if (!Telemetry || ActiveOptions.TelemetryLevel == EHMTelemetryLevel::Off)
	{
		Conclude(EHMExecutionStatus::Executed, TEXT("Telemetria desligada: a entrada foi aplicada, mas nada foi medido."));
		return;
	}
	if (!Telemetry->IsRecording())
	{
		Conclude(EHMExecutionStatus::InfrastructureFailure, TEXT("A sessão de telemetria foi encerrada por outro sistema durante o teste."));
		return;
	}

	if (HandleHitch())
	{
		return;
	}
	if (InteractionDriver)
	{
		InteractionDriver->EndSession();
		Result.Anomalies.Append(InteractionDriver->GetAnomalies());
	}

	Result.Summary = Telemetry->EndSession(true);
	const TConstArrayView<FHMFrameSample> Samples = Telemetry->GetSamples();
	const TConstArrayView<FHMTelemetryEvent> Events = Telemetry->GetEvents();
	CollectAnomalies(Samples, Events);
	if (!Samples.ContainsByPredicate([](const FHMFrameSample& Sample) { return Sample.bValid; }))
	{
		Conclude(EHMExecutionStatus::InfrastructureFailure, FString::Printf(TEXT("Nenhuma amostra válida em %d frames."), Result.Summary.NumFrames));
		return;
	}

	const FHMTestObservation Observation{ Result.Summary, Samples, Events, *DeclaredInput, InputProfile, StepPaces,
		Telemetry->GetProceduralSamples(), BodySamples, BodyActions, InteractionDriver ? &InteractionDriver->GetObservation() : nullptr };
	TArray<FString> FunctionalFailures;
	TArray<FString> QualityFailures;
	TArray<FString> Skipped;
	FString CollectionFailure;
	bool bFunctionalUndecided = false;
	bool bOnlyKnownLimits = true;
	TArray<FString> Known;
	const UHMTestSettings* Settings = GetDefault<UHMTestSettings>();
	const FHMOriginalReference* Reference = Settings->OriginalReferences.FindByPredicate([this](const FHMOriginalReference& Entry) { return Entry.Test == Definition->Id; });
	for (const FHMTestDefinition::FCheck& Check : Definition->Checks)
	{
		const FHMCheckResult& Outcome = Result.Checks.Add_GetRef(Check(Observation));
		if (Outcome.bSkipped)
		{
			Skipped.Add(Outcome.Name);
			bFunctionalUndecided |= Outcome.bFunctional;
		}
		else if (!Outcome.bPassed && Outcome.bCollectionFailure)
		{
			CollectionFailure = Outcome.Observed;
		}
		else if (!Outcome.bPassed)
		{
			(Outcome.bFunctional ? FunctionalFailures : QualityFailures).Add(Outcome.Name);
			if (!Outcome.bFunctional)
			{
				const TOptional<double> Original = Reference ? Reference->Find(Outcome.Metric) : TOptional<double>();
				bOnlyKnownLimits &= Original.IsSet() && Outcome.Value <= Original.GetValue() * (1.0 + Settings->OriginalTolerance);
				if (Original.IsSet())
				{
					Known.Add(FString::Printf(TEXT("%s: %.1f no personagem original"), *Outcome.Name, Original.GetValue()));
				}
			}
		}
	}
	if (!CollectionFailure.IsEmpty())
	{
		Conclude(EHMExecutionStatus::InfrastructureFailure, FString::Printf(TEXT("Coleta inválida: %s"), *CollectionFailure));
		return;
	}

	Result.KnownLimitation = FString::Join(Known, TEXT("; "));

	TArray<FString> Messages;
	if (Skipped.Num() == Result.Checks.Num())
	{
		Result.Quality = EHMQualityStatus::NotEvaluated;
		Messages.Add(TEXT("Nenhuma verificação pôde ser decidida"));
	}
	else if (!FunctionalFailures.IsEmpty())
	{
		Result.Quality = EHMQualityStatus::FunctionalFailure;
	}
	else if (bFunctionalUndecided)
	{
		// Sem saber se funcionou não há o que aprovar. O que faltou vai em "Sem dado para decidir".
		Result.Quality = EHMQualityStatus::NotEvaluated;
	}
	else if (!QualityFailures.IsEmpty())
	{
		Result.Quality = bOnlyKnownLimits ? EHMQualityStatus::KnownLimitation : EHMQualityStatus::QualityConcern;
	}
	else
	{
		Result.Quality = EHMQualityStatus::Approved;
	}
	if (!FunctionalFailures.IsEmpty())
	{
		Messages.Add(FString::Printf(TEXT("Falha funcional: %s"), *FString::Join(FunctionalFailures, TEXT(", "))));
	}
	if (!QualityFailures.IsEmpty())
	{
		Messages.Add(FString::Printf(TEXT("Limite de qualidade excedido: %s"), *FString::Join(QualityFailures, TEXT(", "))));
	}
	if (!Skipped.IsEmpty())
	{
		Messages.Add(FString::Printf(TEXT("Sem dado para decidir: %s"), *FString::Join(Skipped, TEXT(", "))));
	}
	Conclude(EHMExecutionStatus::Executed, FString::Join(Messages, TEXT(". ")));
}

bool UHMTestRunnerSubsystem::HandleHitch()
{
	using namespace HumanMotion::TestRunnerPrivate;

	if (IsClockSynthetic())
	{
		// Um quadro longo aqui foi pedido.
		return false;
	}
	const TConstArrayView<FHMFrameSample> Samples = Telemetry->GetSamples();
	const FHMFrameSample* Hitch = Samples.IsEmpty() ? nullptr : Samples.FindByPredicate([&Samples](const FHMFrameSample& Sample)
	{
		return Sample.RealDeltaTime > HitchSeconds && Sample.Time > Samples[0].Time + HitchWarmupSeconds;
	});
	if (!Hitch)
	{
		return false;
	}

	const FString Reason = FString::Printf(TEXT("quadro de %.0f ms em %.2f s"), Hitch->RealDeltaTime * 1000.0, Hitch->Time);
	Telemetry->AddMetadata(TEXT("discardedAttempt"), Reason);
	const FHMSessionSummary Discarded = Telemetry->EndSession(true);
	// O que foi anotado pertence à tentativa que sai, e não ao resultado da próxima.
	const FString Noted = Result.Anomalies.IsEmpty() ? FString() : TEXT(". ") + FString::Join(Result.Anomalies, TEXT(" "));
	Result.DiscardedAttempts.Add(FString::Printf(TEXT("%s (sessão %s)%s"), *Reason, *Discarded.SessionId, *Noted));
	Result.Anomalies.Reset();

	const int32 NumAttempts = Result.DiscardedAttempts.Num();
	if (NumAttempts >= MaxAttempts)
	{
		Conclude(EHMExecutionStatus::InfrastructureFailure,
			FString::Printf(TEXT("A máquina engasgou em todas as %d tentativas; a última teve um %s."), NumAttempts, *Reason));
		return true;
	}
	UE_LOG(LogHumanMotionTest, Display, TEXT("%s: tentativa %d descartada por engasgo da máquina (%s). Repetindo."),
		*Result.Id.ToString(), NumAttempts, *Reason);
	ReleaseRun();
	BeginPreparing();
	return true;
}

void UHMTestRunnerSubsystem::CollectAnomalies(const TConstArrayView<FHMFrameSample> Samples, const TConstArrayView<FHMTelemetryEvent> Events)
{
	const FHMSessionSummary& Summary = Result.Summary;
	TArray<FString>& Anomalies = Result.Anomalies;
	if (Summary.NumInvalidFrames > 0)
	{
		Anomalies.Add(FString::Printf(TEXT("%d de %d frames inválidos."), Summary.NumInvalidFrames, Summary.NumFrames));
	}
	if (Samples.Num() < Summary.NumFrames)
	{
		Anomalies.Add(FString::Printf(TEXT("Só %d de %d frames foram guardados: as verificações não viram o restante."), Samples.Num(), Summary.NumFrames));
	}
	if (Summary.FootLeft.NumDiscontinuities > 0 || Summary.FootRight.NumDiscontinuities > 0)
	{
		Anomalies.Add(FString::Printf(TEXT("Descontinuidades nos pés: %d à esquerda, %d à direita."),
			Summary.FootLeft.NumDiscontinuities, Summary.FootRight.NumDiscontinuities));
	}
	if (!Summary.Montages.IsEmpty() && !EnumHasAnyFlags(Definition->Requires, EHMTestCapability::Traverse) && !ExpectsIdleBreaks())
	{
		const FString Names = FString::JoinBy(Summary.Montages, TEXT(", "), [](const FName Montage) { return Montage.ToString(); });
		Anomalies.Add(FString::Printf(TEXT("Montagem inesperada: %s."), *Names));
	}

	int32 NumHitches = 0;
	double WorstSeconds = 0.0;
	for (const FHMFrameSample& Sample : Samples)
	{
		if (!IsClockSynthetic() && Sample.RealDeltaTime > HumanMotion::TestRunnerPrivate::HitchSeconds)
		{
			++NumHitches;
			WorstSeconds = FMath::Max(WorstSeconds, Sample.RealDeltaTime);
		}
	}
	if (NumHitches > 0)
	{
		Anomalies.Add(FString::Printf(TEXT("%d frames acima de 100 ms (pior: %.0f ms)."), NumHitches, WorstSeconds * 1000.0));
	}

	for (const FHMTelemetryEvent& Event : Events)
	{
		if (Event.Name == HumanMotion::Events::Anomaly)
		{
			Anomalies.Add(FString::Printf(TEXT("%s (em %.2f s)"), *Event.Detail, Event.Time));
		}
	}
}

void UHMTestRunnerSubsystem::Fail(const EHMExecutionStatus Status, const FString& Message)
{
	if (bBenchmarkRequested)
	{
		AbortBenchmark(Status, Message);
	}
	else
	{
		Conclude(Status, Message);
	}
}

void UHMTestRunnerSubsystem::Conclude(const EHMExecutionStatus Status, const FString& Message)
{
	using namespace HumanMotion::TestRunnerPrivate;

	Result.Execution = Status;
	Result.Message = Message;
	ReleaseRun();
	SetHUDTestName(FText::GetEmpty());
	WriteResult();

	int32 NumPassed = 0;
	int32 NumSkipped = 0;
	for (const FHMCheckResult& Check : Result.Checks)
	{
		NumSkipped += Check.bSkipped ? 1 : 0;
		NumPassed += !Check.bSkipped && Check.bPassed ? 1 : 0;
	}
	UE_LOG(LogHumanMotionTest, Display, TEXT("%s [%s #%d]: %s, %s; %d de %d verificações aprovadas, %d sem dado, %d anomalias. %s"),
		*Result.Id.ToString(), *ActiveOptions.Configuration.ToString(), ActiveOptions.RunIndex, *NameOf(Result.Execution), *NameOf(Result.Quality),
		NumPassed, Result.Checks.Num(), NumSkipped, Result.Anomalies.Num(), *Result.Message);

	Definition = nullptr;
	Phase = EPhase::Idle;
	// Por último e com uma cópia: quem escuta pode iniciar o próximo teste daqui mesmo.
	const FHMTestResult Finished = Result;
	OnTestFinished.Broadcast(Finished);
}

void UHMTestRunnerSubsystem::ReleaseRun()
{
	ReleaseInput();
	if (InteractionDriver)
	{
		InteractionDriver->Release();
	}
	ReleaseBodyControls();
	if (Telemetry)
	{
		if (Telemetry->IsRecording())
		{
			// Uma sessão interrompida não descreve o teste: exportá-la produziria uma medição enganosa.
			Telemetry->ResetSession();
		}
		Telemetry->SetTelemetryLevel(EHMTelemetryLevel::Off);
	}
	// O personagem continua com o jogador: o perfil e a máscara do teste, ou da última troca feita por um passo, não são dele.
	const UWorld* World = GetWorld();
	UHMLocomotionComponent* Locomotion = PawnLocomotion.Get();
	if (Locomotion && Locomotion->HasBegunPlay() && World && !World->bIsTearingDown)
	{
		ApplyLocomotion(Locomotion, NAME_None, INDEX_NONE);
	}
	RestoreEnvironment();
	if (TearDownHandle.IsValid())
	{
		FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);
		TearDownHandle.Reset();
	}
}

void UHMTestRunnerSubsystem::RecordStart(const FString& Configuration, const int32 RunIndex) const
{
	const TSharedRef<FJsonObject> Fields = MakeShared<FJsonObject>();
	Fields->SetStringField(TEXT("id"), Result.Id.ToString());
	Fields->SetStringField(TEXT("configuration"), Configuration);
	Fields->SetNumberField(TEXT("runIndex"), RunIndex);
	FHMRunJournal::Get().Record(TEXT("started"), Fields);
}

void UHMTestRunnerSubsystem::WriteResult()
{
	using namespace HumanMotion::TestRunnerPrivate;

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), 1);
	Root->SetStringField(TEXT("id"), Result.Id.ToString());
	Root->SetStringField(TEXT("title"), Definition->Title);
	Root->SetStringField(TEXT("description"), Definition->Description);
	Root->SetStringField(TEXT("initialConditions"), Definition->InitialConditions);
	Root->SetStringField(TEXT("startMarker"), Definition->StartMarker.ToString());

	TArray<TSharedPtr<FJsonValue>> Inputs;
	for (const FHMTestStep& Step : Definition->Steps)
	{
		const TSharedRef<FJsonObject> Input = MakeShared<FJsonObject>();
		Input->SetStringField(TEXT("label"), Step.Label.ToString());
		Input->SetNumberField(TEXT("duration"), Step.Duration);
		Input->SetNumberField(TEXT("moveX"), Step.Move.X);
		Input->SetNumberField(TEXT("moveY"), Step.Move.Y);
		Input->SetNumberField(TEXT("controlYawRate"), Step.ControlYawRate);
		Input->SetBoolField(TEXT("walk"), Step.bWalk);
		Input->SetBoolField(TEXT("sprint"), Step.bSprint);
		Input->SetBoolField(TEXT("crouch"), Step.bCrouch);
		Input->SetBoolField(TEXT("jump"), Step.bJump);
		Input->SetBoolField(TEXT("traverse"), Step.bTraverse);
		// Só nos passos que os usam: a entrada dos demais testes continua escrita, e comparada, como sempre.
		if (!Step.InputScale.Equals(FVector2D(1.0, 1.0), 0.0))
		{
			Input->SetNumberField(TEXT("inputScaleStart"), Step.InputScale.X);
			Input->SetNumberField(TEXT("inputScaleEnd"), Step.InputScale.Y);
		}
		if (!Step.Profile.IsNone())
		{
			Input->SetStringField(TEXT("locomotionProfile"), Step.Profile.ToString());
		}
		if (Step.bMoveTo)
		{
			Input->SetNumberField(TEXT("moveToX"), Step.MoveOffset.X);
			Input->SetNumberField(TEXT("moveToY"), Step.MoveOffset.Y);
			Input->SetNumberField(TEXT("moveToYaw"), Step.MoveYaw);
		}
		if (Step.BodyAction != EHMBodyTestAction::None)
		{
			const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("action"), NameOf(Step.BodyAction));
			if (Step.BodyAction != EHMBodyTestAction::CancelAll)
			{
				Body->SetStringField(TEXT("label"), Step.Body.Label.ToString());
			}
			if (IsRequest(Step.BodyAction))
			{
				Body->SetStringField(TEXT("region"), NameOf(Step.Body.Region));
				Body->SetStringField(TEXT("mode"), NameOf(Step.Body.Mode));
				Body->SetNumberField(TEXT("weight"), Step.Body.Weight);
				Body->SetNumberField(TEXT("blendInTime"), Step.Body.BlendInTime);
				Body->SetNumberField(TEXT("blendOutTime"), Step.Body.BlendOutTime);
			}
			if (Step.BodyAction != EHMBodyTestAction::CancelAll && Step.BodyAction != EHMBodyTestAction::Release
				&& Step.BodyAction != EHMBodyTestAction::DestroyRequester)
			{
				Body->SetNumberField(TEXT("priority"), Step.Body.Priority);
			}
			Input->SetObjectField(TEXT("bodyControl"), Body);
		}
		if (!Step.Marker.IsNone())
		{
			Input->SetStringField(TEXT("marker"), Step.Marker.ToString());
			Input->SetNumberField(TEXT("markerX"), Step.MarkerOffset.GetLocation().X);
			Input->SetNumberField(TEXT("markerY"), Step.MarkerOffset.GetLocation().Y);
			Input->SetNumberField(TEXT("markerZ"), Step.MarkerOffset.GetLocation().Z);
			Input->SetNumberField(TEXT("markerYaw"), Step.MarkerOffset.Rotator().Yaw);
		}
		if (Step.Until != EHMStepEnd::Duration)
		{
			Input->SetStringField(TEXT("until"), Step.Until == EHMStepEnd::InteractionState ? NameOf(Step.UntilState) : NameOf(Step.Until));
		}
		if (!Step.Interaction.IsEmpty())
		{
			TArray<TSharedPtr<FJsonValue>> Actions;
			for (const FHMInteractionTestStep& Action : Step.Interaction)
			{
				Actions.Add(MakeShared<FJsonValueObject>(UHMInteractionTestDriver::Describe(Action)));
			}
			Input->SetArrayField(TEXT("interaction"), MoveTemp(Actions));
		}
		Inputs.Add(MakeShared<FJsonValueObject>(Input));
	}
	Root->SetArrayField(TEXT("inputs"), MoveTemp(Inputs));
	Root->SetNumberField(TEXT("duration"), Definition->GetDuration());
	Root->SetStringField(TEXT("expected"), Definition->Expected);

	Root->SetStringField(TEXT("configuration"), ActiveOptions.Configuration.ToString());
	Root->SetNumberField(TEXT("runIndex"), ActiveOptions.RunIndex);
	Root->SetField(TEXT("pawnClass"), TextOrNull(CurrentPawnClass ? CurrentPawnClass->GetPathName() : FString()));
	Root->SetStringField(TEXT("telemetryLevel"), NameOf(ActiveOptions.TelemetryLevel));
	if (IsClockSynthetic())
	{
		double Cycle = 0.0;
		float Longest = 0.0f;
		for (const float Seconds : ActiveOptions.FrameTimes)
		{
			Cycle += Seconds;
			Longest = FMath::Max(Longest, Seconds);
		}
		// Sem maxFps: quem compara resultados não pode confundir este com um em tempo real.
		const TSharedRef<FJsonObject> Clock = MakeShared<FJsonObject>();
		Clock->SetStringField(TEXT("kind"), TEXT("synthetic"));
		Clock->SetNumberField(TEXT("framesPerSecond"), ActiveOptions.FrameTimes.Num() / Cycle);
		Clock->SetNumberField(TEXT("longestFrame"), Longest);
		Clock->SetNumberField(TEXT("patternLength"), ActiveOptions.FrameTimes.Num());
		Root->SetObjectField(TEXT("clock"), Clock);
	}
	else
	{
		Root->SetNumberField(TEXT("maxFps"), ActiveOptions.MaxFPS);
	}
	Root->SetBoolField(TEXT("strafe"), Definition->bStrafe);
	WriteLocomotion(AppliedLocomotion, *Root);
	if (AppliedLocomotion.bPresent && DeclaredInput)
	{
		// As velocidades com que as verificações julgaram este resultado. cm/s.
		const TSharedRef<FJsonObject> Speeds = MakeShared<FJsonObject>();
		Speeds->SetNumberField(TEXT("walk"), DeclaredInput->WalkSpeed);
		Speeds->SetNumberField(TEXT("run"), DeclaredInput->RunSpeed);
		Speeds->SetNumberField(TEXT("sprint"), DeclaredInput->SprintSpeed);
		Speeds->SetNumberField(TEXT("strafeRun"), DeclaredInput->StrafeRunSpeed);
		Speeds->SetNumberField(TEXT("backwardRun"), DeclaredInput->BackwardRunSpeed);
		Root->SetObjectField(TEXT("declaredSpeeds"), Speeds);

		// "inputs" é a definição, igual em todas as configurações; aqui está o que cada passo durou nesta.
		TArray<TSharedPtr<FJsonValue>> Paces;
		for (const FHMStepPace& Pace : StepPaces)
		{
			const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("label"), Pace.Label.ToString());
			Item->SetNumberField(TEXT("declaredSpeed"), Pace.DeclaredSpeed);
			Item->SetNumberField(TEXT("duration"), Pace.Duration);
			Paces.Add(MakeShared<FJsonValueObject>(Item));
		}
		Root->SetArrayField(TEXT("paces"), MoveTemp(Paces));
	}
	if (!BodyActions.IsEmpty())
	{
		TArray<TSharedPtr<FJsonValue>> Actions;
		for (const FHMBodyActionRecord& Record : BodyActions)
		{
			const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("step"), Record.Step.ToString());
			Item->SetStringField(TEXT("action"), NameOf(Record.Action));
			Item->SetField(TEXT("label"), TextOrNull(Record.Label.IsNone() ? FString() : Record.Label.ToString()));
			Item->SetField(TEXT("result"), TextOrNull(IsRequest(Record.Action) ? NameOf(Record.Result) : FString()));
			Item->SetBoolField(TEXT("succeeded"), Record.bSucceeded);
			Actions.Add(MakeShared<FJsonValueObject>(Item));
		}
		Root->SetArrayField(TEXT("bodyActions"), MoveTemp(Actions));
	}
	if (InteractionDriver)
	{
		InteractionDriver->WriteEvidence(*Root, Result.Summary.OutputDirectory);
	}

	Root->SetStringField(TEXT("execution"), NameOf(Result.Execution));
	Root->SetStringField(TEXT("quality"), NameOf(Result.Quality));
	Root->SetStringField(TEXT("message"), Result.Message);
	Root->SetStringField(TEXT("knownLimitation"), Result.KnownLimitation);

	TArray<TSharedPtr<FJsonValue>> Checks;
	for (const FHMCheckResult& Check : Result.Checks)
	{
		const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("name"), Check.Name);
		Item->SetBoolField(TEXT("functional"), Check.bFunctional);
		Item->SetBoolField(TEXT("passed"), Check.bPassed);
		Item->SetBoolField(TEXT("skipped"), Check.bSkipped);
		Item->SetStringField(TEXT("expected"), Check.Expected);
		Item->SetStringField(TEXT("observed"), Check.Observed);
		if (!Check.Metric.IsNone() && !Check.bSkipped)
		{
			Item->SetStringField(TEXT("metric"), Check.Metric.ToString());
			Item->SetNumberField(TEXT("value"), Check.Value);
		}
		Checks.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("checks"), MoveTemp(Checks));
	Root->SetArrayField(TEXT("anomalies"), ToJsonArray(Result.Anomalies));
	Root->SetArrayField(TEXT("discardedAttempts"), ToJsonArray(Result.DiscardedAttempts));

	if (Result.Summary.SessionId.IsEmpty())
	{
		Root->SetField(TEXT("summary"), MakeShared<FJsonValueNull>());
	}
	else
	{
		Root->SetObjectField(TEXT("summary"), HumanMotion::Json::ToJson(Result.Summary));
	}
	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetField(TEXT("sessionDirectory"), TextOrNull(Result.Summary.OutputDirectory));
	Root->SetObjectField(TEXT("evidence"), Evidence);
	// O nome do arquivo se repete entre execuções: sem isto, um resultado antigo passaria por atual.
	Root->SetStringField(TEXT("recordedAt"), FDateTime::UtcNow().ToIso8601());
	Root->SetNumberField(TEXT("processId"), FPlatformProcess::GetCurrentProcessId());
	Root->SetObjectField(TEXT("build"), FHMRunJournal::DescribeBuild());

	// Antes do arquivo próprio, que é substituído a cada repetição: o diário guarda todas.
	FHMRunJournal::Get().Record(TEXT("finished"), Root);

	const FString Configuration = FPaths::MakeValidFileName(ActiveOptions.Configuration.ToString(), TEXT('_'));
	const FString FilePath = FHMTelemetryExporter::GetOutputDirectory(*ActiveOptions.OutputSubfolder) / Configuration
		/ FString::Printf(TEXT("%s_run%d.json"), *Result.Id.ToString(), ActiveOptions.RunIndex);
	if (HumanMotion::Json::SaveAtomically(HumanMotion::Json::ToString(Root), FilePath))
	{
		Result.ResultFile = FilePath;
	}
	else
	{
		UE_LOG(LogHumanMotionTest, Error, TEXT("O resultado de %s não pôde ser gravado em %s."), *Result.Id.ToString(), *FilePath);
	}
}

void UHMTestRunnerSubsystem::AddEvent(const FName EventName, const FString& Detail) const
{
	if (Telemetry && Telemetry->IsRecording())
	{
		Telemetry->AddEvent(EventName, Detail);
	}
}

void UHMTestRunnerSubsystem::SetHUDTestName(const FText& Name) const
{
	const AHMLabDirector* Director = AHMLabDirector::Get(this);
	if (UHMDebugHUDWidget* HUD = Director ? Director->GetHUD() : nullptr)
	{
		HUD->TestName = Name;
	}
}

// --- Entrada ---

UEnhancedInputLocalPlayerSubsystem* UHMTestRunnerSubsystem::GetInputSubsystem() const
{
	const APlayerController* Player = Controller.Get();
	return Player ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer()) : nullptr;
}

void UHMTestRunnerSubsystem::Hold(const UInputAction* Action, const FInputActionValue& Value)
{
	UEnhancedInputLocalPlayerSubsystem* Input = GetInputSubsystem();
	if (Action && Input)
	{
		Input->UpdateValueOfContinuousInputInjectionForAction(Action, Value);
		HeldActions.AddUnique(Action);
	}
}

void UHMTestRunnerSubsystem::Release(const UInputAction* Action)
{
	if (!Action || HeldActions.Remove(Action) == 0)
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Input = GetInputSubsystem())
	{
		Input->StopContinuousInputInjectionForAction(Action);
	}
	LastPressTick.Add(Action, TickIndex);
}

void UHMTestRunnerSubsystem::Tap(const UInputAction* Action)
{
	using namespace HumanMotion::TestRunnerPrivate;

	UEnhancedInputLocalPlayerSubsystem* Input = GetInputSubsystem();
	if (!Action || !Input)
	{
		return;
	}
	if (HeldActions.Contains(Action))
	{
		// Já pressionada: um toque não produziria nova pressão.
		Result.Anomalies.Add(FString::Printf(TEXT("Toque em %s ignorado: a ação já estava pressionada."), *Action->GetName()));
		return;
	}
	const uint64* LastPress = LastPressTick.Find(Action);
	if (LastPress && TickIndex < *LastPress + MinTicksBetweenPresses)
	{
		PendingTaps.AddUnique(Action);
		return;
	}
	Input->InjectInputForAction(Action, FInputActionValue(true), {}, {});
	LastPressTick.Add(Action, TickIndex);
}

void UHMTestRunnerSubsystem::FlushTaps()
{
	if (PendingTaps.IsEmpty())
	{
		return;
	}
	const TArray<TWeakObjectPtr<const UInputAction>> Queued = MoveTemp(PendingTaps);
	PendingTaps.Reset();
	for (const TWeakObjectPtr<const UInputAction>& Action : Queued)
	{
		Tap(Action.Get());
	}
}

void UHMTestRunnerSubsystem::SetButton(const FHMButtonBinding& Binding, bool& bCurrent, const bool bDesired)
{
	if (!Binding.Action || bCurrent == bDesired)
	{
		return;
	}
	if (Binding.Behavior == EHMButtonBehavior::Toggle)
	{
		Tap(Binding.Action);
	}
	else if (bDesired)
	{
		Hold(Binding.Action, FInputActionValue(true));
	}
	else
	{
		Release(Binding.Action);
	}
	bCurrent = bDesired;
	LastButtonTick = TickIndex;
}

void UHMTestRunnerSubsystem::ReleaseInput()
{
	const TArray<TObjectPtr<const UInputAction>> Held = HeldActions;
	for (const TObjectPtr<const UInputAction>& Action : Held)
	{
		Release(Action);
	}
	HeldActions.Reset();
	PendingTaps.Reset();
}

// --- Ambiente ---

void UHMTestRunnerSubsystem::OverrideConsoleVariable(const TCHAR* Name, const FString& Value)
{
	IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
	if (!Variable)
	{
		UE_LOG(LogHumanMotionTest, Warning, TEXT("A variável de console %s não existe; o valor %s não foi aplicado."), Name, *Value);
		return;
	}

	FSavedConsoleVariable& Saved = SavedConsoleVariables.AddDefaulted_GetRef();
	Saved.Name = Name;
	Saved.Value = Variable->GetString();
	// Uma camada temporária deixa intactas as prioridades de baixo. Acima dela só resta substituir o valor no lugar.
	Saved.bLayered = (static_cast<uint32>(Variable->GetFlags()) & ECVF_SetByMask) < static_cast<uint32>(ECVF_SetByTemp);
	if (Saved.bLayered)
	{
		Variable->Set(*Value, ECVF_SetByTemp, FName(HumanMotion::TestRunnerPrivate::ConsoleTag));
	}
	else
	{
		Variable->SetWithCurrentPriority(*Value);
	}
}

void UHMTestRunnerSubsystem::SetFrameRateLimit(const float MaxFPS)
{
	OverrideConsoleVariable(TEXT("t.MaxFPS"), FString::SanitizeFloat(FMath::Max(MaxFPS, 0.0f)));
	if (MaxFPS > 0.0f || SavedFrameRateRange.IsSet())
	{
		return;
	}
	// Com t.MaxFPS em 0 o editor ainda se limita ao topo da faixa de suavização e, na bateria, a 60 Hz.
	SavedFrameRateRange = GEngine->SmoothedFrameRateRange;
	GEngine->SmoothedFrameRateRange = FFloatRange::All();
	bSavedForceDisableSmoothing = GEngine->bForceDisableFrameRateSmoothing;
	GEngine->bForceDisableFrameRateSmoothing = true;
	OverrideConsoleVariable(TEXT("r.DontLimitOnBattery"), TEXT("1"));
}

void UHMTestRunnerSubsystem::DisableThrottling()
{
	if (GEditor && !ThrottleHandle.IsValid())
	{
		// Sem foco, o editor cairia para 3 quadros por segundo.
		ThrottleHandle = GEditor->ShouldDisableCPUThrottlingDelegates.Add_GetRef(
			UEditorEngine::FShouldDisableCPUThrottling::CreateLambda([]() { return true; })).GetHandle();
	}
}

void UHMTestRunnerSubsystem::RestoreEnvironment()
{
	for (int32 Index = SavedConsoleVariables.Num() - 1; Index >= 0; --Index)
	{
		const FSavedConsoleVariable& Saved = SavedConsoleVariables[Index];
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Saved.Name);
		if (!Variable)
		{
			continue;
		}
		if (Saved.bLayered)
		{
			Variable->Unset(ECVF_SetByTemp, FName(HumanMotion::TestRunnerPrivate::ConsoleTag));
		}
		else
		{
			Variable->SetWithCurrentPriority(*Saved.Value);
		}
		if (Variable->GetString() != Saved.Value)
		{
			// Também acontece se alguém mudou a variável pelo console durante a execução: nesse caso a escolha é dele.
			UE_LOG(LogHumanMotionTest, Warning, TEXT("%s ficou em %s; antes da execução era %s."), *Saved.Name, *Variable->GetString(), *Saved.Value);
		}
	}
	SavedConsoleVariables.Reset();

	UHMSyntheticTimeStep::Uninstall();
	if (SavedFrameRateRange.IsSet() && GEngine)
	{
		GEngine->SmoothedFrameRateRange = SavedFrameRateRange.GetValue();
		GEngine->bForceDisableFrameRateSmoothing = bSavedForceDisableSmoothing;
	}
	SavedFrameRateRange.Reset();

	if (ThrottleHandle.IsValid() && GEditor)
	{
		const FDelegateHandle Handle = ThrottleHandle;
		const int32 Index = GEditor->ShouldDisableCPUThrottlingDelegates.IndexOfByPredicate(
			[Handle](const UEditorEngine::FShouldDisableCPUThrottling& Delegate) { return Delegate.GetHandle() == Handle; });
		if (Index != INDEX_NONE)
		{
			GEditor->ShouldDisableCPUThrottlingDelegates.RemoveAtSwap(Index);
		}
	}
	ThrottleHandle.Reset();
}

// --- Benchmark ---

void UHMTestRunnerSubsystem::BeginBenchmark()
{
	using namespace HumanMotion::TestRunnerPrivate;

	const int32 NumArms = ActiveBenchmark.Arms.Num();
	BenchmarkWarnings.Reset();
	TelemetryCosts.Reset();
	ArmPositions.Init(INDEX_NONE, ActiveBenchmark.Blocks * NumArms);
	AppliedArms.Init(FAppliedArm(), NumArms);
	BlockIndex = 0;
	OrderIndex = 0;
	bWaitingForPawn = false;
	bMeasuring = false;
	bWritingBenchmark = false;

	SavedHUDMode.Reset();
	const AHMLabDirector* Director = AHMLabDirector::Get(this);
	if (const UHMDebugHUDWidget* HUD = Director ? Director->GetHUD() : nullptr)
	{
		SavedHUDMode = HUD->GetMode();
	}
	if (Director && Director->GetComparisonPawn())
	{
		AddBenchmarkWarning(TEXT("O personagem de comparação do laboratório está em cena: ele entra no custo de todas as configurações e não na contagem de personagens."));
	}

	EnsureTelemetryHost();
	SetFrameRateLimit(0.0f);
	OverrideConsoleVariable(TEXT("r.VSync"), TEXT("0"));
	OverrideConsoleVariable(TEXT("r.VSyncEditor"), TEXT("0"));

	const float TimeDilation = GetWorld()->GetWorldSettings()->GetEffectiveTimeDilation();
	BenchmarkTimeDilation = TimeDilation;
	if (!FMath::IsNearlyEqual(TimeDilation, 1.0f))
	{
		AddBenchmarkWarning(FString::Printf(TEXT("Tempo dilatado (%.2f): os resultados não valem como medida de desempenho."), TimeDilation));
	}

	Recorder = MakeShared<FHMPerformanceRecorder>();
	// Reservado de uma vez: realocar durante a medição custaria tempo justamente nos frames medidos.
	const int32 ExpectedFrames = ActiveBenchmark.Blocks * NumArms * (ActiveBenchmark.FramesPerArm + 2);
	Recorder->Reserve(ExpectedFrames);
	TelemetryCosts.Reserve(ExpectedFrames);
	GEngine->AddPerformanceDataConsumer(Recorder);

	const bool bInteraction = ActiveBenchmark.Arms.ContainsByPredicate([](const FHMBenchmarkArm& Arm)
	{
		return Arm.InteractionLoad != EHMInteractionLoad::Unchanged || !Arm.ReachStyle.IsNone();
	});
	InteractionLoad = bInteraction ? MakeShared<FHMInteractionLoad>() : TSharedPtr<FHMInteractionLoad>();

	Phase = EPhase::Benchmarking;
	PhaseTime = 0.0;
	ArmRandom.Initialize(ActiveBenchmark.Seed);
	ShuffleArms();
	ApplyArm();
}

void UHMTestRunnerSubsystem::ShuffleArms()
{
	const int32 NumArms = ActiveBenchmark.Arms.Num();
	ArmOrder.SetNum(NumArms);
	for (int32 Index = 0; Index < NumArms; ++Index)
	{
		ArmOrder[Index] = Index;
	}
	for (int32 Index = NumArms - 1; Index > 0; --Index)
	{
		ArmOrder.Swap(Index, ArmRandom.RandRange(0, Index));
	}
	for (int32 Position = 0; Position < NumArms; ++Position)
	{
		ArmPositions[BlockIndex * NumArms + ArmOrder[Position]] = Position;
	}
}

void UHMTestRunnerSubsystem::ApplyArm()
{
	using namespace HumanMotion::TestRunnerPrivate;

	const FHMBenchmarkArm& Arm = ActiveBenchmark.Arms[ArmOrder[OrderIndex]];
	bMeasuring = false;
	ArmFrames = 0;
	ArmCorrections = 0;
	FacingWait = 0.0;
	// O primeiro personagem acabou de nascer parado, como os que são trocados.
	const bool bFirstArm = BlockIndex == 0 && OrderIndex == 0;
	ArmSettle = bFirstArm ? ActiveBenchmark.RespawnSettleSeconds : 0.0;

	// Com mais de um personagem, só parte das configurações nasceria de novo: elas seriam medidas sempre no mesmo setor do
	// círculo e com a mesma idade, e as outras não. Todas passam então pela mesma preparação.
	const bool bMixedPawns = ActiveBenchmark.Arms.ContainsByPredicate([this](const FHMBenchmarkArm& Other)
	{
		return Other.PawnClass.Get() != ActiveBenchmark.Arms[0].PawnClass.Get();
	});
	// Perfis diferentes correm em velocidades diferentes; todas as configurações esperam a sua se estabilizar.
	const bool bMixedLocomotion = ActiveBenchmark.Arms.ContainsByPredicate([this](const FHMBenchmarkArm& Other)
	{
		return Other.LocomotionProfile != ActiveBenchmark.Arms[0].LocomotionProfile || Other.FeatureMask != ActiveBenchmark.Arms[0].FeatureMask;
	});
	if (bMixedLocomotion || InteractionLoad)
	{
		ArmSettle = ActiveBenchmark.RespawnSettleSeconds;
	}
	if (Arm.PawnClass.Get() != CurrentPawnClass.Get() || (bMixedPawns && !bFirstArm))
	{
		FString Error;
		if (!EnsurePawn(Arm.PawnClass, Error) || !SpawnCopies(Error))
		{
			AbortBenchmark(EHMExecutionStatus::Blocked, FString::Printf(TEXT("Configuração %s: %s"), *Arm.Name.ToString(), *Error));
			return;
		}
		ArmSettle = ActiveBenchmark.RespawnSettleSeconds;
		bWaitingForPawn = true;
		WaitStart = FPlatformTime::Seconds();
		return;
	}
	// Quem toca começa sempre do mesmo lugar: sem isto, só o primeiro bloco teria a aproximação e o planejamento dela.
	if (GetDistanceFromStart() > MaxCircleDrift || Arm.InteractionLoad == EHMInteractionLoad::Reaching)
	{
		if (!PlaceAtStart() || !PlaceCopies())
		{
			AbortBenchmark(EHMExecutionStatus::Blocked, TEXT("O personagem saiu da área livre e não pôde voltar ao marcador."));
			return;
		}
		ArmSettle = ActiveBenchmark.RespawnSettleSeconds;
	}
	ConfigureArm(Arm);
}

bool UHMTestRunnerSubsystem::SpawnCopies(FString& OutError)
{
	using namespace HumanMotion::TestRunnerPrivate;

	DestroyCopies();
	UWorld* World = GetWorld();
	for (int32 Index = 1; Index < ActiveBenchmark.Characters; ++Index)
	{
		FActorSpawnParameters Parameters;
		Parameters.ObjectFlags |= RF_Transient;
		// O lugar definitivo vem de PlaceCopies, que conhece a formação e confere se o personagem cabe.
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APawn* Copy = World->SpawnActor<APawn>(CurrentPawnClass, FTransform(StartTransform.Rotator(), StartTransform.GetLocation()), Parameters);
		if (!Copy)
		{
			OutError = FString::Printf(TEXT("A cópia %d de %s não pôde ser criada."), Index, *GetNameSafe(CurrentPawnClass));
			return false;
		}
		Copies.Add(Copy);
		// Sem controlador o personagem ignora a entrada de movimento. Nada acontece se a classe já criou o dela.
		Copy->SpawnDefaultController();
		if (!Copy->GetController())
		{
			OutError = FString::Printf(TEXT("A cópia %d de %s ficou sem controlador: a classe não indica um AIController."), Index, *GetNameSafe(CurrentPawnClass));
			return false;
		}
	}
	if (!PlaceCopies())
	{
		OutError = FString::Printf(TEXT("Os %d personagens não cabem em formação ao redor de %s."), ActiveBenchmark.Characters, *ActiveBenchmark.StartMarker.ToString());
		return false;
	}
	return true;
}

void UHMTestRunnerSubsystem::DestroyCopies()
{
	const UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown)
	{
		for (APawn* Copy : Copies)
		{
			if (IsValid(Copy))
			{
				// O controlador de IA sai junto: sem PlayerState, ele se destrói quando perde o personagem.
				Copy->Destroy();
			}
		}
	}
	Copies.Reset();
}

bool UHMTestRunnerSubsystem::PlaceCopies() const
{
	using namespace HumanMotion::TestRunnerPrivate;

	const FRotator Rotation = StartTransform.Rotator();
	for (int32 Index = 0; Index < Copies.Num(); ++Index)
	{
		APawn* Copy = Copies[Index];
		if (!IsValid(Copy))
		{
			return false;
		}
		// O lugar 0 é o do personagem do jogador, no marcador. Colunas alternadas à frente e atrás dele; fileiras à direita, para onde a curva vai.
		const int32 Place = Index + 1;
		const int32 Column = Place % CopiesPerRow;
		const double Side = Column % 2 == 1 ? 1.0 : -1.0;
		const FVector Offset(Side * ((Column + 1) / 2) * CopySpacing, (Place / CopiesPerRow) * CopySpacing, Copy->GetSimpleCollisionHalfHeight() + SpawnClearance);
		if (!Copy->TeleportTo(StartTransform.TransformPosition(Offset), Rotation, false, false))
		{
			return false;
		}
		if (UPawnMovementComponent* Movement = Copy->GetMovementComponent())
		{
			Movement->StopMovementImmediately();
		}
		if (UHMLocomotionComponent* Locomotion = Copy->FindComponentByClass<UHMLocomotionComponent>())
		{
			Locomotion->ResetDynamics();
		}
	}
	return true;
}

bool UHMTestRunnerSubsystem::AlignBenchmarkFacing(const float DeltaTime)
{
	using namespace HumanMotion::TestRunnerPrivate;

	// Um toque por vez: o personagem leva alguns quadros para mostrar o modo em que ficou.
	FacingTime += DeltaTime;
	if (FacingTime >= FacingRetrySeconds)
	{
		FacingTime = 0.0;
		bStrafing = IsFacingCamera(Pawn.Get(), bStrafing);
		SetButton(InputProfile->Strafe, bStrafing, ActiveBenchmark.bStrafe);
	}

	bool bAligned = IsFacingCamera(Pawn.Get(), ActiveBenchmark.bStrafe) == ActiveBenchmark.bStrafe;
	const AHMLabDirector* Director = AHMLabDirector::Get(this);
	for (APawn* Copy : Copies)
	{
		// As cópias não têm teclado: repetem o estado de entrada do jogador, como o personagem de comparação.
		if (IsValid(Copy) && Director && Pawn.IsValid())
		{
			AHMComparisonController::CopyVariables(*Pawn, *Copy, Director->GetMirroredVariables());
			bAligned &= IsFacingCamera(Copy, ActiveBenchmark.bStrafe) == ActiveBenchmark.bStrafe;
		}
	}
	return bAligned;
}

void UHMTestRunnerSubsystem::DriveCopies() const
{
	const FRotator Rotation(0.0, ControlYaw, 0.0);
	const FVector Direction = Rotation.Vector();
	for (APawn* Copy : Copies)
	{
		if (IsValid(Copy))
		{
			if (AController* CopyController = Copy->GetController())
			{
				CopyController->SetControlRotation(Rotation);
			}
			if (!InteractionLoad)
			{
				Copy->AddMovementInput(Direction);
			}
		}
	}
}

EHMTelemetryLevel UHMTestRunnerSubsystem::GetEffectiveLevel(const FHMBenchmarkArm& Arm) const
{
	const AHMLabDirector* Director = Arm.bHUD ? AHMLabDirector::Get(this) : nullptr;
	return Director && Director->GetHUD() ? FMath::Max(Arm.TelemetryLevel, EHMTelemetryLevel::Basic) : Arm.TelemetryLevel;
}

UHMCharacterTelemetryComponent* UHMTestRunnerSubsystem::GetArmTelemetry(const FHMBenchmarkArm& Arm) const
{
	if (UHMCharacterTelemetryComponent* Own = PawnTelemetry.Get())
	{
		return Own;
	}
	// Com o HUD visível quem coleta é o componente do diretor; ligar também o daqui contaria a coleta duas vezes.
	const AHMLabDirector* Director = Arm.bHUD ? AHMLabDirector::Get(this) : nullptr;
	if (Director && Director->GetHUD() && Director->GetTelemetry())
	{
		return Director->GetTelemetry();
	}
	return Telemetry;
}

bool UHMTestRunnerSubsystem::ConfigureArm(const FHMBenchmarkArm& Arm)
{
	bool bLocomotionApplied = ApplyLocomotion(PawnLocomotion.Get(), Arm.LocomotionProfile, Arm.FeatureMask);
	for (const APawn* Copy : Copies)
	{
		if (!IsValid(Copy))
		{
			continue;
		}
		bLocomotionApplied &= ApplyLocomotion(Copy->FindComponentByClass<UHMLocomotionComponent>(), Arm.LocomotionProfile, Arm.FeatureMask);
		// As cópias só andam: a coleta e o desenho delas custariam sem fazer parte do que se mede.
		if (UHMCharacterTelemetryComponent* CopyTelemetry = Copy->FindComponentByClass<UHMCharacterTelemetryComponent>())
		{
			CopyTelemetry->SetTelemetryLevel(EHMTelemetryLevel::Off);
		}
		if (UHMDebugDrawComponent* CopyDraw = Copy->FindComponentByClass<UHMDebugDrawComponent>())
		{
			CopyDraw->SetDrawEnabled(false);
		}
	}
	if (InteractionLoad)
	{
		TArray<APawn*> Subjects = { Pawn.Get() };
		Subjects.Append(Copies);
		// Os múltiplos da razão áurea se espalham por igual entre 0 e 1, com qualquer número de blocos.
		const double CyclePhase = FMath::Frac((BlockIndex + 1) * UE_DOUBLE_GOLDEN_RATIO);
		FString Error;
		if (!InteractionLoad->Apply(*GetWorld(), Subjects, StartTransform, Arm, ArmOrder[OrderIndex], CyclePhase, Error))
		{
			AbortBenchmark(EHMExecutionStatus::Blocked, FString::Printf(TEXT("Configuração %s: %s."), *Arm.Name.ToString(), *Error));
			return false;
		}
	}
	if (!bLocomotionApplied)
	{
		AbortBenchmark(EHMExecutionStatus::Blocked, FString::Printf(TEXT("A configuração %s pede o perfil de locomoção \"%s\" (máscara %d), que o personagem não tem."),
			*Arm.Name.ToString(), *Arm.LocomotionProfile.ToString(), Arm.FeatureMask));
		return false;
	}

	const AHMLabDirector* Director = AHMLabDirector::Get(this);
	UHMDebugHUDWidget* HUD = Director ? Director->GetHUD() : nullptr;
	// Antes da telemetria: enquanto visível, o HUD faz o diretor religar a coleta.
	if (HUD)
	{
		HUD->SetMode(Arm.bHUD ? EHMHUDMode::Full : EHMHUDMode::Hidden);
	}
	else if (Arm.bHUD)
	{
		AddBenchmarkWarning(FString::Printf(TEXT("%s: não há HUD neste mapa; a configuração foi medida sem ele."), *Arm.Name.ToString()));
	}

	if (UHMDebugDrawComponent* Draw = PawnDebugDraw.Get())
	{
		Draw->SetDrawEnabled(Arm.bDebugDraw);
	}
	else if (Arm.bDebugDraw)
	{
		AddBenchmarkWarning(FString::Printf(TEXT("%s: o personagem não tem componente de desenho técnico; a configuração foi medida sem ele."), *Arm.Name.ToString()));
	}

	const EHMTelemetryLevel Level = GetEffectiveLevel(Arm);
	if (Level != Arm.TelemetryLevel)
	{
		AddBenchmarkWarning(FString::Printf(TEXT("%s: o HUD exige coleta; a telemetria foi medida em %s."), *Arm.Name.ToString(),
			*HumanMotion::TestRunnerPrivate::NameOf(Level)));
	}
	if (Telemetry)
	{
		Telemetry->SetObservedActor(Pawn.Get());
	}
	UHMCharacterTelemetryComponent* Source = GetArmTelemetry(Arm);
	for (UHMCharacterTelemetryComponent* Component : { Telemetry.Get(), PawnTelemetry.Get(), Director ? Director->GetTelemetry() : nullptr })
	{
		if (Component && Component != Source)
		{
			Component->SetTelemetryLevel(EHMTelemetryLevel::Off);
		}
	}
	if (Source)
	{
		Source->SetTelemetryLevel(Level);
	}

	FAppliedArm& Applied = AppliedArms[ArmOrder[OrderIndex]];
	Applied.Level = Source ? Level : EHMTelemetryLevel::Off;
	Applied.bHUD = HUD && Arm.bHUD;
	Applied.bDebugDraw = PawnDebugDraw.IsValid() && Arm.bDebugDraw;
	Applied.Locomotion = ReadLocomotion(PawnLocomotion.Get());
	return true;
}

bool UHMTestRunnerSubsystem::IsArmApplied(const FHMBenchmarkArm& Arm) const
{
	const AHMLabDirector* Director = AHMLabDirector::Get(this);
	// Uma sequência de imagens grava em disco a cada quadro e fixa o passo de tempo; a dilatação muda a carga por quadro.
	if ((Director && Director->IsCapturingSequence())
		|| !FMath::IsNearlyEqual(GetWorld()->GetWorldSettings()->GetEffectiveTimeDilation(), BenchmarkTimeDilation))
	{
		return false;
	}
	if (PawnLocomotion.IsValid() && !IsLocomotionApplied(*PawnLocomotion, Arm.LocomotionProfile, Arm.FeatureMask))
	{
		return false;
	}
	if (InteractionLoad && !InteractionLoad->IsApplied())
	{
		return false;
	}
	for (const APawn* Copy : Copies)
	{
		const UHMLocomotionComponent* Locomotion = IsValid(Copy) ? Copy->FindComponentByClass<UHMLocomotionComponent>() : nullptr;
		if (!IsValid(Copy) || (Locomotion && !IsLocomotionApplied(*Locomotion, Arm.LocomotionProfile, Arm.FeatureMask)))
		{
			return false;
		}
	}
	const UHMCharacterTelemetryComponent* Source = GetArmTelemetry(Arm);
	if (!Source || Source->GetTelemetryLevel() != GetEffectiveLevel(Arm))
	{
		return false;
	}
	for (const UHMCharacterTelemetryComponent* Component : { Telemetry.Get(), PawnTelemetry.Get(), Director ? Director->GetTelemetry() : nullptr })
	{
		if (Component && Component != Source && Component->GetTelemetryLevel() != EHMTelemetryLevel::Off)
		{
			return false;
		}
	}
	const UHMDebugHUDWidget* HUD = Director ? Director->GetHUD() : nullptr;
	if (HUD && (HUD->GetMode() != EHMHUDMode::Hidden) != Arm.bHUD)
	{
		return false;
	}
	const UHMDebugDrawComponent* Draw = PawnDebugDraw.Get();
	return !Draw || Draw->IsDrawEnabled() == Arm.bDebugDraw;
}

void UHMTestRunnerSubsystem::TickBenchmark(const float DeltaTime)
{
	using namespace HumanMotion::TestRunnerPrivate;

	if (bWritingBenchmark)
	{
		if (BenchmarkTask.IsCompleted())
		{
			CompleteBenchmarkWrite();
		}
		return;
	}
	if (!IsPawnCurrent())
	{
		AbortBenchmark(EHMExecutionStatus::InfrastructureFailure, TEXT("O personagem foi destruído ou trocado durante o benchmark."));
		return;
	}

	const FHMBenchmarkArm& Arm = ActiveBenchmark.Arms[ArmOrder[OrderIndex]];
	if (bWaitingForPawn)
	{
		FString Reason;
		if (!IsPawnReady(Reason))
		{
			if (FPlatformTime::Seconds() - WaitStart > PawnReadyTimeout)
			{
				AbortBenchmark(EHMExecutionStatus::Blocked, FString::Printf(TEXT("Configuração %s: o personagem não ficou pronto em %.0f s: %s."),
					*Arm.Name.ToString(), PawnReadyTimeout, *Reason));
			}
			return;
		}
		bWaitingForPawn = false;
		if (!ConfigureArm(Arm))
		{
			return;
		}
	}

	bool bLoadReady = true;
	if (InteractionLoad)
	{
		// Antes de Advance, que lê os contadores deste quadro.
		if (bMeasuring)
		{
			InteractionLoad->RecordFrame(Recorder->GetFrames().Num());
		}
		FString Error;
		bLoadReady = InteractionLoad->Advance(DeltaTime, Error);
		if (!Error.IsEmpty())
		{
			AbortBenchmark(EHMExecutionStatus::Blocked, FString::Printf(TEXT("Configuração %s: %s."), *Arm.Name.ToString(), *Error));
			return;
		}
		ApplyControlRotation();
	}
	else
	{
		// Corrida circular: velocidade e curvatura constantes, para que a carga não dependa do instante medido.
		ControlYaw = FRotator::NormalizeAxis(ControlYaw + CircleYawRate * DeltaTime);
		ApplyControlRotation();
		Hold(InputProfile->MoveAction, FInputActionValue(FVector2D(0.0, 1.0)));
	}
	DriveCopies();

	const bool bApplied = IsArmApplied(Arm);
	if (bMeasuring)
	{
		if (!bApplied)
		{
			AbortBenchmark(EHMExecutionStatus::InfrastructureFailure,
				FString::Printf(TEXT("Personagens, perfil de locomoção, telemetria, HUD, visuais, velocidade do tempo ou captura de imagens mudaram durante a medição de %s."), *Arm.Name.ToString()));
			return;
		}
		RecordTelemetryCost();
		if (Recorder->GetFrames().Num() - ArmFirstFrame >= ActiveBenchmark.FramesPerArm)
		{
			AdvanceArm();
		}
		return;
	}

	if (!bApplied)
	{
		if (++ArmCorrections > MaxArmCorrections)
		{
			AbortBenchmark(EHMExecutionStatus::Blocked,
				FString::Printf(TEXT("A configuração %s não se mantém: outro sistema (visuais técnicos, gravação ou captura de imagens do laboratório?) interfere."), *Arm.Name.ToString()));
			return;
		}
		if (ConfigureArm(Arm))
		{
			ArmFrames = 0;
		}
		return;
	}
	ArmSettle -= DeltaTime;
	if (!AlignBenchmarkFacing(DeltaTime))
	{
		FacingWait += DeltaTime;
		if (FacingWait > MaxFacingSeconds)
		{
			AbortBenchmark(EHMExecutionStatus::Blocked, FString::Printf(TEXT("Configuração %s: os personagens não assumiram a orientação %s."),
				*Arm.Name.ToString(), ActiveBenchmark.bStrafe ? TEXT("pela câmera") : TEXT("pelo movimento")));
			return;
		}
		// A preparação recomeça do instante em que todos correm do mesmo jeito.
		ArmSettle = FMath::Max(ArmSettle, static_cast<double>(ActiveBenchmark.RespawnSettleSeconds));
		ArmFrames = 0;
		return;
	}
	if (!bLoadReady || ArmSettle > 0.0 || ArmFrames++ < ActiveBenchmark.SettleFrames)
	{
		return;
	}
	bMeasuring = true;
	ArmFirstFrame = Recorder->GetFrames().Num();
	Recorder->SetLabel(ArmOrder[OrderIndex], BlockIndex);
}

void UHMTestRunnerSubsystem::RecordTelemetryCost()
{
	// O gravador descreve sempre o frame anterior, e a coleta deste frame só acontece depois deste tick: o último custo
	// conhecido é o do mesmo frame que o gravador acabou de acrescentar.
	const UHMCharacterTelemetryComponent* Source = GetArmTelemetry(ActiveBenchmark.Arms[ArmOrder[OrderIndex]]);
	const bool bCollecting = Source && Source->GetTelemetryLevel() != EHMTelemetryLevel::Off;
	const int32 NumFrames = Recorder->GetFrames().Num();
	while (TelemetryCosts.Num() < NumFrames)
	{
		const bool bNewest = TelemetryCosts.Num() == NumFrames - 1;
		TelemetryCosts.Add(bNewest && bCollecting ? static_cast<double>(Source->GetLastCollectionCostMs()) : -1.0);
	}
}

void UHMTestRunnerSubsystem::AdvanceArm()
{
	Recorder->SetLabel(INDEX_NONE, INDEX_NONE);
	bMeasuring = false;
	if (++OrderIndex >= ArmOrder.Num())
	{
		OrderIndex = 0;
		if (++BlockIndex >= ActiveBenchmark.Blocks)
		{
			FinishBenchmark();
			return;
		}
		ShuffleArms();
	}
	ApplyArm();
}

void UHMTestRunnerSubsystem::AddBenchmarkWarning(const FString& Warning)
{
	// A mesma configuração se repete a cada bloco; um aviso basta.
	if (!BenchmarkWarnings.Contains(Warning))
	{
		BenchmarkWarnings.Add(Warning);
		UE_LOG(LogHumanMotionTest, Warning, TEXT("Benchmark: %s"), *Warning);
	}
}

FString UHMTestRunnerSubsystem::BuildBenchmarkInfo() const
{
	using namespace HumanMotion::TestRunnerPrivate;

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), 1);
	Root->SetStringField(TEXT("name"), ActiveBenchmark.Name);
	Root->SetNumberField(TEXT("seed"), ActiveBenchmark.Seed);
	Root->SetNumberField(TEXT("blocks"), ActiveBenchmark.Blocks);
	Root->SetNumberField(TEXT("framesPerArm"), ActiveBenchmark.FramesPerArm);
	Root->SetNumberField(TEXT("settleFrames"), ActiveBenchmark.SettleFrames);
	Root->SetNumberField(TEXT("characters"), ActiveBenchmark.Characters);

	TArray<TSharedPtr<FJsonValue>> Arms;
	for (int32 Index = 0; Index < ActiveBenchmark.Arms.Num(); ++Index)
	{
		const FHMBenchmarkArm& Arm = ActiveBenchmark.Arms[Index];
		const FAppliedArm Applied = AppliedArms.IsValidIndex(Index) ? AppliedArms[Index] : FAppliedArm();
		const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("name"), Arm.Name.ToString());
		Item->SetField(TEXT("pawnClass"), TextOrNull(Arm.PawnClass ? Arm.PawnClass->GetPathName() : FString()));
		// O que foi medido, não o que foi pedido: um HUD ausente ou um nível imposto por ele mudariam o sentido do custo.
		Item->SetStringField(TEXT("requestedTelemetryLevel"), NameOf(Arm.TelemetryLevel));
		Item->SetStringField(TEXT("telemetryLevel"), NameOf(Applied.Level));
		Item->SetBoolField(TEXT("debugDraw"), Applied.bDebugDraw);
		Item->SetBoolField(TEXT("hud"), Applied.bHUD);
		WriteLocomotion(Applied.Locomotion, *Item);
		if (InteractionLoad)
		{
			InteractionLoad->WriteArm(Index, Recorder->GetFrames(), *Item);
		}
		Arms.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("arms"), MoveTemp(Arms));

	const UWorld* World = GetWorld();
	FString Resolution;
	if (const UGameViewportClient* Viewport = World->GetGameViewport())
	{
		FVector2D Size = FVector2D::ZeroVector;
		Viewport->GetViewportSize(Size);
		Resolution = FString::Printf(TEXT("%dx%d"), FMath::RoundToInt32(Size.X), FMath::RoundToInt32(Size.Y));
	}
	const TSharedRef<FJsonObject> Environment = MakeShared<FJsonObject>();
	Environment->SetField(TEXT("cpu"), TextOrNull(FPlatformMisc::GetCPUBrand().TrimStartAndEnd()));
	Environment->SetField(TEXT("gpu"), TextOrNull(GRHIAdapterName.TrimStartAndEnd()));
	Environment->SetStringField(TEXT("engineVersion"), FEngineVersion::Current().ToString());
	Environment->SetStringField(TEXT("map"), GetMapName(World));
	Environment->SetField(TEXT("resolution"), TextOrNull(Resolution));
	Environment->SetStringField(TEXT("buildConfiguration"), LexToString(FApp::GetBuildConfiguration()));

	const TSharedRef<FJsonObject> Variables = MakeShared<FJsonObject>();
	for (const TCHAR* Name : { TEXT("t.MaxFPS"), TEXT("r.VSync"), TEXT("r.VSyncEditor"), TEXT("r.ScreenPercentage"),
		TEXT("sg.ResolutionQuality"), TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"),
		TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"),
		TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality") })
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		Variables->SetField(Name, TextOrNull(Variable ? Variable->GetString() : FString()));
	}
	Environment->SetObjectField(TEXT("consoleVariables"), Variables);
	Root->SetObjectField(TEXT("environment"), Environment);
	Root->SetArrayField(TEXT("warnings"), ToJsonArray(BenchmarkWarnings));
	return HumanMotion::Json::ToString(Root);
}

void UHMTestRunnerSubsystem::FinishBenchmark()
{
	using namespace HumanMotion::TestRunnerPrivate;

	// Antes de EndBenchmark: o ambiente que interessa é o da medição, não o restaurado.
	FString Info = BuildBenchmarkInfo();
	FBenchmarkRows Rows;
	for (const FHMBenchmarkArm& Arm : ActiveBenchmark.Arms)
	{
		FString Name = Arm.Name.ToString();
		for (const TCHAR* Reserved : { TEXT(","), TEXT("\""), TEXT("\n"), TEXT("\r") })
		{
			Name.ReplaceInline(Reserved, TEXT("_"));
		}
		Rows.ArmNames.Add(MoveTemp(Name));
	}
	Rows.ArmPositions = ArmPositions;
	Rows.Frames = Recorder->GetFrames();
	Rows.TelemetryCosts = MoveTemp(TelemetryCosts);
	if (InteractionLoad)
	{
		Rows.InteractionCosts = InteractionLoad->GetFrames();
	}

	FString FileName = FPaths::MakeValidFileName(ActiveBenchmark.Name, TEXT('_'));
	if (FileName.IsEmpty())
	{
		FileName = TEXT("benchmark");
	}
	const FString BasePath = FHMTelemetryExporter::GetOutputDirectory(TEXT("Benchmarks"))
		/ FString::Printf(TEXT("%s_%s"), *FileName, *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
	PendingBenchmarkFile = BasePath + TEXT(".csv");

	EndBenchmark();
	bWritingBenchmark = true;
	BenchmarkTask = UE::Tasks::Launch(UE_SOURCE_LOCATION,
		[Rows = MoveTemp(Rows), Info = MoveTemp(Info), BasePath]()
		{
			// O sidecar primeiro: um CSV no disco implica que a sua descrição também está lá.
			return HumanMotion::Json::SaveAtomically(Info, BasePath + TEXT(".json"))
				&& HumanMotion::Json::SaveAtomically(BuildBenchmarkCsv(Rows), BasePath + TEXT(".csv"));
		},
		UE::Tasks::ETaskPriority::BackgroundNormal);
}

void UHMTestRunnerSubsystem::CompleteBenchmarkWrite()
{
	const bool bSaved = BenchmarkTask.GetResult();
	BenchmarkTask = UE::Tasks::TTask<bool>();
	bWritingBenchmark = false;
	bBenchmarkRequested = false;
	Phase = EPhase::Idle;
	if (bSaved)
	{
		BenchmarkFile = PendingBenchmarkFile;
		Result.Execution = EHMExecutionStatus::Executed;
		Result.Message = FString::Printf(TEXT("%d configurações em %d blocos, %d avisos."), ActiveBenchmark.Arms.Num(), ActiveBenchmark.Blocks, BenchmarkWarnings.Num());
		UE_LOG(LogHumanMotionTest, Display, TEXT("Benchmark %s gravado em %s. %s"), *ActiveBenchmark.Name, *BenchmarkFile, *Result.Message);
	}
	else
	{
		Result.Execution = EHMExecutionStatus::InfrastructureFailure;
		Result.Message = FString::Printf(TEXT("Os resultados não puderam ser gravados em %s."), *PendingBenchmarkFile);
		UE_LOG(LogHumanMotionTest, Error, TEXT("Benchmark %s: %s"), *ActiveBenchmark.Name, *Result.Message);
	}
	RecordBenchmarkEnd();
}

void UHMTestRunnerSubsystem::AbortBenchmark(const EHMExecutionStatus Status, const FString& Message)
{
	if (bWritingBenchmark)
	{
		// A medição já terminou; só falta o disco.
		BenchmarkTask.Wait();
		CompleteBenchmarkWrite();
		return;
	}
	EndBenchmark();
	TelemetryCosts.Reset();
	bBenchmarkRequested = false;
	Phase = EPhase::Idle;
	Result.Execution = Status;
	Result.Message = Message;
	UE_LOG(LogHumanMotionTest, Warning, TEXT("Benchmark %s descartado (%s): %s"), *ActiveBenchmark.Name,
		*HumanMotion::TestRunnerPrivate::NameOf(Status), *Message);
	RecordBenchmarkEnd();
}

void UHMTestRunnerSubsystem::RecordBenchmarkEnd() const
{
	const TSharedRef<FJsonObject> Fields = MakeShared<FJsonObject>();
	Fields->SetStringField(TEXT("id"), Result.Id.ToString());
	Fields->SetStringField(TEXT("configuration"), TEXT("Benchmark"));
	Fields->SetNumberField(TEXT("runIndex"), 0);
	Fields->SetStringField(TEXT("execution"), HumanMotion::TestRunnerPrivate::NameOf(Result.Execution));
	Fields->SetStringField(TEXT("message"), Result.Message);
	FHMRunJournal::Get().Record(TEXT("finished"), Fields);
}

void UHMTestRunnerSubsystem::EndBenchmark()
{
	bMeasuring = false;
	bWaitingForPawn = false;
	if (Recorder)
	{
		if (GEngine)
		{
			GEngine->RemovePerformanceDataConsumer(Recorder);
		}
		Recorder.Reset();

		// Só há o que restaurar se BeginBenchmark chegou a configurar algo. Componentes que já receberam EndPlay não podem
		// religar os seus delegates.
		UHMCharacterTelemetryComponent* Own = PawnTelemetry.Get();
		if (Own && Own->HasBegunPlay())
		{
			Own->SetTelemetryLevel(PawnTelemetryLevel);
		}
		// O componente do próprio diretor também foi configurado por ConfigureArm; se o HUD voltar visível, ele o religa.
		const AHMLabDirector* LabDirector = AHMLabDirector::Get(this);
		UHMCharacterTelemetryComponent* Shared = LabDirector ? LabDirector->GetTelemetry() : nullptr;
		if (Shared && Shared->GetOwner() == LabDirector && Shared->HasBegunPlay() && !Shared->IsRecording())
		{
			Shared->SetTelemetryLevel(EHMTelemetryLevel::Off);
		}
		UHMDebugDrawComponent* Draw = PawnDebugDraw.Get();
		if (Draw && Draw->HasBegunPlay())
		{
			Draw->SetDrawEnabled(bPawnDebugDraw);
		}
		const AHMLabDirector* Director = SavedHUDMode.IsSet() ? AHMLabDirector::Get(this) : nullptr;
		if (UHMDebugHUDWidget* HUD = Director ? Director->GetHUD() : nullptr)
		{
			HUD->SetMode(SavedHUDMode.GetValue());
		}
	}
	SavedHUDMode.Reset();

	if (InteractionLoad)
	{
		// Enquanto as cópias existem: os alvos saem junto com elas.
		InteractionLoad->End();
		InteractionLoad.Reset();
	}
	DestroyCopies();

	// Sem isto o próximo teste, que usa "o personagem atual", mediria o da configuração sorteada por último.
	const UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown && InitialPawnClass && CurrentPawnClass && InitialPawnClass.Get() != CurrentPawnClass.Get())
	{
		FString Error;
		if (!EnsurePawn(InitialPawnClass, Error))
		{
			UE_LOG(LogHumanMotionTest, Warning, TEXT("O personagem inicial não foi restaurado: %s"), *Error);
		}
	}
	InitialPawnClass = nullptr;
	ReleaseRun();
}
