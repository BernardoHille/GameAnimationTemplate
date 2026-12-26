// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Telemetry/HMCharacterTelemetryComponent.h"

#include "Algo/MinElement.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "AnimationRuntime.h"
#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreGlobals.h"
#include "Engine/HitResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "HumanMotionLog.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ReferenceSkeleton.h"
#include "Telemetry/HMMotionAnalysis.h"
#include "Telemetry/HMSkeletonProfile.h"
#include "Telemetry/HMStatistics.h"
#include "Telemetry/HMTelemetryExporter.h"
#include "UObject/Package.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMCharacterTelemetryComponent)

namespace HumanMotion::CharacterTelemetry
{
	constexpr double IdleSpeed = 5.0;   // cm/s
	constexpr double WalkSpeed = 260.0; // cm/s
	constexpr double RunSpeed = 600.0;  // cm/s

	/** Traço por pé: começa acima do ball para achar o piso mesmo com o pé enterrado, e desce o bastante para o balanço. */
	constexpr double FootTraceUp = 40.0;
	constexpr double FootTraceDown = 100.0;

	/** Folga sob a colisão de pawns sem CharacterMovement: em rampas, o centro do piso fica abaixo da base da cápsula. */
	constexpr double GroundTolerance = 15.0;
	/** Afastando-se do piso mais rápido que isto, o pawn já saltou, ainda que o traço alcance o chão. */
	constexpr double GroundSeparationSpeed = 50.0;

	/** Um minuto a 60 Hz. Reservar em blocos evita realocar durante a maior parte de uma sessão. */
	constexpr int32 SampleChunk = 3600;

	constexpr double ResolveRetrySeconds = 0.5;

	static FName GetMovementModeName(const UCharacterMovementComponent& Movement)
	{
		static const FName Inactive(TEXT("NoMovement"));
		static const FName Walking(TEXT("Walking"));
		static const FName NavWalking(TEXT("NavWalking"));
		static const FName Falling(TEXT("Falling"));
		static const FName Swimming(TEXT("Swimming"));
		static const FName Flying(TEXT("Flying"));
		static const FName Custom(TEXT("Custom"));
		static const FName Unknown(TEXT("Unknown"));

		switch (Movement.MovementMode.GetValue())
		{
		case MOVE_None:
			return Inactive;
		case MOVE_Walking:
			return Walking;
		case MOVE_NavWalking:
			return NavWalking;
		case MOVE_Falling:
			return Falling;
		case MOVE_Swimming:
			return Swimming;
		case MOVE_Flying:
			return Flying;
		case MOVE_Custom:
			return FName(Custom, NAME_EXTERNAL_TO_INTERNAL(static_cast<int32>(Movement.CustomMovementMode)));
		default:
			return Unknown;
		}
	}

	static bool ClassifyGait(FName Gait, EHMLocomotionType& OutType)
	{
		static const FName Walk(TEXT("Walk"));
		static const FName Walking(TEXT("Walking"));
		static const FName Jog(TEXT("Jog"));
		static const FName Run(TEXT("Run"));
		static const FName Running(TEXT("Running"));
		static const FName Sprint(TEXT("Sprint"));
		static const FName Sprinting(TEXT("Sprinting"));

		if (Gait == Walk || Gait == Walking)
		{
			OutType = EHMLocomotionType::Walk;
			return true;
		}
		if (Gait == Run || Gait == Running || Gait == Jog)
		{
			OutType = EHMLocomotionType::Run;
			return true;
		}
		if (Gait == Sprint || Gait == Sprinting)
		{
			OutType = EHMLocomotionType::Sprint;
			return true;
		}
		return false;
	}

	static EHMLocomotionType ClassifyLocomotion(const FHMFrameSample& Sample, bool bRootMotionMontage)
	{
		if (bRootMotionMontage)
		{
			return EHMLocomotionType::Scripted;
		}
		if (!Sample.bOnGround)
		{
			return EHMLocomotionType::InAir;
		}
		// A marcha declarada continua valendo com o personagem parado; só a velocidade distingue Idle.
		const bool bMoving = Sample.HorizontalSpeed >= IdleSpeed;
		if (Sample.bCrouched)
		{
			return bMoving ? EHMLocomotionType::CrouchMove : EHMLocomotionType::CrouchIdle;
		}
		if (!bMoving)
		{
			return EHMLocomotionType::Idle;
		}
		EHMLocomotionType Declared = EHMLocomotionType::Unknown;
		if (Sample.Has(EHMDataField::Gait) && ClassifyGait(Sample.Animation.Gait, Declared))
		{
			return Declared;
		}
		if (Sample.HorizontalSpeed < WalkSpeed)
		{
			return EHMLocomotionType::Walk;
		}
		return Sample.HorizontalSpeed < RunSpeed ? EHMLocomotionType::Run : EHMLocomotionType::Sprint;
	}

	/** Bones fora do LOD atual conservam uma transformação antiga: lê-los pareceria um pé rígido em relação ao corpo. */
	static bool IsBoneEvaluated(const USkeletalMeshComponent& Component, int32 BoneIndex)
	{
		return BoneIndex != INDEX_NONE
			&& Component.FillComponentSpaceTransformsRequiredBones.Contains(static_cast<FBoneIndexType>(BoneIndex));
	}

	static bool HasProfileBones(const USkeletalMeshComponent& Component, const UHMSkeletonProfile& Profile)
	{
		for (const FName Bone : { Profile.PelvisBone, Profile.LeftLeg.FootBone, Profile.LeftLeg.BallBone, Profile.RightLeg.FootBone, Profile.RightLeg.BallBone })
		{
			if (Component.GetBoneIndex(Bone) == INDEX_NONE)
			{
				return false;
			}
		}
		return true;
	}

	static double YawOf(const FVector& Direction)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
	}

	template <typename EnumType>
	static FString NameOf(EnumType Value)
	{
		return StaticEnum<EnumType>()->GetNameStringByValue(static_cast<int64>(Value));
	}

	static FString ToText(bool bValue)
	{
		return bValue ? TEXT("true") : TEXT("false");
	}
}

struct UHMCharacterTelemetryComponent::FCollectContext
{
	const AActor* Actor = nullptr;
	const ACharacter* Character = nullptr;
	const UCharacterMovementComponent* Movement = nullptr;
	const USkeletalMeshComponent* MeshComponent = nullptr;
	/** A pose foi finalizada neste frame. */
	bool bPosed = false;
	int32 MovementStateKey = 0;
	/** Ponto do piso sob a colisão; só vale com EHMDataField::FloorNormal disponível. */
	FVector FloorPoint = FVector::ZeroVector;
	FCollisionQueryParams TraceParams;
	FHMFootFrameContext Foot;
};

UHMCharacterTelemetryComponent::UHMCharacterTelemetryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

// --- Ciclo de vida ---

void UHMCharacterTelemetryComponent::BeginPlay()
{
	Super::BeginPlay();
	if (Level != EHMTelemetryLevel::Off)
	{
		Bind();
	}
}

void UHMCharacterTelemetryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bRecording)
	{
		EndSession(true);
	}
	Unbind();
	Super::EndPlay(EndPlayReason);
}

void UHMCharacterTelemetryComponent::Bind()
{
	if (PostTickHandle.IsValid())
	{
		return;
	}
	PostTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UHMCharacterTelemetryComponent::HandlePostActorTick);
	SinceLastSample = 0.0;
	LastTickFrame = 0;
	NextResolveSeconds = 0.0;
	// Um teleporte avisado com a coleta desligada não pertence ao que será medido agora.
	bPendingTeleport = false;
	ResetAnalyzers(bRecording);
	if (!bRecording)
	{
		Distance = 0.0;
		RestartSessionClock();
	}
	ResolveMesh();
}

void UHMCharacterTelemetryComponent::Unbind()
{
	if (PostTickHandle.IsValid())
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(PostTickHandle);
		PostTickHandle.Reset();
	}
	ReleaseMesh();
	bHasLatest = false;
	bPendingTeleport = false;
}

const UHMSkeletonProfile& UHMCharacterTelemetryComponent::GetProfile() const
{
	return SkeletonProfile ? *SkeletonProfile : *GetDefault<UHMSkeletonProfile>();
}

// --- Controle ---

void UHMCharacterTelemetryComponent::SetTelemetryLevel(EHMTelemetryLevel NewLevel)
{
	if (NewLevel == Level)
	{
		return;
	}
	if (NewLevel == EHMTelemetryLevel::Off)
	{
		if (bRecording)
		{
			EndSession(true);
		}
		Unbind();
		Level = EHMTelemetryLevel::Off;
		return;
	}
	Level = NewLevel;
	if (HasBegunPlay())
	{
		Bind();
	}
	if (bRecording)
	{
		Metadata.Add(TEXT("telemetryLevel"), HumanMotion::CharacterTelemetry::NameOf(Level));
	}
}

AActor* UHMCharacterTelemetryComponent::GetObservedActor() const
{
	return ObservedActor.IsExplicitlyNull() ? GetOwner() : ObservedActor.Get();
}

void UHMCharacterTelemetryComponent::SetObservedActor(AActor* NewActor)
{
	if (NewActor == GetOwner())
	{
		NewActor = nullptr;
	}
	const bool bSame = NewActor ? ObservedActor.Get() == NewActor : ObservedActor.IsExplicitlyNull();
	if (bSame)
	{
		return;
	}
	ObservedActor = NewActor;

	// Nenhuma derivada pode ligar dois atores diferentes.
	bHasLatest = false;
	bPendingTeleport = false;
	bWarnedMissingMesh = false;
	NextResolveSeconds = 0.0;
	ReleaseMesh();
	if (PostTickHandle.IsValid())
	{
		ResolveMesh();
	}
	if (bRecording)
	{
		UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("O ator observado mudou durante a sessão %s: o resumo mistura dois personagens."), *SessionId);
		AddEvent(HumanMotion::Events::Anomaly, FString::Printf(TEXT("Ator observado trocado para %s"), *GetNameSafe(GetObservedActor())));
		WriteSubjectMetadata();
	}
}

void UHMCharacterTelemetryComponent::SetSkeletonProfile(UHMSkeletonProfile* NewProfile)
{
	if (SkeletonProfile == NewProfile)
	{
		return;
	}
	SkeletonProfile = NewProfile;
	Probe.Reset();
	ResetAnalyzers(bRecording);
	if (PostTickHandle.IsValid())
	{
		// O perfil também decide qual mesh serve quando o ator não é um ACharacter.
		ResolveMesh();
	}
	if (bRecording)
	{
		UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("O perfil de esqueleto mudou durante a sessão %s: a estatística dos pés recomeçou."), *SessionId);
		AddEvent(HumanMotion::Events::Anomaly, TEXT("Perfil de esqueleto trocado; estatística dos pés reiniciada"));
		WriteEnvironmentMetadata();
		WriteSubjectMetadata();
	}
}

void UHMCharacterTelemetryComponent::NotifyTeleport()
{
	bPendingTeleport = true;
}

void UHMCharacterTelemetryComponent::AddEvent(FName EventName, const FString& Detail)
{
	if (!bRecording)
	{
		return;
	}
	FHMTelemetryEvent& Event = Events.AddDefaulted_GetRef();
	Event.Time = GetSessionClock();
	Event.Name = EventName;
	Event.Detail = Detail;
}

void UHMCharacterTelemetryComponent::AddMetadata(const FString& Key, const FString& Value)
{
	if (!bRecording)
	{
		UE_LOG(LogHumanMotionTelemetry, Verbose, TEXT("Metadado \"%s\" ignorado: não há sessão em andamento."), *Key);
		return;
	}
	Metadata.Add(Key, Value);
}

// --- Sessão ---

double UHMCharacterTelemetryComponent::GetSessionClock() const
{
	// O relógio do mundo já avançou quando atores e subsistemas executam: um evento e a amostra do mesmo frame coincidem.
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.0, World->GetTimeSeconds() - SessionStartSeconds) : SessionTime;
}

void UHMCharacterTelemetryComponent::RestartSessionClock()
{
	const UWorld* World = GetWorld();
	SessionStartSeconds = World ? World->GetTimeSeconds() : 0.0;
	SessionTime = 0.0;
}

void UHMCharacterTelemetryComponent::ResetAnalyzers(bool bAccumulate)
{
	for (FHMFootSlideAnalyzer* Analyzer : { &LeftFoot, &RightFoot })
	{
		Analyzer->SetSettings(FootSlideSettings);
		Analyzer->SetAccumulate(bAccumulate);
		Analyzer->Reset();
	}
}

void UHMCharacterTelemetryComponent::ClearSession()
{
	bBufferFull = false;
	bSawTimeDilation = false;
	Distance = 0.0;
	NumFrames = 0;
	NumInvalidFrames = 0;
	EverAvailable = EHMDataField::None;
	AnimationSequence.Reset();
	Montages.Reset();
	MovementModes.Reset();
	Metadata.Reset();
	Samples.Reset();
	ProceduralSamples.Reset();
	Events.Reset();
	CostsMs.Reset();
	RestartSessionClock();
}

FString UHMCharacterTelemetryComponent::StartSession(FName TestId)
{
	using namespace HumanMotion::CharacterTelemetry;

	if (bRecording)
	{
		UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("A sessão %s ainda estava em andamento e foi encerrada."), *SessionId);
		EndSession(true);
	}
	if (Level == EHMTelemetryLevel::Off)
	{
		SetTelemetryLevel(EHMTelemetryLevel::Basic);
	}

	FinishedSession.Reset();
	ClearSession();
	ResetAnalyzers(true);
	CurrentTestId = TestId;
	SessionId = FHMTelemetryExporter::MakeSessionId(TestId);
	const int32 InitialCapacity = FMath::Min(SampleChunk, MaxBufferedSamples);
	Samples.Reserve(InitialCapacity);
	CostsMs.Reserve(InitialCapacity);

	bRecording = true;
	WriteEnvironmentMetadata();
	WriteSubjectMetadata();
	UE_LOG(LogHumanMotionTelemetry, Log, TEXT("Sessão %s iniciada (nível %s, ator %s)."), *SessionId, *NameOf(Level), *GetNameSafe(GetObservedActor()));
	return SessionId;
}

FHMSessionSummary UHMCharacterTelemetryComponent::BuildSummary() const
{
	if (!bRecording)
	{
		return FinishedSession.IsValid() ? FinishedSession->Summary : FHMSessionSummary();
	}

	FHMSessionSummary Summary;
	Summary.SessionId = SessionId;
	Summary.TestId = CurrentTestId.IsNone() ? FString() : CurrentTestId.ToString();
	Summary.SubjectClass = SubjectClass;
	Summary.Level = Level;
	Summary.Duration = SessionTime;
	Summary.NumFrames = NumFrames;
	Summary.NumInvalidFrames = NumInvalidFrames;
	Summary.bTimeDilated = bSawTimeDilation;
	Summary.FootLeft = LeftFoot.Summarize();
	Summary.FootRight = RightFoot.Summarize();
	Summary.Motion = HumanMotion::Analysis::AnalyzeMotion(Samples, Events);
	Summary.AnimationSequence = AnimationSequence;
	Summary.Montages = Montages;
	Summary.MovementModes = MovementModes;
	Summary.CollectionCostMs = HumanMotion::Statistics::Summarize(CostsMs);

	constexpr uint32 LastField = static_cast<uint32>(EHMDataField::Root);
	for (uint32 Bit = 1; Bit <= LastField; Bit <<= 1)
	{
		const EHMDataField Field = static_cast<EHMDataField>(Bit);
		if (!EnumHasAnyFlags(EverAvailable, Field))
		{
			Summary.UnavailableFields.Add(HumanMotion::CharacterTelemetry::NameOf(Field));
		}
	}
	return Summary;
}

TSharedRef<FHMSessionData> UHMCharacterTelemetryComponent::TakeSessionData()
{
	const TSharedRef<FHMSessionData> Data = MakeShared<FHMSessionData>();
	Data->Metadata = MoveTemp(Metadata);
	Data->Samples = MoveTemp(Samples);
	Data->ProceduralSamples = MoveTemp(ProceduralSamples);
	Data->Events = MoveTemp(Events);
	Data->StancesLeft = LeftFoot.GetStances();
	Data->StancesRight = RightFoot.GetStances();
	return Data;
}

FHMSessionSummary UHMCharacterTelemetryComponent::EndSession(bool bExport)
{
	if (!bRecording)
	{
		return FHMSessionSummary();
	}
	LeftFoot.Finish();
	RightFoot.Finish();

	FHMSessionSummary Summary = BuildSummary();
	if (bExport)
	{
		Summary.OutputDirectory = FHMTelemetryExporter::GetSessionDirectory(SessionId);
	}

	const TSharedRef<FHMSessionData> Data = TakeSessionData();
	Data->Summary = Summary;
	FinishedSession = Data;
	bRecording = false;
	ClearSession();
	ResetAnalyzers(false);

	if (bExport)
	{
		FHMTelemetryExporter::ExportAsync(Data);
	}
	UE_LOG(LogHumanMotionTelemetry, Log, TEXT("Sessão %s encerrada: %d frames (%d inválidos) em %.2f s."),
		*Summary.SessionId, Summary.NumFrames, Summary.NumInvalidFrames, Summary.Duration);
	OnSessionEnded.Broadcast(Summary);
	return Summary;
}

void UHMCharacterTelemetryComponent::ResetSession()
{
	bRecording = false;
	SessionId.Reset();
	CurrentTestId = NAME_None;
	FinishedSession.Reset();
	ClearSession();
	ResetAnalyzers(false);
}

TConstArrayView<FHMFrameSample> UHMCharacterTelemetryComponent::GetSamples() const
{
	return FinishedSession.IsValid() ? TConstArrayView<FHMFrameSample>(FinishedSession->Samples) : TConstArrayView<FHMFrameSample>(Samples);
}

TConstArrayView<FHMTelemetryEvent> UHMCharacterTelemetryComponent::GetEvents() const
{
	return FinishedSession.IsValid() ? TConstArrayView<FHMTelemetryEvent>(FinishedSession->Events) : TConstArrayView<FHMTelemetryEvent>(Events);
}

TConstArrayView<FHMProceduralSample> UHMCharacterTelemetryComponent::GetProceduralSamples() const
{
	return FinishedSession.IsValid() ? TConstArrayView<FHMProceduralSample>(FinishedSession->ProceduralSamples)
		: TConstArrayView<FHMProceduralSample>(ProceduralSamples);
}

void UHMCharacterTelemetryComponent::WriteEnvironmentMetadata()
{
	using namespace HumanMotion::CharacterTelemetry;

	if (const UWorld* World = GetWorld())
	{
		Metadata.Add(TEXT("map"), UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()));
	}
	Metadata.Add(TEXT("engineVersion"), FEngineVersion::Current().ToString());
	Metadata.Add(TEXT("buildConfiguration"), LexToString(FApp::GetBuildConfiguration()));
	Metadata.Add(TEXT("editor"), ToText(GIsEditor));
	Metadata.Add(TEXT("startedAtUtc"), FDateTime::UtcNow().ToIso8601());

	const UHMSkeletonProfile& Profile = GetProfile();
	Metadata.Add(TEXT("telemetryLevel"), NameOf(Level));
	Metadata.Add(TEXT("skeletonProfile"), SkeletonProfile ? SkeletonProfile->GetPathName() : FString(TEXT("Default")));
	Metadata.Add(TEXT("contactCurveEncoding"), NameOf(Profile.ContactCurveEncoding));
	Metadata.Add(TEXT("contactCurveLeft"), Profile.LeftLeg.ContactCurve.ToString());
	Metadata.Add(TEXT("contactCurveRight"), Profile.RightLeg.ContactCurve.ToString());
	Metadata.Add(TEXT("heelBackOffset"), FString::SanitizeFloat(Profile.HeelBackOffset));
	Metadata.Add(TEXT("toeForwardOffset"), FString::SanitizeFloat(Profile.ToeForwardOffset));

	Metadata.Add(TEXT("contactEnterThreshold"), FString::SanitizeFloat(FootSlideSettings.ContactEnterThreshold));
	Metadata.Add(TEXT("contactExitThreshold"), FString::SanitizeFloat(FootSlideSettings.ContactExitThreshold));
	Metadata.Add(TEXT("contactHeight"), FString::SanitizeFloat(FootSlideSettings.ContactHeight));
	Metadata.Add(TEXT("moderateSpeed"), FString::SanitizeFloat(FootSlideSettings.ModerateSpeed));
	Metadata.Add(TEXT("severeSpeed"), FString::SanitizeFloat(FootSlideSettings.SevereSpeed));
	Metadata.Add(TEXT("maxValidDeltaTime"), FString::SanitizeFloat(FootSlideSettings.MaxValidDeltaTime));
	Metadata.Add(TEXT("maxPlausibleFootSpeed"), FString::SanitizeFloat(FootSlideSettings.MaxPlausibleFootSpeed));
	Metadata.Add(TEXT("warmupSamples"), FString::FromInt(FootSlideSettings.WarmupSamples));

	Metadata.Add(TEXT("sampleInterval"), FString::SanitizeFloat(SampleInterval));
	Metadata.Add(TEXT("teleportDistance"), FString::SanitizeFloat(TeleportDistance));
	Metadata.Add(TEXT("groundTraceChannel"), NameOf(GroundTraceChannel.GetValue()));
	Metadata.Add(TEXT("maxBufferedSamples"), FString::FromInt(MaxBufferedSamples));
}

void UHMCharacterTelemetryComponent::WriteSubjectMetadata()
{
	using namespace HumanMotion::CharacterTelemetry;

	const AActor* Actor = GetObservedActor();
	const UHMLocomotionComponent* Component = Actor ? Actor->FindComponentByClass<UHMLocomotionComponent>() : nullptr;
	Locomotion = Component;
	if (Actor)
	{
		SubjectClass = Actor->GetClass()->GetPathName();
		Metadata.Add(TEXT("actorClass"), SubjectClass);
	}
	if (Component)
	{
		const UHMCharacterLocomotionProfile* Profile = Component->GetProfile();
		Metadata.Add(TEXT("locomotionProfile"), Profile ? Profile->ProfileName.ToString() : FString(TEXT("None")));
		Metadata.Add(TEXT("featureMask"), FString::FromInt(Component->GetFeatureMask()));
	}
	else
	{
		// Se o ator foi trocado durante a sessão, o perfil do anterior não descreve este.
		Metadata.Remove(TEXT("locomotionProfile"));
		Metadata.Remove(TEXT("featureMask"));
	}
	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	if (!MeshComponent)
	{
		return;
	}
	const UAnimInstance* Instance = MeshComponent->GetAnimInstance();
	Metadata.Add(TEXT("meshComponent"), MeshComponent->GetName());
	Metadata.Add(TEXT("mesh"), GetPathNameSafe(MeshComponent->GetSkeletalMeshAsset()));
	Metadata.Add(TEXT("animClass"), Instance ? Instance->GetClass()->GetPathName() : FString());
	Metadata.Add(TEXT("visibilityBasedAnimTickOption"), NameOf(MeshComponent->VisibilityBasedAnimTickOption));
	Metadata.Add(TEXT("updateRateOptimizations"), ToText(MeshComponent->bEnableUpdateRateOptimizations));
	Metadata.Add(TEXT("feetMeasured"), ToText(LeftRig.IsValid() && RightRig.IsValid()));

	// Com um visual retargetado por cima, o que se vê não é a mesh medida: o relatório precisa dizer isso.
	Metadata.Add(TEXT("meshVisible"), ToText(MeshComponent->IsVisible()));
	TArray<USceneComponent*> Children;
	MeshComponent->GetChildrenComponents(true, Children);
	FString VisibleChildren;
	for (const USceneComponent* Child : Children)
	{
		const USkeletalMeshComponent* ChildMesh = Cast<USkeletalMeshComponent>(Child);
		if (ChildMesh && ChildMesh->GetSkeletalMeshAsset() && ChildMesh->IsVisible())
		{
			VisibleChildren += VisibleChildren.IsEmpty() ? TEXT("") : TEXT("; ");
			VisibleChildren += ChildMesh->GetSkeletalMeshAsset()->GetPathName();
		}
	}
	Metadata.Add(TEXT("visibleChildMeshes"), VisibleChildren);
}

// --- Mesh observada ---

bool UHMCharacterTelemetryComponent::ResolveMesh()
{
	using namespace HumanMotion::CharacterTelemetry;

	ReleaseMesh();
	const AActor* Actor = GetObservedActor();
	if (!Actor)
	{
		return false;
	}

	USkeletalMeshComponent* Found = nullptr;
	const ACharacter* Character = Cast<ACharacter>(Actor);
	if (Character && Character->GetMesh() && Character->GetMesh()->GetSkeletalMeshAsset())
	{
		Found = Character->GetMesh();
	}
	else
	{
		const UHMSkeletonProfile& Profile = GetProfile();
		Actor->ForEachComponent<USkeletalMeshComponent>(false, [&Found, &Profile](USkeletalMeshComponent* Candidate)
		{
			if (!Found && HasProfileBones(*Candidate, Profile))
			{
				Found = Candidate;
			}
		});
	}

	if (!Found)
	{
		// O asset pode ser atribuído depois do BeginPlay; tentar todo frame percorreria os componentes sem necessidade.
		NextResolveSeconds = FPlatformTime::Seconds() + ResolveRetrySeconds;
		if (!bWarnedMissingMesh)
		{
			bWarnedMissingMesh = true;
			UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("%s não tem skeletal mesh com os bones do perfil: os frames serão inválidos e só posição e velocidade serão gravadas."), *Actor->GetName());
		}
		return false;
	}

	Mesh = Found;
	PoseHandle = Found->RegisterOnBoneTransformsFinalizedDelegate(
		FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &UHMCharacterTelemetryComponent::HandlePoseFinalized));

	if (!bWarnedPoseRefresh && Found->VisibilityBasedAnimTickOption != EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones)
	{
		bWarnedPoseRefresh = true;
		UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("%s usa %s: fora da tela os bones param de atualizar e esses frames serão inválidos."),
			*Actor->GetName(), *NameOf(Found->VisibilityBasedAnimTickOption));
	}
	BuildRig();
	return true;
}

void UHMCharacterTelemetryComponent::ReleaseMesh()
{
	if (USkeletalMeshComponent* MeshComponent = Mesh.Get())
	{
		MeshComponent->UnregisterOnBoneTransformsFinalizedDelegate(PoseHandle);
	}
	PoseHandle.Reset();
	Mesh.Reset();
	ObservedAnimInstance.Reset();
	LastPoseFrame = 0;
	Probe.Reset();
	BuildRig();
}

void UHMCharacterTelemetryComponent::BuildRig()
{
	LeftRig = FFootRig();
	RightRig = FFootRig();
	RootBoneIndex = INDEX_NONE;
	PelvisBoneIndex = INDEX_NONE;
	LeftHandBoneIndex = INDEX_NONE;
	RightHandBoneIndex = INDEX_NONE;
	RootToFacing = FQuat::Identity;
	bReinitialized = true;

	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	const USkeletalMesh* Asset = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	RigAsset = Asset;
	if (!Asset)
	{
		return;
	}

	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const UHMSkeletonProfile& Profile = GetProfile();
	// O índice 0 é sempre a raiz da hierarquia, qualquer que seja o nome dela.
	RootBoneIndex = FMath::Max(0, Skeleton.FindBoneIndex(Profile.RootBone));
	PelvisBoneIndex = Skeleton.FindBoneIndex(Profile.PelvisBone);
	LeftHandBoneIndex = Skeleton.FindBoneIndex(Profile.LeftHandBone);
	RightHandBoneIndex = Skeleton.FindBoneIndex(Profile.RightHandBone);

	const auto BuildFoot = [&Skeleton, &Profile](const FHMLegProfile& Leg)
	{
		FFootRig Rig;
		const int32 FootIndex = Skeleton.FindBoneIndex(Leg.FootBone);
		const int32 BallIndex = Skeleton.FindBoneIndex(Leg.BallBone);
		if (FootIndex == INDEX_NONE || BallIndex == INDEX_NONE)
		{
			return Rig;
		}
		const FTransform Foot = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, FootIndex);
		const FTransform Ball = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, BallIndex);
		const FVector Forward = (Ball.GetLocation() - Foot.GetLocation()).GetSafeNormal2D();
		if (Forward.IsZero())
		{
			return Rig;
		}
		// Na pose de referência o personagem está em pé sobre z = 0 do espaço do componente.
		const auto OnFloor = [](const FVector& Point) { return FVector(Point.X, Point.Y, 0.0); };
		Rig.FootBone = FootIndex;
		Rig.BallBone = BallIndex;
		Rig.HeelInFoot = Foot.InverseTransformPosition(OnFloor(Foot.GetLocation() - Forward * Profile.HeelBackOffset));
		Rig.BallInBall = Ball.InverseTransformPosition(OnFloor(Ball.GetLocation()));
		Rig.ToeInBall = Ball.InverseTransformPosition(OnFloor(Ball.GetLocation() + Forward * Profile.ToeForwardOffset));
		return Rig;
	};
	LeftRig = BuildFoot(Profile.LeftLeg);
	RightRig = BuildFoot(Profile.RightLeg);

	// A mesh do personagem é girada em relação ao ator (em geral -90 graus) e o osso raiz pode ter rotação própria na
	// pose de referência. Descontar as duas faz RootYaw coincidir com o yaw do ator quando não há offset no osso raiz.
	const FQuat RootReference = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, RootBoneIndex).GetRotation();
	const AActor* Actor = MeshComponent->GetOwner();
	const ACharacter* Character = Cast<ACharacter>(Actor);
	FQuat MeshToActor = FQuat::Identity;
	if (Character && Character->GetMesh() == MeshComponent)
	{
		// Valor inicial da classe: a rotação relativa atual inclui a suavização de rede.
		MeshToActor = Character->GetBaseRotationOffset();
	}
	else if (Actor)
	{
		MeshToActor = Actor->GetActorQuat().Inverse() * MeshComponent->GetComponentQuat();
	}
	RootToFacing = (MeshToActor * RootReference).Inverse();

	if (!LeftRig.IsValid() || !RightRig.IsValid())
	{
		UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("%s não tem todos os bones dos pés do perfil: o deslizamento ficará indisponível."), *Asset->GetName());
	}
}

USkeletalMeshComponent* UHMCharacterTelemetryComponent::UpdateMesh(const AActor& Actor)
{
	USkeletalMeshComponent* MeshComponent = Mesh.Get();
	bool bSubjectChanged = false;
	if (!MeshComponent || MeshComponent->GetOwner() != &Actor)
	{
		if (FPlatformTime::Seconds() < NextResolveSeconds || !ResolveMesh())
		{
			return nullptr;
		}
		MeshComponent = Mesh.Get();
		bSubjectChanged = true;
	}
	else if (MeshComponent->GetSkeletalMeshAsset() != RigAsset.Get())
	{
		BuildRig();
		bSubjectChanged = true;
	}

	const UAnimInstance* Instance = MeshComponent->GetAnimInstance();
	if (Instance != ObservedAnimInstance.Get())
	{
		ObservedAnimInstance = Instance;
		Probe.Reset();
		bReinitialized = true;
		bSubjectChanged = true;
	}
	if (bSubjectChanged && bRecording)
	{
		WriteSubjectMetadata();
		// A primeira amostra da sessão apenas registra o estado inicial.
		if (NumFrames > 0)
		{
			AddEvent(HumanMotion::Events::Anomaly, FString::Printf(TEXT("Mesh ou AnimInstance trocados: %s / %s"),
				*GetNameSafe(MeshComponent->GetSkeletalMeshAsset()), *GetNameSafe(Instance ? Instance->GetClass() : nullptr)));
		}
	}
	return MeshComponent;
}

// --- Coleta ---

void UHMCharacterTelemetryComponent::HandlePoseFinalized()
{
	LastPoseFrame = GFrameCounter;
}

void UHMCharacterTelemetryComponent::HandlePostActorTick(UWorld* World, ELevelTick /*TickType*/, float DeltaSeconds)
{
	if (World != GetWorld())
	{
		return;
	}

	// O motor não chama este delegate em pausa: só frames consecutivos medem o tempo real de um quadro.
	const double Now = FPlatformTime::Seconds();
	const double RealDeltaSeconds = LastTickFrame + 1 == GFrameCounter ? Now - LastTickSeconds : FApp::GetDeltaTime();
	LastTickFrame = GFrameCounter;
	LastTickSeconds = Now;

	if (World->IsPaused() || DeltaSeconds <= 0.0f)
	{
		return;
	}

	if (bRecording && !bSawTimeDilation)
	{
		const AWorldSettings* Settings = World->GetWorldSettings();
		const AActor* Actor = GetObservedActor();
		const float Dilation = (Settings ? Settings->GetEffectiveTimeDilation() : 1.0f) * (Actor ? Actor->CustomTimeDilation : 1.0f);
		bSawTimeDilation = !FMath::IsNearlyEqual(Dilation, 1.0f);
	}

	SinceLastSample += DeltaSeconds;
	if (SampleInterval > 0.0f && SinceLastSample + UE_DOUBLE_KINDA_SMALL_NUMBER < SampleInterval)
	{
		return;
	}
	const double SampleDelta = SinceLastSample;
	SinceLastSample = 0.0;
	Collect(SampleDelta, RealDeltaSeconds);
}

void UHMCharacterTelemetryComponent::Collect(double DeltaSeconds, double RealDeltaSeconds)
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::CollectTelemetry);

		FHMFrameSample Sample;
		if (!BuildSample(DeltaSeconds, RealDeltaSeconds, Sample))
		{
			// BuildSample só falha sem ator. Sem este registro, a sessão pareceria uma gravação curta e completa.
			if (bRecording && bHasLatest)
			{
				AddEvent(HumanMotion::Events::Anomaly, TEXT("Ator observado destruído: nenhuma amostra depois deste instante"));
				Metadata.Add(TEXT("subjectLostAt"), FString::SanitizeFloat(SessionTime));
				UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("O ator observado foi destruído durante a sessão %s: nada mais será medido."), *SessionId);
			}
			bHasLatest = false;
			return;
		}
		if (bRecording)
		{
			Record(Sample);
		}
		Latest = MoveTemp(Sample);
		bHasLatest = true;
	}
	LastCostMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles);
	if (bRecording && CostsMs.Num() < MaxBufferedSamples)
	{
		CostsMs.Add(LastCostMs);
	}
	OnSample.Broadcast(Latest);
}

void UHMCharacterTelemetryComponent::Record(const FHMFrameSample& Sample)
{
	using namespace HumanMotion::CharacterTelemetry;

	++NumFrames;
	NumInvalidFrames += Sample.bValid ? 0 : 1;
	EverAvailable |= Sample.Available;

	if (Sample.Has(EHMDataField::ActiveAnimation) && (AnimationSequence.IsEmpty() || AnimationSequence.Last() != Sample.Animation.AnimationName))
	{
		AnimationSequence.Add(Sample.Animation.AnimationName);
	}
	// Comparar com o frame anterior, e não com o último da lista, conta de novo um montage repetido após intervalo.
	const FName Montage = Sample.Animation.MontageName;
	if (!Montage.IsNone() && (Montages.IsEmpty() || !bHasLatest || Latest.Animation.MontageName != Montage))
	{
		Montages.Add(Montage);
	}
	if (Sample.Has(EHMDataField::MovementState) && (MovementModes.IsEmpty() || MovementModes.Last() != Sample.MovementMode))
	{
		MovementModes.Add(Sample.MovementMode);
	}

	if (Samples.Num() < MaxBufferedSamples)
	{
		if (Samples.Num() == Samples.Max())
		{
			Samples.Reserve(FMath::Min(Samples.Num() + SampleChunk, MaxBufferedSamples));
		}
		Samples.Add(Sample);
		if (const UHMLocomotionComponent* Component = Locomotion.Get())
		{
			RecordProcedural(*Component, Sample);
		}
	}
	else if (!bBufferFull)
	{
		bBufferFull = true;
		Metadata.Add(TEXT("samplesTruncatedAt"), FString::SanitizeFloat(Sample.Time));
		UE_LOG(LogHumanMotionTelemetry, Warning, TEXT("Sessão %s atingiu %d amostras: os pés continuam sendo medidos, mas os frames seguintes não serão guardados."),
			*SessionId, MaxBufferedSamples);
	}
}

void UHMCharacterTelemetryComponent::RecordProcedural(const UHMLocomotionComponent& Component, const FHMFrameSample& Sample)
{
	// Acompanha a capacidade de Samples, para também não realocar no meio de um bloco.
	ProceduralSamples.Reserve(Samples.Max());
	FHMProceduralSample& Procedural = ProceduralSamples.AddDefaulted_GetRef();
	Procedural.FrameNumber = Sample.FrameNumber;
	Procedural.Time = Sample.Time;
	Procedural.FeatureMask = Component.GetFeatureMask();
	Procedural.State = Component.GetState();
	Procedural.ComponentCostMs = Component.GetLastTickCostMs();
	Procedural.bHasBody = Component.IsPoseLayerInstalled();
	if (Procedural.bHasBody)
	{
		Procedural.Body = Component.GetBodyOutput();
	}

	// Os metadados guardam um perfil só. Sem este registro, um resumo com dois pareceria ser de um.
	if (ProceduralSamples.Num() > 1)
	{
		const FHMProceduralSample& Previous = ProceduralSamples.Last(1);
		if (Previous.State.Profile != Procedural.State.Profile || Previous.FeatureMask != Procedural.FeatureMask)
		{
			AddEvent(HumanMotion::Events::LocomotionChanged, FString::Printf(TEXT("Perfil %s, funcionalidades %d"),
				*Procedural.State.Profile.ToString(), Procedural.FeatureMask));
		}
	}
}

bool UHMCharacterTelemetryComponent::BuildSample(double DeltaSeconds, double RealDeltaSeconds, FHMFrameSample& Sample)
{
	using namespace HumanMotion::CharacterTelemetry;

	FCollectContext Context;
	Context.Actor = GetObservedActor();
	if (!Context.Actor)
	{
		return false;
	}
	Context.Character = Cast<ACharacter>(Context.Actor);
	Context.Movement = Context.Character ? Context.Character->GetCharacterMovement() : nullptr;
	Context.MeshComponent = UpdateMesh(*Context.Actor);
	Context.bPosed = Context.MeshComponent && LastPoseFrame == GFrameCounter;

	// Só quem traça paga pela montagem da lista de atores ignorados.
	if (Level == EHMTelemetryLevel::Advanced || !Context.Movement)
	{
		Context.TraceParams = FCollisionQueryParams(SCENE_QUERY_STAT(HMTelemetryTrace), false, Context.Actor);
		Context.Actor->ForEachAttachedActors([&Context](AActor* Attached)
		{
			Context.TraceParams.AddIgnoredActor(Attached);
			return true;
		});
	}

	SessionTime = GetSessionClock();
	Sample.FrameNumber = static_cast<int64>(GFrameCounter);
	Sample.Time = SessionTime;
	Sample.DeltaTime = DeltaSeconds;
	Sample.RealDeltaTime = RealDeltaSeconds;
	Sample.ActorLocation = Context.Actor->GetActorLocation();
	Sample.ActorRotation = Context.Actor->GetActorRotation();
	Sample.CollisionHalfHeight = Context.Actor->GetSimpleCollisionHalfHeight();
	CollectMovement(Context, Sample);

	// --- Continuidade com a amostra anterior ---
	const FVector Displacement = Sample.ActorLocation - Latest.ActorLocation;
	const double Explained = FMath::Max(Latest.Velocity.Size(), Sample.Velocity.Size()) * DeltaSeconds;
	const bool bTeleported = bPendingTeleport || (bHasLatest && Displacement.Size() > Explained + TeleportDistance);
	bPendingTeleport = false;
	if (bTeleported)
	{
		AddEvent(HumanMotion::Events::Teleport, bHasLatest ? FString::Printf(TEXT("%.1f cm"), Displacement.Size()) : FString());
	}

	const double MaxDelta = FMath::Max<double>(FootSlideSettings.MaxValidDeltaTime, 2.0 * SampleInterval);
	Sample.bValid = bHasLatest && Context.bPosed && !bTeleported && !bReinitialized && DeltaSeconds <= MaxDelta;
	bReinitialized = false;

	// bValid descreve o par com a amostra anterior: as derivadas existem exatamente quando ele é verdadeiro.
	if (Sample.bValid)
	{
		const FVector PreviousVelocity(Latest.Velocity.X, Latest.Velocity.Y, 0.0);
		const FVector CurrentVelocity(Sample.Velocity.X, Sample.Velocity.Y, 0.0);
		Sample.HorizontalAcceleration = (CurrentVelocity - PreviousVelocity) / DeltaSeconds;
		// A direção média mantém o sinal correto no frame em que a velocidade chega a zero.
		Sample.TangentialAcceleration = FVector::DotProduct(Sample.HorizontalAcceleration, (CurrentVelocity + PreviousVelocity).GetSafeNormal());
		Sample.YawRate = FMath::FindDeltaAngleDegrees(Latest.ActorRotation.Yaw, Sample.ActorRotation.Yaw) / DeltaSeconds;
	}

	// O deslocamento que levou ao primeiro frame da sessão aconteceu antes dela.
	const bool bFirstOfSession = bRecording && NumFrames == 0;
	if (bHasLatest && !bTeleported && !bFirstOfSession)
	{
		Distance += Displacement.Size2D();
	}
	Sample.DistanceTravelled = Distance;

	// --- Corpo e animação ---
	CollectBody(Context, Sample);
	bool bRootMotionMontage = false;
	if (Context.MeshComponent)
	{
		Probe.Read(*Context.MeshComponent, Context.Actor, GetProfile(), Level, Sample.Animation);
		if (!Context.bPosed)
		{
			// Sem avaliação, as curvas ainda são as do último frame avaliado.
			EnumRemoveFlags(Sample.Animation.Available, EHMDataField::ContactCurveLeft | EHMDataField::ContactCurveRight);
			Sample.Animation.ContactLeft = 0.0f;
			Sample.Animation.ContactRight = 0.0f;
		}
		Sample.Available |= Sample.Animation.Available;
		const UAnimInstance* Instance = Context.MeshComponent->GetAnimInstance();
		bRootMotionMontage = Instance && Instance->GetRootMotionMontageInstance() != nullptr;
	}
	Sample.LocomotionType = ClassifyLocomotion(Sample, bRootMotionMontage);

	// --- Pés ---
	Context.Foot.DeltaTime = DeltaSeconds;
	Context.Foot.Time = SessionTime;
	Context.Foot.bGrounded = Sample.bOnGround;
	Context.Foot.MovementStateKey = Context.MovementStateKey;
	// O frame seguinte a um sem pose também é descontínuo: a posição anterior do pé não era a desse instante.
	Context.Foot.bDiscontinuity = !Sample.bValid || !bLatestPosed;
	bLatestPosed = Context.bPosed;

	const bool bLeftSurface = CollectFoot(true, Context, Sample);
	const bool bRightSurface = CollectFoot(false, Context, Sample);
	if (bLeftSurface && bRightSurface)
	{
		Sample.Available |= EHMDataField::FootTrace;
	}
	return true;
}

void UHMCharacterTelemetryComponent::CollectMovement(FCollectContext& Context, FHMFrameSample& Sample) const
{
	using namespace HumanMotion::CharacterTelemetry;

	if (const UCharacterMovementComponent* Movement = Context.Movement)
	{
		Sample.Velocity = Movement->Velocity;
		Sample.MovementMode = GetMovementModeName(*Movement);
		Sample.bOnGround = Movement->IsMovingOnGround();
		Sample.bCrouched = Context.Character->IsCrouched();
		Sample.DesiredSpeed = Movement->GetMaxSpeed();

		// A aceleração do CharacterMovement é a entrada já processada; sem ela, vale a última entrada consumida.
		FVector Desired = Movement->GetCurrentAcceleration().GetSafeNormal2D();
		if (Desired.IsZero())
		{
			Desired = Context.Character->GetLastMovementInputVector().GetSafeNormal2D();
		}
		Sample.DesiredDirection = Desired;
		Sample.Available |= EHMDataField::MovementState | EHMDataField::DesiredSpeed | EHMDataField::DesiredDirection;

		// Em NavWalking o piso vem da navmesh e CurrentFloor pode estar desatualizado.
		const FFindFloorResult& Floor = Movement->CurrentFloor;
		if (Movement->MovementMode == MOVE_Walking && Floor.bBlockingHit)
		{
			Sample.FloorNormal = FVector(Floor.HitResult.ImpactNormal);
			Context.FloorPoint = FVector(Floor.HitResult.ImpactPoint);
			Sample.Available |= EHMDataField::FloorNormal;
		}
		Context.MovementStateKey = static_cast<int32>(Movement->MovementMode.GetValue())
			| (static_cast<int32>(Movement->CustomMovementMode) << 8)
			| (Sample.bCrouched ? 1 << 16 : 0);
	}
	else
	{
		Sample.Velocity = Context.Actor->GetVelocity();
		if (const UWorld* World = GetWorld())
		{
			const FVector Start = Sample.ActorLocation;
			const FVector End = Start - FVector::UpVector * (Context.Actor->GetSimpleCollisionHalfHeight() + GroundTolerance);
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Start, End, GroundTraceChannel, Context.TraceParams) && !Hit.bStartPenetrating
				&& FVector::DotProduct(Sample.Velocity, FVector(Hit.ImpactNormal)) < GroundSeparationSpeed)
			{
				Sample.bOnGround = true;
				Sample.FloorNormal = FVector(Hit.ImpactNormal);
				Context.FloorPoint = FVector(Hit.ImpactPoint);
				Sample.Available |= EHMDataField::FloorNormal;
			}
		}
		Context.MovementStateKey = Sample.bOnGround ? 1 : 0;
	}

	Sample.HorizontalSpeed = Sample.Velocity.Size2D();
	Sample.VerticalSpeed = Sample.Velocity.Z;
	const FVector Direction = Sample.Velocity.GetSafeNormal2D();
	if (!Direction.IsZero() && !Sample.DesiredDirection.IsZero())
	{
		Sample.DesiredDirectionError = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Direction, Sample.DesiredDirection), -1.0, 1.0)));
	}
	if (Sample.Has(EHMDataField::FloorNormal))
	{
		const FVector& Normal = Sample.FloorNormal;
		Sample.FloorSlope = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Normal.Z, -1.0, 1.0)));
		if (!Direction.IsZero())
		{
			Sample.SlopeAlongMovement = FMath::RadiansToDegrees(FMath::Atan2(-(Normal.X * Direction.X + Normal.Y * Direction.Y), Normal.Z));
		}
	}
}

void UHMCharacterTelemetryComponent::CollectBody(const FCollectContext& Context, FHMFrameSample& Sample) const
{
	using namespace HumanMotion::CharacterTelemetry;

	const USkeletalMeshComponent* MeshComponent = Context.MeshComponent;
	if (!MeshComponent || RootBoneIndex == INDEX_NONE)
	{
		return;
	}

	const FTransform RootTransform = MeshComponent->GetBoneTransform(RootBoneIndex);
	Sample.Root = RootTransform.GetLocation();
	Sample.RootCapsuleOffset = FVector::Dist2D(Sample.Root, Sample.ActorLocation);

	// Frente do corpo = osso raiz final, no referencial do ator. Com Offset Root Bone, é ela que difere do yaw do ator.
	const FVector Facing = (RootTransform.GetRotation() * RootToFacing).GetForwardVector();
	Sample.RootYaw = YawOf(Facing);
	if (!Sample.Velocity.GetSafeNormal2D().IsZero())
	{
		// Positivo = o corpo se desloca para a sua direita (yaw horário, como no motor).
		Sample.MovementAngle = FMath::FindDeltaAngleDegrees(Sample.RootYaw, YawOf(Sample.Velocity));
	}

	if (Context.bPosed && IsBoneEvaluated(*MeshComponent, RootBoneIndex))
	{
		Sample.Available |= EHMDataField::Root;
	}

	if (PelvisBoneIndex != INDEX_NONE)
	{
		Sample.Pelvis = MeshComponent->GetBoneTransform(PelvisBoneIndex).GetLocation();
		Sample.PelvisCapsuleOffset = FVector::Dist2D(Sample.Pelvis, Sample.ActorLocation);
		if (Context.bPosed && IsBoneEvaluated(*MeshComponent, PelvisBoneIndex))
		{
			Sample.Available |= EHMDataField::Pelvis;
		}
	}
	if (LeftHandBoneIndex != INDEX_NONE && RightHandBoneIndex != INDEX_NONE)
	{
		Sample.HandLeft = MeshComponent->GetBoneTransform(LeftHandBoneIndex).GetLocation();
		Sample.HandRight = MeshComponent->GetBoneTransform(RightHandBoneIndex).GetLocation();
		if (Context.bPosed && IsBoneEvaluated(*MeshComponent, LeftHandBoneIndex) && IsBoneEvaluated(*MeshComponent, RightHandBoneIndex))
		{
			Sample.Available |= EHMDataField::Hands;
		}
	}
}

bool UHMCharacterTelemetryComponent::CollectFoot(bool bLeft, const FCollectContext& Context, FHMFrameSample& Sample)
{
	using namespace HumanMotion::CharacterTelemetry;

	const FFootRig& Rig = bLeft ? LeftRig : RightRig;
	const USkeletalMeshComponent* MeshComponent = Context.MeshComponent;
	if (!MeshComponent || !Rig.IsValid())
	{
		return false;
	}
	FHMFootFrame& Foot = bLeft ? Sample.FootLeft : Sample.FootRight;
	FHMFootSlideAnalyzer& Analyzer = bLeft ? LeftFoot : RightFoot;

	const FTransform FootTransform = MeshComponent->GetBoneTransform(Rig.FootBone);
	const FTransform BallTransform = MeshComponent->GetBoneTransform(Rig.BallBone);
	// Sem avaliação neste quadro (malha oculta, LOD sem os ossos do pé), a transformação é antiga e não é exportada.
	const bool bEvaluated = Context.bPosed && IsBoneEvaluated(*MeshComponent, Rig.FootBone) && IsBoneEvaluated(*MeshComponent, Rig.BallBone);
	if (bEvaluated)
	{
		Foot.Position = FootTransform.GetLocation();
		Foot.Rotation = FootTransform.Rotator();
		Foot.Ball = BallTransform.GetLocation();
	}

	FHMFootInput Input;
	Input.BallBone = BallTransform.GetLocation();
	bool bTraced = false;
	FHitResult Hit;

	// Sem pose nova os pontos ficam vazios: o analisador então não tem como produzir velocidade nem altura.
	if (bEvaluated)
	{
		Input.SolePoints.Add(FootTransform.TransformPosition(Rig.HeelInFoot));
		Input.SolePoints.Add(BallTransform.TransformPosition(Rig.BallInBall));
		Input.SolePoints.Add(BallTransform.TransformPosition(Rig.ToeInBall));

		Input.bHasContactCurve = Sample.Has(bLeft ? EHMDataField::ContactCurveLeft : EHMDataField::ContactCurveRight);
		Input.NormalizedContact = bLeft ? Sample.Animation.ContactLeft : Sample.Animation.ContactRight;

		bool bHasSurface = false;
		if (Sample.Has(EHMDataField::FloorNormal))
		{
			Foot.SurfaceNormal = Sample.FloorNormal;
			if (Level == EHMTelemetryLevel::Basic && Sample.FloorNormal.Z > UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				// Ponto do plano do piso na vertical do pé, para que a marcação apareça sob ele.
				const double Height = FVector::DotProduct(Foot.Ball - Context.FloorPoint, Sample.FloorNormal) / Sample.FloorNormal.Z;
				Foot.SurfacePoint = Foot.Ball - FVector::UpVector * Height;
				bHasSurface = true;
			}
		}
		if (Level == EHMTelemetryLevel::Advanced && Sample.bOnGround)
		{
			// Colisão complexa: interessa a superfície que se vê sob o pé, não a simplificada usada pelo movimento.
			FCollisionQueryParams Params = Context.TraceParams;
			Params.bTraceComplex = true;
			const UWorld* World = GetWorld();
			bTraced = World
				&& World->LineTraceSingleByChannel(Hit, Foot.Ball + FVector::UpVector * FootTraceUp, Foot.Ball - FVector::UpVector * FootTraceDown, GroundTraceChannel, Params)
				&& !Hit.bStartPenetrating;
			if (bTraced)
			{
				Foot.SurfaceNormal = FVector(Hit.ImpactNormal);
				Foot.SurfacePoint = FVector(Hit.ImpactPoint);
				bHasSurface = true;
			}
		}
		Input.SurfaceNormal = Foot.SurfaceNormal;
		if (bHasSurface && Sample.bOnGround)
		{
			for (const FVector& Point : Input.SolePoints)
			{
				Input.SoleHeights.Add(FVector::DotProduct(Point - Foot.SurfacePoint, Foot.SurfaceNormal));
			}
		}

		if (Sample.bOnGround && Context.Character)
		{
			// Cada pé desconta a superfície em que está. Sem traço, ou com a sola longe do ponto traçado (pé além da borda de
			// uma plataforma), vale a base da cápsula.
			FMovementBaseInterfaceData TracedBase;
			const FMovementBaseInterfaceData* Base = Context.Character->GetMovementBaseInterfaceData();
			FName BaseBone = Context.Character->GetBasedMovement().BoneName;
			if (bTraced && Input.SoleHeights.Num() > 0 && *Algo::MinElement(Input.SoleHeights) <= FootSlideSettings.ContactHeight)
			{
				TracedBase = MovementBaseUtility::GetMovementBaseDataFromHitResult(&Hit);
				Base = &TracedBase;
				BaseBone = Hit.BoneName;
			}
			if (MovementBaseUtility::IsDynamicBase(Base))
			{
				Input.BaseVelocity = MovementBaseUtility::GetMovementBaseVelocity(Base, BaseBone)
					+ MovementBaseUtility::GetMovementBaseTangentialVelocity(Base, BaseBone, Foot.Ball);
			}
		}
	}

	Foot.Slide = Analyzer.Update(Input, Context.Foot);
	return bTraced;
}
