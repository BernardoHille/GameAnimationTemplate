// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Lab/HMLabDirector.h"

#include "Algo/Sort.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Debug/HMDebugDrawComponent.h"
#include "Debug/HMDebugHUDWidget.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/HitResult.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "HumanMotionLog.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "Kismet/GameplayStatics.h"
#include "Lab/HMLabZone.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Slate/SceneViewport.h"
#include "Telemetry/HMCharacterTelemetryComponent.h"
#include "Telemetry/HMSkeletonProfile.h"
#include "Telemetry/HMTelemetryExporter.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMLabDirector)

#define LOCTEXT_NAMESPACE "HMLabDirector"

namespace HumanMotion::LabDirectorPrivate
{
	constexpr int32 MappingPriority = 100;
	constexpr int32 HUDZOrder = 1000;

	constexpr float CameraBlendSeconds = 0.25f;
	constexpr double YawFollowRate = 5.0;     // 1/s
	constexpr double HeightFollowRate = 12.0; // 1/s
	constexpr double ChestHeight = 95.0;
	constexpr double FeetLookHeight = 12.0;
	constexpr double MinCameraClearance = 10.0;

	constexpr float TimeScales[] = {1.0f, 0.5f, 0.25f, 0.1f};
	constexpr float MinTimeScale = 0.05f;

	FText GetCameraName(EHMReviewCamera Value)
	{
		switch (Value)
		{
		case EHMReviewCamera::Side: return LOCTEXT("CameraSide", "Lateral");
		case EHMReviewCamera::Front: return LOCTEXT("CameraFront", "Frontal");
		case EHMReviewCamera::Rear: return LOCTEXT("CameraRear", "Traseira");
		case EHMReviewCamera::Top: return LOCTEXT("CameraTop", "Superior");
		case EHMReviewCamera::ThreeQuarter: return LOCTEXT("CameraThreeQuarter", "Três quartos");
		case EHMReviewCamera::FeetCloseUp: return LOCTEXT("CameraFeet", "Pés");
		case EHMReviewCamera::Follow: return LOCTEXT("CameraFollow", "Acompanhamento");
		case EHMReviewCamera::Observation: return LOCTEXT("CameraObservation", "Observação da zona");
		case EHMReviewCamera::Gameplay:
		default: return LOCTEXT("CameraGameplay", "Jogo");
		}
	}

	FString GetCameraId(EHMReviewCamera Value)
	{
		return StaticEnum<EHMReviewCamera>()->GetNameStringByValue(static_cast<int64>(Value));
	}

	/** Distância da sola ao centro do pawn. */
	double GetCentreHeight(const APawn& Pawn)
	{
		if (const ACharacter* Character = Cast<ACharacter>(&Pawn))
		{
			return Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		}
		return Pawn.GetSimpleCollisionHalfHeight();
	}

	FVector GetFeet(const APawn& Pawn)
	{
		return Pawn.GetActorLocation() - FVector(0.0, 0.0, GetCentreHeight(Pawn));
	}

	/** Ponto médio entre os tornozelos, ou Fallback se o esqueleto não tiver os ossos do perfil. */
	FVector GetFeetMidpoint(const APawn& Pawn, const UHMSkeletonProfile& Profile, const FVector& Fallback)
	{
		const ACharacter* Character = Cast<ACharacter>(&Pawn);
		const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : Pawn.FindComponentByClass<USkeletalMeshComponent>();
		const FName Left = Profile.LeftLeg.FootBone;
		const FName Right = Profile.RightLeg.FootBone;
		if (!Mesh || Mesh->GetBoneIndex(Left) == INDEX_NONE || Mesh->GetBoneIndex(Right) == INDEX_NONE)
		{
			return Fallback;
		}
		return (Mesh->GetSocketLocation(Left) + Mesh->GetSocketLocation(Right)) * 0.5;
	}

	FTransform GetStartFeet(const APlayerController& PlayerController, const APawn& Pawn)
	{
		const APlayerStart* Start = Cast<APlayerStart>(PlayerController.StartSpot.Get());
		if (!Start)
		{
			const TActorIterator<APlayerStart> It(PlayerController.GetWorld());
			Start = It ? *It : nullptr;
		}
		if (!Start)
		{
			return FTransform(FRotator(0.0, Pawn.GetActorRotation().Yaw, 0.0), GetFeet(Pawn));
		}
		const double HalfHeight = Start->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		return FTransform(FRotator(0.0, Start->GetActorRotation().Yaw, 0.0), Start->GetActorLocation() - FVector(0.0, 0.0, HalfHeight));
	}

	FText MakeHelpLine(const FString& Key, const FText& Description)
	{
		return FText::FromString(Key + TEXT("\t") + Description.ToString());
	}
}

AHMLabDirector::AHMLabDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	// Último grupo antes de a engine atualizar as câmeras: em TG_PostUpdateWork a câmera de revisão ficaria um frame atrás.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;
#endif
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AHMLabDirector* AHMLabDirector::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}
	const TActorIterator<AHMLabDirector> It(World);
	return It ? *It : nullptr;
}

void AHMLabDirector::BeginPlay()
{
	Super::BeginPlay();

	const AHMLabDirector* First = Get(this);
	if (First && First != this)
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("Há mais de um AHMLabDirector no mapa; %s ficará inativo."), *GetName());
		SetActorTickEnabled(false);
	}
}

void AHMLabDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Shutdown();
	Super::EndPlay(EndPlayReason);
}

void AHMLabDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bInitialized && !IsValid(Controller))
	{
		Shutdown();
	}
	if (!bInitialized && !TryInitialize())
	{
		return;
	}

	APawn* Pawn = Controller->GetPawn();
	if (Pawn && Pawn != ConfiguredPawn.Get())
	{
		ConfigurePawn(Pawn);
	}

	if (bManualRecording && (!Telemetry.IsValid() || !Telemetry->IsRecording()))
	{
		FinishRecording();
	}
	UpdateTelemetryLevel();
	UpdateCurrentZone();
	// Tempo real: em câmera lenta a suavização continua com a mesma resposta. Em sequências, é o passo fixo da imagem.
	UpdateCamera(FMath::Min(GetWorld()->DeltaRealTimeSeconds, 0.1f));
	if (HUD)
	{
		HUD->TimeScale = GetTimeScale();
	}
	UpdateCapture();
}

// --- Inicialização e encerramento ---

bool AHMLabDirector::TryInitialize()
{
	using namespace HumanMotion::LabDirectorPrivate;

	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	if (!PlayerController || !PlayerController->IsLocalController() || !PlayerController->GetLocalPlayer())
	{
		return false;
	}
	APawn* Pawn = PlayerController->GetPawn();
	if (!Pawn)
	{
		return false;
	}

	Controller = PlayerController;

	Zones.Reset();
	for (TActorIterator<AHMLabZone> It(World); It; ++It)
	{
		Zones.Add(*It);
	}
	Algo::SortBy(Zones, [](const AHMLabZone* Zone) { return Zone->ZoneNumber; });
	for (int32 Index = 1; Index < Zones.Num(); ++Index)
	{
		if (Zones[Index]->ZoneNumber == Zones[Index - 1]->ZoneNumber)
		{
			UE_LOG(LogHumanMotionLab, Warning, TEXT("Zona %d repetida (%s e %s)."), Zones[Index]->ZoneNumber, *Zones[Index - 1]->GetName(), *Zones[Index]->GetName());
		}
	}

	HomeTransform = GetStartFeet(*PlayerController, *Pawn);
	LastPoint = HomeTransform;
	InitialTimeScale = GetTimeScale();

	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ReviewCameraActor = World->SpawnActor<ACameraActor>(Parameters);
	if (ReviewCameraActor)
	{
		UCameraComponent* CameraComponent = ReviewCameraActor->GetCameraComponent();
		CameraComponent->SetConstraintAspectRatio(false);
		// Peso zero: exposição e pós-processamento continuam sendo exatamente os do mapa.
		CameraComponent->SetPostProcessBlendWeight(0.0f);
	}

	TSubclassOf<UHMDebugHUDWidget> WidgetClass = HUDClass.LoadSynchronous();
	if (!WidgetClass)
	{
		if (!HUDClass.IsNull())
		{
			UE_LOG(LogHumanMotionLab, Warning, TEXT("Não foi possível carregar o HUD %s; usando o padrão."), *HUDClass.ToString());
		}
		WidgetClass = UHMDebugHUDWidget::StaticClass();
	}
	HUD = CreateWidget<UHMDebugHUDWidget>(PlayerController, WidgetClass);
	if (HUD)
	{
		HUD->AddToPlayerScreen(HUDZOrder);
	}

	CreateInput();
	ConfigurePawn(Pawn);
	RefreshHelpLines();
	RefreshHUDTexts();

	bInitialized = true;
	UE_LOG(LogHumanMotionLab, Log, TEXT("Laboratório pronto: %d zona(s), personagem %s."), Zones.Num(), *Pawn->GetClass()->GetName());
	return true;
}

void AHMLabDirector::Shutdown()
{
	StopCapture();
	ReleasePawn();

	// Durante o encerramento do PIE o mundo inteiro é descartado; mexer em outros atores nesse momento só traz risco.
	const UWorld* World = GetWorld();
	const bool bWorldAlive = World && !World->bIsTearingDown;

	if (IsValid(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystemFromController<UEnhancedInputLocalPlayerSubsystem>(Controller))
		{
			if (MappingContext)
			{
				Subsystem->RemoveMappingContext(MappingContext);
			}
		}
		DisableInput(Controller);
		if (bWorldAlive)
		{
			RestoreGameplayView(0.0f);
		}
	}
	if (InputComponent)
	{
		InputComponent->ClearActionBindings();
	}
	Actions.Reset();
	MappingContext = nullptr;

	if (HUD)
	{
		HUD->RemoveFromParent();
		HUD = nullptr;
	}
	if (bWorldAlive)
	{
		if (IsValid(ReviewCameraActor))
		{
			ReviewCameraActor->Destroy();
		}
		if (bInitialized)
		{
			UGameplayStatics::SetGlobalTimeDilation(this, InitialTimeScale);
		}
	}
	ReviewCameraActor = nullptr;
	Controller = nullptr;
	CurrentZone.Reset();
	ObservationZone.Reset();
	bCameraNeedsSnap = true;
	bInitialized = false;
}

void AHMLabDirector::CreateInput()
{
	// A classe padrão do projeto pode não ser a do Enhanced Input; criar aqui dispensa essa suposição.
	if (!InputComponent)
	{
		CreateInputComponent(UEnhancedInputComponent::StaticClass());
	}
	if (!Cast<UEnhancedInputComponent>(InputComponent))
	{
		UE_LOG(LogHumanMotionLab, Error, TEXT("O componente de entrada do diretor não é do Enhanced Input; as teclas do laboratório ficarão inativas."));
		return;
	}

	MappingContext = NewObject<UInputMappingContext>(this, NAME_None, RF_Transient);

	static const FKey ZoneKeys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ZoneKeys); ++Index)
	{
		AddKey(ZoneKeys[Index], [this, ZoneNumber = Index + 1]() { TeleportToZone(ZoneNumber); });
	}
	AddKey(EKeys::Zero, [this]() { TeleportHome(); });
	AddKey(EKeys::BackSpace, [this]() { RestartFromLastPoint(); });
	AddKey(EKeys::V, [this]() { CycleCamera(); });
	AddKey(EKeys::T, [this]() { CycleTimeScale(); });
	AddKey(EKeys::U, [this]() { CycleHUDMode(); });
	AddKey(EKeys::O, [this]() { ToggleTechnicalVisuals(); });
	AddKey(EKeys::K, [this]() { ToggleRecording(); });
	AddKey(EKeys::P, [this]() { ToggleImageSequence(); });
	AddKey(EKeys::H, [this]() { ToggleHelp(); });

	EnsureMappingContext();
	EnableInput(Controller);
}

UInputAction* AHMLabDirector::AddKey(const FKey& Key, TFunction<void()> Handler)
{
	UInputAction* Action = NewObject<UInputAction>(this, NAME_None, RF_Transient);
	Action->ValueType = EInputActionValueType::Boolean;
	Action->Triggers.Add(NewObject<UInputTriggerPressed>(Action));
	Actions.Add(Action);
	MappingContext->MapKey(Action, Key);

	CastChecked<UEnhancedInputComponent>(InputComponent)->BindActionValueLambda(Action, ETriggerEvent::Triggered,
		[Callback = MoveTemp(Handler)](const FInputActionValue&) { Callback(); });
	return Action;
}

void AHMLabDirector::EnsureMappingContext()
{
	if (!MappingContext || !IsValid(Controller))
	{
		return;
	}
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystemFromController<UEnhancedInputLocalPlayerSubsystem>(Controller);
	if (!Subsystem)
	{
		UE_LOG(LogHumanMotionLab, Error, TEXT("Subsistema do Enhanced Input indisponível; as teclas do laboratório ficarão inativas."));
		return;
	}
	if (!Subsystem->HasMappingContext(MappingContext))
	{
		FModifyContextOptions Options;
		Options.bForceImmediately = true;
		Subsystem->AddMappingContext(MappingContext, HumanMotion::LabDirectorPrivate::MappingPriority, Options);
	}
}

// --- Personagem e telemetria ---

void AHMLabDirector::ConfigurePawn(APawn* Pawn)
{
	ReleasePawn();
	ConfiguredPawn = Pawn;
	bCameraNeedsSnap = true;
	if (!Pawn)
	{
		return;
	}

	UHMCharacterTelemetryComponent* PawnTelemetry = Pawn->FindComponentByClass<UHMCharacterTelemetryComponent>();
	if (!PawnTelemetry)
	{
		if (!FallbackTelemetry)
		{
			FallbackTelemetry = NewObject<UHMCharacterTelemetryComponent>(this, NAME_None, RF_Transient);
			FallbackTelemetry->SkeletonProfile = FallbackSkeletonProfile;
			FallbackTelemetry->RegisterComponent();
		}
		FallbackTelemetry->SetObservedActor(Pawn);
		PawnTelemetry = FallbackTelemetry;
	}
	Telemetry = PawnTelemetry;
	BaselineLevel = PawnTelemetry->GetTelemetryLevel();
	AppliedLevel = BaselineLevel;

	UHMDebugDrawComponent* PawnDebugDraw = Pawn->FindComponentByClass<UHMDebugDrawComponent>();
	if (!PawnDebugDraw)
	{
		if (!FallbackDebugDraw)
		{
			FallbackDebugDraw = NewObject<UHMDebugDrawComponent>(this, NAME_None, RF_Transient);
			FallbackDebugDraw->RegisterComponent();
		}
		PawnDebugDraw = FallbackDebugDraw;
	}
	DebugDraw = PawnDebugDraw;
	bDebugDrawBaseline = PawnDebugDraw->IsDrawEnabled();
	if (!bInitialized)
	{
		bTechnicalVisuals = bDebugDrawBaseline;
	}
	PawnDebugDraw->SetTelemetry(PawnTelemetry);
	PawnDebugDraw->SetDrawEnabled(bTechnicalVisuals);

	if (HUD)
	{
		HUD->SetTelemetry(PawnTelemetry);
	}
	// Um personagem pode limpar os contextos de entrada ao ser possuído.
	EnsureMappingContext();
	UpdateTelemetryLevel();
}

void AHMLabDirector::ReleasePawn()
{
	if (bManualRecording)
	{
		FinishRecording();
	}

	// Depois do EndPlay do componente, mudar o nível registraria delegates outra vez em um mundo que está acabando.
	UHMCharacterTelemetryComponent* Component = Telemetry.Get();
	if (Component && Component->HasBegunPlay() && !Component->IsRecording() && Component->GetTelemetryLevel() == AppliedLevel)
	{
		Component->SetTelemetryLevel(BaselineLevel);
	}
	if (Component && Component == FallbackTelemetry && Component->HasBegunPlay())
	{
		// Este componente é do diretor: ligado sem um personagem, passaria a coletar o próprio diretor.
		if (!Component->IsRecording())
		{
			Component->SetTelemetryLevel(EHMTelemetryLevel::Off);
		}
		Component->SetObservedActor(nullptr);
	}
	Telemetry.Reset();

	UHMDebugDrawComponent* Draw = DebugDraw.Get();
	if (Draw && Draw->HasBegunPlay())
	{
		Draw->SetDrawEnabled(bDebugDrawBaseline);
	}
	DebugDraw.Reset();

	if (HUD)
	{
		HUD->SetTelemetry(nullptr);
	}
	ConfiguredPawn.Reset();
}

void AHMLabDirector::UpdateTelemetryLevel()
{
	UHMCharacterTelemetryComponent* Component = Telemetry.Get();
	if (!Component || !Component->HasBegunPlay())
	{
		return;
	}

	// Diferente do último nível aplicado: alguém o escolheu de propósito, e passa a ser o nível a respeitar.
	const EHMTelemetryLevel Current = Component->GetTelemetryLevel();
	if (Current != AppliedLevel)
	{
		BaselineLevel = Current;
	}

	const EHMHUDMode Mode = HUD ? HUD->GetMode() : EHMHUDMode::Hidden;
	EHMTelemetryLevel Required = EHMTelemetryLevel::Off;
	if (bTechnicalVisuals || Mode == EHMHUDMode::Technical)
	{
		Required = EHMTelemetryLevel::Advanced;
	}
	else if (Mode != EHMHUDMode::Hidden || bManualRecording)
	{
		Required = EHMTelemetryLevel::Basic;
	}

	// Mudar de nível durante uma sessão misturaria nela dois critérios de medição, e Off a encerraria. O nível pedido
	// vale a partir do fim da gravação.
	const EHMTelemetryLevel Target = Component->IsRecording() ? Current : FMath::Max(BaselineLevel, Required);
	if (Target != Current)
	{
		Component->SetTelemetryLevel(Target);
	}
	AppliedLevel = Target;
}

UHMCharacterTelemetryComponent* AHMLabDirector::GetTelemetry() const
{
	return Telemetry.Get();
}

void AHMLabDirector::ToggleTechnicalVisuals()
{
	bTechnicalVisuals = !bTechnicalVisuals;
	if (UHMDebugDrawComponent* Draw = DebugDraw.Get())
	{
		Draw->SetDrawEnabled(bTechnicalVisuals);
	}
}

void AHMLabDirector::ToggleRecording()
{
	UHMCharacterTelemetryComponent* Component = Telemetry.Get();
	if (!Component)
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("Nenhum personagem para gravar."));
		return;
	}
	if (bManualRecording)
	{
		FinishRecording();
		return;
	}
	if (Component->IsRecording())
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("A telemetria já está gravando a sessão %s, iniciada por outro sistema."), *Component->GetSessionId());
		return;
	}

	const AHMLabZone* Zone = CurrentZone.Get();
	const int32 ZoneNumber = Zone ? Zone->ZoneNumber : 0;

	// O nível precisa subir antes: StartSession em Off o mudaria por conta própria e ele pareceria escolha do dono.
	bManualRecording = true;
	UpdateTelemetryLevel();
	const FString SessionId = Component->StartSession(FName(*FString::Printf(TEXT("Manual_%d"), ZoneNumber)));
	if (HUD)
	{
		HUD->TestName = FText::Format(LOCTEXT("ManualRecording", "Gravação manual (zona {0})"), ZoneNumber);
	}
	UE_LOG(LogHumanMotionLab, Log, TEXT("Gravação iniciada: %s."), *SessionId);
}

void AHMLabDirector::FinishRecording()
{
	bManualRecording = false;
	if (HUD)
	{
		HUD->TestName = FText::GetEmpty();
	}
	UHMCharacterTelemetryComponent* Component = Telemetry.Get();
	if (Component && Component->IsRecording())
	{
		const FHMSessionSummary Summary = Component->EndSession(true);
		UE_LOG(LogHumanMotionLab, Log, TEXT("Gravação encerrada: %s, %d quadros em %.2f s."), *Summary.SessionId, Summary.NumFrames, Summary.Duration);
	}
}

// --- Teleporte ---

bool AHMLabDirector::TeleportToZone(int32 ZoneNumber)
{
	for (const AHMLabZone* Zone : Zones)
	{
		if (IsValid(Zone) && Zone->ZoneNumber == ZoneNumber)
		{
			return TeleportPlayer(Zone->GetEntryTransform());
		}
	}
	UE_LOG(LogHumanMotionLab, Warning, TEXT("A zona %d não existe neste mapa."), ZoneNumber);
	return false;
}

void AHMLabDirector::TeleportHome()
{
	TeleportPlayer(HomeTransform);
}

void AHMLabDirector::RestartFromLastPoint()
{
	TeleportPlayer(LastPoint);
}

bool AHMLabDirector::TeleportPlayer(const FTransform& FeetTransform)
{
	APawn* Pawn = nullptr;
	if (IsValid(Controller))
	{
		Pawn = Controller->GetPawn();
	}
	if (!Pawn)
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("Teleporte ignorado: o jogador não controla nenhum personagem."));
		return false;
	}

	FVector Destination = FeetTransform.GetLocation() + FVector(0.0, 0.0, HumanMotion::LabDirectorPrivate::GetCentreHeight(*Pawn));
	ACharacter* Character = Cast<ACharacter>(Pawn);
	if (Character)
	{
		// O CharacterMovement mantém a cápsula nesta folga do piso; encostada, ela nasceria em penetração nas rampas.
		Destination.Z += 0.5 * (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST);
		if (Character->IsPlayingRootMotion())
		{
			// Uma montage com alvo em mundo (transposição) arrastaria o personagem de volta ao ponto de origem.
			Character->StopAnimMontage();
		}
	}

	const FRotator Facing(0.0, FeetTransform.Rotator().Yaw, 0.0);
	if (UHMCharacterTelemetryComponent* Component = Telemetry.Get())
	{
		Component->NotifyTeleport();
	}
	if (!Pawn->TeleportTo(Destination, Facing, false, true))
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("O personagem não pôde ser teleportado para %s."), *Destination.ToCompactString());
		return false;
	}
	if (UPawnMovementComponent* Movement = Pawn->GetMovementComponent())
	{
		Movement->StopMovementImmediately();
	}
	Controller->SetControlRotation(Facing);
	if (Controller->PlayerCameraManager)
	{
		Controller->PlayerCameraManager->SetGameCameraCutThisFrame();
	}

	LastPoint = FeetTransform;
	bCameraNeedsSnap = true;
	return true;
}

// --- Câmeras ---

void AHMLabDirector::SetReviewCamera(EHMReviewCamera NewCamera)
{
	if (NewCamera >= EHMReviewCamera::Count || NewCamera == Camera)
	{
		return;
	}
	if (NewCamera == EHMReviewCamera::Observation && !ResolveObservationZone())
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("Não há zona para a câmera de observação."));
		return;
	}

	const bool bWasReview = Camera != EHMReviewCamera::Gameplay;
	Camera = NewCamera;
	if (Camera == EHMReviewCamera::Gameplay)
	{
		// O gerenciador de câmera mistura em tempo dilatado; o fator mantém a mesma duração real.
		RestoreGameplayView(HumanMotion::LabDirectorPrivate::CameraBlendSeconds * GetTimeScale());
	}
	else if (bWasReview)
	{
		// O alvo de visão é o mesmo ator, então a engine não mistura: a transição é feita em UpdateCamera.
		CameraBlendStart = CameraPose;
		CameraBlendRemaining = HumanMotion::LabDirectorPrivate::CameraBlendSeconds;
	}
	else
	{
		bCameraNeedsSnap = true;
		bBlendIntoReview = true;
	}
	NoteCaptureState();
	RefreshHUDTexts();
}

void AHMLabDirector::CycleCamera()
{
	int32 Next = (static_cast<int32>(Camera) + 1) % static_cast<int32>(EHMReviewCamera::Count);
	if (static_cast<EHMReviewCamera>(Next) == EHMReviewCamera::Observation && !ResolveObservationZone())
	{
		Next = static_cast<int32>(EHMReviewCamera::Gameplay);
	}
	SetReviewCamera(static_cast<EHMReviewCamera>(Next));
}

bool AHMLabDirector::ResolveObservationZone()
{
	if (ObservationZone.IsValid())
	{
		return true;
	}
	const APawn* Pawn = ConfiguredPawn.Get();
	double BestDistance = TNumericLimits<double>::Max();
	for (AHMLabZone* Zone : Zones)
	{
		if (!IsValid(Zone))
		{
			continue;
		}
		const double Distance = Pawn ? FVector::DistSquared(Zone->GetActorLocation(), Pawn->GetActorLocation()) : 0.0;
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			ObservationZone = Zone;
		}
	}
	return ObservationZone.IsValid();
}

void AHMLabDirector::RestoreGameplayView(float BlendTime)
{
	if (!IsValid(Controller) || !ReviewCameraActor || Controller->GetViewTarget() != ReviewCameraActor.Get())
	{
		return;
	}
	AActor* Target = Controller->GetPawn();
	if (!Target)
	{
		Target = Controller;
	}
	Controller->SetViewTargetWithBlend(Target, BlendTime, VTBlend_Cubic);
}

void AHMLabDirector::UpdateCamera(float DeltaSeconds)
{
	using namespace HumanMotion::LabDirectorPrivate;

	const APawn* Pawn = ConfiguredPawn.Get();
	if (Camera == EHMReviewCamera::Gameplay || !Pawn || !IsValid(ReviewCameraActor))
	{
		return;
	}

	const FVector Feet = GetFeet(*Pawn);
	const double Yaw = Pawn->GetActorRotation().Yaw;
	if (bCameraNeedsSnap)
	{
		SmoothedTarget = Feet;
		SmoothedYaw = Yaw;
		CameraBlendRemaining = 0.0;
	}
	else
	{
		// No plano a câmera é rígida: qualquer atraso ali pareceria escorregamento do personagem. Só degraus são suavizados.
		const double HeightAlpha = 1.0 - FMath::Exp(-HeightFollowRate * DeltaSeconds);
		const double YawAlpha = 1.0 - FMath::Exp(-YawFollowRate * DeltaSeconds);
		SmoothedTarget = FVector(Feet.X, Feet.Y, FMath::Lerp(SmoothedTarget.Z, Feet.Z, HeightAlpha));
		SmoothedYaw = FRotator::NormalizeAxis(SmoothedYaw + FMath::FindDeltaAngleDegrees(SmoothedYaw, Yaw) * YawAlpha);
	}

	FCameraPose Pose = ComputeCameraPose(*Pawn);
	if (CameraBlendRemaining > 0.0)
	{
		CameraBlendRemaining = FMath::Max(0.0, CameraBlendRemaining - DeltaSeconds);
		const double Alpha = FMath::SmoothStep(0.0, 1.0, 1.0 - CameraBlendRemaining / CameraBlendSeconds);
		Pose.Location = FMath::Lerp(CameraBlendStart.Location, Pose.Location, Alpha);
		Pose.Rotation = FQuat::Slerp(CameraBlendStart.Rotation, Pose.Rotation, Alpha);
		Pose.FieldOfView = FMath::Lerp(CameraBlendStart.FieldOfView, Pose.FieldOfView, static_cast<float>(Alpha));
	}
	CameraPose = Pose;
	ReviewCameraActor->SetActorLocationAndRotation(Pose.Location, Pose.Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	ReviewCameraActor->GetCameraComponent()->SetFieldOfView(Pose.FieldOfView);

	bool bCut = bCameraNeedsSnap && !bBlendIntoReview;
	// Conferido todo frame porque a posse de um novo personagem devolve a visão a ele, às vezes alguns frames depois.
	if (Controller->GetViewTarget() != ReviewCameraActor.Get())
	{
		bCut = !bBlendIntoReview;
		Controller->SetViewTargetWithBlend(ReviewCameraActor, bBlendIntoReview ? CameraBlendSeconds * GetTimeScale() : 0.0f, VTBlend_Cubic);
	}
	if (bCut && Controller->PlayerCameraManager)
	{
		Controller->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	bCameraNeedsSnap = false;
	bBlendIntoReview = false;
}

AHMLabDirector::FCameraPose AHMLabDirector::ComputeCameraPose(const APawn& Pawn) const
{
	using namespace HumanMotion::LabDirectorPrivate;

	const FRotator Heading(0.0, SmoothedYaw, 0.0);
	const FVector Chest = SmoothedTarget + FVector(0.0, 0.0, ChestHeight);

	FCameraPose Pose;
	FVector LookAt = Chest;
	switch (Camera)
	{
	case EHMReviewCamera::Side:
		Pose.Location = SmoothedTarget + Heading.RotateVector(FVector(0.0, 240.0, 105.0));
		break;
	case EHMReviewCamera::Front:
		Pose.Location = SmoothedTarget + Heading.RotateVector(FVector(280.0, 0.0, 120.0));
		Pose.FieldOfView = 70.0f;
		break;
	case EHMReviewCamera::Rear:
		Pose.Location = SmoothedTarget + Heading.RotateVector(FVector(-280.0, 0.0, 130.0));
		Pose.FieldOfView = 70.0f;
		break;
	case EHMReviewCamera::Top:
		// Olhar para baixo é degenerado para uma direção: o yaw precisa vir do personagem.
		Pose.Location = SmoothedTarget + FVector(0.0, 0.0, 450.0);
		Pose.Rotation = FRotator(-90.0, SmoothedYaw, 0.0).Quaternion();
		Pose.FieldOfView = 70.0f;
		return Pose;
	case EHMReviewCamera::ThreeQuarter:
		Pose.Location = SmoothedTarget + Heading.RotateVector(FVector(210.0, 210.0, 145.0));
		Pose.FieldOfView = 70.0f;
		break;
	case EHMReviewCamera::FeetCloseUp:
	{
		const UHMCharacterTelemetryComponent* Component = Telemetry.Get();
		const UHMSkeletonProfile* Profile = Component ? Component->SkeletonProfile.Get() : nullptr;
		if (!Profile)
		{
			Profile = GetDefault<UHMSkeletonProfile>();
		}
		const FVector Middle = GetFeetMidpoint(Pawn, *Profile, SmoothedTarget);
		LookAt = FVector(Middle.X, Middle.Y, SmoothedTarget.Z + FeetLookHeight);
		Pose.Location = LookAt + Heading.RotateVector(FVector(25.0, 107.0, 10.0));
		Pose.FieldOfView = 40.0f;

		// Tão perto do chão, uma rampa transversal enterraria a câmera.
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(HMLabCameraGround), false, &Pawn);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Pose.Location + FVector(0.0, 0.0, 70.0), Pose.Location - FVector(0.0, 0.0, 30.0), ECC_Visibility, Params)
			&& !Hit.bStartPenetrating)
		{
			Pose.Location.Z = FMath::Max(Pose.Location.Z, Hit.ImpactPoint.Z + MinCameraClearance);
		}
		break;
	}
	case EHMReviewCamera::Observation:
		if (const AHMLabZone* Zone = ObservationZone.Get())
		{
			const FTransform& ZoneTransform = Zone->GetActorTransform();
			Pose.Location = ZoneTransform.TransformPosition(Zone->ObservationCamera);
			Pose.FieldOfView = 70.0f;
			if (Zone != CurrentZone.Get())
			{
				LookAt = ZoneTransform.TransformPosition(Zone->ObservationTarget);
			}
			break;
		}
		[[fallthrough]];
	case EHMReviewCamera::Follow:
	default:
		Pose.Location = SmoothedTarget + FVector(-250.0, 250.0, 200.0);
		Pose.FieldOfView = 70.0f;
		break;
	}
	Pose.Rotation = (LookAt - Pose.Location).Rotation().Quaternion();
	return Pose;
}

void AHMLabDirector::UpdateCurrentZone()
{
	AHMLabZone* Previous = CurrentZone.Get();
	AHMLabZone* Found = nullptr;
	if (const APawn* Pawn = ConfiguredPawn.Get())
	{
		// Zonas podem se sobrepor nas bordas; permanecer na atual evita alternância.
		const FVector Location = Pawn->GetActorLocation();
		if (Previous && Previous->ContainsPoint(Location))
		{
			return;
		}
		for (AHMLabZone* Zone : Zones)
		{
			if (IsValid(Zone) && Zone->ContainsPoint(Location))
			{
				Found = Zone;
				break;
			}
		}
	}
	if (Found == Previous)
	{
		return;
	}

	CurrentZone = Found;
	if (Found && ObservationZone.Get() != Found)
	{
		ObservationZone = Found;
		if (Camera == EHMReviewCamera::Observation)
		{
			CameraBlendStart = CameraPose;
			CameraBlendRemaining = HumanMotion::LabDirectorPrivate::CameraBlendSeconds;
		}
	}
	RefreshHUDTexts();
}

// --- Tempo e HUD ---

float AHMLabDirector::GetTimeScale() const
{
	return UGameplayStatics::GetGlobalTimeDilation(this);
}

void AHMLabDirector::SetTimeScale(float Scale)
{
	if (!FMath::IsFinite(Scale))
	{
		return;
	}
	UGameplayStatics::SetGlobalTimeDilation(this, FMath::Clamp(Scale, HumanMotion::LabDirectorPrivate::MinTimeScale, 1.0f));
	NoteCaptureState();
}

void AHMLabDirector::CycleTimeScale()
{
	using namespace HumanMotion::LabDirectorPrivate;

	const float Current = GetTimeScale();
	for (const float Scale : TimeScales)
	{
		if (Scale < Current - UE_KINDA_SMALL_NUMBER)
		{
			SetTimeScale(Scale);
			return;
		}
	}
	SetTimeScale(TimeScales[0]);
}

void AHMLabDirector::CycleHUDMode()
{
	if (HUD)
	{
		HUD->CycleMode();
	}
}

void AHMLabDirector::ToggleHelp()
{
	if (HUD)
	{
		HUD->SetHelpVisible(!HUD->IsHelpVisible());
	}
}

void AHMLabDirector::RefreshHUDTexts()
{
	if (!HUD)
	{
		return;
	}
	const AHMLabZone* Zone = CurrentZone.Get();
	HUD->ZoneName = Zone ? FText::Format(LOCTEXT("ZoneName", "{0} · {1}"), Zone->ZoneNumber, Zone->DisplayName) : FText::GetEmpty();

	const FText CameraName = HumanMotion::LabDirectorPrivate::GetCameraName(Camera);
	// O HUD é Slate e não entra nas imagens, então pode avisar que há uma sequência em andamento.
	HUD->CameraName = bCapturing ? FText::Format(LOCTEXT("CameraCapturing", "{0} · gravando imagens"), CameraName) : CameraName;
}

void AHMLabDirector::RefreshHelpLines()
{
	using namespace HumanMotion::LabDirectorPrivate;

	if (!HUD)
	{
		return;
	}
	TArray<FText> Lines;
	for (const AHMLabZone* Zone : Zones)
	{
		if (IsValid(Zone))
		{
			Lines.Add(MakeHelpLine(FString::FromInt(Zone->ZoneNumber),
				Zone->DisplayName.IsEmpty() ? FText::Format(LOCTEXT("UnnamedZone", "Zona {0}"), Zone->ZoneNumber) : Zone->DisplayName));
		}
	}
	Lines.Add(MakeHelpLine(TEXT("0"), LOCTEXT("HelpHome", "Voltar ao início")));
	Lines.Add(MakeHelpLine(TEXT("Backspace"), LOCTEXT("HelpRestart", "Reiniciar no último ponto")));
	Lines.Add(MakeHelpLine(TEXT("V"), LOCTEXT("HelpCamera", "Próxima câmera")));
	Lines.Add(MakeHelpLine(TEXT("T"), LOCTEXT("HelpTime", "Velocidade do tempo: 1 / 0,5 / 0,25 / 0,1")));
	Lines.Add(MakeHelpLine(TEXT("U"), LOCTEXT("HelpHUD", "Modo do HUD")));
	Lines.Add(MakeHelpLine(TEXT("O"), LOCTEXT("HelpVisuals", "Visuais técnicos")));
	Lines.Add(MakeHelpLine(TEXT("K"), LOCTEXT("HelpRecord", "Gravar telemetria (iniciar / encerrar)")));
	Lines.Add(MakeHelpLine(TEXT("P"), LOCTEXT("HelpCapture", "Sequência de imagens (iniciar / encerrar)")));
	Lines.Add(MakeHelpLine(TEXT("H"), LOCTEXT("HelpHelp", "Mostrar ou ocultar esta ajuda")));
	Lines.Add(MakeHelpLine(FString(), LOCTEXT("HelpCharacter", "Os controles do próprio personagem continuam ativos.")));
	Lines.Add(MakeHelpLine(FString(), LOCTEXT("HelpMovement", "Em qualquer câmera, andar é relativo à direção de controle do jogo.")));
	HUD->HelpLines = MoveTemp(Lines);
}

// --- Sequência de imagens ---

void AHMLabDirector::ToggleImageSequence()
{
	if (bCapturing)
	{
		StopCapture();
	}
	else
	{
		StartCapture();
	}
}

void AHMLabDirector::StartCapture()
{
	const UWorld* World = GetWorld();
	const UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
	if (!bInitialized || !ViewportClient || !ViewportClient->Viewport)
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("Sequência de imagens indisponível: não há uma viewport de jogo."));
		return;
	}

	const FString Name = FPaths::MakeValidFileName(FString::Printf(TEXT("%s_%s_%s"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")),
		*UWorld::RemovePIEPrefix(World->GetMapName()), *HumanMotion::LabDirectorPrivate::GetCameraId(Camera)), TEXT('_'));
	CaptureDirectory = FHMTelemetryExporter::GetOutputDirectory(TEXT("Videos")) / Name;
	if (!IFileManager::Get().MakeDirectory(*CaptureDirectory, true))
	{
		UE_LOG(LogHumanMotionLab, Error, TEXT("Não foi possível criar %s."), *CaptureDirectory);
		return;
	}

	ActiveFrameRate = FMath::Clamp(CaptureFrameRate, 5, 60);
	CaptureFrameLimit = FMath::Max(1, FMath::RoundToInt32(MaxCaptureSeconds * ActiveFrameRate));
	CaptureStartFrame = GFrameCounter;
	CapturedFrames = 0;
	SkippedFrames = 0;
	CaptureResolution = FIntPoint::ZeroValue;
	CaptureExtension.Reset();
	PendingImage.Reset();
	CaptureMarks.Reset();
	CapturedSessions.Reset();
	bImagePending = false;
	bCapturing = true;
	NoteCaptureState();

	bPreviousUseFixedTimeStep = FApp::UseFixedTimeStep();
	PreviousFixedDeltaTime = FApp::GetFixedDeltaTime();
	FApp::SetFixedDeltaTime(1.0 / ActiveFrameRate);
	FApp::SetUseFixedTimeStep(true);

	ViewportRenderedHandle = UGameViewportClient::OnViewportRendered().AddUObject(this, &AHMLabDirector::HandleViewportRendered);
	ScreenshotProcessedHandle = FScreenshotRequest::OnScreenshotRequestProcessed().AddUObject(this, &AHMLabDirector::HandleScreenshotProcessed);
	RefreshHUDTexts();
	UE_LOG(LogHumanMotionLab, Log, TEXT("Sequência de imagens iniciada em %s."), *CaptureDirectory);
}

void AHMLabDirector::UpdateCapture()
{
	// O passo fixo só vale a partir do frame seguinte ao pedido; o atual ainda tem duração variável.
	if (!bCapturing || GFrameCounter == CaptureStartFrame)
	{
		return;
	}
	MarkRecordedSessions();
	if (CaptureMarks.IsEmpty() || !FMath::IsNearlyEqual(CaptureMarks.Last().TimeScale, GetTimeScale()))
	{
		// A dilatação também muda por fora deste ator, como pelo comando slomo.
		NoteCaptureState();
	}

	if (bImagePending)
	{
		++SkippedFrames;
	}
	if (CapturedFrames == 0 && SkippedFrames >= ActiveFrameRate)
	{
		UE_LOG(LogHumanMotionLab, Error, TEXT("Nenhuma imagem pôde ser gravada: a viewport não está sendo desenhada ou outro sistema intercepta as capturas."));
		StopCapture();
		return;
	}
	if (CapturedFrames + SkippedFrames >= CaptureFrameLimit)
	{
		StopCapture();
		return;
	}
	bImagePending = true;
}

void AHMLabDirector::HandleViewportRendered(FViewport* Viewport)
{
	// Pedir aqui, entre o desenho e a leitura desta viewport, garante que nenhuma viewport do editor atenda ao pedido.
	const UWorld* World = GetWorld();
	const UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
	if (!bImagePending || !ViewportClient || Viewport != ViewportClient->Viewport || FScreenshotRequest::IsScreenshotRequested())
	{
		return;
	}
	const bool bHDR = Viewport->GetSceneHDREnabled();
	CaptureExtension = bHDR ? TEXT("exr") : TEXT("png");
	CaptureResolution = Viewport->GetRenderTargetTextureSizeXY();
	PendingImage = CaptureDirectory / FString::Printf(TEXT("frame_%05d.%s"), CapturedFrames, *CaptureExtension);
	FScreenshotRequest::RequestScreenshot(PendingImage, false, false, bHDR);
	// O motor recorta a imagem pela resolução da última captura feita no processo. Zero, o valor inicial, é "sem recorte".
	GScreenshotResolutionX = 0;
	GScreenshotResolutionY = 0;
}

void AHMLabDirector::HandleScreenshotProcessed()
{
	if (PendingImage.IsEmpty())
	{
		return;
	}
	// A gravação é síncrona. Sem arquivo, um delegate externo consumiu a imagem e o quadro continua pendente.
	if (IFileManager::Get().FileExists(*PendingImage))
	{
		++CapturedFrames;
		bImagePending = false;
	}
	PendingImage.Reset();
}

void AHMLabDirector::StopCapture()
{
	if (!bCapturing)
	{
		return;
	}
	bCapturing = false;
	bImagePending = false;

	UGameViewportClient::OnViewportRendered().Remove(ViewportRenderedHandle);
	FScreenshotRequest::OnScreenshotRequestProcessed().Remove(ScreenshotProcessedHandle);
	ViewportRenderedHandle.Reset();
	ScreenshotProcessedHandle.Reset();
	FApp::SetFixedDeltaTime(PreviousFixedDeltaTime);
	FApp::SetUseFixedTimeStep(bPreviousUseFixedTimeStep);

	WriteCaptureInfo();
	RefreshHUDTexts();
	UE_LOG(LogHumanMotionLab, Log, TEXT("Sequência encerrada: %d imagens a %d fps, %d quadros sem imagem, em %s."),
		CapturedFrames, ActiveFrameRate, SkippedFrames, *CaptureDirectory);
}

void AHMLabDirector::WriteCaptureInfo() const
{
	using namespace HumanMotion::LabDirectorPrivate;

	const TSharedRef<FJsonObject> Info = MakeShared<FJsonObject>();
	Info->SetNumberField(TEXT("schemaVersion"), 1);
	Info->SetStringField(TEXT("name"), FPaths::GetCleanFilename(CaptureDirectory));
	Info->SetNumberField(TEXT("frameRate"), ActiveFrameRate);
	Info->SetNumberField(TEXT("count"), CapturedFrames);
	Info->SetNumberField(TEXT("skippedFrames"), SkippedFrames);
	if (CapturedFrames > 0)
	{
		Info->SetStringField(TEXT("pattern"), TEXT("frame_%05d.") + CaptureExtension);
		Info->SetStringField(TEXT("resolution"), FString::Printf(TEXT("%dx%d"), CaptureResolution.X, CaptureResolution.Y));
	}
	const UWorld* World = GetWorld();
	Info->SetStringField(TEXT("map"), World ? UWorld::RemovePIEPrefix(World->GetMapName()) : FString());
	Info->SetStringField(TEXT("camera"), GetCameraId(CaptureMarks.IsEmpty() ? Camera : CaptureMarks[0].Camera));

	TArray<TSharedPtr<FJsonValue>> Changes;
	for (const FCaptureMark& Mark : CaptureMarks)
	{
		const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("image"), Mark.Image);
		Entry->SetStringField(TEXT("camera"), GetCameraId(Mark.Camera));
		Entry->SetNumberField(TEXT("timeScale"), Mark.TimeScale);
		Changes.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Info->SetArrayField(TEXT("changes"), Changes);

	TArray<TSharedPtr<FJsonValue>> Sessions;
	for (const FString& SessionId : CapturedSessions)
	{
		Sessions.Add(MakeShared<FJsonValueString>(SessionId));
	}
	Info->SetArrayField(TEXT("sessionIds"), Sessions);

	const FString FilePath = CaptureDirectory / TEXT("sequence.json");
	if (!HumanMotion::Json::SaveAtomically(HumanMotion::Json::ToString(Info), FilePath))
	{
		UE_LOG(LogHumanMotionLab, Error, TEXT("Não foi possível gravar %s."), *FilePath);
	}
}

void AHMLabDirector::NoteCaptureState()
{
	if (bCapturing)
	{
		FCaptureMark& Mark = CaptureMarks.AddDefaulted_GetRef();
		Mark.Image = CapturedFrames;
		Mark.Camera = Camera;
		Mark.TimeScale = GetTimeScale();
	}
}

void AHMLabDirector::MarkRecordedSessions()
{
	// Inclui a telemetria dos testes automatizados, que o diretor não conhece, e sessões abertas no meio da sequência.
	const UWorld* World = GetWorld();
	for (TObjectIterator<UHMCharacterTelemetryComponent> It; It; ++It)
	{
		if (It->GetWorld() == World && It->IsRecording() && !CapturedSessions.Contains(It->GetSessionId()))
		{
			It->AddMetadata(TEXT("imageSequence"), TEXT("1"));
			CapturedSessions.Add(It->GetSessionId());
		}
	}
}

#undef LOCTEXT_NAMESPACE
