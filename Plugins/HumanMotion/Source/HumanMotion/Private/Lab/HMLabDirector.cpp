// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Lab/HMLabDirector.h"

#include "Algo/Sort.h"
#include "Async/Async.h"
#include "BodyControl/HMBodyControlComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Containers/Ticker.h"
#include "Debug/HMDebugDrawComponent.h"
#include "Debug/HMDebugHUDWidget.h"
#include "Debug/HMInteractionDebugComponent.h"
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
#include "ImageCore.h"
#include "ImageUtils.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Lab/HMComparisonController.h"
#include "Lab/HMLabZone.h"
#include "Lab/HMTouchTarget.h"
#include "Locomotion/HMLocomotionComponent.h"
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
	/** Imagens comprimidas ao mesmo tempo. Com mais, a memória cresce e a máquina fica sem núcleos para o próprio jogo. */
	constexpr int32 MaxImageWrites = 6;

	constexpr float CameraBlendSeconds = 0.25f;
	constexpr double YawFollowRate = 5.0;     // 1/s
	constexpr double HeightFollowRate = 12.0; // 1/s
	constexpr double ChestHeight = 95.0;
	constexpr double FeetLookHeight = 12.0;
	constexpr double MinCameraClearance = 10.0;

	constexpr float TimeScales[] = {1.0f, 0.5f, 0.25f, 0.1f};
	constexpr float MinTimeScale = 0.05f;

	/** Quanto as câmeras gerais recuam para enquadrar também o personagem de comparação. */
	constexpr double ComparisonCameraReach = 1.5;
	/** Afastamento máximo que o enquadramento acompanha. Além dele a câmera fica com o jogador, que é o personagem em revisão. */
	constexpr double ComparisonFramingLimit = 400.0;
	/** Quanto o personagem de comparação precisa passar para o lado da câmera antes que ela troque de lado. */
	constexpr double CameraSideTolerance = 80.0;
	/** Alcance da procura do piso, para cima e para baixo, onde o personagem de comparação ficará. */
	constexpr double ComparisonFloorReach = 120.0;
	constexpr double LabelClearance = 18.0;

	/**
	 * Liga o passo de tempo fixo na frequência pedida, ou devolve o que havia antes, com zero. O relógio do motor é herdado por
	 * tarefa: o que se altera nele durante o tick de um ator se perde quando a tarefa termina. Por isso a troca espera o ticker do
	 * motor, que roda depois dos atores e antes do quadro seguinte.
	 */
	void RequestFixedTimeStep(int32 FrameRate)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([FrameRate](float)
		{
			static TOptional<TPair<bool, double>> Previous;
			if (FrameRate > 0)
			{
				if (!Previous)
				{
					Previous.Emplace(FApp::UseFixedTimeStep(), FApp::GetFixedDeltaTime());
				}
				FApp::SetFixedDeltaTime(1.0 / FrameRate);
				FApp::SetUseFixedTimeStep(true);
			}
			else if (Previous)
			{
				FApp::SetFixedDeltaTime(Previous->Value);
				FApp::SetUseFixedTimeStep(Previous->Key);
				Previous.Reset();
			}
			return false;
		}));
	}
	constexpr float LabelSize = 13.0f;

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

	/**
	 * Leva um personagem a um ponto, parado, com os PÉS na origem do transform. Com bRequireSpace, falha se não couber ali.
	 * O CharacterMovement mantém a cápsula em uma pequena folga do piso; encostada, ela nasceria em penetração nas rampas.
	 */
	bool TeleportPawn(APawn& Pawn, const FTransform& Feet, bool bRequireSpace)
	{
		FVector Destination = Feet.GetLocation() + FVector(0.0, 0.0, GetCentreHeight(Pawn));
		if (ACharacter* Character = Cast<ACharacter>(&Pawn))
		{
			Destination.Z += 0.5 * (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST);
			if (Character->IsPlayingRootMotion())
			{
				// Uma montage com alvo em mundo (transposição) arrastaria o personagem de volta ao ponto de origem.
				Character->StopAnimMontage();
			}
		}
		if (!Pawn.TeleportTo(Destination, FRotator(0.0, Feet.Rotator().Yaw, 0.0), false, !bRequireSpace))
		{
			return false;
		}
		if (UPawnMovementComponent* Movement = Pawn.GetMovementComponent())
		{
			Movement->StopMovementImmediately();
		}
		AHMLabDirector::AlignBody(Pawn);
		if (UHMLocomotionComponent* Locomotion = Pawn.FindComponentByClass<UHMLocomotionComponent>())
		{
			// Molas, cansaço e a frenagem em curso pertencem ao lugar de onde ele saiu.
			Locomotion->ResetDynamics();
		}
		return true;
	}

	/** Quem é quem na comparação. Com o componente, vale o nome do perfil, mesmo o que não altera nada: senão os dois seriam "Original". */
	FText DescribeSubject(const APawn& Pawn)
	{
		const UHMLocomotionComponent* Locomotion = Pawn.FindComponentByClass<UHMLocomotionComponent>();
		if (!Locomotion)
		{
			return LOCTEXT("SubjectOriginal", "Original");
		}
		const UHMCharacterLocomotionProfile* Profile = Locomotion->GetProfile();
		return Profile ? FText::Format(LOCTEXT("SubjectHumanMotion", "HumanMotion: {0}"), FText::FromName(Profile->ProfileName))
			: LOCTEXT("SubjectNoProfile", "HumanMotion, sem perfil");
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
	UpdateComparison();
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
		HUD->SelectedFeature = SelectedFeature;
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
	AddKey(EKeys::L, [this]() { CycleLocomotionProfile(); });
	AddKey(EKeys::I, [this]() { SelectNextFeature(); });
	AddKey(EKeys::Y, [this]() { ToggleSelectedFeature(); });
	AddKey(EKeys::B, [this]() { ToggleBodyControlDemo(); });
	AddKey(EKeys::G, [this]() { ToggleComparison(); });
	MappingContext->MapKey(AddKey(EKeys::F, [this]() { Interact(); }), EKeys::Gamepad_DPad_Up);
	MappingContext->MapKey(AddKey(EKeys::X, [this]() { CancelInteraction(); }), EKeys::Gamepad_DPad_Down);
	AddKey(EKeys::Z, [this]() { CycleApproachMode(); });
	AddKey(EKeys::Period, [this]() { CycleHand(); });
	AddKey(EKeys::Q, [this]() { CycleReachProfile(); });
	AddKey(EKeys::Comma, [this]() { CycleInteractionView(); });
	if (HUD)
	{
		HUD->InteractKey = EKeys::F.GetDisplayName();
		HUD->CancelKey = EKeys::X.GetDisplayName();
	}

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
	ConfigureInteraction(*Pawn);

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
	DestroyComparison();
	if (const APawn* Pawn = ConfiguredPawn.Get())
	{
		UHMBodyControlComponent* BodyControl = Pawn->FindComponentByClass<UHMBodyControlComponent>();
		if (BodyControl && BodyControl->HasBegunPlay() && BodyControl->IsRightArmDemoActive())
		{
			BodyControl->ToggleRightArmDemo();
		}
		UHMInteractionComponent* Interaction = Pawn->FindComponentByClass<UHMInteractionComponent>();
		if (Interaction && Interaction->HasBegunPlay())
		{
			// Quem fica para trás solta o objeto e a vaga nele.
			Interaction->Interrupt();
		}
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
	ReleaseInteraction();

	if (HUD)
	{
		HUD->SetTelemetry(nullptr);
	}
	ConfiguredPawn.Reset();
}

void AHMLabDirector::ConfigureInteraction(APawn& Pawn)
{
	if (!Pawn.FindComponentByClass<UHMInteractionComponent>())
	{
		return;
	}
	UHMInteractionDebugComponent* Debug = Pawn.FindComponentByClass<UHMInteractionDebugComponent>();
	if (!Debug)
	{
		if (!FallbackInteractionDebug)
		{
			FallbackInteractionDebug = NewObject<UHMInteractionDebugComponent>(this, NAME_None, RF_Transient);
			FallbackInteractionDebug->RegisterComponent();
		}
		FallbackInteractionDebug->SetCharacter(&Pawn);
		Debug = FallbackInteractionDebug;
	}
	InteractionDebug = Debug;
	InteractionDrawBaseline = Debug->GetDrawFlags();
	if (!bInitialized)
	{
		InteractionDrawFlags = InteractionDrawBaseline;
	}
	Debug->SetDrawFlags(InteractionDrawFlags);

	Awareness = Pawn.FindComponentByClass<UHMSpatialAwarenessComponent>();
	if (Awareness.IsValid())
	{
		Awareness->OnSelectionChanged.AddUniqueDynamic(this, &AHMLabDirector::HandleSelectionChanged);
		HighlightTarget(Awareness->GetSelected());
	}
}

void AHMLabDirector::ReleaseInteraction()
{
	UHMInteractionDebugComponent* Debug = InteractionDebug.Get();
	if (Debug && Debug->HasBegunPlay())
	{
		Debug->SetDrawFlags(InteractionDrawBaseline);
		if (Debug == FallbackInteractionDebug)
		{
			Debug->SetCharacter(nullptr);
		}
	}
	InteractionDebug.Reset();

	if (UHMSpatialAwarenessComponent* Source = Awareness.Get())
	{
		Source->OnSelectionChanged.RemoveDynamic(this, &AHMLabDirector::HandleSelectionChanged);
	}
	Awareness.Reset();
	const UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown)
	{
		HighlightTarget(FHMInteractionPointRef());
	}
	HighlightedTarget.Reset();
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

	if (UHMInteractionComponent* Interaction = GetInteraction())
	{
		// O alvo ficou para trás: o braço apontaria para ele do outro lado do mapa. Também numa interação que o jogador não pode cancelar.
		Interaction->Interrupt();
	}
	if (UHMCharacterTelemetryComponent* Component = Telemetry.Get())
	{
		Component->NotifyTeleport();
	}
	if (!HumanMotion::LabDirectorPrivate::TeleportPawn(*Pawn, FeetTransform, false))
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("O personagem não pôde ser teleportado para %s."), *FeetTransform.GetLocation().ToCompactString());
		return false;
	}
	PlaceComparison(FeetTransform, true);
	Controller->SetControlRotation(FRotator(0.0, FeetTransform.Rotator().Yaw, 0.0));
	if (Controller->PlayerCameraManager)
	{
		Controller->PlayerCameraManager->SetGameCameraCutThisFrame();
	}

	LastPoint = FeetTransform;
	bCameraNeedsSnap = true;
	return true;
}

void AHMLabDirector::AlignBody(APawn& Pawn)
{
	const ACharacter* Character = Cast<ACharacter>(&Pawn);
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (UAnimInstance* Instance = Mesh ? Mesh->GetAnimInstance() : nullptr)
	{
		if (Mesh->IsRunningParallelEvaluation())
		{
			Mesh->HandleExistingParallelEvaluationTask(true, true);
		}
		Instance->InitializeAnimation();
	}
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

	// O outro personagem não gira em torno do jogador: quando este vira, quem estava à direita passa para a esquerda.
	const double Across = FRotator(0.0, Yaw, 0.0).UnrotateVector(GetComparisonSeparation(*Pawn)).Y;
	double NewSide = CameraSide;
	if (!bComparisonActive)
	{
		NewSide = 1.0;
	}
	else if (FMath::Abs(Across) > CameraSideTolerance)
	{
		NewSide = Across > 0.0 ? -1.0 : 1.0;
	}
	if (NewSide != CameraSide)
	{
		CameraSide = NewSide;
		// Um corte: deslizando de um lado ao outro, a câmera atravessaria os personagens.
		bCameraNeedsSnap |= Camera == EHMReviewCamera::Side || Camera == EHMReviewCamera::ThreeQuarter || Camera == EHMReviewCamera::FeetCloseUp;
	}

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

FVector AHMLabDirector::GetComparisonSeparation(const APawn& Pawn) const
{
	if (!bComparisonActive || !IsValid(ComparisonPawn))
	{
		return FVector::ZeroVector;
	}
	// Só no plano: a altura do alvo já é suavizada, e somar a do outro devolveria à câmera os degraus que ele sobe.
	const FVector Separation = ComparisonPawn->GetActorLocation() - Pawn.GetActorLocation();
	return FVector(Separation.X, Separation.Y, 0.0).GetClampedToMaxSize2D(HumanMotion::LabDirectorPrivate::ComparisonFramingLimit);
}

AHMLabDirector::FCameraPose AHMLabDirector::ComputeCameraPose(const APawn& Pawn) const
{
	using namespace HumanMotion::LabDirectorPrivate;

	const FRotator Heading(0.0, SmoothedYaw, 0.0);

	// Com o personagem de comparação em cena, as câmeras gerais recuam e miram o meio, para caberem os dois. A lateral e a dos
	// pés continuam no jogador, mas do lado oposto: daquele em que o outro está, ficariam dentro dele.
	const bool bFrameBoth = bComparisonActive && Camera != EHMReviewCamera::Side && Camera != EHMReviewCamera::FeetCloseUp
		&& Camera != EHMReviewCamera::Observation;
	const FVector Centre = bFrameBoth ? SmoothedTarget + GetComparisonSeparation(Pawn) * 0.5 : SmoothedTarget;
	const double Reach = bFrameBoth ? ComparisonCameraReach : 1.0;
	const FVector Chest = Centre + FVector(0.0, 0.0, ChestHeight);

	FCameraPose Pose;
	FVector LookAt = Chest;
	switch (Camera)
	{
	case EHMReviewCamera::Side:
		Pose.Location = Centre + Heading.RotateVector(FVector(0.0, 240.0 * CameraSide, 105.0));
		break;
	case EHMReviewCamera::Front:
		Pose.Location = Centre + Heading.RotateVector(FVector(280.0 * Reach, 0.0, 120.0));
		Pose.FieldOfView = 70.0f;
		break;
	case EHMReviewCamera::Rear:
		Pose.Location = Centre + Heading.RotateVector(FVector(-280.0 * Reach, 0.0, 130.0));
		Pose.FieldOfView = 70.0f;
		break;
	case EHMReviewCamera::Top:
		// Olhar para baixo é degenerado para uma direção: o yaw precisa vir do personagem.
		Pose.Location = Centre + FVector(0.0, 0.0, 450.0 * Reach);
		Pose.Rotation = FRotator(-90.0, SmoothedYaw, 0.0).Quaternion();
		Pose.FieldOfView = 70.0f;
		return Pose;
	case EHMReviewCamera::ThreeQuarter:
		Pose.Location = Centre + Heading.RotateVector(FVector(210.0 * Reach, 210.0 * Reach * CameraSide, 145.0));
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
		Pose.Location = LookAt + Heading.RotateVector(FVector(25.0, 107.0 * CameraSide, 10.0));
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
		Pose.Location = Centre + FVector(-250.0, 250.0, 200.0) * Reach;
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
	Lines.Add(MakeHelpLine(TEXT("L"), LOCTEXT("HelpProfile", "Próximo perfil de locomoção")));
	Lines.Add(MakeHelpLine(TEXT("I"), LOCTEXT("HelpSelectFeature", "Escolher a funcionalidade da locomoção")));
	Lines.Add(MakeHelpLine(TEXT("Y"), LOCTEXT("HelpToggleFeature", "Ligar ou desligar a funcionalidade escolhida")));
	Lines.Add(MakeHelpLine(TEXT("B"), LOCTEXT("HelpBodyControl", "Demonstração do braço direito")));
	Lines.Add(MakeHelpLine(TEXT("G"), ComparisonPawnClass.IsNull()
		? LOCTEXT("HelpComparisonUnavailable", "Personagem de comparação (sem classe definida)")
		: LOCTEXT("HelpComparison", "Personagem de comparação, com as mesmas entradas")));
	Lines.Add(MakeHelpLine(TEXT("F"), LOCTEXT("HelpInteract", "Tocar o alvo ou soltar (no controle, direcional para cima)")));
	Lines.Add(MakeHelpLine(TEXT("X"), LOCTEXT("HelpCancel", "Cancelar a interação (no controle, direcional para baixo)")));
	Lines.Add(MakeHelpLine(TEXT("Z"), LOCTEXT("HelpApproach", "Modo de aproximação: manual / assistido / automático")));
	Lines.Add(MakeHelpLine(TEXT("."), LOCTEXT("HelpHand", "Mão: automática / esquerda / direita")));
	Lines.Add(MakeHelpLine(TEXT("Q"), LOCTEXT("HelpReachProfile", "Próximo estilo de alcance")));
	Lines.Add(MakeHelpLine(TEXT(","), LOCTEXT("HelpInteractionView", "Próxima vista dos visuais da interação")));
	Lines.Add(MakeHelpLine(TEXT("H"), LOCTEXT("HelpHelp", "Mostrar ou ocultar esta ajuda")));
	Lines.Add(MakeHelpLine(FString(), LOCTEXT("HelpCharacter", "Os controles do próprio personagem continuam ativos.")));
	Lines.Add(MakeHelpLine(FString(), LOCTEXT("HelpMovement", "Em qualquer câmera, andar é relativo à direção de controle do jogo.")));
	HUD->HelpLines = MoveTemp(Lines);
}

void AHMLabDirector::ShowNotice(const FText& Text) const
{
	if (HUD)
	{
		HUD->ShowNotice(Text);
	}
}

// --- Locomoção ---

UHMLocomotionComponent* AHMLabDirector::GetLocomotion() const
{
	const APawn* Pawn = ConfiguredPawn.Get();
	return Pawn ? Pawn->FindComponentByClass<UHMLocomotionComponent>() : nullptr;
}

UHMLocomotionComponent* AHMLabDirector::RequireLocomotion() const
{
	UHMLocomotionComponent* Locomotion = GetLocomotion();
	if (!Locomotion)
	{
		ShowNotice(LOCTEXT("NoLocomotion", "Este personagem não usa a locomoção do HumanMotion."));
	}
	return Locomotion;
}

void AHMLabDirector::CycleLocomotionProfile()
{
	UHMLocomotionComponent* Locomotion = RequireLocomotion();
	if (!Locomotion)
	{
		return;
	}
	if (Locomotion->Profiles.IsEmpty())
	{
		ShowNotice(LOCTEXT("NoProfiles", "O personagem não tem perfis de locomoção cadastrados."));
		return;
	}
	Locomotion->CycleProfile();
	const UHMCharacterLocomotionProfile* Profile = Locomotion->GetProfile();
	const FText ProfileName = Profile ? FText::FromName(Profile->ProfileName) : LOCTEXT("ProfileNone", "nenhum");
	ShowNotice(FText::Format(LOCTEXT("ProfileChanged", "Perfil de locomoção: {0}"), ProfileName));
	UE_LOG(LogHumanMotionLab, Log, TEXT("Perfil de locomoção: %s."), *ProfileName.ToString());
}

void AHMLabDirector::SelectNextFeature()
{
	const UHMLocomotionComponent* Locomotion = RequireLocomotion();
	if (!Locomotion)
	{
		return;
	}
	SelectedFeature = static_cast<EHMLocomotionFeature>((static_cast<uint8>(SelectedFeature) + 1) % static_cast<uint8>(EHMLocomotionFeature::Count));
	if (HUD)
	{
		HUD->SelectedFeature = SelectedFeature;
	}
	ShowNotice(FText::Format(Locomotion->IsFeatureEnabled(SelectedFeature)
		? LOCTEXT("FeatureSelectedOn", "{0} (escolhida, ligada)")
		: LOCTEXT("FeatureSelectedOff", "{0} (escolhida, desligada)"), UHMDebugHUDWidget::GetFeatureName(SelectedFeature)));
}

void AHMLabDirector::ToggleSelectedFeature()
{
	UHMLocomotionComponent* Locomotion = RequireLocomotion();
	if (!Locomotion)
	{
		return;
	}
	const bool bEnable = !Locomotion->IsFeatureEnabled(SelectedFeature);
	Locomotion->SetFeatureEnabled(SelectedFeature, bEnable);
	const FText FeatureName = UHMDebugHUDWidget::GetFeatureName(SelectedFeature);
	ShowNotice(FText::Format(bEnable ? LOCTEXT("FeatureOn", "{0}: ligado") : LOCTEXT("FeatureOff", "{0}: desligado"), FeatureName));
	UE_LOG(LogHumanMotionLab, Log, TEXT("%s: %s."), *FeatureName.ToString(), bEnable ? TEXT("ligado") : TEXT("desligado"));
}

void AHMLabDirector::ToggleBodyControlDemo()
{
	const APawn* Pawn = ConfiguredPawn.Get();
	UHMBodyControlComponent* BodyControl = Pawn ? Pawn->FindComponentByClass<UHMBodyControlComponent>() : nullptr;
	if (!BodyControl)
	{
		ShowNotice(LOCTEXT("NoBodyControl", "Este personagem não tem controle corporal."));
		return;
	}
	const bool bWasActive = BodyControl->IsRightArmDemoActive();
	BodyControl->ToggleRightArmDemo();
	if (BodyControl->IsRightArmDemoActive())
	{
		ShowNotice(LOCTEXT("ArmDemoOn", "Demonstração do braço direito: ligada"));
	}
	else
	{
		ShowNotice(bWasActive
			? LOCTEXT("ArmDemoOff", "Demonstração do braço direito: encerrada")
			: LOCTEXT("ArmDemoRefused", "O braço direito está sob outro controle: a demonstração foi recusada."));
	}
}

// --- Interação ---

UHMInteractionComponent* AHMLabDirector::GetInteraction() const
{
	const APawn* Pawn = ConfiguredPawn.Get();
	return Pawn ? Pawn->FindComponentByClass<UHMInteractionComponent>() : nullptr;
}

UHMReachComponent* AHMLabDirector::GetReach() const
{
	const APawn* Pawn = ConfiguredPawn.Get();
	return Pawn ? Pawn->FindComponentByClass<UHMReachComponent>() : nullptr;
}

UHMInteractionComponent* AHMLabDirector::RequireInteraction() const
{
	UHMInteractionComponent* Interaction = GetInteraction();
	if (!Interaction)
	{
		ShowNotice(LOCTEXT("NoInteraction", "Este personagem não interage com objetos."));
	}
	return Interaction;
}

void AHMLabDirector::Interact()
{
	UHMInteractionComponent* Interaction = RequireInteraction();
	if (!Interaction)
	{
		return;
	}
	const FHMInteractionRecord& Record = Interaction->GetRecord();
	const bool bWasInteracting = Interaction->IsInteracting();
	const int32 PreviousId = Record.Id;
	const FText Selected = FText::FromString(Awareness.IsValid() ? Awareness->GetSelected().Describe() : FString());

	if (Interaction->Interact())
	{
		const bool bReleased = bWasInteracting && Record.Id == PreviousId && Record.Outcome == EHMInteractionOutcome::Completed;
		ShowNotice(bReleased ? LOCTEXT("InteractRelease", "Soltar") : FText::Format(LOCTEXT("InteractStart", "Tocar: {0}"), Selected));
	}
	else if (Record.Id != PreviousId)
	{
		ShowNotice(FText::Format(LOCTEXT("InteractRefused", "{0}: {1}"), FText::FromString(Record.Target.Describe()),
			FText::FromString(HumanMotion::Reach::ToString(Record.Reason))));
	}
	else if (Interaction->IsInteracting())
	{
		ShowNotice(FText::Format(LOCTEXT("InteractBusy", "Já em andamento: {0}"), FText::FromString(Record.Target.Describe())));
	}
	else if (Interaction->HasPending())
	{
		ShowNotice(LOCTEXT("InteractWaiting", "Outro pedido já espera o braço."));
	}
	else
	{
		ShowNotice(LOCTEXT("InteractNoTarget", "Nenhum alvo que dê para tocar daqui."));
	}
}

void AHMLabDirector::CancelInteraction()
{
	UHMInteractionComponent* Interaction = RequireInteraction();
	if (!Interaction)
	{
		return;
	}
	const bool bWasInteracting = Interaction->IsInteracting() || Interaction->HasPending();
	Interaction->Cancel();
	ShowNotice(!bWasInteracting ? LOCTEXT("CancelNothing", "Nenhuma interação em andamento.")
		: Interaction->IsInteracting() || Interaction->HasPending() ? LOCTEXT("CancelLocked", "Esta interação não pode ser cancelada.")
		: LOCTEXT("CancelDone", "Interação cancelada."));
}

void AHMLabDirector::CycleApproachMode()
{
	UHMInteractionComponent* Interaction = RequireInteraction();
	if (!Interaction)
	{
		return;
	}
	constexpr uint8 NumModes = static_cast<uint8>(EHMApproachMode::Automatic) + 1;
	Interaction->SetMode(static_cast<EHMApproachMode>((static_cast<uint8>(Interaction->Defaults.Mode) + 1) % NumModes));
	const FText ModeName = UHMDebugHUDWidget::GetApproachModeName(Interaction->Defaults.Mode);
	ShowNotice(FText::Format(LOCTEXT("ApproachModeChanged", "Modo de aproximação: {0}"), ModeName));
	UE_LOG(LogHumanMotionLab, Log, TEXT("Modo de aproximação: %s."), *ModeName.ToString());
}

void AHMLabDirector::CycleHand()
{
	UHMInteractionComponent* Interaction = RequireInteraction();
	if (!Interaction)
	{
		return;
	}
	const EHMHandRule Current = Interaction->Defaults.Hand;
	Interaction->SetHand(Current == EHMHandRule::OnlyLeft ? EHMHandRule::OnlyRight : Current == EHMHandRule::OnlyRight ? EHMHandRule::Any : EHMHandRule::OnlyLeft);
	const FText HandName = UHMDebugHUDWidget::GetHandRuleName(Interaction->Defaults.Hand);
	ShowNotice(FText::Format(LOCTEXT("HandChanged", "Mão: {0}"), HandName));
	UE_LOG(LogHumanMotionLab, Log, TEXT("Mão: %s."), *HandName.ToString());
}

void AHMLabDirector::CycleReachProfile()
{
	UHMReachComponent* Reach = RequireInteraction() ? GetReach() : nullptr;
	if (!Reach)
	{
		return;
	}
	const int32 NumProfiles = Reach->Profiles.Num();
	const int32 Current = Reach->Profiles.IndexOfByKey(Reach->Profile);
	UHMReachProfile* Next = nullptr;
	for (int32 Step = 1; Step <= NumProfiles && !Next; ++Step)
	{
		// A lista é editada à mão e pode ter entradas vazias.
		Next = Reach->Profiles[(Current + Step) % NumProfiles];
	}
	if (!Next)
	{
		ShowNotice(LOCTEXT("NoReachProfiles", "O personagem não tem estilos de alcance cadastrados."));
		return;
	}
	Reach->SetProfile(Next);
	ShowNotice(FText::Format(LOCTEXT("ReachProfileChanged", "Estilo de alcance: {0}"), FText::FromName(Next->ProfileName)));
	UE_LOG(LogHumanMotionLab, Log, TEXT("Estilo de alcance: %s."), *Next->ProfileName.ToString());
}

void AHMLabDirector::CycleInteractionView()
{
	UHMInteractionDebugComponent* Debug = RequireInteraction() ? InteractionDebug.Get() : nullptr;
	if (!Debug)
	{
		return;
	}
	const FText ViewName = Debug->CycleView();
	InteractionDrawFlags = Debug->GetDrawFlags();
	ShowNotice(FText::Format(LOCTEXT("InteractionViewChanged", "Visuais da interação: {0}"), ViewName));
}

void AHMLabDirector::HandleSelectionChanged(const FHMInteractionPointRef& Previous, const FHMInteractionPointRef& Current)
{
	HighlightTarget(Current);
}

void AHMLabDirector::HighlightTarget(const FHMInteractionPointRef& Selected)
{
	const UHMInteractionTargetComponent* Component = Selected.Target.Get();
	AHMTouchTarget* Next = Component ? Cast<AHMTouchTarget>(Component->GetOwner()) : nullptr;
	AHMTouchTarget* Lit = HighlightedTarget.Get();
	if (Next == Lit)
	{
		return;
	}
	if (Lit)
	{
		Lit->SetSelected(false);
	}
	if (Next)
	{
		Next->SetSelected(true);
	}
	HighlightedTarget = Next;
}

// --- Personagem de comparação ---

void AHMLabDirector::ToggleComparison()
{
	if (bComparisonActive)
	{
		DestroyComparison();
		ShowNotice(LOCTEXT("ComparisonOff", "Personagem de comparação removido."));
		return;
	}
	if (ComparisonPawnClass.IsNull())
	{
		ShowNotice(LOCTEXT("ComparisonUnavailable", "Comparação indisponível: defina Comparison Pawn Class no diretor do laboratório."));
		return;
	}
	if (!SpawnComparison())
	{
		UE_LOG(LogHumanMotionLab, Warning, TEXT("Não foi possível criar o personagem de comparação (%s)."), *ComparisonPawnClass.ToString());
		ShowNotice(LOCTEXT("ComparisonFailed", "Não foi possível criar o personagem de comparação. Veja o log."));
		return;
	}
	ShowNotice(LOCTEXT("ComparisonOn", "Comparação ligada: os dois personagens recebem as mesmas entradas."));
}

bool AHMLabDirector::SpawnComparison()
{
	using namespace HumanMotion::LabDirectorPrivate;

	UWorld* World = GetWorld();
	APawn* Leader = ConfiguredPawn.Get();
	UClass* PawnClass = ComparisonPawnClass.LoadSynchronous();
	if (!World || !Leader || !PawnClass)
	{
		return false;
	}

	const FRotator Facing(0.0, Leader->GetActorRotation().Yaw, 0.0);
	const FTransform SpawnTransform(Facing, Leader->GetActorLocation() + Facing.RotateVector(ComparisonOffset));
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ComparisonController = World->SpawnActor<AHMComparisonController>(Parameters);

	Parameters.bDeferConstruction = true;
	APawn* Twin = World->SpawnActor<APawn>(PawnClass, SpawnTransform, Parameters);
	if (Twin)
	{
		// A classe pode pedir um jogador ou uma IA ao nascer; quem conduz este é só o controlador de comparação.
		Twin->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		Twin->AutoPossessAI = EAutoPossessAI::Disabled;
		Twin->FinishSpawning(SpawnTransform);
	}
	ComparisonPawn = Twin;
	bComparisonActive = true;
	if (!ComparisonController || !IsValid(Twin))
	{
		DestroyComparison();
		return false;
	}

	// Só o de comparação muda: ignorar basta de um dos lados, e o personagem do jogador continua como o jogo o fez. Ignorar
	// também os traços evita que câmera, pés e telemetria do jogador encontrem o outro no caminho.
	const UPrimitiveComponent* LeaderRoot = Cast<UPrimitiveComponent>(Leader->GetRootComponent());
	const ECollisionChannel LeaderChannel = LeaderRoot ? LeaderRoot->GetCollisionObjectType() : ECC_Pawn;
	TInlineComponentArray<UPrimitiveComponent*> Primitives(Twin);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		for (const ECollisionChannel Channel : { LeaderChannel, ECC_Visibility, ECC_Camera })
		{
			Primitive->SetCollisionResponseToChannel(Channel, ECR_Ignore);
		}
	}

	ComparisonController->Possess(Twin);
	const UPawnMovementComponent* LeaderMovement = Leader->GetMovementComponent();
	PlaceComparison(FTransform(Facing, GetFeet(*Leader)), !LeaderMovement || LeaderMovement->IsMovingOnGround());
	ComparisonController->Follow(*Leader, MirroredVariables);
	if (UPawnMovementComponent* TwinMovement = Twin->GetMovementComponent(); TwinMovement && LeaderMovement)
	{
		// Ligada em movimento, a comparação não deve começar por uma arrancada que só um deles faz.
		TwinMovement->Velocity = LeaderMovement->Velocity;
	}

	PlayerLabel = CreateLabel();
	ComparisonLabel = CreateLabel();
	bCameraNeedsSnap = true;
	UE_LOG(LogHumanMotionLab, Log, TEXT("Personagem de comparação criado: %s."), *PawnClass->GetName());
	return true;
}

void AHMLabDirector::PlaceComparison(const FTransform& LeaderFeet, bool bOnFloor)
{
	using namespace HumanMotion::LabDirectorPrivate;

	if (!bComparisonActive || !IsValid(ComparisonPawn))
	{
		return;
	}

	const FRotator Facing(0.0, LeaderFeet.Rotator().Yaw, 0.0);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HMLabComparisonFloor), false, ConfiguredPawn.Get());
	Params.AddIgnoredActor(ComparisonPawn.Get());

	const FVector Candidates[] = { ComparisonOffset, FVector(ComparisonOffset.X, -ComparisonOffset.Y, ComparisonOffset.Z) };
	for (const FVector& Candidate : Candidates)
	{
		FVector Feet = LeaderFeet.GetLocation() + Facing.RotateVector(Candidate);
		if (bOnFloor)
		{
			FHitResult Hit;
			const FVector Reach(0.0, 0.0, ComparisonFloorReach);
			if (!GetWorld()->LineTraceSingleByChannel(Hit, Feet + Reach, Feet - Reach, ECC_Visibility, Params) || Hit.bStartPenetrating)
			{
				continue;
			}
			Feet.Z = Hit.ImpactPoint.Z;
		}
		if (TeleportPawn(*ComparisonPawn, FTransform(Facing, Feet), true))
		{
			return;
		}
	}

	// Os dois não colidem: sobrepostos ainda se comparam, e é melhor do que um deles nascer dentro de uma parede.
	UE_LOG(LogHumanMotionLab, Warning, TEXT("Não há espaço ao lado do jogador: o personagem de comparação ficou no mesmo ponto."));
	TeleportPawn(*ComparisonPawn, LeaderFeet, false);
}

void AHMLabDirector::UpdateComparison()
{
	if (!bComparisonActive)
	{
		return;
	}
	const APawn* Leader = ConfiguredPawn.Get();
	if (!Leader || !IsValid(ComparisonPawn))
	{
		DestroyComparison();
		ShowNotice(LOCTEXT("ComparisonLost", "O personagem de comparação deixou de existir e a comparação foi encerrada."));
		return;
	}
	UpdateLabel(PlayerLabel, *Leader);
	UpdateLabel(ComparisonLabel, *ComparisonPawn);
}

void AHMLabDirector::DestroyComparison()
{
	if (!bComparisonActive)
	{
		return;
	}
	bComparisonActive = false;
	bCameraNeedsSnap = true;

	const UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown)
	{
		// O personagem leva junto o controlador que o possui; a segunda verificação cobre o que ficou sem par.
		if (IsValid(ComparisonPawn))
		{
			ComparisonPawn->Destroy();
		}
		if (IsValid(ComparisonController))
		{
			ComparisonController->Destroy();
		}
		for (UTextRenderComponent* Label : { PlayerLabel.Get(), ComparisonLabel.Get() })
		{
			if (IsValid(Label))
			{
				Label->DestroyComponent();
			}
		}
	}
	ComparisonPawn = nullptr;
	ComparisonController = nullptr;
	PlayerLabel = nullptr;
	ComparisonLabel = nullptr;
}

UTextRenderComponent* AHMLabDirector::CreateLabel()
{
	// Texto no mundo, e não no HUD: a interface não entra nas sequências de imagens, e é nelas que mais importa saber quem é quem.
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this, NAME_None, RF_Transient);
	Label->SetupAttachment(GetRootComponent());
	Label->SetAbsolute(true, true, true);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(HumanMotion::LabDirectorPrivate::LabelSize);
	Label->SetText(FText::GetEmpty());
	Label->SetCastShadow(false);
	Label->RegisterComponent();
	return Label;
}

void AHMLabDirector::UpdateLabel(UTextRenderComponent* Label, const APawn& Pawn) const
{
	using namespace HumanMotion::LabDirectorPrivate;

	if (!Label)
	{
		return;
	}
	const FText Subject = DescribeSubject(Pawn);
	if (!Subject.EqualTo(Label->Text))
	{
		Label->SetText(Subject);
	}
	// Oposta à da câmera, e não apontada para ela: assim o texto fica reto também na vista superior.
	const FRotator View = Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetCameraRotation() : Controller->GetControlRotation();
	const FVector Head = GetFeet(Pawn) + FVector(0.0, 0.0, 2.0 * GetCentreHeight(Pawn) + LabelClearance);
	Label->SetWorldLocationAndRotation(Head, FRotator(-View.Pitch, View.Yaw + 180.0, 0.0));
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
	UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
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
	FailedImages = 0;
	CaptureResolution = FIntPoint::ZeroValue;
	CaptureExtension.Reset();
	PendingImage.Reset();
	CaptureMarks.Reset();
	CapturedSessions.Reset();
	bImagePending = false;
	bCapturing = true;
	NoteCaptureState();

	HumanMotion::LabDirectorPrivate::RequestFixedTimeStep(ActiveFrameRate);

	FSceneViewport* SceneViewport = ViewportClient->GetGameViewport();
	if (SceneViewport && !SceneViewport->HasFixedSize() && CaptureSize.X > 0 && CaptureSize.Y > 0)
	{
		// Na janela a imagem fica esticada durante a gravação; o que é gravado sai na proporção pedida.
		SceneViewport->SetFixedViewportSize(CaptureSize.X, CaptureSize.Y);
		bViewportResized = true;
	}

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
	// Tempo, perfil e funcionalidades também mudam por fora deste ator, como pelo comando slomo ou por um teste.
	const FCaptureMark Current = DescribeCaptureState();
	const FCaptureMark* Last = CaptureMarks.IsEmpty() ? nullptr : &CaptureMarks.Last();
	if (!Last || !FMath::IsNearlyEqual(Last->TimeScale, Current.TimeScale) || Last->bHasLocomotion != Current.bHasLocomotion
		|| Last->Profile != Current.Profile || Last->FeatureMask != Current.FeatureMask || Last->bComparison != Current.bComparison)
	{
		CaptureMarks.Add(Current);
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
	if (!bHDR)
	{
		SaveImageInBackground(*Viewport);
		return;
	}
	FScreenshotRequest::RequestScreenshot(PendingImage, false, false, bHDR);
	// O motor recorta a imagem pela resolução da última captura feita no processo. Zero, o valor inicial, é "sem recorte".
	GScreenshotResolutionX = 0;
	GScreenshotResolutionY = 0;
}

void AHMLabDirector::SaveImageInBackground(FViewport& Viewport)
{
	// A captura do motor comprime na thread do jogo: em 1080p são cerca de 0,3 s por imagem.
	TArray<FColor> Pixels;
	if (GetViewportScreenShot(&Viewport, Pixels) && Pixels.Num() == CaptureResolution.X * CaptureResolution.Y)
	{
		if (ImageWrites.Num() >= HumanMotion::LabDirectorPrivate::MaxImageWrites)
		{
			FinishImageWrite();
		}
		ImageWrites.Add(Async(EAsyncExecution::ThreadPool, [Pixels = MoveTemp(Pixels), Size = CaptureResolution, Path = PendingImage]() mutable
		{
			for (FColor& Pixel : Pixels)
			{
				Pixel.A = 255;
			}
			return FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y));
		}));
		++CapturedFrames;
		bImagePending = false;
	}
	PendingImage.Reset();
}

void AHMLabDirector::FinishImageWrite()
{
	if (!ImageWrites[0].Get())
	{
		++FailedImages;
	}
	ImageWrites.RemoveAt(0);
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
	while (!ImageWrites.IsEmpty())
	{
		FinishImageWrite();
	}
	if (FailedImages > 0)
	{
		UE_LOG(LogHumanMotionLab, Error, TEXT("%d imagens não puderam ser gravadas em %s. Confira o espaço em disco."), FailedImages, *CaptureDirectory);
	}

	UGameViewportClient::OnViewportRendered().Remove(ViewportRenderedHandle);
	FScreenshotRequest::OnScreenshotRequestProcessed().Remove(ScreenshotProcessedHandle);
	ViewportRenderedHandle.Reset();
	ScreenshotProcessedHandle.Reset();
	HumanMotion::LabDirectorPrivate::RequestFixedTimeStep(0);
	if (bViewportResized)
	{
		bViewportResized = false;
		UGameViewportClient* ViewportClient = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
		if (FSceneViewport* SceneViewport = ViewportClient ? ViewportClient->GetGameViewport() : nullptr)
		{
			SceneViewport->SetFixedViewportSize(0, 0);
		}
	}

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
	Info->SetNumberField(TEXT("failedImages"), FailedImages);
	if (CapturedFrames > 0)
	{
		Info->SetStringField(TEXT("pattern"), TEXT("frame_%05d.") + CaptureExtension);
		Info->SetStringField(TEXT("resolution"), FString::Printf(TEXT("%dx%d"), CaptureResolution.X, CaptureResolution.Y));
	}
	const UWorld* World = GetWorld();
	Info->SetStringField(TEXT("map"), World ? UWorld::RemovePIEPrefix(World->GetMapName()) : FString());
	Info->SetStringField(TEXT("camera"), GetCameraId(CaptureMarks.IsEmpty() ? Camera : CaptureMarks[0].Camera));

	// Sem o componente de locomoção os campos não existem: um perfil "vazio" seria lido como o do personagem original.
	const auto WriteLocomotion = [](FJsonObject& Object, const FCaptureMark& Mark)
	{
		if (Mark.bHasLocomotion)
		{
			Object.SetStringField(TEXT("locomotionProfile"), Mark.Profile.ToString());
			Object.SetNumberField(TEXT("featureMask"), Mark.FeatureMask);
		}
		Object.SetBoolField(TEXT("comparison"), Mark.bComparison);
	};
	WriteLocomotion(*Info, CaptureMarks.IsEmpty() ? DescribeCaptureState() : CaptureMarks[0]);

	TArray<TSharedPtr<FJsonValue>> Changes;
	for (const FCaptureMark& Mark : CaptureMarks)
	{
		const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("image"), Mark.Image);
		Entry->SetStringField(TEXT("camera"), GetCameraId(Mark.Camera));
		Entry->SetNumberField(TEXT("timeScale"), Mark.TimeScale);
		WriteLocomotion(*Entry, Mark);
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

AHMLabDirector::FCaptureMark AHMLabDirector::DescribeCaptureState() const
{
	FCaptureMark Mark;
	Mark.Image = CapturedFrames;
	Mark.Camera = Camera;
	Mark.TimeScale = GetTimeScale();
	Mark.bComparison = bComparisonActive;
	if (const UHMLocomotionComponent* Locomotion = GetLocomotion())
	{
		const UHMCharacterLocomotionProfile* Profile = Locomotion->GetProfile();
		Mark.bHasLocomotion = true;
		Mark.Profile = Profile ? Profile->ProfileName : FName();
		Mark.FeatureMask = Locomotion->GetFeatureMask();
	}
	return Mark;
}

void AHMLabDirector::NoteCaptureState()
{
	if (bCapturing)
	{
		CaptureMarks.Add(DescribeCaptureState());
	}
}

void AHMLabDirector::MarkRecordedSessions()
{
	// Inclui sessões abertas no meio da sequência. A de um teste automatizado entra na lista, mas é descartada: a gravação o interrompe.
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
