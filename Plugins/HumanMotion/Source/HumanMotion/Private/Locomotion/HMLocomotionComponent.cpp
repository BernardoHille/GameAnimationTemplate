// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Locomotion/HMLocomotionComponent.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNode_HMBodyMechanics.h"
#include "Animation/HMMotionMatchingLibrary.h"
#include "Animation/HMMotionSet.h"
#include "AnimationRuntime.h"
#include "BodyControl/HMBodyControlComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreGlobals.h"
#include "Engine/HitResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "HumanMotionLog.h"
#include "Input/HMInputProfile.h"
#include "InputAction.h"
#include "PoseSearch/AnimNode_MotionMatching.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ReferenceSkeleton.h"
#include "Telemetry/HMSkeletonProfile.h"
#include "UObject/EnumProperty.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

#include <cmath>

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMLocomotionComponent)

namespace HumanMotion::LocomotionComponentPrivate
{
	// --- Movimento. cm, s, graus ---

	/** Salto de posição que a velocidade não explica. */
	constexpr double TeleportDistance = 150.0;
	/** Uma soltura abaixo disto não é uma parada, é o fim de um ajuste de posição. */
	constexpr float MinStopSpeed = 20.0f;
	constexpr float RestSpeed = 5.0f;
	/** Entrada que devolve o personagem ao jogador num deslocamento já cancelado, mesmo que ele não pudesse ser interrompido. */
	constexpr float ReleasedCancelInput = 0.3f;
	/** Abaixo destas velocidades a direção do movimento é ruído. */
	constexpr float MinTurnAngleSpeed = 10.0f;
	constexpr float MinTurnRateSpeed = 60.0f;
	constexpr double MaxTurnRate = 360.0;
	/** Acima deste ângulo o corpo está virando, não fazendo uma curva: encurvar a previsão atrasaria a escolha do pivô. */
	constexpr float MaxCurveAngle = 45.0f;
	/** Abaixo disto, em cm/s, mudar de direção não exige frear. */
	constexpr float MinPivotSpeed = 50.0f;
	/** Virada concluída, em graus. */
	constexpr float PivotEndAngle = 6.0f;
	/** Giro parado: velocidade até a qual o corpo conta como parado, torção em que ele termina e duração máxima. */
	constexpr float TurnInPlaceSpeed = 12.0f;
	constexpr double TurnInPlaceEndAngle = 8.0;
	constexpr float TurnInPlaceTimeout = 2.5f;
	/** Mudança do rumo pedido, em graus, que recomeça uma virada em andamento. */
	constexpr float PivotReplanAngle = 20.0f;
	/** Fração da velocidade pedida em que a curva começa a entrar na previsão, e em que entra inteira. Antes disso, a arrancada em curva
	 *  pareceria uma mudança de rumo e a busca trocaria de animação de partida com o pé no chão. */
	constexpr float CurveSpeedStart = 0.6f;
	constexpr float CurveSpeedFull = 0.95f;

	/** Quanto o rumo pedido pode girar, em graus, antes de a virada escolhida deixar de servir. */
	constexpr double MaxHoldTurn = 30.0;
	/** Quadros de busca livre após um pedido novo: a alavanca leva alguns para chegar ao rumo final. */
	constexpr int32 HoldOpenFrames = 3;
	/** A virada termina com a velocidade a menos deste ângulo do pedido. graus. */
	constexpr float HoldAlignedAngle = 10.0f;
	/** A virada só começa a girar a velocidade no quadro seguinte ao da escolha. s. */
	constexpr float MinPivotHold = 0.1f;
	/** Nenhuma virada do conjunto dura mais do que isto. s. */
	constexpr float MaxHoldTime = 1.0f;
	/** Limites da taxa que sincroniza a virada. Fora deles a passada parece acelerada ou em câmera lenta. */
	constexpr float MinPivotRate = 0.85f;
	constexpr float MaxPivotRate = 1.35f;
	/** Com menos do que isto por andar, a razão entre os tempos vira ruído. s. */
	constexpr float MinRateTime = 0.1f;
	/** Trecho examinado de uma animação de virada e passo da leitura. s. */
	constexpr double TurnScanTime = 1.6;
	constexpr double TurnScanStep = 0.05;
	/** A virada termina quando a raiz volta a esta fração da velocidade do fim do trecho. */
	constexpr double TurnCruiseFraction = 0.95;


	/** Algum pé tocou o chão há menos de Behind segundos, ou vai tocar dentro de Ahead? As curvas de contato do asset valem 1 com o pé apoiado. */
	bool IsFootLanding(const UAnimSequence& Sequence, double Time, double Behind, double Ahead, const UHMSkeletonProfile& Bones)
	{
		const double Length = Sequence.GetPlayLength();
		const auto IsPlanted = [&Sequence, Length](FName Curve, double At)
		{
			const double Wrapped = Sequence.bLoop && Length > 0.0 ? FMath::Fmod(At + Length, Length) : FMath::Clamp(At, 0.0, Length);
			return Sequence.EvaluateCurveData(Curve, FAnimExtractContext(Wrapped)) >= 0.5f;
		};
		for (const FName Curve : { Bones.LeftLeg.ContactCurve, Bones.RightLeg.ContactCurve })
		{
			if (!Curve.IsNone() && !IsPlanted(Curve, Time - Behind) && IsPlanted(Curve, Time + Ahead))
			{
				return true;
			}
		}
		return false;
	}

	/** Instante em que a raiz retoma a velocidade de cruzeiro depois da virada. From se ela já a tem. */
	float FindTurnEnd(const UAnimSequence* Sequence, float From)
	{
		if (!Sequence || !Sequence->GetSkeleton())
		{
			return From;
		}
		const auto GetStep = [Sequence](double Time)
		{
			return Sequence->ExtractRootMotionFromRange(Time - TurnScanStep, Time, FAnimExtractContext()).GetTranslation().Size2D();
		};
		const double Start = FMath::Max(static_cast<double>(From), TurnScanStep);
		double Time = FMath::Min(Start + TurnScanTime, static_cast<double>(Sequence->GetPlayLength()));
		// De trás para a frente: antes da virada a velocidade também é a de cruzeiro.
		const double Cruise = GetStep(Time) * TurnCruiseFraction;
		while (Time > Start && GetStep(Time) >= Cruise)
		{
			Time -= TurnScanStep;
		}
		return static_cast<float>(FMath::Max(Time, static_cast<double>(From)));
	}
	/** Alavanca quase parada enviada sem normalizar: limita a compensação. */
	constexpr float MinInputScale = 0.05f;
	/** Quadros seguidos desfazendo a nossa escrita até concluir que o dono escreve a marcha em todos. */
	constexpr int32 GaitRewritesNeeded = 2;
	/** Dois, porque a troca pode ser pedida antes ou depois da atualização da animação no mesmo quadro. */
	constexpr int32 SearchRestartFrames = 2;

	constexpr double AccelerationTimeConstant = 0.06;
	constexpr double TurnRateTimeConstant = 0.12;

	// --- Piso ---

	constexpr int32 NumPathPoints = 6;
	/** Menor que qualquer piso de degrau de uso comum: entre dois pontos há no máximo uma quina. */
	constexpr double PathPointSpacing = 20.0;
	constexpr double PathTraceRange = 90.0;
	constexpr double FlatNormal = 0.98;
	/** Abaixo disto a face atingida é a lateral de um degrau, e a inclinação dela não descreve o piso. */
	constexpr double MinFloorNormal = 0.6;
	constexpr double MinStepHeight = 6.0;
	constexpr double MaxStepRise = 45.0;
	/**
	 * Um desnível maior que o de um degrau comum pode ser a tábua de uma estante ou o assento de um banco: com pelo menos este vão embaixo,
	 * o pé passa por baixo dela, e não por cima. A espessura é a de uma tábua ou de um tampo.
	 */
	constexpr double CommonStepRise = 26.0;
	constexpr double BoardThickness = 8.0;
	constexpr double RoomUnderBoard = 15.0;
	/** Desnível entre pontos vizinhos a partir do qual vale a pena olhar o piso sob cada pé. */
	constexpr double UnevenHeight = 3.0;
	constexpr float StairEnterTime = 0.15f;
	constexpr float StairExitTime = 0.3f;
	constexpr double SlopeTimeConstant = 0.1;
	/** Inclinação em que o caminho conta inteiramente como subida ou descida. */
	constexpr float FullClimbSlope = 10.0f;
	constexpr double FootTraceRange = 68.0;
	/** Antecipação da quina: distância à frente da ponta, conforme a velocidade do pé. */
	constexpr double MinLookAhead = 12.0;
	constexpr double MaxLookAhead = 22.0;
	constexpr double MinLookAheadSpeed = 100.0;
	constexpr double MaxLookAheadSpeed = 1000.0;
	/** Calcanhar, ball, ponta e um ponto à frente dela. */
	constexpr int32 NumSolePoints = 4;
	/** Cada passo divide por dois a incerteza da quina: 17 cm entre calcanhar e bola viram 0,5 cm. */
	constexpr int32 EdgeSearchSteps = 5;
	constexpr double MinFootDirectionSpeed = 30.0;
	/** Até onde um pé vai à frente do corpo, e a faixa de altura em que ele passa. Abaixo dela fica o próprio piso. */
	constexpr double WallSearchRange = 90.0;
	constexpr double WallSearchBottom = 10.0;
	constexpr double WallSearchTop = 40.0;
	/** A sola pode ir rente ao chão, onde a parede e o piso se confundem. */
	constexpr double MinWallHeight = 5.0;
	/** Folga entre a ponta e a parede, e quanto adiante da face se procura o topo do que pode ser só um degrau. */
	constexpr double ToeGap = 1.0;
	constexpr double StepTreadDepth = 3.0;
	/** Os atores presos ao personagem (armas, acessórios) mudam pouco: a lista de ignorados não precisa ser refeita todo quadro. */
	constexpr double GroundQueryRefreshInterval = 0.5;

	// --- Pesos ---

	constexpr double WeightTimeConstant = 0.12;
	/** Do controle do corpo, ao ser ligado ou desligado. s. */
	constexpr float ControlFadeTime = 0.35f;
	constexpr double GroundWeightTimeConstant = 0.08;
	/** 95% em 0,15 s. */
	constexpr double StillExitTimeConstant = 0.05;
	constexpr double StillEnterTimeConstant = 0.4;
	constexpr float WeightTolerance = 0.001f;
	/** Um filtro exponencial percorre 95% do caminho em três constantes de tempo. */
	constexpr double TimeConstantsToSettle = 3.0;

	/** Filtro exponencial que chega ao alvo: um peso de 1e-8 ainda manteria o nó de pose trabalhando. */
	float ApproachWeight(float Current, float Goal, double TimeConstant, float DeltaTime)
	{
		const float Next = static_cast<float>(HumanMotion::Locomotion::Smooth(Current, Goal, TimeConstant, DeltaTime));
		return FMath::Abs(Next - Goal) < WeightTolerance ? Goal : Next;
	}

	/** graus, no plano. */
	double GetHeading(const FVector& Direction)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
	}

	/** Ângulo de From até To, no plano. graus. Positivo = para a direita. */
	double GetSignedAngle(const FVector& From, const FVector& To)
	{
		return FMath::FindDeltaAngleDegrees(GetHeading(From), GetHeading(To));
	}

	/** Verdadeiro se Function só puder rodar depois de Other. */
	bool DependsOn(FTickFunction& Function, const FTickFunction& Other, TSet<const FTickFunction*>& Visited)
	{
		bool bAlreadyVisited = false;
		Visited.Add(&Function, &bAlreadyVisited);
		if (bAlreadyVisited)
		{
			return false;
		}
		for (FTickPrerequisite& Prerequisite : Function.GetPrerequisites())
		{
			FTickFunction* Next = Prerequisite.Get();
			if (Next && (Next == &Other || DependsOn(*Next, Other, Visited)))
			{
				return true;
			}
		}
		return false;
	}

	template <typename FunctionType>
	int32 ForEachInWorld(const UWorld* World, FunctionType&& Function)
	{
		int32 NumApplied = 0;
		for (TObjectIterator<UHMLocomotionComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->HasBegunPlay() && Function(**It))
			{
				++NumApplied;
			}
		}
		return NumApplied;
	}

	void RunProfileCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() != 1)
		{
			UE_LOG(LogHumanMotion, Display, TEXT("Uso: hm.Locomotion.Profile <nome>"));
			return;
		}
		const FName Name(*Args[0]);
		const int32 NumApplied = ForEachInWorld(World, [Name](UHMLocomotionComponent& Component) { return Component.SetProfileByName(Name); });
		UE_LOG(LogHumanMotion, Display, TEXT("Perfil %s aplicado a %d personagem(ns)."), *Name.ToString(), NumApplied);
	}

	void RunFeatureCommand(const TArray<FString>& Args, UWorld* World)
	{
		const UEnum* Features = StaticEnum<EHMLocomotionFeature>();
		constexpr int32 NumFeatures = static_cast<int32>(EHMLocomotionFeature::Count);
		TArray<FString> Names;
		int32 Found = INDEX_NONE;
		for (int32 Index = 0; Index < NumFeatures; ++Index)
		{
			Names.Add(Features->GetNameStringByValue(Index));
			if (Args.Num() == 2 && Names[Index].Equals(Args[0], ESearchCase::IgnoreCase))
			{
				Found = Index;
			}
		}
		if (Found == INDEX_NONE || (Args[1] != TEXT("0") && Args[1] != TEXT("1")))
		{
			UE_LOG(LogHumanMotion, Display, TEXT("Uso: hm.Locomotion.Feature <nome> <0|1>. Nomes: %s"), *FString::Join(Names, TEXT(", ")));
			return;
		}
		const bool bEnable = Args[1] == TEXT("1");
		const int32 NumApplied = ForEachInWorld(World, [Found, bEnable](UHMLocomotionComponent& Component)
		{
			Component.SetFeatureEnabled(static_cast<EHMLocomotionFeature>(Found), bEnable);
			return true;
		});
		UE_LOG(LogHumanMotion, Display, TEXT("%s %s em %d personagem(ns)."), *Names[Found], bEnable ? TEXT("ligada") : TEXT("desligada"), NumApplied);
	}

	FAutoConsoleCommandWithWorldAndArgs ProfileCommand(
		TEXT("hm.Locomotion.Profile"),
		TEXT("Troca o perfil de locomoção de todos os personagens do mundo. hm.Locomotion.Profile <nome>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunProfileCommand));

	FAutoConsoleCommandWithWorldAndArgs FeatureCommand(
		TEXT("hm.Locomotion.Feature"),
		TEXT("Liga ou desliga uma funcionalidade da locomoção em todos os personagens do mundo. hm.Locomotion.Feature <nome> <0|1>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunFeatureCommand));
}

// --- Valores com dois donos ---

float UHMLocomotionComponent::FOwnedValue::Read(float Current)
{
	if (!bWritten || Current != Written)
	{
		Owner = Current;
	}
	return Owner;
}

void UHMLocomotionComponent::FOwnedValue::Override(float& Field, float Value)
{
	Read(Field);
	// Se o dono passasse a escrever exatamente o nosso número, a escrita dele seria confundida com a nossa. Um passo de ponto
	// flutuante acima não muda nada no movimento e torna a coincidência impossível para os números que as pessoas digitam.
	Written = Value > 1.0f && Value != Owner ? std::nextafter(Value, MAX_flt) : Value;
	Field = Written;
	bWritten = true;
}

void UHMLocomotionComponent::FOwnedValue::Release(float& Field)
{
	if (bWritten && Field == Written)
	{
		Field = Owner;
	}
	bWritten = false;
}

// --- Ciclo de vida ---

UHMLocomotionComponent::UHMLocomotionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UHMLocomotionComponent::BeginPlay()
{
	Super::BeginPlay();

	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	Character = OwnerCharacter;
	Movement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	Mesh = OwnerCharacter ? OwnerCharacter->GetMesh() : nullptr;
	if (!Movement.IsValid() || !Mesh.IsValid())
	{
		UE_LOG(LogHumanMotion, Warning, TEXT("%s: a locomoção precisa de um ACharacter com CharacterMovement e malha."), *GetPathName());
		SetComponentTickEnabled(false);
		return;
	}
	BodyControl = OwnerCharacter->FindComponentByClass<UHMBodyControlComponent>();
	OwnerCharacter->OnCharacterMovementUpdated.AddDynamic(this, &UHMLocomotionComponent::HandleMovementUpdated);

	Random.Initialize(VariationSeed);
	for (int32 Index = 0; Index < static_cast<int32>(EHMLocomotionFeature::Count); ++Index)
	{
		FeatureWeights[Index] = IsFeatureEnabled(static_cast<EHMLocomotionFeature>(Index)) ? 1.0f : 0.0f;
	}
	BuildRig();
	SyncTickOrder();
	InstallPoseLayer();

	if (Profile)
	{
		// Escolhido por outro sistema antes de o jogo começar.
		RefreshProfile();
	}
	else
	{
		SetProfile(InitialProfile || Profiles.IsEmpty() ? InitialProfile.Get() : Profiles[0].Get());
	}
}

void UHMLocomotionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ACharacter* OwnerCharacter = Character.Get())
	{
		OwnerCharacter->OnCharacterMovementUpdated.RemoveDynamic(this, &UHMLocomotionComponent::HandleMovementUpdated);
	}
	FinishAnimationWork();
	StopIdleBreak(IdleBreakInterruptTime);
	EndMoveTo();
	RestoreMovement();
	RestoreVariables();
	AnimOverrides.Restore();
	ConfiguredInstance.Reset();
	ReleaseTickOrder();

	USkeletalMeshComponent* MeshComponent = Mesh.Get();
	const AActor* OwnerActor = GetOwner();
	// Com o ator ou o mapa indo embora, criar outra instância de animação seria trabalho jogado fora.
	if (bPoseLayerInstalled && MeshComponent && EndPlayReason == EEndPlayReason::Destroyed && OwnerActor && !OwnerActor->IsActorBeingDestroyed())
	{
		MeshComponent->SetOverridePostProcessAnimBP(PreviousPostProcessClass, false);
		MeshComponent->InitializeAnimScriptInstance(false);
	}
	bPoseLayerInstalled = false;
	// Sem eles, uma troca de perfil depois daqui só guarda a escolha: o personagem já foi devolvido.
	Character.Reset();
	Movement.Reset();
	Mesh.Reset();
	BodyControl.Reset();

	Super::EndPlay(EndPlayReason);
}

void UHMLocomotionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::Locomotion);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	USkeletalMeshComponent* MeshComponent = Mesh.Get();
	if (!Character.IsValid() || !Movement.IsValid() || !MeshComponent || DeltaTime <= 0.0f)
	{
		return;
	}

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::LocomotionSync);
		FinishAnimationWork();
		SyncTickOrder();
		if (MeshComponent->GetSkeletalMeshAsset() != RigAsset.Get())
		{
			BuildRig();
		}
		if (MeshComponent->GetAnimInstance() != ConfiguredInstance.Get())
		{
			ApplyAnimationSettings();
		}
	}
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::LocomotionMovement);
		UpdateMoveTo(DeltaTime);
		UpdateInput(DeltaTime);
		UpdateKinematics();
	}
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::LocomotionGround);
		UpdateGround(DeltaTime);
		UpdateFeet(DeltaTime);
	}
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::LocomotionMovement);
		UpdateStop(DeltaTime);
		UpdateMovement(DeltaTime);
		UpdateSearchHold(DeltaTime);
	}
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::LocomotionBody);
		UpdateEffort(DeltaTime);
		UpdateIdle(DeltaTime);
		UpdateTurnInPlace(DeltaTime);
		PublishAnimationVariables();
		BuildBodyInput(DeltaTime);
	}

	Clock += DeltaTime;
	LastDeltaTime = DeltaTime;
	LastTickCostMs = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles));
}

// --- Controle ---

void UHMLocomotionComponent::SetProfile(UHMCharacterLocomotionProfile* NewProfile)
{
	const bool bChanged = Profile != NewProfile;
	Profile = NewProfile;
	RefreshProfile();
	if (bChanged)
	{
		OnProfileChanged.Broadcast(NewProfile);
	}
}

bool UHMLocomotionComponent::SetProfileByName(FName Name)
{
	for (UHMCharacterLocomotionProfile* Candidate : Profiles)
	{
		if (Candidate && Candidate->ProfileName == Name)
		{
			SetProfile(Candidate);
			return true;
		}
	}
	return false;
}

void UHMLocomotionComponent::CycleProfile()
{
	const int32 Current = Profiles.IndexOfByKey(Profile);
	for (int32 Offset = 1; Offset <= Profiles.Num(); ++Offset)
	{
		// Fora da lista, Current é -1 e o primeiro candidato é o início dela.
		if (UHMCharacterLocomotionProfile* Candidate = Profiles[(Current + Offset) % Profiles.Num()])
		{
			SetProfile(Candidate);
			return;
		}
	}
}

void UHMLocomotionComponent::SetFeatureEnabled(EHMLocomotionFeature Feature, bool bEnabled)
{
	if (Feature < EHMLocomotionFeature::Count)
	{
		const int32 Bit = 1 << static_cast<int32>(Feature);
		SetFeatureMask(bEnabled ? FeatureMask | Bit : FeatureMask & ~Bit);
	}
}

bool UHMLocomotionComponent::IsFeatureEnabled(EHMLocomotionFeature Feature) const
{
	return Feature < EHMLocomotionFeature::Count && (FeatureMask & (1 << static_cast<int32>(Feature))) != 0;
}

void UHMLocomotionComponent::SetFeatureMask(int32 Mask)
{
	if (FeatureMask != Mask)
	{
		FeatureMask = Mask;
		// O movimento e os pesos seguem a máscara no próximo tick; as variáveis da animação só são escritas aqui.
		ApplyAnimationSettings();
	}
}

void UHMLocomotionComponent::RefreshProfile()
{
	State.Profile = Profile ? Profile->ProfileName : NAME_None;
	State.bPassthrough = !IsActiveProfile();
	// Uma parada em andamento continua sendo medida, mas com a frenagem do perfil novo.
	Stop.BaseDeceleration = 0.0f;
	Stop.Deceleration = 0.0f;
	Stop.bMatched = false;
	Stop.bFollowing = false;
	Stop.MatchedAnimation.Reset();
	if (!IsActiveProfile())
	{
		RestoreMovement();
	}
	ApplyAnimationSettings();
}

void UHMLocomotionComponent::ResetDynamics()
{
	ResetFilters();
	bResetPending = true;
	CancelMoveTo(true);
	StopIdleBreak(IdleBreakInterruptTime);
	State.Effort = 0.0f;
	State.Breath = 0.0f;
	State.IdleTime = 0.0f;
	State.LastStopDistance = 0.0f;
	State.LastStopTime = 0.0f;
	BodyTurn = FBodyTurn();
	BreathPhase = 0.0;
	StillClock = 0.0f;
	LastIdleBreak = INDEX_NONE;
	Random.Initialize(VariationSeed);
}

void UHMLocomotionComponent::SetEffort(float NewEffort)
{
	if (FMath::IsFinite(NewEffort))
	{
		State.Effort = FMath::Clamp(NewEffort, 0.0f, 1.0f);
	}
}

float UHMLocomotionComponent::GetDeclaredSpeed(EHMGait Gait) const
{
	return IsActiveProfile() && IsFeatureEnabled(EHMLocomotionFeature::Inertia) ? Profile->GetGait(Gait).Speed : 0.0f;
}

bool UHMLocomotionComponent::IsPoseLayerInstalled() const
{
	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	const UAnimInstance* Instance = MeshComponent ? MeshComponent->GetPostProcessInstance() : nullptr;
	return bPoseLayerInstalled && Instance && PostProcessAnimClass && Instance->IsA(PostProcessAnimClass);
}

// --- Ordem dos ticks ---

void UHMLocomotionComponent::SyncTickOrder()
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	FTickFunction& MovementTick = Movement->PrimaryComponentTick;
	AController* CurrentController = Character->GetController();
	// O dono acrescenta os componentes dele depois do nosso BeginPlay, a posse acrescenta o Controller, e uma plataforma móvel
	// entra e sai da lista durante o jogo. Comparar é barato; refazer só acontece quando muda.
	if (KnownController.Get() == CurrentController && MovementTick.GetPrerequisites() == KnownPrerequisites && !KnownPrerequisites.IsEmpty())
	{
		return;
	}

	MovementTick.AddPrerequisite(this, PrimaryComponentTick);
	Mesh->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	KnownPrerequisites = MovementTick.GetPrerequisites();
	KnownController = CurrentController;

	TArray<FTickPrerequisite> Wanted = KnownPrerequisites;
	if (CurrentController)
	{
		Wanted.AddUnique(FTickPrerequisite(CurrentController, CurrentController->PrimaryActorTick));
	}
	if (UHMBodyControlComponent* Control = BodyControl.Get())
	{
		// Os pesos dos pedidos copiados para a pose devem ser os deste quadro.
		Wanted.AddUnique(FTickPrerequisite(Control, Control->PrimaryComponentTick));
	}

	for (int32 Index = AddedPrerequisites.Num() - 1; Index >= 0; --Index)
	{
		FTickPrerequisite& Added = AddedPrerequisites[Index];
		if (Wanted.Contains(Added))
		{
			continue;
		}
		if (FTickFunction* Function = Added.Get())
		{
			PrimaryComponentTick.RemovePrerequisite(Added.PrerequisiteObject.Get(), *Function);
		}
		AddedPrerequisites.RemoveAt(Index);
	}

	for (FTickPrerequisite& Prerequisite : Wanted)
	{
		FTickFunction* Function = Prerequisite.Get();
		if (!Function || Function == &PrimaryComponentTick || PrimaryComponentTick.GetPrerequisites().Contains(Prerequisite))
		{
			continue;
		}
		// Quem já espera por nós não pode ser esperado: a engine quebraria o ciclo num ponto qualquer.
		TSet<const FTickFunction*> Visited;
		if (!DependsOn(*Function, PrimaryComponentTick, Visited))
		{
			PrimaryComponentTick.AddPrerequisite(Prerequisite.PrerequisiteObject.Get(), *Function);
			AddedPrerequisites.Add(Prerequisite);
		}
	}
}

void UHMLocomotionComponent::ReleaseTickOrder()
{
	if (UCharacterMovementComponent* MovementComponent = Movement.Get())
	{
		MovementComponent->PrimaryComponentTick.RemovePrerequisite(this, PrimaryComponentTick);
	}
	if (USkeletalMeshComponent* MeshComponent = Mesh.Get())
	{
		MeshComponent->PrimaryComponentTick.RemovePrerequisite(this, PrimaryComponentTick);
	}
	for (FTickPrerequisite& Added : AddedPrerequisites)
	{
		if (FTickFunction* Function = Added.Get())
		{
			PrimaryComponentTick.RemovePrerequisite(Added.PrerequisiteObject.Get(), *Function);
		}
	}
	AddedPrerequisites.Reset();
	KnownPrerequisites.Reset();
	KnownController.Reset();
}

// --- Malha e animação ---

void UHMLocomotionComponent::InstallPoseLayer()
{
	USkeletalMeshComponent* MeshComponent = Mesh.Get();
	if (!PostProcessAnimClass || !MeshComponent || bPoseLayerInstalled)
	{
		return;
	}
	// Um nível descarregado e recarregado passa por BeginPlay outra vez com o nosso ainda na malha: guardá-lo perderia o original.
	if (MeshComponent->OverridePostProcessAnimBP.Get() != PostProcessAnimClass.Get())
	{
		PreviousPostProcessClass = MeshComponent->OverridePostProcessAnimBP;
	}
	// Sem reiniciar: o Animation Blueprint principal guarda o histórico de pose de que o Motion Matching depende.
	MeshComponent->SetOverridePostProcessAnimBP(PostProcessAnimClass, false);
	MeshComponent->InitializeAnimScriptInstance(false);
	bPoseLayerInstalled = true;
	if (!IsPoseLayerInstalled())
	{
		UE_LOG(LogHumanMotion, Warning, TEXT("%s: %s não pôde ser instalado como pós-processo da malha. A camada procedural não vai aparecer."),
			*GetPathName(), *PostProcessAnimClass->GetName());
	}
}

void UHMLocomotionComponent::BuildRig()
{
	FootRigs[0] = FFootRig();
	FootRigs[1] = FFootRig();
	FootTracks[0] = FFootTrack();
	FootTracks[1] = FFootTrack();
	RootBoneIndex = 0;
	RootToFacing = FQuat::Identity;

	const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
	RigAsset = Asset;
	if (!Asset)
	{
		return;
	}

	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	const UHMSkeletonProfile& Bones = SkeletonProfile ? *SkeletonProfile : *GetDefault<UHMSkeletonProfile>();
	RootBoneIndex = FMath::Max(0, Skeleton.FindBoneIndex(Bones.RootBone));

	const auto BuildFoot = [&Skeleton, &Bones](const FHMLegProfile& Leg)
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
		Rig.HeelInFoot = Foot.InverseTransformPosition(OnFloor(Foot.GetLocation() - Forward * Bones.HeelBackOffset));
		Rig.BallInBall = Ball.InverseTransformPosition(OnFloor(Ball.GetLocation()));
		Rig.ToeInBall = Ball.InverseTransformPosition(OnFloor(Ball.GetLocation() + Forward * Bones.ToeForwardOffset));
		return Rig;
	};
	FootRigs[0] = BuildFoot(Bones.LeftLeg);
	FootRigs[1] = BuildFoot(Bones.RightLeg);
	if (!FootRigs[0].IsValid() || !FootRigs[1].IsValid())
	{
		UE_LOG(LogHumanMotion, Warning, TEXT("%s não tem todos os ossos dos pés do perfil de esqueleto: os pés não vão se ajustar a degraus."), *Asset->GetName());
	}

	// A malha é girada em relação ao ator e a raiz pode ter rotação própria na pose de referência: descontar as duas faz a
	// frente medida coincidir com a do ator quando a animação não gira a raiz.
	const FQuat RootReference = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, RootBoneIndex).GetRotation();
	RootToFacing = (Character->GetBaseRotationOffset() * RootReference).Inverse();
}

void UHMLocomotionComponent::FinishAnimationWork() const
{
	USkeletalMeshComponent* MeshComponent = Mesh.Get();
	if (MeshComponent && MeshComponent->IsRunningParallelEvaluation())
	{
		MeshComponent->HandleExistingParallelEvaluationTask(true, true);
	}
}

void UHMLocomotionComponent::ApplyAnimationSettings()
{
	USkeletalMeshComponent* MeshComponent = Mesh.Get();
	if (!MeshComponent)
	{
		return;
	}
	FinishAnimationWork();

	UAnimInstance* Instance = MeshComponent->GetAnimInstance();
	if (Instance != ConfiguredInstance.Get())
	{
		RestoreVariables();
		BindVariables(Instance);
		// A montagem tocava na instância antiga.
		ActiveIdleBreak.Reset();
		NextIdleBreak = -1.0;
	}
	if (!Instance || !IsActiveProfile())
	{
		RestoreVariables();
		AnimOverrides.Restore();
		return;
	}

	const bool bMotionMatching = IsFeatureEnabled(EHMLocomotionFeature::MotionMatching);
	WriteMotionSet(bMotionMatching ? Profile->MotionSet.Get() : nullptr);
	if (Published.Tuning)
	{
		*Published.Tuning->ContainerPtrToValuePtr<FHMMotionMatchingTuning>(Instance) = bMotionMatching ? Profile->MotionMatching : FHMMotionMatchingTuning();
	}
	Published.bWritten = true;

	if (!bWarnedVariables && (!Published.MotionSet || !Published.Tuning || !Published.TurnRate || !Published.StopDistance || !Published.StopTime))
	{
		bWarnedVariables = true;
		TArray<FString> Missing;
		if (!Published.MotionSet)
		{
			Missing.Add(MotionSetVariable.ToString());
		}
		if (!Published.Tuning)
		{
			Missing.Add(TuningVariable.ToString());
		}
		if (!Published.TurnRate)
		{
			Missing.Add(TrajectoryTurnRateVariable.ToString());
		}
		if (!Published.StopDistance)
		{
			Missing.Add(TrajectoryStopDistanceVariable.ToString());
		}
		if (!Published.StopTime)
		{
			Missing.Add(TrajectoryStopTimeVariable.ToString());
		}
		UE_LOG(LogHumanMotion, Warning, TEXT("%s não tem estas variáveis, ou são de outro tipo: %s. A parte correspondente do perfil fica sem efeito."),
			*Instance->GetClass()->GetName(), *FString::Join(Missing, TEXT(", ")));
	}

	AnimOverrides.Apply(Instance, Profile->AnimOverrides, [this](EHMLocomotionFeature Feature) { return IsFeatureEnabled(Feature); });
}

void UHMLocomotionComponent::WriteMotionSet(UObject* MotionSet)
{
	UAnimInstance* Instance = ConfiguredInstance.Get();
	if (!Instance || !Published.MotionSet)
	{
		return;
	}
	void* Value = Published.MotionSet->ContainerPtrToValuePtr<void>(Instance);
	if (Published.MotionSet->GetObjectPropertyValue(Value) != MotionSet)
	{
		Published.MotionSet->SetObjectPropertyValue(Value, MotionSet);
		Published.RestartFrames = HumanMotion::LocomotionComponentPrivate::SearchRestartFrames;
	}
}

void UHMLocomotionComponent::BindVariables(UAnimInstance* Instance)
{
	// O nó pertence à instância anterior, que pode já não existir.
	HeldNode = nullptr;
	SearchHold = FSearchHold();
	Published = FPublishedVariables();
	ConfiguredInstance = Instance;
	if (!Instance)
	{
		return;
	}

	const UClass* InstanceClass = Instance->GetClass();
	const FObjectProperty* MotionSetProperty = FindFProperty<FObjectProperty>(InstanceClass, MotionSetVariable);
	if (MotionSetProperty && UHMMotionSet::StaticClass()->IsChildOf(MotionSetProperty->PropertyClass))
	{
		Published.MotionSet = MotionSetProperty;
		Published.OriginalMotionSet = MotionSetProperty->GetObjectPropertyValue(MotionSetProperty->ContainerPtrToValuePtr<void>(Instance));
	}
	const FStructProperty* TuningProperty = FindFProperty<FStructProperty>(InstanceClass, TuningVariable);
	if (TuningProperty && TuningProperty->Struct == FHMMotionMatchingTuning::StaticStruct())
	{
		Published.Tuning = TuningProperty;
		Published.OriginalTuning = *TuningProperty->ContainerPtrToValuePtr<FHMMotionMatchingTuning>(Instance);
	}
	Published.RestartSearch = FindFProperty<FBoolProperty>(InstanceClass, RestartSearchVariable);
	Published.TurnInPlace = FindFProperty<FBoolProperty>(InstanceClass, TurnInPlaceVariable);
	// Uma variável "float" de Blueprint é guardada como double: a classe numérica atende aos dois.
	const auto FindReal = [InstanceClass](FName Name) -> const FNumericProperty*
	{
		const FNumericProperty* Property = FindFProperty<FNumericProperty>(InstanceClass, Name);
		return Property && Property->IsFloatingPoint() ? Property : nullptr;
	};
	Published.StopDistance = FindReal(TrajectoryStopDistanceVariable);
	Published.StopTime = FindReal(TrajectoryStopTimeVariable);
	Published.Facing = FindReal(TrajectoryFacingVariable);
	Published.FacingTime = FindReal(TrajectoryFacingTimeVariable);
	Published.TurnRate = FindReal(TrajectoryTurnRateVariable);
	if (Published.TurnRate)
	{
		Published.OriginalTurnRate = Published.TurnRate->GetFloatingPointPropertyValue(Published.TurnRate->ContainerPtrToValuePtr<void>(Instance));
	}
}

void UHMLocomotionComponent::RestoreVariables()
{
	HoldSearch(nullptr);
	UAnimInstance* Instance = ConfiguredInstance.Get();
	if (Instance && Published.bWritten)
	{
		WriteMotionSet(Published.OriginalMotionSet.Get());
		if (Published.Tuning)
		{
			*Published.Tuning->ContainerPtrToValuePtr<FHMMotionMatchingTuning>(Instance) = Published.OriginalTuning;
		}
		if (Published.TurnRate)
		{
			Published.TurnRate->SetFloatingPointPropertyValue(Published.TurnRate->ContainerPtrToValuePtr<void>(Instance), Published.OriginalTurnRate);
		}
		if (Published.StopTime)
		{
			Published.StopTime->SetFloatingPointPropertyValue(Published.StopTime->ContainerPtrToValuePtr<void>(Instance), 0.0);
		}
	}
	Published.bWritten = false;
}

void UHMLocomotionComponent::UpdateTurnInPlace(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	const FHMPreciseMoveOutput& Order = MoveOrder.Move.GetOutput();
	if (MoveOrder.bActive)
	{
		BodyTurn.bWanted = true;
		BodyTurn.Goal = Order.bHasYawGoal ? Order.YawGoal : Character->GetActorRotation().Yaw;
	}
	// Andando, quem vira o corpo é a própria caminhada; e quem retoma o controle não quer mais o giro.
	const bool bStanding = State.bGrounded && State.CurrentSpeed < TurnInPlaceSpeed
		&& (MoveOrder.bActive ? Order.Phase == EHMPrecisePhase::Turning || Order.Phase == EHMPrecisePhase::Settling : !State.bHasInput);
	const double Twist = FMath::Abs(FMath::FindDeltaAngleDegrees(BodyForward.Rotation().Yaw, BodyTurn.Goal));
	if (!BodyTurn.bWanted || !bStanding)
	{
		BodyTurn.bActive = false;
	}
	else if (!BodyTurn.bActive && Twist >= MoveOrder.Move.GetRequest().BodyTurnAngle)
	{
		BodyTurn.bActive = true;
		BodyTurn.Time = 0.0f;
		Published.RestartFrames = SearchRestartFrames;
	}
	else if (BodyTurn.bActive)
	{
		BodyTurn.Time += DeltaTime;
		BodyTurn.bActive = Twist > TurnInPlaceEndAngle && BodyTurn.Time < TurnInPlaceTimeout;
	}
	BodyTurn.bWanted = MoveOrder.bActive || BodyTurn.bActive;
}

void UHMLocomotionComponent::PublishAnimationVariables()
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	UAnimInstance* Instance = ConfiguredInstance.Get();
	// Com a busca suspensa, o nó descartaria o pedido.
	if (Instance && !HeldNode)
	{
		// Vale também para a volta ao original, em que mais nada é publicado.
		if (Published.RestartSearch)
		{
			Published.RestartSearch->SetPropertyValue(Published.RestartSearch->ContainerPtrToValuePtr<void>(Instance), Published.RestartFrames > 0);
		}
		Published.RestartFrames = FMath::Max(Published.RestartFrames - 1, 0);
	}
	if (Instance && Published.TurnInPlace && Published.Facing && Published.FacingTime)
	{
		// Responde a um pedido de MoveTo, e não ao perfil: vale também com o que não altera nada.
		const double Left = BodyTurn.bActive ? FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, BodyTurn.Goal) : 0.0;
		Published.TurnInPlace->SetPropertyValue(Published.TurnInPlace->ContainerPtrToValuePtr<void>(Instance), BodyTurn.bActive);
		Published.Facing->SetFloatingPointPropertyValue(Published.Facing->ContainerPtrToValuePtr<void>(Instance), Left);
		Published.FacingTime->SetFloatingPointPropertyValue(Published.FacingTime->ContainerPtrToValuePtr<void>(Instance), FMath::Abs(Left) / MoveOrder.Move.GetRequest().MaxYawRate);
	}
	if (!Instance || !Published.bWritten)
	{
		return;
	}
	if (Published.StopDistance && Published.StopTime)
	{
		// Com frenagem constante, o tempo até parar é o dobro da distância pela velocidade.
		const double StopDistance = MoveOrder.bActive && IsFeatureEnabled(EHMLocomotionFeature::Braking) ? MoveOrder.Move.GetOutput().StopDistance : 0.0;
		const double StopTime = StopDistance > 0.0 && State.CurrentSpeed > RestSpeed ? 2.0 * StopDistance / State.CurrentSpeed : 0.0;
		Published.StopDistance->SetFloatingPointPropertyValue(Published.StopDistance->ContainerPtrToValuePtr<void>(Instance), StopDistance);
		Published.StopTime->SetFloatingPointPropertyValue(Published.StopTime->ContainerPtrToValuePtr<void>(Instance), StopTime);
	}
	if (!Published.TurnRate)
	{
		return;
	}
	// Sem entrada a frenagem é reta, e o giro medido ainda guardaria o resto da curva.
	const bool bCurving = IsFeatureEnabled(EHMLocomotionFeature::CurveCorrections) && State.bGrounded && State.bHasInput
		&& State.CurrentSpeed >= MinTurnRateSpeed && FMath::Abs(State.TurnAngle) <= MaxCurveAngle;
	const float AtSpeed = State.DesiredSpeed > 0.0f ? FMath::SmoothStep(CurveSpeedStart, CurveSpeedFull, State.CurrentSpeed / State.DesiredSpeed) : 1.0f;
	const float TurnRate = bCurving ? State.TurnRate * Profile->Turning.TrajectoryCurvature * AtSpeed : 0.0f;
	Published.TurnRate->SetFloatingPointPropertyValue(Published.TurnRate->ContainerPtrToValuePtr<void>(Instance), static_cast<double>(TurnRate));
}

// --- Entrada e marcha ---

bool UHMLocomotionComponent::ReadMoveAction(float& OutMagnitude) const
{
	const APlayerController* Player = Cast<APlayerController>(Character->GetController());
	const UEnhancedPlayerInput* Input = Player && Player->IsLocalController() ? Cast<UEnhancedPlayerInput>(Player->PlayerInput) : nullptr;
	if (!Input || !InputProfile || !InputProfile->MoveAction)
	{
		return false;
	}
	const float Magnitude = Input->GetActionValue(InputProfile->MoveAction).GetMagnitude();
	// Zero com o personagem recebendo entrada quer dizer que ela veio de outra ação ou de um script.
	if (!FMath::IsFinite(Magnitude) || Magnitude <= UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	OutMagnitude = FMath::Min(Magnitude, 1.0f);
	return true;
}

float UHMLocomotionComponent::GetPlayerInput() const
{
	float Magnitude = Character.IsValid() ? static_cast<float>(FMath::Min(Character->GetPendingMovementInputVector().Size2D(), 1.0)) : 0.0f;
	// O personagem costuma normalizar a direção: o vetor diria "tudo" por um ruído da alavanca.
	float Deflection = 0.0f;
	if (Magnitude > 0.0f && ReadMoveAction(Deflection))
	{
		Magnitude = FMath::Min(Magnitude, Deflection);
	}
	return Magnitude;
}

bool UHMLocomotionComponent::ReadGait(EHMGait& OutGait) const
{
	const ACharacter* Source = Character.Get();
	if (!Source || !GaitProperty)
	{
		return false;
	}
	const void* Value = GaitProperty->ContainerPtrToValuePtr<void>(Source);
	int64 Number = INDEX_NONE;
	if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(GaitProperty))
	{
		Number = EnumProperty->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value);
	}
	else if (const FByteProperty* ByteProperty = CastField<FByteProperty>(GaitProperty))
	{
		Number = ByteProperty->GetPropertyValue(Value);
	}
	if (Number < static_cast<int64>(EHMGait::Walk) || Number > static_cast<int64>(EHMGait::Sprint))
	{
		return false;
	}
	OutGait = static_cast<EHMGait>(Number);
	return true;
}

void UHMLocomotionComponent::WriteGait(EHMGait Gait) const
{
	ACharacter* Destination = Character.Get();
	if (!Destination || !GaitProperty)
	{
		return;
	}
	void* Value = GaitProperty->ContainerPtrToValuePtr<void>(Destination);
	if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(GaitProperty))
	{
		EnumProperty->GetUnderlyingProperty()->SetIntPropertyValue(Value, static_cast<int64>(Gait));
	}
	else if (const FByteProperty* ByteProperty = CastField<FByteProperty>(GaitProperty))
	{
		ByteProperty->SetPropertyValue(Value, static_cast<uint8>(Gait));
	}
}

bool UHMLocomotionComponent::UpdateOwnerGait(EHMGait& OutStored)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	const UClass* CharacterClass = Character->GetClass();
	if (GaitClass.Get() != CharacterClass)
	{
		GaitClass = CharacterClass;
		GaitProperty = SkeletonProfile && !SkeletonProfile->GaitVariable.IsNone() ? FindFProperty<FProperty>(CharacterClass, SkeletonProfile->GaitVariable) : nullptr;
	}
	if (!ReadGait(OutStored))
	{
		return false;
	}
	if (!bGaitWritten)
	{
		OwnerGait = OutStored;
	}
	else if (OutStored != WrittenGait)
	{
		NumGaitRewrites = OutStored == OwnerGait ? FMath::Min(NumGaitRewrites + 1, GaitRewritesNeeded) : NumGaitRewrites;
		OwnerGait = OutStored;
	}
	else if (NumGaitRewrites >= GaitRewritesNeeded)
	{
		// Este dono escreve a marcha em todo quadro: se está igual à nossa, foi ele quem a escolheu agora.
		OwnerGait = OutStored;
	}
	else
	{
		// O valor pode ser só o que deixamos no quadro anterior: a escolha do dono continua sendo a última conhecida.
		NumGaitRewrites = 0;
	}
	return true;
}

float UHMLocomotionComponent::GetReferenceSpeed(EHMGait Gait) const
{
	if (!InputProfile)
	{
		return 0.0f;
	}
	switch (Gait)
	{
	case EHMGait::Walk:
		return InputProfile->WalkSpeed;
	case EHMGait::Sprint:
		return InputProfile->SprintSpeed;
	case EHMGait::Run:
	default:
		return InputProfile->RunSpeed;
	}
}

bool UHMLocomotionComponent::MoveTo(const FHMPreciseMoveRequest& Request, float CancelInput)
{
	if (!Character.IsValid() || !Movement.IsValid() || !Movement->IsMovingOnGround() || Movement->IsCrouching() || Character->IsPlayingRootMotion())
	{
		return false;
	}
	if (!MoveOrder.Move.Start(Request))
	{
		return false;
	}
	MoveOrder.CancelInput = CancelInput;
	if (!MoveOrder.bActive)
	{
		MoveOrder.bActive = true;
		MoveOrder.bOrientToMovement = false;
		MoveOrder.bFollowController = false;
		MoveOrder.bUseControllerYaw = false;
		HoldRotation();
	}
	return true;
}

bool UHMLocomotionComponent::MoveToPoint(const FVector& Location, float Yaw, bool bFaceYaw)
{
	FHMPreciseMoveRequest Request;
	Request.Location = FVector2D(Location);
	if (bFaceYaw)
	{
		Request.Yaw = Yaw;
	}
	return MoveTo(Request);
}

void UHMLocomotionComponent::CancelMoveTo(bool bImmediate)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	if (MoveOrder.bActive)
	{
		MoveOrder.Move.Cancel(bImmediate);
		// Quem está desistindo não segura mais o jogador.
		MoveOrder.CancelInput = FMath::Min(MoveOrder.CancelInput, ReleasedCancelInput);
		if (bImmediate)
		{
			EndMoveTo();
		}
	}
}

void UHMLocomotionComponent::HoldRotation()
{
	// O dono pode religá-los enquanto o deslocamento dura: o que ele quis por último é o que volta no fim.
	MoveOrder.bOrientToMovement |= Movement->bOrientRotationToMovement;
	MoveOrder.bFollowController |= Movement->bUseControllerDesiredRotation;
	MoveOrder.bUseControllerYaw |= Character->bUseControllerRotationYaw;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Character->bUseControllerRotationYaw = false;
}

void UHMLocomotionComponent::EndMoveTo()
{
	if (!MoveOrder.bActive)
	{
		return;
	}
	MoveOrder.bActive = false;
	if (Movement.IsValid() && Character.IsValid())
	{
		Movement->bOrientRotationToMovement |= MoveOrder.bOrientToMovement;
		Movement->bUseControllerDesiredRotation |= MoveOrder.bFollowController;
		Character->bUseControllerRotationYaw |= MoveOrder.bUseControllerYaw;
	}
}

void UHMLocomotionComponent::UpdateMoveTo(float DeltaTime)
{
	if (!MoveOrder.bActive)
	{
		if (bPlayerInputHeld)
		{
			Character->ConsumeMovementInputVector();
		}
		return;
	}
	UCharacterMovementComponent& Moving = *Movement;
	if (!Moving.IsMovingOnGround() || Moving.IsCrouching() || Character->IsPlayingRootMotion() || GetPlayerInput() >= MoveOrder.CancelInput)
	{
		// A entrada do jogador já está pendente e vale neste mesmo quadro.
		CancelMoveTo(true);
		return;
	}
	HoldRotation();

	const float Speed = static_cast<float>(Moving.Velocity.Size2D());
	const bool bInertia = IsActiveProfile() && IsFeatureEnabled(EHMLocomotionFeature::Inertia);
	const bool bBraking = IsActiveProfile() && IsFeatureEnabled(EHMLocomotionFeature::Braking);
	const float WalkSpeed = bInertia ? Profile->GetGait(EHMGait::Walk).Speed : GetReferenceSpeed(EHMGait::Walk);
	MoveOrder.MaxSpeed = WalkSpeed > 0.0f ? WalkSpeed : Owned.MaxWalkSpeed.Read(Moving.MaxWalkSpeed);
	MoveOrder.Acceleration = bInertia ? HumanMotion::Locomotion::GetAcceleration(Profile->GetGait(EHMGait::Walk), Speed) : Owned.MaxAcceleration.Read(Moving.MaxAcceleration);
	MoveOrder.Braking = bBraking ? HumanMotion::Locomotion::GetBrakingDeceleration(*Profile, Speed) : Owned.BrakingDeceleration.Read(Moving.BrakingDecelerationWalking);

	FHMPreciseMoveSample Sample;
	Sample.Location = FVector2D(Character->GetActorLocation());
	Sample.Velocity = FVector2D(Moving.Velocity);
	Sample.Yaw = Character->GetActorRotation().Yaw;
	Sample.MaxSpeed = MoveOrder.MaxSpeed;
	Sample.Acceleration = MoveOrder.Acceleration;
	Sample.Braking = MoveOrder.Braking;
	const FHMPreciseMoveOutput& Output = MoveOrder.Move.Update(Sample, DeltaTime);

	Character->ConsumeMovementInputVector();
	if (!Output.Input.IsNearlyZero())
	{
		Character->AddMovementInput(FVector(Output.Input, 0.0));
	}
	FRotator Rotation = Character->GetActorRotation();
	if (!FMath::IsNearlyEqual(FRotator::NormalizeAxis(Output.Yaw - Rotation.Yaw), 0.0, UE_DOUBLE_KINDA_SMALL_NUMBER))
	{
		Rotation.Yaw = Output.Yaw;
		Moving.MoveUpdatedComponent(FVector::ZeroVector, Rotation, false);
	}
	if (!MoveOrder.Move.IsActive())
	{
		EndMoveTo();
	}
}

void UHMLocomotionComponent::UpdateInput(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	// O Controller já rodou: o que está pendente é a entrada deste quadro, a mesma que o CharacterMovement vai consumir. O último
	// vetor consumido é o do quadro anterior, e com ele a frenagem começaria um quadro depois da soltura.
	FVector Requested = Character->GetPendingMovementInputVector();
	Requested.Z = 0.0;
	if (Requested.ContainsNaN())
	{
		Requested = FVector::ZeroVector;
	}
	MovementInputScale = static_cast<float>(FMath::Min(Requested.Size(), 1.0));
	if (MovementInputScale <= UE_KINDA_SMALL_NUMBER)
	{
		// Navegação e personagens remotos não passam pelo vetor de entrada.
		Requested = Character->GetLocalRole() == ROLE_SimulatedProxy ? Movement->GetCurrentAcceleration() : Movement->GetLastUpdateRequestedVelocity();
		Requested.Z = 0.0;
		if (Requested.ContainsNaN())
		{
			Requested = FVector::ZeroVector;
		}
		MovementInputScale = 1.0f;
	}

	float Magnitude = Requested.IsNearlyZero() ? 0.0f : 1.0f;
	InputResponse = Magnitude;
	const bool bAnalog = IsActiveProfile() && IsFeatureEnabled(EHMLocomotionFeature::Inertia) && Profile->Analog.bEnabled && !MoveOrder.bActive;
	if (Magnitude > 0.0f && ReadMoveAction(Magnitude) && bAnalog)
	{
		InputResponse = HumanMotion::Locomotion::ShapeInput(Magnitude, Profile->Analog);
		FHMAnalogSettings Linear = Profile->Analog;
		Linear.Exponent = 1.0f;
		Magnitude = HumanMotion::Locomotion::ShapeInput(Magnitude, Linear);
		if (Magnitude <= 0.0f)
		{
			// Ruído da alavanca: o personagem costuma normalizar a direção, e andaria com a aceleração inteira.
			Character->ConsumeMovementInputVector();
			Requested = FVector::ZeroVector;
		}
	}
	State.InputMagnitude = Magnitude;
	State.bHasInput = Magnitude > 0.0f;
	RequestedDirection = Requested.GetSafeNormal2D();

	EHMGait Stored = OwnerGait;
	const bool bHasGait = UpdateOwnerGait(Stored);
	EHMGait Chosen = OwnerGait;
	if (MoveOrder.bActive)
	{
		Chosen = EHMGait::Walk;
	}
	else if (bAnalog && !Movement->IsCrouching())
	{
		if (State.bHasInput)
		{
			Chosen = GaitSelector.Update(OwnerGait, InputResponse, Profile->Analog, DeltaTime);
		}
		else if (Movement->Velocity.SizeSquared2D() > FMath::Square(static_cast<double>(RestSpeed)))
		{
			// Freando, a marcha é a de quando a entrada foi solta: por ela o Animation Blueprint escolhe a parada.
			Chosen = FMath::Min(State.Gait, OwnerGait);
		}
		else
		{
			GaitSelector.Reset();
		}
	}
	State.Gait = Chosen;
	if (bHasGait)
	{
		if (Chosen != Stored)
		{
			WriteGait(Chosen);
		}
		WrittenGait = Chosen;
		bGaitWritten = Chosen != OwnerGait;
	}
}

// --- Medidas ---

void UHMLocomotionComponent::ResetFilters()
{
	SmoothedAcceleration = FVector::ZeroVector;
	SmoothedTurnRate = 0.0;
	Stop = FStopTracker();
	Pivot = FPivot();
	SearchHold = FSearchHold();
	// A marcha não muda num teleporte: com a padrão, o quadro seguinte veria uma troca que não houve.
	GaitWait = FGaitWait();
	GaitWait.Gait = State.Gait;
	GaitSelector.Reset();
	FootTracks[0] = FFootTrack();
	FootTracks[1] = FFootTrack();
	ForgetPath();
	State.bPathMeasured = false;
	bHasLastState = false;
	State.LocalAcceleration = FVector::ZeroVector;
	State.TurnRate = 0.0f;
	State.TurnAngle = 0.0f;
	State.StairAlpha = 0.0f;
	State.PathSlope = 0.0f;
	State.bBraking = false;
	State.bStopMatched = false;
}

void UHMLocomotionComponent::UpdateKinematics()
{
	using namespace HumanMotion::LocomotionComponentPrivate;
	using HumanMotion::Locomotion::Smooth;

	const FVector Location = Character->GetActorLocation();
	const FVector Velocity = Movement->Velocity.ContainsNaN() ? FVector::ZeroVector : Movement->Velocity;
	State.bGrounded = Movement->IsMovingOnGround();
	State.CurrentSpeed = static_cast<float>(Velocity.Size2D());

	bTeleported = bResetPending;
	bResetPending = false;
	if (bHasLastState)
	{
		// O deslocamento que a própria velocidade explica não é salto: numa queda com a taxa baixa, ele passa do limite.
		const FVector Unexplained = Location - LastLocation - Velocity * static_cast<double>(LastDeltaTime);
		bTeleported |= Unexplained.SizeSquared() > FMath::Square(TeleportDistance);
	}
	if (bTeleported)
	{
		ResetFilters();
	}

	// A frente do corpo é a da raiz animada: o Animation Blueprint pode deixar a cápsula girar antes do corpo.
	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	FVector Forward = (MeshComponent->GetBoneTransform(RootBoneIndex, FTransform::Identity).GetRotation() * RootToFacing).GetForwardVector();
	Forward.Z = 0.0;
	if (!Forward.ContainsNaN() && Forward.Normalize())
	{
		const FVector WorldForward = MeshComponent->GetComponentQuat().RotateVector(Forward).GetSafeNormal2D();
		BodyForward = WorldForward.IsZero() ? BodyForward : WorldForward;
	}

	// A velocidade e a pose lidas agora são do fim do quadro anterior: é a duração dele que as separa das de antes.
	if (bHasLastState && LastDeltaTime > 0.0f)
	{
		const double Elapsed = LastDeltaTime;
		const FVector Measured = State.bGrounded ? (Velocity - LastVelocity) / Elapsed : FVector::ZeroVector;
		SmoothedAcceleration.X = Smooth(SmoothedAcceleration.X, Measured.X, AccelerationTimeConstant, Elapsed);
		SmoothedAcceleration.Y = Smooth(SmoothedAcceleration.Y, Measured.Y, AccelerationTimeConstant, Elapsed);

		if (State.CurrentSpeed < MinTurnRateSpeed)
		{
			SmoothedTurnRate = 0.0;
		}
		else if (LastVelocity.Size2D() >= MinTurnRateSpeed)
		{
			const double Rate = FMath::Clamp(GetSignedAngle(LastVelocity, Velocity) / Elapsed, -MaxTurnRate, MaxTurnRate);
			SmoothedTurnRate = Smooth(SmoothedTurnRate, Rate, TurnRateTimeConstant, Elapsed);
		}
	}

	const FVector Right = FVector::UpVector ^ BodyForward;
	State.LocalAcceleration = FVector(SmoothedAcceleration | BodyForward, SmoothedAcceleration | Right, 0.0);
	State.TurnRate = static_cast<float>(SmoothedTurnRate);
	State.TurnAngle = State.bHasInput && State.CurrentSpeed >= MinTurnAngleSpeed ? static_cast<float>(GetSignedAngle(Velocity, RequestedDirection)) : 0.0f;

	LastVelocity = Velocity;
	LastLocation = Location;
	bHasLastState = true;
}

// --- Piso ---

bool UHMLocomotionComponent::TraceFloor(const FVector& Point, double Above, double Below, FHitResult& OutHit) const
{
	const UWorld* World = GetWorld();
	const FVector Start(Point.X, Point.Y, Point.Z + Above);
	const FVector End(Point.X, Point.Y, Point.Z - Below);
	return World && World->LineTraceSingleByChannel(OutHit, Start, End, GroundTraceChannel, GroundQuery) && !OutHit.bStartPenetrating;
}

bool UHMLocomotionComponent::IsOverhang(const FVector& Top) const
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	// Colisão simples: nela, um degrau maciço é um volume, e quem parte de dentro dele começa atravessado.
	FCollisionQueryParams Query = GroundQuery;
	Query.bTraceComplex = false;
	const UWorld* World = GetWorld();
	const FVector Start = Top - FVector::UpVector * BoardThickness;
	FHitResult Hit;
	return World && !World->LineTraceSingleByChannel(Hit, Start, Start - FVector::UpVector * RoomUnderBoard, GroundTraceChannel, Query);
}

void UHMLocomotionComponent::ForgetPath()
{
	bPathKnown = false;
	bPathUneven = false;
	bWallNear = false;
	PathStairs = 0.0f;
	PathIncline = 0.0;
}

void UHMLocomotionComponent::UpdateGround(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	// Sem ninguém para usar a medição, nenhuma consulta física é feita.
	const bool bWanted = IsActiveProfile() && (IsFeatureEnabled(EHMLocomotionFeature::Inertia) || IsFeatureEnabled(EHMLocomotionFeature::FootStabilization)
		|| IsFeatureEnabled(EHMLocomotionFeature::PelvisAdjustment));
	if (bWanted && Clock >= NextGroundQueryRefresh)
	{
		NextGroundQueryRefresh = Clock + GroundQueryRefreshInterval;
		// Geometria visível, não a de colisão: muita escada colide como rampa, e os pés pisam no que se vê.
		GroundQuery = FCollisionQueryParams(SCENE_QUERY_STAT(HMLocomotionGround), true, Character.Get());
		Character->ForEachAttachedActors([this](AActor* Attached)
		{
			GroundQuery.AddIgnoredActor(Attached);
			return true;
		});
	}

	// Parado, vale o último piso medido. Sem nenhum, como depois de um salto no lugar, mede uma vez para onde o corpo olha.
	const bool bMoving = State.CurrentSpeed >= MinTurnAngleSpeed;
	if (!bWanted || !State.bGrounded)
	{
		ForgetPath();
	}
	else if (!bPathKnown || (bMoving && Clock >= NextPathQuery))
	{
		NextPathQuery = Clock + GroundQueryInterval;
		ForgetPath();
		bPathKnown = true;
		const FVector Direction = bMoving ? LastVelocity.GetSafeNormal2D() : BodyForward;
		const FVector Feet = Character->GetActorLocation() - FVector::UpVector * Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		// A busca de cima para baixo não vê uma parede: os traços dela começam dentro. Aqui só se pergunta se vale a pena olhar pé a pé.
		const FVector SearchCenter = Feet + FVector::UpVector * (0.5 * (WallSearchBottom + WallSearchTop));
		const FCollisionShape SearchBox = FCollisionShape::MakeBox(FVector(WallSearchRange, WallSearchRange, 0.5 * (WallSearchTop - WallSearchBottom)));
		bWallNear = GetWorld()->OverlapBlockingTestByChannel(SearchCenter, FQuat::Identity, GroundTraceChannel, SearchBox, GroundQuery);
		double Heights[NumPathPoints] = {};
		int32 NumPoints = 0;
		int32 NumSteps = 0;
		bool bPreviousFlat = false;
		for (int32 Index = 0; Index < NumPathPoints; ++Index)
		{
			FHitResult Hit;
			if (!TraceFloor(Feet + Direction * (PathPointSpacing * Index), PathTraceRange, PathTraceRange, Hit))
			{
				break;
			}
			const double Height = Hit.ImpactPoint.Z - Feet.Z;
			const bool bFlat = Hit.ImpactNormal.Z > FlatNormal;
			if (NumPoints > 0)
			{
				const double Rise = FMath::Abs(Height - Heights[NumPoints - 1]);
				if (Rise > MaxStepRise || (Height - Heights[NumPoints - 1] > CommonStepRise && IsOverhang(Hit.ImpactPoint)))
				{
					// Parede ou queda: o caminho a pé termina aqui.
					break;
				}
				bPathUneven |= Rise > UnevenHeight;
				NumSteps += Rise >= MinStepHeight && bFlat && bPreviousFlat ? 1 : 0;
			}
			Heights[NumPoints++] = Height;
			bPreviousFlat = bFlat;
		}

		if (NumPoints > 1)
		{
			// Reta de mínimos quadrados: entre o primeiro e o último ponto, a inclinação de uma escada pularia a cada quina.
			const double MeanIndex = 0.5 * (NumPoints - 1);
			double Covariance = 0.0;
			double Variance = 0.0;
			for (int32 Index = 0; Index < NumPoints; ++Index)
			{
				Covariance += (Index - MeanIndex) * Heights[Index];
				Variance += FMath::Square(Index - MeanIndex);
			}
			PathIncline = FMath::RadiansToDegrees(FMath::Atan(Covariance / (Variance * PathPointSpacing)));
		}
		// Um degrau só pode ser um meio-fio.
		PathStairs = 0.5f * static_cast<float>(FMath::Min(NumSteps, 2));
	}

	const float Rate = 1.0f / (PathStairs > State.StairAlpha ? StairEnterTime : StairExitTime);
	State.StairAlpha = FMath::FInterpConstantTo(State.StairAlpha, PathStairs, DeltaTime, Rate);
	State.PathSlope = static_cast<float>(HumanMotion::Locomotion::Smooth(State.PathSlope, PathIncline, SlopeTimeConstant, DeltaTime));
	State.bPathMeasured = bPathKnown;
}

void UHMLocomotionComponent::UpdateFeet(float DeltaTime)
{
	FootReferenceHeight = Mesh->GetComponentLocation().Z;
	if (BodyNodeInstance.IsValid() && BodyNode)
	{
		// O resultado da mesma avaliação que produziu a pose lida abaixo. O que o nó entrega no PreUpdate é o de um quadro antes dela.
		BodyOutput = BodyNode->GetOutput();
		BodyPose = BodyNode->GetPose();
	}
	const bool bFloor = State.StairAlpha > 0.0f || bPathUneven;
	const bool bWanted = IsActiveProfile() && State.bGrounded && (bFloor || bWallNear)
		&& (IsFeatureEnabled(EHMLocomotionFeature::FootStabilization) || IsFeatureEnabled(EHMLocomotionFeature::PelvisAdjustment));
	FHMFootGround* Grounds[] = { &BodyInput.LeftFoot, &BodyInput.RightFoot };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		*Grounds[Side] = FHMFootGround();
		if (bWanted && FootRigs[Side].IsValid())
		{
			TraceFoot(FootRigs[Side], FootTracks[Side], *Grounds[Side], Side == 0 ? BodyOutput.LeftFootSlide : BodyOutput.RightFootSlide,
				Side == 0 ? BodyOutput.LeftFootTilt : BodyOutput.RightFootTilt, bFloor, DeltaTime);
		}
		else
		{
			FootTracks[Side].bValid = false;
		}
	}
}

double UHMLocomotionComponent::GetWallOverlap(const FVector& Toe, const FVector& FootForward) const
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	// A cápsula não cabe numa parede: do corpo até a ponta, a primeira face atingida é o limite do pé.
	const double Ahead = (Toe - Character->GetActorLocation()) | FootForward;
	const UWorld* World = GetWorld();
	if (!World || Ahead <= 0.0)
	{
		return 0.0;
	}
	const FVector End(Toe.X, Toe.Y, FMath::Max(Toe.Z, FootReferenceHeight + MinWallHeight));
	const FVector Start = End - FootForward * Ahead;
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, End + FootForward * ToeGap, GroundTraceChannel, GroundQuery) || Hit.bStartPenetrating
		|| Hit.ImpactNormal.Z > MinFloorNormal)
	{
		return 0.0;
	}
	// A lateral de um degrau não é parede: o pé sobe nele, e quem cuida disso é a altura do piso.
	FHitResult Top;
	const FVector Tread = Hit.ImpactPoint + FootForward * StepTreadDepth;
	if (TraceFloor(Tread, MaxStepRise, 0.0, Top))
	{
		return 0.0;
	}
	return FMath::Max(Ahead + ToeGap - FVector::Dist2D(Start, Hit.ImpactPoint), 0.0);
}

void UHMLocomotionComponent::TraceFoot(const FFootRig& Rig, FFootTrack& Track, FHMFootGround& Ground, float Slide, float Tilt, bool bFloor, float DeltaTime) const
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	const FTransform Foot = MeshComponent->GetBoneTransform(Rig.FootBone);
	const FTransform Ball = MeshComponent->GetBoneTransform(Rig.BallBone);
	const double HeightScale = MeshComponent->GetComponentScale().Z;
	if (Foot.ContainsNaN() || Ball.ContainsNaN() || FMath::IsNearlyZero(HeightScale))
	{
		Track.bValid = false;
		return;
	}

	// O pé como a animação o deixou: o deslocamento que o nó somou não pode mudar a medida que o produz.
	const FVector PosedHeel = Foot.TransformPosition(Rig.HeelInFoot);
	const FVector FootForward = (Ball.TransformPosition(Rig.ToeInBall) - PosedHeel).GetSafeNormal2D();
	const FQuat ToeDown(FVector::UpVector ^ FootForward, FMath::DegreesToRadians(Tilt));
	const FVector Applied = FootForward * Slide * HeightScale;
	const auto GetUnmoved = [&](const FVector& Point) { return PosedHeel + ToeDown.RotateVector(Point - PosedHeel) - Applied; };
	const FVector Location = GetUnmoved(Ball.GetLocation());
	FVector FootVelocity = Track.bValid && LastDeltaTime > 0.0f ? (Location - Track.Location) / static_cast<double>(LastDeltaTime) : LastVelocity;
	FootVelocity.Z = 0.0;
	Track.bValid = true;
	Track.Location = Location;

	// A pose lida é a do quadro anterior: o piso que interessa é o de onde o pé vai estar.
	const FVector Advance = FootVelocity * static_cast<double>(DeltaTime);
	const FVector Toe = GetUnmoved(Ball.TransformPosition(Rig.ToeInBall)) + Advance;
	const FVector Heel = GetUnmoved(PosedHeel) + Advance;
	if (bWallNear)
	{
		Ground.WallOverlap = static_cast<float>(GetWallOverlap(Toe, FootForward) / HeightScale);
	}
	if (!bFloor)
	{
		return;
	}
	const double FootSpeed = FootVelocity.Size();
	const FVector Direction = (FootSpeed >= MinFootDirectionSpeed ? FootVelocity : Toe - Heel).GetSafeNormal2D();
	const double LookAhead = FMath::GetMappedRangeValueClamped(FVector2D(MinLookAheadSpeed, MaxLookAheadSpeed), FVector2D(MinLookAhead, MaxLookAhead), FootSpeed);

	const FVector Points[NumSolePoints] = { Heel, GetUnmoved(Ball.TransformPosition(Rig.BallInBall)) + Advance, Toe, Toe + Direction * LookAhead };
	double Heights[NumSolePoints] = {};
	FVector Normals[NumSolePoints] = {};
	bool bFound[NumSolePoints] = {};
	double Lowest = UE_MAX_FLT;
	for (int32 Index = 0; Index < NumSolePoints; ++Index)
	{
		FHitResult Hit;
		bFound[Index] = TraceFloor(FVector(Points[Index].X, Points[Index].Y, FootReferenceHeight), FootTraceRange, FootTraceRange, Hit);
		if (bFound[Index])
		{
			Heights[Index] = (Hit.ImpactPoint.Z - FootReferenceHeight) / HeightScale;
			Normals[Index] = Hit.ImpactNormal;
			Lowest = FMath::Min(Lowest, Heights[Index]);
		}
	}
	if (!bFound[0] && !bFound[1] && !bFound[2])
	{
		return;
	}
	// Um ponto sobre o vazio não segura o pé nem o atrapalha: acompanha o mais baixo dos que têm piso.
	for (int32 Index = 0; Index < NumSolePoints; ++Index)
	{
		Heights[Index] = bFound[Index] ? Heights[Index] : Lowest;
	}

	// O que passa da altura de um degrau é parede: o pé não vai por cima dela.
	const auto IsWall = [&](int32 Index, int32 Beside)
	{
		const double Rise = (Heights[Index] - Heights[Beside]) * HeightScale;
		return Rise > MaxStepRise
			|| (Rise > CommonStepRise && IsOverhang(FVector(Points[Index].X, Points[Index].Y, FootReferenceHeight + Heights[Index] * HeightScale)));
	};
	if (IsWall(0, 1))
	{
		// Atrás do pé pode ser uma parede ou o piso em que ele está, à beira de uma queda: decide a altura em que a pose o deixou.
		const double Posed = (Heel.Z - FootReferenceHeight) / HeightScale;
		const bool bWallBehind = Posed < 0.5 * (Heights[0] + Heights[1]);
		for (int32 Index = bWallBehind ? 0 : 1; Index < (bWallBehind ? 1 : NumSolePoints); ++Index)
		{
			Heights[Index] = bWallBehind ? Heights[1] : Heights[0];
		}
	}
	Heights[1] = IsWall(1, 0) ? Heights[0] : Heights[1];
	Heights[2] = IsWall(2, 1) ? Heights[1] : Heights[2];
	Heights[3] = IsWall(3, 2) ? Heights[2] : Heights[3];

	Ground.bValid = true;
	Ground.HeelHeight = static_cast<float>(Heights[0]);
	Ground.BallHeight = static_cast<float>(Heights[1]);
	Ground.ToeHeight = static_cast<float>(Heights[2]);

	// Numa rampa a altura também muda de um ponto ao outro, sem quina nenhuma a cruzar: só conta o que a inclinação não explica.
	const auto GetRise = [&](int32 From, int32 To)
	{
		if (!bFound[From] || !bFound[To])
		{
			return 0.0;
		}
		const FVector Span = Points[To] - Points[From];
		const auto GetExcess = [&](const FVector& Normal)
		{
			const double Slope = Normal.Z > MinFloorNormal ? -(Normal.X * Span.X + Normal.Y * Span.Y) / Normal.Z : 0.0;
			return Heights[To] - Heights[From] - Slope / HeightScale;
		};
		// Na emenda de uma rampa com o plano, um dos dois lados explica a diferença.
		const double FromSide = GetExcess(Normals[From]);
		const double ToSide = GetExcess(Normals[To]);
		return FMath::Abs(FromSide) < FMath::Abs(ToSide) ? FromSide : ToSide;
	};
	const double AheadRise = GetRise(2, 3);
	Ground.AheadHeight = static_cast<float>(Heights[2] + FMath::Max(AheadRise, 0.0));
	Ground.EdgeHeight = static_cast<float>(FMath::Max3(FMath::Abs(GetRise(0, 1)), FMath::Abs(GetRise(1, 2)), FMath::Abs(AheadRise)));

	// Só um dos extremos sobre o degrau de cima: acha a quina entre ele e a bola do pé, por bisseção.
	const auto GetOverlap = [&](int32 End)
	{
		const double Threshold = 0.5 * (Heights[End] + Heights[1]);
		FVector Low = Points[1];
		FVector High = Points[End];
		for (int32 Index = 0; Index < EdgeSearchSteps; ++Index)
		{
			const FVector Middle = 0.5 * (Low + High);
			FHitResult Hit;
			const bool bUpper = TraceFloor(FVector(Middle.X, Middle.Y, FootReferenceHeight), FootTraceRange, FootTraceRange, Hit)
				&& (Hit.ImpactPoint.Z - FootReferenceHeight) / HeightScale > Threshold;
			(bUpper ? High : Low) = Middle;
		}
		return static_cast<float>(FVector::Dist2D(Points[End], Low) / HeightScale);
	};
	const bool bToeOnStep = Heights[2] - Heights[1] > MinStepHeight;
	const bool bHeelOnStep = Heights[0] - Heights[1] > MinStepHeight;
	// Entre dois degraus mais altos o pé não tem para onde ir.
	Ground.ToeOverlap = bToeOnStep && !bHeelOnStep ? GetOverlap(2) : 0.0f;
	Ground.HeelOverlap = bHeelOnStep && !bToeOnStep ? GetOverlap(0) : 0.0f;
}

// --- Parada e movimento ---

FAnimNode_MotionMatching* UHMLocomotionComponent::FindMotionMatchingNode() const
{
	UAnimInstance* Instance = ConfiguredInstance.Get();
	const IAnimClassInterface* AnimClass = Instance ? IAnimClassInterface::GetFromClass(Instance->GetClass()) : nullptr;
	FAnimNode_MotionMatching* Playing = nullptr;
	if (!AnimClass)
	{
		return Playing;
	}
	float PlayingWeight = 0.0f;
	for (const FStructProperty* Property : AnimClass->GetAnimNodeProperties())
	{
		if (!Property || !Property->Struct || !Property->Struct->IsChildOf(FAnimNode_MotionMatching::StaticStruct()))
		{
			continue;
		}
		FAnimNode_MotionMatching* Node = Property->ContainerPtrToValuePtr<FAnimNode_MotionMatching>(Instance);
		const float Weight = Node->GetCachedBlendWeight();
		if (!Node->AnimPlayers.IsEmpty() && (!Playing || Weight > PlayingWeight))
		{
			Playing = Node;
			PlayingWeight = Weight;
		}
	}
	return Playing;
}

void UHMLocomotionComponent::HoldSearch(FAnimNode_MotionMatching* Node, float Rate)
{
	static const FBoolProperty* const ShouldSearch = FindFProperty<FBoolProperty>(FAnimNode_MotionMatching::StaticStruct(), TEXT("bShouldSearch"));
	static const FFloatProperty* const RateMultiplier = FindFProperty<FFloatProperty>(FAnimNode_MotionMatching::StaticStruct(), TEXT("PlayRateMultiplier"));
	if (!ShouldSearch || !RateMultiplier)
	{
		return;
	}
	if (Node != HeldNode)
	{
		if (HeldNode && ConfiguredInstance.IsValid())
		{
			ShouldSearch->SetPropertyValue_InContainer(HeldNode, true);
			RateMultiplier->SetPropertyValue_InContainer(HeldNode, HeldRateMultiplier);
		}
		// Um nó que o Animation Blueprint já deixou sem busca não é nosso para devolver.
		HeldNode = Node && ShouldSearch->GetPropertyValue_InContainer(Node) ? Node : nullptr;
		if (HeldNode)
		{
			ShouldSearch->SetPropertyValue_InContainer(HeldNode, false);
			HeldRateMultiplier = RateMultiplier->GetPropertyValue_InContainer(HeldNode);
		}
	}
	// Sem busca, a engine congela a taxa na estimativa do primeiro quadro. O multiplicador a desfaz e põe a nossa no lugar.
	const float Frozen = HeldNode ? HeldNode->GetMotionMatchingState().SearchResult.WantedPlayRate : 0.0f;
	if (Frozen > UE_KINDA_SMALL_NUMBER)
	{
		RateMultiplier->SetPropertyValue_InContainer(HeldNode, HeldRateMultiplier * Rate / Frozen);
	}
}

bool UHMLocomotionComponent::WaitForStep()
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	if (!Stop.bActive || !IsActiveProfile() || !IsFeatureEnabled(EHMLocomotionFeature::Braking) || Movement->IsCrouching() || Published.RestartFrames > 0
		|| Profile->Braking.StepWait <= 0.0f || Clock - Stop.StartTime >= 2.0f * Profile->Braking.StepWait)
	{
		return false;
	}
	FAnimNode_MotionMatching* Node = FindMotionMatchingNode();
	const UHMMotionSet* MotionSet = IsFeatureEnabled(EHMLocomotionFeature::MotionMatching) ? Profile->MotionSet.Get() : nullptr;
	if (!Node || !MotionSet)
	{
		return false;
	}
	const FBlendStackAnimPlayer& Player = Node->AnimPlayers[0];
	const UAnimSequence* Sequence = Cast<UAnimSequence>(Player.GetAnimationAsset());
	const auto& Selection = Node->GetMotionMatchingState().SearchResult;
	const UHMSkeletonProfile& Bones = SkeletonProfile ? *SkeletonProfile : *GetDefault<UHMSkeletonProfile>();
	if (!Sequence || MotionSet->FindSituation(Selection.SelectedDatabase.Get()) != EHMMotionSituation::Loop
		|| !IsFootLanding(*Sequence, Player.GetCurrentAssetTime(), 0.0, Profile->Braking.StepWait, Bones))
	{
		return false;
	}
	HoldSearch(Node, Selection.WantedPlayRate);
	return true;
}

bool UHMLocomotionComponent::WaitForGaitStep(FAnimNode_MotionMatching* Node)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	const float Settle = Profile->Braking.GaitStepSettle;
	if (!Node || Settle <= 0.0f || Clock - GaitWait.StartTime >= Settle + Profile->Braking.StepWait)
	{
		return false;
	}
	const FBlendStackAnimPlayer& Player = Node->AnimPlayers[0];
	const UAnimSequence* Sequence = Cast<UAnimSequence>(Player.GetAnimationAsset());
	const UHMSkeletonProfile& Bones = SkeletonProfile ? *SkeletonProfile : *GetDefault<UHMSkeletonProfile>();
	const UPoseSearchDatabase* Database = Node->GetMotionMatchingState().SearchResult.SelectedDatabase.Get();
	// Uma parada em reprodução não acompanha a cápsula que volta a acelerar. A partida serve: o fim dela já é o ciclo.
	if (!Sequence || UHMMotionMatchingLibrary::ClassifyDatabase(Database, Profile->MotionSet) == EHMMotionSituation::Stop
		|| !IsFootLanding(*Sequence, Player.GetCurrentAssetTime(), Settle, Profile->Braking.StepWait, Bones))
	{
		return false;
	}
	HoldSearch(Node, Node->GetMotionMatchingState().SearchResult.WantedPlayRate * State.CurrentSpeed / FMath::Max(GaitWait.Speed, 1.0f));
	return true;
}

void UHMLocomotionComponent::UpdateSearchHold(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	const bool bWasHeld = HeldNode != nullptr;
	if (GaitWait.Gait != State.Gait)
	{
		// Entre a corrida e o sprint as passadas se parecem, e a troca direta não arrasta o pé.
		// Uma segunda troca durante a espera não a renova: a passada em reprodução ainda é a da primeira.
		if (!GaitWait.bActive)
		{
			GaitWait.bActive = (GaitWait.Gait == EHMGait::Walk || State.Gait == EHMGait::Walk) && State.CurrentSpeed > MinTurnRateSpeed;
			GaitWait.StartTime = Clock;
			GaitWait.Speed = State.CurrentSpeed;
		}
		GaitWait.Gait = State.Gait;
	}
	if (Stop.bWaiting)
	{
		SearchHold = FSearchHold();
		GaitWait.bActive = false;
		return;
	}
	// O Animation Blueprint pede a interrupção em um único quadro, o da mudança de estado. Se ele caiu na suspensão, o nó o descartou, e
	// a animação antiga ainda concorreria com as do estado novo.
	const auto Release = [this, bWasHeld]()
	{
		HoldSearch(nullptr);
		Published.RestartFrames = FMath::Max(Published.RestartFrames, bWasHeld ? 1 : 0);
	};
	const bool bWanted = Published.RestartFrames == 0 && IsActiveProfile() && IsFeatureEnabled(EHMLocomotionFeature::MotionMatching) && State.bGrounded && State.bHasInput
		&& !Movement->IsCrouching() && Movement->bOrientRotationToMovement;
	FAnimNode_MotionMatching* Node = bWanted ? FindMotionMatchingNode() : nullptr;
	const UPoseSearchDatabase* Database = Node ? Node->GetMotionMatchingState().SearchResult.SelectedDatabase.Get() : nullptr;
	const bool bTurning = Database && (Profile->PivotDatabases.Contains(Database)
		|| UHMMotionMatchingLibrary::ClassifyDatabase(Database, Profile->MotionSet) == EHMMotionSituation::Pivot);
	GaitWait.bActive = GaitWait.bActive && bWanted && !bTurning && WaitForGaitStep(Node);
	if (GaitWait.bActive)
	{
		SearchHold = FSearchHold();
		return;
	}
	if (!bTurning)
	{
		SearchHold = FSearchHold();
		Release();
		return;
	}

	const FBlendStackAnimPlayer& Player = Node->AnimPlayers[0];
	const UObject* Animation = Player.GetAnimationAsset();
	if (SearchHold.Animation != Animation)
	{
		const int32 OpenFrames = SearchHold.OpenFrames;
		SearchHold = FSearchHold();
		SearchHold.Animation = Animation;
		SearchHold.Direction = RequestedDirection;
		SearchHold.Gait = State.Gait;
		SearchHold.OpenFrames = OpenFrames;
		SearchHold.ClipEnd = FindTurnEnd(Cast<UAnimSequence>(Animation), Player.GetCurrentAssetTime());
	}
	else if (SearchHold.Gait != State.Gait || (SearchHold.Direction | RequestedDirection) < FMath::Cos(FMath::DegreesToRadians(MaxHoldTurn)))
	{
		// Outro pedido: a busca volta neste mesmo quadro.
		if (SearchHold.Gait != State.Gait)
		{
			Release();
		}
		SearchHold.Direction = RequestedDirection;
		SearchHold.Gait = State.Gait;
		SearchHold.Time = 0.0f;
		SearchHold.OpenFrames = HoldOpenFrames;
		SearchHold.Rate = 1.0f;
		SearchHold.bDone = false;
	}
	SearchHold.Time += DeltaTime;
	// Quase parado, no meio de uma inversão, o ângulo da velocidade não existe e vale zero.
	const bool bArrived = !Pivot.bActive && State.CurrentSpeed >= MinTurnAngleSpeed && FMath::Abs(State.TurnAngle) < HoldAlignedAngle
		&& SearchHold.Time > MinPivotHold;
	SearchHold.bDone |= bArrived || SearchHold.Time > MaxHoldTime;
	const float ClipRemaining = SearchHold.ClipEnd - Player.GetCurrentAssetTime();
	if (Pivot.bActive && Pivot.Remaining > MinRateTime && ClipRemaining > MinRateTime)
	{
		// A animação ainda está no início do quadro, e a cápsula já foi calculada para o fim dele.
		SearchHold.Rate = FMath::Clamp(ClipRemaining / (Pivot.Remaining + DeltaTime), MinPivotRate, MaxPivotRate);
	}
	HoldSearch(SearchHold.bDone || SearchHold.OpenFrames > 0 ? nullptr : Node, SearchHold.Rate);
	SearchHold.OpenFrames = FMath::Max(SearchHold.OpenFrames - 1, 0);
}

UHMLocomotionComponent::FStopClip UHMLocomotionComponent::ReadStopClip(float DeltaTime) const
{
	FStopClip Clip;
	const FAnimNode_MotionMatching* Playing = IsActiveProfile() ? FindMotionMatchingNode() : nullptr;
	if (!Playing)
	{
		return Clip;
	}

	const UPoseSearchDatabase* Database = Playing->GetMotionMatchingState().SearchResult.SelectedDatabase.Get();
	const UHMMotionSet* MotionSet = IsFeatureEnabled(EHMLocomotionFeature::MotionMatching) ? Profile->MotionSet.Get() : nullptr;
	if (!Database || UHMMotionMatchingLibrary::ClassifyDatabase(Database, MotionSet) != EHMMotionSituation::Stop)
	{
		return Clip;
	}
	const FBlendStackAnimPlayer& Player = Playing->AnimPlayers[0];
	const UAnimSequence* Sequence = Cast<UAnimSequence>(Player.GetAnimationAsset());
	if (!Sequence || !Sequence->GetSkeleton())
	{
		return Clip;
	}
	const double Length = Sequence->GetPlayLength();
	const double Time = FMath::Clamp(static_cast<double>(Player.GetCurrentAssetTime()), 0.0, Length);
	const double Advance = Player.GetPlayRate() * DeltaTime;
	// A posição é interpolada em linha reta entre as chaves: num quadro mais curto que elas, a velocidade da raiz anda em degraus, e a
	// cápsula frearia um quadro sim, outro não. A janela de uma chave em torno do quadro a devolve contínua.
	const double Window = FMath::Max<double>(Advance, Sequence->GetSamplingFrameRate().AsInterval());
	const double Start = Time + 0.5 * (Advance - Window);
	const double From = FMath::Max(Start, 0.0);
	const double To = FMath::Clamp(Start + Window, From, Length);
	// Antes do começo não há animação, e a janela encolhe; depois do fim ela está parada, e isso conta.
	const double Covered = Start + Window - From;
	const FVector Scale = Mesh->GetComponentScale();
	const FVector Remaining = Sequence->ExtractRootMotionFromRange(Time, Length, FAnimExtractContext()).GetTranslation() * Scale;
	const FVector Step = Sequence->ExtractRootMotionFromRange(From, To, FAnimExtractContext()).GetTranslation() * Scale * (Covered > 0.0 ? Advance / Covered : 0.0);
	if (!Remaining.ContainsNaN() && !Step.ContainsNaN())
	{
		Clip.Animation = Sequence;
		Clip.Remaining = static_cast<float>(Remaining.Size2D());
		Clip.Step = static_cast<float>(Step.Size2D());
	}
	return Clip;
}

void UHMLocomotionComponent::UpdateStop(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	const float Speed = State.CurrentSpeed;
	StrideTraveled = Speed < RestSpeed ? 0.0f : StrideTraveled + Speed * LastDeltaTime;
	if (State.bHasInput || !State.bGrounded)
	{
		Stop = FStopTracker();
	}
	else if (!Stop.bActive)
	{
		if (Speed > MinStopSpeed)
		{
			// Clock ainda não avançou: é o instante em que esta posição e esta velocidade foram produzidas.
			Stop.bActive = true;
			Stop.StartTime = Clock;
			Stop.Commitment = HumanMotion::Locomotion::GetStrideCommitment(StrideTraveled);
		}
	}
	else if (Speed < RestSpeed)
	{
		State.LastStopDistance = Stop.Traveled + Speed * LastDeltaTime;
		State.LastStopTime = static_cast<float>(Clock - Stop.StartTime);
		Stop = FStopTracker();
	}
	else
	{
		// Pela velocidade, que é relativa à base: medido no mundo, o deslocamento de uma plataforma contaria como frenagem.
		Stop.Traveled += Speed * LastDeltaTime;
	}

	// Agachado, a frenagem é a do dono: casar com a animação só diria ao HUD o que não aconteceu.
	if (Stop.bActive && IsActiveProfile() && IsFeatureEnabled(EHMLocomotionFeature::Braking) && !Movement->IsCrouching() && !MoveOrder.bActive)
	{
		if (Stop.BaseDeceleration <= 0.0f)
		{
			Stop.BaseDeceleration = HumanMotion::Locomotion::GetBrakingDeceleration(*Profile, Speed);
			Stop.Deceleration = Stop.BaseDeceleration;
		}
		if (Profile->Braking.bMatchStopAnimation)
		{
			FHMBrakingSettings Braking = Profile->Braking;
			Braking.MinMatchScale = FMath::Lerp(1.0f, FMath::Min(Braking.MinMatchScale, 1.0f), Stop.Commitment);
			// O tempo da animação, a posição e a velocidade são todos do fim do quadro anterior.
			const FStopClip Clip = ReadStopClip(DeltaTime);
			const bool bNewClip = Clip.Animation && Clip.Animation != Stop.MatchedAnimation.Get();
			const bool bRestarted = bNewClip || (Clip.Animation && Stop.bFollowing && !Stop.Follower.IsContinuous(Clip.Remaining));
			if (bRestarted)
			{
				Stop.bFollowing = Stop.Commitment >= 1.0f && Stop.Follower.Begin(Speed, Clip.Remaining, Clip.Step, Stop.BaseDeceleration, Braking, DeltaTime);
				Stop.FollowStart = Stop.Traveled;
				Stop.MatchedAnimation = Clip.Animation;
				Stop.bMatched = true;
			}
			else if (!Clip.Animation)
			{
				Stop.bFollowing = false;
			}
			if (Stop.bFollowing)
			{
				const float Traveled = Stop.Traveled - Stop.FollowStart;
				Stop.FollowSpeed = Stop.Follower.Update(Speed, Clip.Remaining, Clip.Step, Traveled, DeltaTime);
				// A previsão de trajetória supõe desaceleração constante: recebe a que para no mesmo lugar.
				Stop.Deceleration = HumanMotion::Locomotion::MatchBraking(Speed, Stop.Follower.GetDistanceLeft(Traveled), Stop.BaseDeceleration, Braking);
			}
			else if (bRestarted)
			{
				// A animação está em outra velocidade, ou longe demais do perfil: casa só a distância. O CharacterMovement freia antes de
				// mover e, com passo dt, percorre v²/2a - v·dt/2: somar esse meio passo faz a parada cair no mesmo lugar em qualquer taxa
				// de quadros.
				Stop.Deceleration = HumanMotion::Locomotion::MatchBraking(Speed, Clip.Remaining + 0.5f * Speed * DeltaTime, Stop.BaseDeceleration, Braking);
			}
		}
	}
	else
	{
		Stop.BaseDeceleration = 0.0f;
		Stop.Deceleration = 0.0f;
		Stop.bMatched = false;
		Stop.bFollowing = false;
		Stop.MatchedAnimation.Reset();
	}
	Stop.bWaiting = !MoveOrder.bActive && WaitForStep();
	State.bBraking = Stop.bActive;
	State.bStopMatched = Stop.bMatched;
}

void UHMLocomotionComponent::RestoreMovement()
{
	if (UCharacterMovementComponent* MovementComponent = Movement.Get())
	{
		Owned.MaxWalkSpeed.Release(MovementComponent->MaxWalkSpeed);
		Owned.MinAnalogWalkSpeed.Release(MovementComponent->MinAnalogWalkSpeed);
		Owned.MaxAcceleration.Release(MovementComponent->MaxAcceleration);
		Owned.BrakingDeceleration.Release(MovementComponent->BrakingDecelerationWalking);
		Owned.BrakingFrictionFactor.Release(MovementComponent->BrakingFrictionFactor);
		Owned.GroundFriction.Release(MovementComponent->GroundFriction);
	}
	EHMGait Stored = OwnerGait;
	if (bGaitWritten && ReadGait(Stored) && Stored == WrittenGait)
	{
		WriteGait(OwnerGait);
	}
	bGaitWritten = false;
}

void UHMLocomotionComponent::UpdateMovement(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;
	namespace Locomotion = HumanMotion::Locomotion;

	UCharacterMovementComponent& Moving = *Movement;
	const float Speed = State.CurrentSpeed;
	if (MoveOrder.bActive)
	{
		Pivot.bActive = false;
		Owned.MaxWalkSpeed.Override(Moving.MaxWalkSpeed, MoveOrder.MaxSpeed);
		Owned.MinAnalogWalkSpeed.Override(Moving.MinAnalogWalkSpeed, 0.0f);
		Owned.MaxAcceleration.Override(Moving.MaxAcceleration, MoveOrder.Acceleration);
		Owned.BrakingDeceleration.Override(Moving.BrakingDecelerationWalking, MoveOrder.Braking);
		Owned.BrakingFrictionFactor.Override(Moving.BrakingFrictionFactor, 0.0f);
		Owned.GroundFriction.Release(Moving.GroundFriction);
		State.DesiredSpeed = State.bHasInput ? MoveOrder.MaxSpeed * MovementInputScale : 0.0f;
		State.BrakingDeceleration = Moving.BrakingDecelerationWalking;
		State.PredictedStopDistance = Locomotion::GetStopDistance(Speed, MoveOrder.Braking);
		return;
	}
	const float OwnerMaxSpeed = Owned.MaxWalkSpeed.Read(Moving.MaxWalkSpeed);
	const float OwnerBraking = Owned.BrakingDeceleration.Read(Moving.BrakingDecelerationWalking);
	if (!State.bHasInput && State.bGrounded)
	{
		OwnerReleaseDeceleration = OwnerBraking;
	}

	// Agachado, tudo é do dono. No ar, só o limite de velocidade é nosso: com o original, o personagem aceleraria no pulo.
	const bool bControlled = IsActiveProfile() && !Moving.IsCrouching();
	const bool bInertia = bControlled && IsFeatureEnabled(EHMLocomotionFeature::Inertia);
	const bool bBraking = bControlled && State.bGrounded && IsFeatureEnabled(EHMLocomotionFeature::Braking);
	const bool bCurves = bControlled && State.bGrounded && IsFeatureEnabled(EHMLocomotionFeature::CurveCorrections);

	// Um personagem que repassa a deflexão no vetor de entrada teria velocidade e aceleração reduzidas duas vezes: aqui e no
	// CharacterMovement.
	const bool bUndoInputScale = bInertia && Profile->Analog.bEnabled && MovementInputScale < 1.0f;
	const float InputGain = bUndoInputScale ? 1.0f / FMath::Max(MovementInputScale, MinInputScale) : 1.0f;

	float DesiredSpeed = (Moving.IsCrouching() ? Moving.GetMaxSpeed() : OwnerMaxSpeed) * MovementInputScale;
	if (bInertia)
	{
		const FHMGaitSettings& Gait = Profile->GetGait(State.Gait);
		// Sem entrada a velocidade máxima não age, mas a previsão e o Animation Blueprint a leem: mantém a da marcha.
		const float Response = State.bHasInput ? InputResponse : 1.0f;
		const float GaitSpeed = Locomotion::GetGaitSpeed(Gait, State.Gait, Response, Profile->Analog, OwnerGait == EHMGait::Walk);
		const float Reference = GetReferenceSpeed(OwnerGait);
		// O dono já reduziu a própria velocidade de lado e de costas: aplicar uma razão conserva essa proporção.
		float DirectionalSpeed = Reference > 0.0f ? OwnerMaxSpeed * GaitSpeed / Reference : GaitSpeed;
		if (Gait.LateralSpeedScale > 0.0f && Gait.BackwardSpeedScale > 0.0f)
		{
			const double BodyAngle = State.bHasInput && !Moving.bOrientRotationToMovement ? GetSignedAngle(Character->GetActorForwardVector(), RequestedDirection) : 0.0;
			DirectionalSpeed = GaitSpeed * Locomotion::GetDirectionalScale(Gait, static_cast<float>(BodyAngle));
		}

		const float Climb = FMath::Clamp(State.PathSlope / FullClimbSlope, -1.0f, 1.0f);
		const float StairSpeed = Climb >= 0.0f ? Profile->Stairs.UpSpeedScale : Profile->Stairs.DownSpeedScale;
		const float MaxSpeed = DirectionalSpeed * FMath::Lerp(1.0f, StairSpeed, State.StairAlpha * FMath::Abs(Climb));

		DesiredSpeed = bUndoInputScale ? MaxSpeed : MaxSpeed * MovementInputScale;
		Owned.MaxWalkSpeed.Override(Moving.MaxWalkSpeed, MaxSpeed * InputGain);
		// O piso do CharacterMovement ignoraria qualquer velocidade desejada menor que ele.
		Owned.MinAnalogWalkSpeed.Override(Moving.MinAnalogWalkSpeed, 0.0f);
	}
	else
	{
		Owned.MaxWalkSpeed.Release(Moving.MaxWalkSpeed);
		Owned.MinAnalogWalkSpeed.Release(Moving.MinAnalogWalkSpeed);
	}
	State.DesiredSpeed = State.bHasInput ? DesiredSpeed : 0.0f;

	if (bInertia && State.bGrounded)
	{
		Owned.MaxAcceleration.Override(Moving.MaxAcceleration, Locomotion::GetAcceleration(Profile->GetGait(State.Gait), Speed) * InputGain);
	}
	else
	{
		Owned.MaxAcceleration.Release(Moving.MaxAcceleration);
	}

	float ReleaseDeceleration = OwnerReleaseDeceleration > 0.0f ? OwnerReleaseDeceleration : OwnerBraking;
	if (bBraking)
	{
		ReleaseDeceleration = Stop.Deceleration > 0.0f ? Stop.Deceleration : Locomotion::GetBrakingDeceleration(*Profile, Speed);
		// Esperando o pé, o corpo segue na velocidade da passada: já freando, a busca escolheria uma parada mais curta que o passo.
		const float Deceleration = State.bHasInput ? Profile->GetGait(State.Gait).SlowdownDeceleration : Stop.bWaiting ? 0.0f : ReleaseDeceleration;
		Owned.BrakingDeceleration.Override(Moving.BrakingDecelerationWalking, Deceleration);
		// Com atrito na frenagem a desaceleração dependeria da velocidade, e a distância calculada não seria a percorrida.
		Owned.BrakingFrictionFactor.Override(Moving.BrakingFrictionFactor, 0.0f);
		if (Stop.bFollowing && Speed > UE_KINDA_SMALL_NUMBER && !Character->IsPlayingRootMotion())
		{
			// O CharacterMovement ainda vai descontar a frenagem deste quadro: a velocidade entregue a ele já a inclui.
			const double Kept = (Stop.FollowSpeed + ReleaseDeceleration * DeltaTime) / Speed;
			Moving.Velocity.X *= Kept;
			Moving.Velocity.Y *= Kept;
		}
	}
	else
	{
		Owned.BrakingDeceleration.Release(Moving.BrakingDecelerationWalking);
		Owned.BrakingFrictionFactor.Release(Moving.BrakingFrictionFactor);
	}
	State.BrakingDeceleration = Moving.BrakingDecelerationWalking;
	State.PredictedStopDistance = State.bGrounded ? Locomotion::GetStopDistance(Speed, ReleaseDeceleration) : 0.0f;

	if (!bCurves)
	{
		Pivot.bActive = false;
		Owned.GroundFriction.Release(Moving.GroundFriction);
		return;
	}
	const FHMGaitSettings& Gait = Profile->GetGait(State.Gait);
	const float Friction = Locomotion::GetTurnFriction(Gait, Speed, State.TurnAngle);
	Owned.GroundFriction.Override(Moving.GroundFriction, Friction);

	const FVector2D Velocity(Moving.Velocity);
	const FVector2D Direction(RequestedDirection);
	const bool bWasPivoting = Pivot.bActive;
	if (!State.bHasInput || Gait.PivotDeceleration <= 0.0f || Character->IsPlayingRootMotion())
	{
		Pivot.bActive = false;
	}
	else if (!Pivot.bActive)
	{
		Pivot.bActive = Speed >= MinPivotSpeed && FMath::Abs(State.TurnAngle) >= Profile->Turning.SharpAngleStart;
	}
	else
	{
		// Perto do ponto mais lento não há direção para comparar.
		Pivot.bActive = Speed < MinPivotSpeed || (Velocity | Direction) < FMath::Cos(FMath::DegreesToRadians(PivotEndAngle)) * Speed;
	}
	if (!Pivot.bActive)
	{
		if (State.bHasInput && Speed > DesiredSpeed * 1.01f && !Direction.IsNearlyZero() && !Character->IsPlayingRootMotion())
		{
			const float TurnFriction = Locomotion::GetTurnFriction(Profile->GetGait(Locomotion::FindGaitOfSpeed(*Profile, Speed)), Speed, State.TurnAngle);
			const FVector2D Turned = Locomotion::StepTurn(Velocity, Direction, TurnFriction, DeltaTime);
			Moving.Velocity.X = Turned.X;
			Moving.Velocity.Y = Turned.Y;
		}
		return;
	}

	// O CharacterMovement ainda vai somar a aceleração deste quadro: a velocidade entregue a ele já a desconta. O atrito e a frenagem
	// ficam fora só durante o movimento; a previsão de trajetória os lê depois dele.
	const FVector2D Target = Direction * DesiredSpeed;
	if (!bWasPivoting)
	{
		Pivot.Deceleration = Locomotion::GetPivotDeceleration(*Profile, State.Gait, Speed);
	}
	const float Deceleration = FMath::Max(Pivot.Deceleration, Gait.PivotDeceleration);
	if (Gait.PivotDepth <= 0.0f)
	{
		Pivot.SlowingTime = 0.0f;
	}
	else if (!bWasPivoting || (Target | Pivot.Target) < FMath::Cos(FMath::DegreesToRadians(PivotReplanAngle)) * Target.Size() * Pivot.Target.Size())
	{
		// Um pedido em outro rumo no meio da virada é uma virada nova, a partir da velocidade de agora.
		Pivot.Target = Target;
		Pivot.TurnPoint = Locomotion::GetPivotTurnPoint(Velocity, Target, Gait.PivotDepth);
		Pivot.SlowingTime = static_cast<float>(FVector2D::Distance(Velocity, Pivot.TurnPoint)) / Deceleration;
	}
	const FVector2D Next = Locomotion::StepPivotThrough(Velocity, Pivot.TurnPoint, Target, Deceleration, Gait.PivotAcceleration, DeltaTime, Pivot.SlowingTime);
	const FVector2D Given = Next - Direction * (Moving.MaxAcceleration * FMath::Min(MovementInputScale, 1.0f) * DeltaTime);
	Moving.Velocity.X = Given.X;
	Moving.Velocity.Y = Given.Y;
	Pivot.Remaining = Locomotion::GetPivotTime(Pivot.SlowingTime > 0.0f ? Pivot.TurnPoint : Next, Target, Deceleration, Gait.PivotAcceleration)
		+ Pivot.SlowingTime;
	Pivot.PredictedFriction = Friction;
	Pivot.PredictedBraking = Moving.BrakingDecelerationWalking;
	Owned.GroundFriction.Override(Moving.GroundFriction, 0.0f);
	if (bBraking)
	{
		Owned.BrakingDeceleration.Override(Moving.BrakingDecelerationWalking, 0.0f);
	}
}

// --- Esforço e repouso ---

void UHMLocomotionComponent::UpdateEffort(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	// O cansaço pertence ao estilo: o personagem original não tem um, e só descansa do que trouxe de outro perfil.
	const UHMCharacterLocomotionProfile& Style = Profile ? *Profile : *GetDefault<UHMCharacterLocomotionProfile>();
	const float Goal = IsActiveProfile() ? HumanMotion::Locomotion::GetEffortTarget(Style, State.CurrentSpeed) : 0.0f;
	const float SettleTime = Goal > State.Effort ? Style.Breathing.BuildUpTime : Style.Breathing.RecoveryTime;
	State.Effort = static_cast<float>(HumanMotion::Locomotion::Smooth(State.Effort, Goal, SettleTime / TimeConstantsToSettle, DeltaTime));

	// A fase acumula: mudar o período só muda a rapidez, nunca a posição no ciclo.
	State.BreathPeriod = FMath::Max(FMath::Lerp(Style.Breathing.RestPeriod, Style.Breathing.EffortPeriod, State.Effort), 0.1f);
	BreathPhase = FMath::Frac(BreathPhase + static_cast<double>(DeltaTime) / State.BreathPeriod);
	State.Breath = HumanMotion::Locomotion::GetBreathVolume(static_cast<float>(BreathPhase), State.Effort);
}

void UHMLocomotionComponent::StopIdleBreak(float BlendTime)
{
	UAnimInstance* Instance = ConfiguredInstance.Get();
	const UAnimMontage* Montage = Cast<UAnimMontage>(ActiveIdleBreak.Get());
	// Por montagem, não por slot: outro sistema pode estar usando o mesmo slot.
	if (Instance && Montage && Instance->Montage_IsActive(Montage))
	{
		Instance->Montage_Stop(BlendTime, Montage);
	}
	ActiveIdleBreak.Reset();
	NextIdleBreak = -1.0;
}

void UHMLocomotionComponent::UpdateIdle(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	const bool bStill = State.bGrounded && !State.bHasInput && State.CurrentSpeed < RestSpeed;
	State.IdleTime = bStill ? State.IdleTime + DeltaTime : 0.0f;

	UAnimInstance* Instance = ConfiguredInstance.Get();
	const bool bAllowed = bStill && !bIdleBreaksHeld && Instance && IsActiveProfile() && IsFeatureEnabled(EHMLocomotionFeature::IdleVariations)
		&& !Movement->IsCrouching() && !Profile->Idle.Breaks.IsEmpty() && !Profile->Idle.BreakSlot.IsNone();
	if (!bAllowed)
	{
		StopIdleBreak(IdleBreakInterruptTime);
		return;
	}

	const FHMIdleSettings& Idle = Profile->Idle;
	if (const UAnimMontage* Montage = Cast<UAnimMontage>(ActiveIdleBreak.Get()))
	{
		if (Instance->Montage_IsActive(Montage))
		{
			return;
		}
	}
	ActiveIdleBreak.Reset();
	const auto DrawNext = [this, &Idle]()
	{
		NextIdleBreak = State.IdleTime + Random.FRandRange(Idle.BreakMinDelay, FMath::Max(Idle.BreakMinDelay, Idle.BreakMaxDelay));
	};
	if (NextIdleBreak < 0.0)
	{
		DrawNext();
	}
	if (State.IdleTime < NextIdleBreak)
	{
		return;
	}
	// Se outra montagem estiver tocando, esta vez é perdida: começar assim que ela acabasse pareceria parte dela.
	DrawNext();
	if (Instance->IsAnyMontagePlaying())
	{
		return;
	}

	// Sorteia entre as que não são a última, sem repetir o sorteio até acertar.
	const int32 NumBreaks = Idle.Breaks.Num();
	const bool bSkipLast = NumBreaks > 1 && Idle.Breaks.IsValidIndex(LastIdleBreak);
	int32 Choice = Random.RandRange(0, NumBreaks - (bSkipLast ? 2 : 1));
	Choice += bSkipLast && Choice >= LastIdleBreak ? 1 : 0;
	LastIdleBreak = Choice;

	UAnimMontage* Played = Idle.Breaks[Choice] ? Instance->PlaySlotAnimationAsDynamicMontage(Idle.Breaks[Choice], Idle.BreakSlot, Idle.BreakBlendTime, Idle.BreakBlendTime) : nullptr;
	if (!Played)
	{
		if (!bWarnedIdleBreak)
		{
			bWarnedIdleBreak = true;
			UE_LOG(LogHumanMotion, Warning, TEXT("Variação de repouso %d do perfil %s não pôde tocar em %s."), Choice, *Profile->ProfileName.ToString(), *Instance->GetClass()->GetName());
		}
		return;
	}
	if (FAnimMontageInstance* Playing = Instance->GetActiveInstanceForMontage(Played))
	{
		// A raiz de uma variação não pode mover a cápsula, nem travar a aceleração de quem sai andando no meio dela.
		Playing->PushDisableRootMotion();
	}
	ActiveIdleBreak = Played;
	IdleBreakInterruptTime = Idle.BreakInterruptTime;
	// A próxima conta a partir do fim desta.
	NextIdleBreak = -1.0;
}

// --- Retrato para o nó de pose ---

void UHMLocomotionComponent::BuildBodyInput(float DeltaTime)
{
	using namespace HumanMotion::LocomotionComponentPrivate;

	for (int32 Index = 0; Index < static_cast<int32>(EHMLocomotionFeature::Count); ++Index)
	{
		const float Goal = IsFeatureEnabled(static_cast<EHMLocomotionFeature>(Index)) ? 1.0f : 0.0f;
		// Um braço estendido está longe da animação: ele sai em rampa, suavizada ao usar o peso. A exponencial arrancaria com a mão num quadro.
		FeatureWeights[Index] = Index == static_cast<int32>(EHMLocomotionFeature::BodyControl) ? FMath::FInterpConstantTo(FeatureWeights[Index], Goal, DeltaTime, 1.0f / ControlFadeTime)
			: ApproachWeight(FeatureWeights[Index], Goal, WeightTimeConstant, DeltaTime);
	}
	const auto GetWeight = [this](EHMLocomotionFeature Feature) { return FeatureWeights[static_cast<int32>(Feature)]; };

	// Numa montagem com movimento de raiz (transposição, por exemplo) a pose é autorada para aquele lugar.
	const bool bScripted = Character->IsPlayingRootMotion();
	const bool bStill = State.IdleTime > 0.0f;
	// Agachado, o tronco dobrado é intencional.
	const bool bUpright = !bScripted && !Movement->IsCrouching() && (State.bGrounded || Movement->IsFalling());
	ProfileWeight = ApproachWeight(ProfileWeight, IsActiveProfile() ? 1.0f : 0.0f, WeightTimeConstant, DeltaTime);
	GroundWeight = ApproachWeight(GroundWeight, State.bGrounded && !bScripted ? 1.0f : 0.0f, GroundWeightTimeConstant, DeltaTime);
	UprightWeight = ApproachWeight(UprightWeight, bUpright ? 1.0f : 0.0f, WeightTimeConstant, DeltaTime);
	StillWeight = ApproachWeight(StillWeight, bStill ? 1.0f : 0.0f, bStill ? StillEnterTimeConstant : StillExitTimeConstant, DeltaTime);
	StillClock = StillWeight > 0.0f ? StillClock + DeltaTime : 0.0f;

	BodyInput.Frame = GFrameCounter;
	BodyInput.Weight = ProfileWeight;
	BodyInput.bGrounded = State.bGrounded;
	BodyInput.bTeleported = bTeleported;

	const FVector Right = FVector::UpVector ^ BodyForward;
	BodyInput.LocalVelocity = FVector(LastVelocity | BodyForward, LastVelocity | Right, LastVelocity.Z);
	BodyInput.LocalAcceleration = State.LocalAcceleration;
	BodyInput.Speed = State.CurrentSpeed;
	BodyInput.TurnRate = State.TurnRate;
	// Orientado pela câmera, o corpo não vai virar para onde a entrada aponta: não há o que antecipar.
	BodyInput.DesiredFacingDelta = State.bHasInput && Movement->bOrientRotationToMovement ? static_cast<float>(GetSignedAngle(BodyForward, RequestedDirection)) : 0.0f;

	BodyInput.LeanWeight = GetWeight(EHMLocomotionFeature::ProceduralLean) * GroundWeight;
	BodyInput.PostureWeight = GetWeight(EHMLocomotionFeature::ProceduralLean) * UprightWeight;
	BodyInput.SecondaryWeight = GetWeight(EHMLocomotionFeature::SecondaryMotion);
	BodyInput.BreathingWeight = GetWeight(EHMLocomotionFeature::Breathing);
	BodyInput.IdleWeight = GetWeight(EHMLocomotionFeature::IdleVariations) * StillWeight;
	BodyInput.FootWeight = GetWeight(EHMLocomotionFeature::FootStabilization) * GroundWeight;
	BodyInput.PelvisWeight = GetWeight(EHMLocomotionFeature::PelvisAdjustment) * GroundWeight;

	BodyInput.Breath = State.Breath;
	BodyInput.Effort = State.Effort;
	BodyInput.IdleTime = StillClock;

	UpdateComponentSpaceInput();
}

void UHMLocomotionComponent::UpdateComponentSpaceInput()
{
	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	const FVector Forward = MeshComponent->GetComponentQuat().UnrotateVector(BodyForward).GetSafeNormal2D();
	BodyInput.Forward = Forward.IsZero() ? BodyInput.Forward : Forward;

	BodyInput.Controls.Reset();
	const float ControlWeight = FMath::SmoothStep(0.0f, 1.0f, FeatureWeights[static_cast<int32>(EHMLocomotionFeature::BodyControl)]);
	const UHMBodyControlComponent* Control = BodyControl.Get();
	if (Control && ControlWeight > 0.0f)
	{
		Control->BuildSnapshot(*MeshComponent, BodyInput.Controls, BodyForward);
		for (FHMResolvedBodyControl& Resolved : BodyInput.Controls)
		{
			Resolved.Weight *= ControlWeight;
		}
	}
}

void UHMLocomotionComponent::HandleMovementUpdated(float /*DeltaSeconds*/, FVector /*OldLocation*/, FVector /*OldVelocity*/)
{
	if (Pivot.bActive && Movement.IsValid() && Owned.GroundFriction.IsOverridden())
	{
		Owned.GroundFriction.Override(Movement->GroundFriction, Pivot.PredictedFriction);
		if (Owned.BrakingDeceleration.IsOverridden())
		{
			Owned.BrakingDeceleration.Override(Movement->BrakingDecelerationWalking, Pivot.PredictedBraking);
		}
	}
	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	// Antes do primeiro tick não há retrato para corrigir.
	if (!MeshComponent || BodyInput.Frame == 0)
	{
		return;
	}
	UpdateComponentSpaceInput();
	// No quadro do pulo, os pés já não podem ficar presos ao chão.
	BodyInput.bGrounded = Movement.IsValid() && Movement->IsMovingOnGround();

	// Ao subir um degrau a cápsula salta a altura dele neste quadro, e as alturas foram medidas a partir da posição anterior.
	const double Height = MeshComponent->GetComponentLocation().Z;
	const double HeightScale = MeshComponent->GetComponentScale().Z;
	const float Shift = FMath::IsNearlyZero(HeightScale) ? 0.0f : static_cast<float>((Height - FootReferenceHeight) / HeightScale);
	FootReferenceHeight = Height;
	for (FHMFootGround* Ground : { &BodyInput.LeftFoot, &BodyInput.RightFoot })
	{
		if (Ground->bValid)
		{
			Ground->HeelHeight -= Shift;
			Ground->BallHeight -= Shift;
			Ground->ToeHeight -= Shift;
			Ground->AheadHeight -= Shift;
		}
	}
}
