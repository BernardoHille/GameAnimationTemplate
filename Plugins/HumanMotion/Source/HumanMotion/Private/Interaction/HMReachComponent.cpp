// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMReachComponent.h"

#include "Animation/HMBodyMechanicsSolver.h"
#include "AnimationRuntime.h"
#include "BodyControl/HMBodyControlComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "HAL/PlatformTime.h"
#include "HumanMotionLog.h"
#include "Interaction/HMSpatialQueries.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMReachComponent)

namespace HumanMotion::ReachComponentPrivate
{
	/** Tempo parado antes de a pose valer como "corpo em pé". s. */
	constexpr float StillTime = 0.15f;
	/** Em quanto tempo a mão que desistiu do alvo perde a velocidade com que o seguia. s. */
	constexpr double StopTime = 0.06;
	/** Parte da folga do perfil exigida ao conferir de novo um alcance em andamento. */
	constexpr float RecheckClearance = 0.8f;
	/** Tornozelo mais lento que isto está parado. O balanço do repouso fica bem abaixo. cm/s. */
	constexpr double FootStillSpeed = 8.0;
	/** Entrada do braço na disputa. A mão mal começou a sair do lugar, então o tempo não aparece. */
	constexpr float ControlBlend = 0.10f;
	/** Tronco, pelve, ombro e cotovelo acompanhando uma solução que muda. rad/s. */
	constexpr double SolutionFrequency = 14.0;
	/** Um toque ao lado do corpo não precisa de preparação: a antecipação encolhe até esta fração. */
	constexpr double MinLeadScale = 0.45;
	/** Fase de contato, em que a mão se acomoda. O tempo de permanência já conta. s. */
	constexpr double SettleTime = 0.10;
	constexpr double ArrivedProgress = 0.995;
	/** Entre dois pedidos da cabeça, se outro sistema a tem. s. */
	constexpr double GazeRetryTime = 0.25;
	/** Parte do caminho em que a mão deixa de ir com o tronco e passa a seguir o que foi conferido. */
	constexpr double CarryEnd = 0.25;
	/** Na volta a mão de verdade passa até uns 3 cm abaixo da prevista: o tronco se ergue depois dela. Um caminho rente é conferido assim. cm. */
	constexpr double ReturnSag = 4.0;
	/** Além do limite do pescoço, o olhar ainda anda isto: sobra para o tórax virar sem que ele troque de lado. graus. */
	constexpr double GazeSlack = 30.0;
	/** Um alvo a menos que isto das costas continua do lado em que já se olhava. graus. */
	constexpr double GazeBehind = 40.0;
	/** Alvo e ombro que se mexeram menos que isto não mudam a solução de forma visível. O braço chega ao ponto exato de qualquer modo. cm e cosseno. */
	constexpr double ResolveDistance = 0.25;
	constexpr double ResolveCosine = 0.9998;
	/** Velocidade média da mão numa volta urgente: com só o tempo do perfil, um braço estendido voltaria a mais de 10 m/s. cm/s. */
	constexpr double UrgentHandSpeed = 260.0;
	/** Da base ao centro do crânio. cm. */
	constexpr double SkullHeight = 8.0;
	/** Menor recolhimento, para uma mão que mal saiu. s. */
	constexpr double MinRetractTime = 0.15;
	constexpr int32 MaxTrace = 256;
	/** Com o personagem mais rápido que isto, os pés são do passo. cm/s. */
	constexpr float PlantSpeed = 10.0f;
	/** Limite de um tronco que não é nosso. Zero dividiria o esforço por zero. graus e cm. */
	constexpr float NoMotion = 0.1f;
	/** Largura da sola de um adulto. O esqueleto não a diz: não há osso na borda do pé. cm. */
	constexpr float FootWidth = 9.0f;

	EHMBodyRegion GetArmRegion(EHMHand Hand)
	{
		return Hand == EHMHand::Left ? EHMBodyRegion::LeftArm : EHMBodyRegion::RightArm;
	}
}

// --- Molas ---

void UHMReachComponent::FSpringVector::Reset(const FVector& Value)
{
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Axes[Axis].Reset(Value[Axis]);
	}
}

void UHMReachComponent::FSpringVector::Update(const FVector& Target, double Frequency, double DeltaTime)
{
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Axes[Axis].Update(Target[Axis], Frequency, DeltaTime);
	}
}

// --- Ciclo de vida ---

UHMReachComponent::UHMReachComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	LeftHand.HandBone = TEXT("hand_l");
	LeftHand.MiddleFingerBone = TEXT("middle_01_l");
	LeftHand.IndexFingerBone = TEXT("index_01_l");
	LeftHand.LittleFingerBone = TEXT("pinky_01_l");
	RightHand.HandBone = TEXT("hand_r");
	RightHand.MiddleFingerBone = TEXT("middle_01_r");
	RightHand.IndexFingerBone = TEXT("index_01_r");
	RightHand.LittleFingerBone = TEXT("pinky_01_r");
}

void UHMReachComponent::BeginPlay()
{
	Super::BeginPlay();

	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	Mesh = Character ? Character->GetMesh() : nullptr;
	Locomotion = GetOwner()->FindComponentByClass<UHMLocomotionComponent>();
	BodyControl = GetOwner()->FindComponentByClass<UHMBodyControlComponent>();
	if (!Mesh.IsValid() || !Locomotion.IsValid() || !BodyControl.IsValid())
	{
		UE_LOG(LogHumanMotion, Warning, TEXT("%s: o alcance precisa de um Character com HM Locomotion e HM Body Control. Desligado."), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}
	// O pedido deste quadro entra na pose deste quadro.
	BodyControl->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	Locomotion->SetPoseSampling(true);
	PoseHandle = Mesh->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &UHMReachComponent::HandlePoseFinalized));
}

void UHMReachComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Abort();
	if (Mesh.IsValid() && PoseHandle.IsValid())
	{
		Mesh->UnregisterOnBoneTransformsFinalizedDelegate(PoseHandle);
		PoseHandle.Reset();
	}
	if (Locomotion.IsValid())
	{
		Locomotion->SetPoseSampling(false);
	}
	if (BodyControl.IsValid())
	{
		BodyControl->PrimaryComponentTick.RemovePrerequisite(this, PrimaryComponentTick);
	}
	Super::EndPlay(EndPlayReason);
}

void UHMReachComponent::SetProfile(UHMReachProfile* NewProfile)
{
	Profile = NewProfile;
}

bool UHMReachComponent::SetProfileByName(FName Name)
{
	const TObjectPtr<UHMReachProfile>* Found = Profiles.FindByPredicate([Name](const TObjectPtr<UHMReachProfile>& Candidate) { return Candidate && Candidate->ProfileName == Name; });
	if (Found)
	{
		SetProfile(*Found);
	}
	return Found != nullptr;
}

void UHMReachComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::Reach);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Mesh.IsValid() || !Locomotion.IsValid() || !BodyControl.IsValid() || DeltaTime <= 0.0f)
	{
		return;
	}
	MeasureHands();
	UpdateFeet(DeltaTime);
	UpdateBody();
	UpdateGaze(DeltaTime);
	if (IsActive())
	{
		AdvanceReach(DeltaTime);
	}
	LastTickCostMs = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles));
}

// --- Corpo ---

void UHMReachComponent::MeasureHands()
{
	const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
	if (Asset == MeasuredMesh.Get())
	{
		return;
	}
	MeasuredMesh = Asset;
	StandingBody = FHMBodyGeometry();
	for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
	{
		FHandFrame& Frame = Hands[Hand == EHMHand::Left ? 0 : 1];
		Frame = FHandFrame();
		if (!Asset)
		{
			continue;
		}
		const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
		const FHMHandContactSetup& Setup = GetSetup(Hand);
		const auto GetReference = [&Skeleton](FName Bone, FTransform& Out)
		{
			const int32 Index = Skeleton.FindBoneIndex(Bone);
			if (Index != INDEX_NONE)
			{
				Out = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Index);
			}
			return Index;
		};
		FTransform HandBone;
		FTransform Middle;
		FTransform Index;
		FTransform Little;
		const int32 BoneIndex = GetReference(Setup.HandBone, HandBone);
		if (BoneIndex == INDEX_NONE || GetReference(Setup.MiddleFingerBone, Middle) == INDEX_NONE || GetReference(Setup.IndexFingerBone, Index) == INDEX_NONE
			|| GetReference(Setup.LittleFingerBone, Little) == INDEX_NONE)
		{
			UE_LOG(LogHumanMotion, Warning, TEXT("%s: %s não tem os ossos da mão configurados (%s). Ela não será usada."), *GetNameSafe(GetOwner()), *GetNameSafe(Asset),
				*Setup.HandBone.ToString());
			continue;
		}
		const FVector Fingers = (Middle.GetLocation() - HandBone.GetLocation()).GetSafeNormal();
		const FVector Across = Little.GetLocation() - Index.GetLocation();
		// Mãos espelhadas: do indicador ao mínimo, com os dedos para a frente e a palma para baixo, é a direita de uma e a esquerda da outra.
		const FVector PalmOut = (Hand == EHMHand::Right ? Across ^ Fingers : Fingers ^ Across).GetSafeNormal();
		Frame.BoneIndex = BoneIndex;
		Frame.ContactInBone = HandBone.GetRotation().Inverse() * FRotationMatrix::MakeFromXZ(Fingers, PalmOut).ToQuat();
	}
}

FTransform UHMReachComponent::GetBodyToWorld() const
{
	return FTransform(FRotationMatrix::MakeFromXZ(Locomotion->GetBodyForward(), FVector::UpVector).ToQuat(), Mesh->GetComponentLocation());
}

void UHMReachComponent::UpdateFeet(float DeltaTime)
{
	const FHMBodyPoseSample& Pose = Locomotion->GetBodyPose();
	const double Scale = Mesh->GetComponentScale().Z;
	bool bMoving = !Pose.bValid;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		// Visto do corpo, que viaja com o piso: numa plataforma em movimento os pés parados continuam parados. A cápsula que anda ou gira é
		// conferida à parte por quem espera o corpo assentar.
		const FVector Ankle = Pose.Legs[Side].Ankle * Scale;
		bMoving |= FVector::Dist(Ankle, LastAnkles[Side]) > HumanMotion::ReachComponentPrivate::FootStillSpeed * DeltaTime;
		LastAnkles[Side] = Ankle;
	}
	FeetStillTime = bMoving ? 0.0f : FeetStillTime + DeltaTime;
}

void UHMReachComponent::UpdateBody()
{
	const FHMBodyPoseSample& Pose = Locomotion->GetBodyPose();
	const FHMLocomotionState& Motion = Locomotion->GetState();
	bBodyStill = Motion.bGrounded && Motion.IdleTime > HumanMotion::ReachComponentPrivate::StillTime && AreFeetStill();
	if (!Pose.bValid)
	{
		return;
	}
	const HumanMotion::BodyMechanics::FBodyFrame Axes = HumanMotion::BodyMechanics::FBodyFrame::Make(Pose.Forward);
	const double Scale = Mesh->GetComponentScale().Z;
	const auto ToBodySpace = [&Axes, Scale](const FVector& Point) { return FVector(Point | Axes.Forward, Point | Axes.Right, Point | Axes.Up) * Scale; };
	Facing = ToBodySpace(Pose.Facing).GetSafeNormal();
	FaceLocation = ToBodySpace(Pose.Head);
	if (Body.bValid && !bBodyStill && !IsActive())
	{
		// As proporções valem para o corpo em pé, e não para uma passada.
		return;
	}

	Body.bValid = true;
	Body.Pelvis = ToBodySpace(Pose.Pelvis);
	Body.Spine.Reset();
	for (const FVector& Vertebra : Pose.Spine)
	{
		Body.Spine.Add(ToBodySpace(Vertebra));
	}
	Body.Neck = ToBodySpace(Pose.Neck);
	Body.Head = FaceLocation;
	const FBoxSphereBounds Bounds = Mesh->GetSkeletalMeshAsset()->GetImportedBounds();
	Body.Height = static_cast<float>((Bounds.Origin.Z + Bounds.BoxExtent.Z) * Scale);
	double Heel = 0.0;
	double Toe = 0.0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FHMBodyPoseSample::FArm& Source = Pose.Arms[Side];
		const FHMHandContactSetup& Setup = Side == 0 ? LeftHand : RightHand;
		FHMArmGeometry& Arm = Body.Arms[Side];
		Arm.bValid = Source.bValid && Hands[Side].BoneIndex != INDEX_NONE;
		Arm.Clavicle = ToBodySpace(Source.Clavicle);
		Arm.Shoulder = ToBodySpace(Source.Shoulder);
		Arm.Elbow = ToBodySpace(Source.Elbow);
		Arm.Wrist = ToBodySpace(Source.Hand.GetLocation());
		Arm.UpperLength = static_cast<float>(FVector::Dist(Arm.Shoulder, Arm.Elbow));
		Arm.LowerLength = static_cast<float>(FVector::Dist(Arm.Elbow, Arm.Wrist));
		Arm.PalmOffset = Setup.PalmOffset * Scale;
		Arm.FingertipOffset = Setup.FingertipOffset * Scale;

		const FHMBodyPoseSample::FLeg& Limb = Pose.Legs[Side];
		FHMLegGeometry& Leg = Body.Legs[Side];
		Leg.Hip = ToBodySpace(Limb.Hip);
		Leg.Ankle = ToBodySpace(Limb.Ankle);
		Leg.UpperLength = static_cast<float>(FVector::Dist(Limb.Hip, Limb.Knee) * Scale);
		Leg.LowerLength = static_cast<float>(FVector::Dist(Limb.Knee, Limb.Ankle) * Scale);
		const FVector Along = Limb.Toe - Limb.Heel;
		Leg.Yaw = Along.SizeSquared2D() > 1.0 ? static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Along | Axes.Right, Along | Axes.Forward))) : 0.0f;
		Heel += 0.5 * FVector::Dist2D(Limb.Ankle, Limb.Heel) * Scale;
		Toe += 0.5 * FVector::Dist2D(Limb.Ankle, Limb.Toe) * Scale;
	}
	if (Toe > 1.0)
	{
		Body.HeelLength = static_cast<float>(Heel);
		Body.ToeLength = static_cast<float>(Toe);
	}
	Body.FootWidth = static_cast<float>(HumanMotion::ReachComponentPrivate::FootWidth * Scale);
	if (bBodyStill || !StandingBody.bValid)
	{
		StandingBody = Body;
	}
}

FHMReachGoal UHMReachComponent::ToBody(const FHMReachGoal& WorldGoal) const
{
	return HumanMotion::Reach::Transform(WorldGoal, GetBodyToWorld().Inverse());
}

bool UHMReachComponent::IsArmTaken(EHMHand Hand) const
{
	return !BodyControl.IsValid() || !BodyControl->IsRegionFree(HumanMotion::ReachComponentPrivate::GetArmRegion(Hand), EHMBodyControlMode::Override, GetProfile().BodyPriority, ArmHandle);
}

FHMReachLimits UHMReachComponent::GetLimits() const
{
	using namespace HumanMotion::ReachComponentPrivate;

	FHMReachLimits Limits = GetProfile().Limits;
	if (!BodyControl.IsValid())
	{
		return Limits;
	}
	const int32 Priority = GetProfile().BodyPriority;
	if (!BodyControl->IsRegionFree(EHMBodyRegion::Spine, EHMBodyControlMode::Additive, Priority, TrunkHandle))
	{
		Limits.MaxTwist = Limits.MaxForwardLean = Limits.MaxBackwardLean = Limits.MaxSideLean = NoMotion;
		Limits.TrunkInfluence = 0.0f;
	}
	if (!BodyControl->IsRegionFree(EHMBodyRegion::Pelvis, EHMBodyControlMode::Additive, Priority, PelvisHandle))
	{
		Limits.MaxPelvisShift = NoMotion;
		Limits.MaxPelvisDrop = 0.02f * NoMotion;
		Limits.PelvisInfluence = Limits.WeightShift = 0.0f;
	}
	return Limits;
}

HumanMotion::Reach::FHandChoice UHMReachComponent::MakeHandChoice(EHMHandRule Rule) const
{
	HumanMotion::Reach::FHandChoice Choice;
	Choice.Rule = Rule;
	Choice.Dominant = GetProfile().DominantHand;
	Choice.Bias = GetProfile().DominantBias;
	Choice.bLeftBusy = IsArmTaken(EHMHand::Left);
	Choice.bRightBusy = IsArmTaken(EHMHand::Right);
	return Choice;
}

FHMBodyReachSolution UHMReachComponent::Evaluate(const FHMReachGoal& WorldGoal, EHMHandRule Rule, FHMBodyReachSolution* OutOther) const
{
	return Mesh.IsValid() && Locomotion.IsValid() ? EvaluateFrom(GetBodyToWorld(), WorldGoal, Rule, OutOther) : FHMBodyReachSolution();
}

FHMBodyReachSolution UHMReachComponent::EvaluateFrom(const FTransform& BodyToWorld, const FHMReachGoal& WorldGoal, EHMHandRule Rule, FHMBodyReachSolution* OutOther) const
{
	if (!Body.bValid || !BodyControl.IsValid())
	{
		return FHMBodyReachSolution();
	}
	const FHMReachLimits Limits = GetLimits();
	HumanMotion::Reach::FQuery Query;
	Query.Limits = &Limits;
	Query.StepDistance = GetProfile().Approach.StepDistance;
	return HumanMotion::Reach::SolveHands(Body, HumanMotion::Reach::Transform(WorldGoal, BodyToWorld.Inverse()), MakeHandChoice(Rule), Query, OutOther);
}

// --- Caminho ---

namespace HumanMotion::ReachComponentPrivate
{
	/** Alcance inteiro no mundo, para conferir contra a geometria. */
	FHMReachSweep MakeSweep(const FHMBodyGeometry& Body, const FHMBodyReachSolution& Solution, const HumanMotion::Reach::FHandPath& Path, const FQuat& StartHand,
		const FTransform& BodyToWorld, const AActor* TargetActor)
	{
		const FHMArmGeometry& Arm = Body.GetArm(Solution.Hand);
		const FVector Center(Arm.PalmOffset.X, 0.0, 0.0);
		FHMReachSweep Sweep;
		Sweep.StartShoulder = BodyToWorld.TransformPosition(Arm.Shoulder);
		Sweep.StartElbow = BodyToWorld.TransformPosition(Arm.Elbow);
		Sweep.StartWrist = BodyToWorld.TransformPosition(Arm.Wrist);
		Sweep.EndShoulder = BodyToWorld.TransformPosition(Solution.Shoulder);
		Sweep.EndElbow = BodyToWorld.TransformPosition(Solution.Elbow);
		Sweep.EndWrist = BodyToWorld.TransformPosition(Solution.Wrist);
		Sweep.ElbowDirection = BodyToWorld.TransformVector(Solution.ElbowDirection);
		Sweep.ElbowFrame = HumanMotion::BodyMechanics::FElbowFrame::Make(HumanMotion::BodyMechanics::FBodyFrame::Make(BodyToWorld.GetUnitAxis(EAxis::X)), Solution.Hand == EHMHand::Left);
		Sweep.UpperLength = Arm.UpperLength;
		Sweep.LowerLength = Arm.LowerLength;
		Sweep.StartHandOffset = StartHand.RotateVector(Center);
		Sweep.EndHandOffset = BodyToWorld.TransformVector(Solution.HandRotation.RotateVector(Center));
		Sweep.FingerLength = static_cast<float>(FMath::Max(0.0, Arm.FingertipOffset.X - Arm.PalmOffset.X));
		Sweep.Path = HumanMotion::Reach::Transform(Path, BodyToWorld);
		Sweep.TargetActor = TargetActor;
		return Sweep;
	}
}

EHMReachReason UHMReachComponent::PlanPath(const FHMReachGoal& WorldGoal, const FHMBodyReachSolution& InSolution, FHMSpatialQueries& Queries, const AActor* TargetActor,
	HumanMotion::Reach::FHandPath& OutPath) const
{
	return PlanPathFrom(GetBodyToWorld(), WorldGoal, InSolution, Queries, TargetActor, GetProfile().Clearance.MaxDetours, OutPath, true);
}

bool UHMReachComponent::IsHeadClear(const FTransform& BodyToWorld, const FHMBodyReachSolution& InSolution, FHMSpatialQueries& Queries) const
{
	const float Radius = GetProfile().Clearance.HeadRadius;
	if (Radius <= 0.0f)
	{
		return true;
	}
	const auto GetCenter = [&BodyToWorld](const FHMBodyGeometry& Posed)
	{
		// O osso da cabeça fica na base do crânio.
		return BodyToWorld.TransformPosition(Posed.Head + HumanMotion::ReachComponentPrivate::SkullHeight * (Posed.Head - Posed.Neck).GetSafeNormal());
	};
	// Nem o objeto do alvo é exceção: a mão encosta nele, o rosto não. O que já toca a cabeça de pé não conta.
	return Queries.IsHandPathClear(GetCenter(Body), GetCenter(HumanMotion::Reach::PoseTrunk(Body, InSolution.TrunkTurn, InSolution.PelvisOffset)), Radius, nullptr, true);
}

EHMReachReason UHMReachComponent::PlanPathFrom(const FTransform& BodyToWorld, const FHMReachGoal& WorldGoal, const FHMBodyReachSolution& InSolution, FHMSpatialQueries& Queries,
	const AActor* TargetActor, int32 MaxDetours, HumanMotion::Reach::FHandPath& OutPath, bool bFingers) const
{
	using namespace HumanMotion::ReachComponentPrivate;

	if (!IsHeadClear(BodyToWorld, InSolution, Queries))
	{
		return EHMReachReason::BodyObstructed;
	}
	const FHMArmGeometry& Arm = Body.GetArm(InSolution.Hand);
	const FHMReachGoal BodyGoal = HumanMotion::Reach::Transform(WorldGoal, BodyToWorld.Inverse());
	FTransform HandNow;
	GetContactTransform(InSolution.Hand, EHMHandContact::Palm, HandNow);
	// A mão vai junto com o corpo.
	const FQuat StartHand = BodyToWorld.GetRotation() * GetBodyToWorld().GetRotation().Inverse() * HandNow.GetRotation();
	EHMReachReason FirstReason = EHMReachReason::PathObstructed;
	bool bFound = false;
	FVector LastArc(UE_DOUBLE_BIG_NUMBER);
	double LastArcPosition = 0.0;
	for (int32 Detour = 0; Detour <= MaxDetours; ++Detour)
	{
		HumanMotion::Reach::FHandPath Candidate;
		if (!HumanMotion::Reach::MakeReachPath(GetProfile().Timing, InSolution.Hand, Arm.Shoulder, Arm.Wrist, BodyGoal, InSolution.Wrist, InSolution.Shoulder,
			Detour, Candidate))
		{
			break;
		}
		if (Candidate.Arc.Equals(LastArc, 0.1) && FMath::IsNearlyEqual(Candidate.ArcPosition, LastArcPosition, 0.01))
		{
			// Sem um tampo por perto, passar por cima da borda é o próprio caminho natural.
			continue;
		}
		LastArc = Candidate.Arc;
		LastArcPosition = Candidate.ArcPosition;
		bool bFingersClear = true;
		const EHMReachReason Reason = HumanMotion::Reach::CheckReach(Queries, MakeSweep(Body, InSolution, Candidate, StartHand, BodyToWorld, TargetActor), GetProfile().Clearance,
			0.0, bFingers ? &bFingersClear : nullptr);
		if (Reason == EHMReachReason::None && (bFingersClear || !bFound))
		{
			// Um caminho em que só os dedos raspam serve, se nenhum desvio os livrar.
			OutPath = Candidate;
			bFound = true;
		}
		if (Reason == EHMReachReason::None && bFingersClear)
		{
			return Reason;
		}
		// O motivo que interessa ao jogador é o do caminho natural, não o do último desvio.
		FirstReason = Detour == 0 ? Reason : FirstReason;
	}
	return bFound ? EHMReachReason::None : FirstReason;
}

EHMReachReason UHMReachComponent::CheckPath(FHMSpatialQueries& Queries, const AActor* TargetActor) const
{
	if (!IsActive() || bRetracting)
	{
		return EHMReachReason::None;
	}
	// O caminho foi aceito com a folga inteira. Interrompê-lo exige mais que ela: senão o balanço do corpo derrubaria alcances rentes.
	FHMClearanceSettings Clearance = GetProfile().Clearance;
	Clearance.HandRadius *= HumanMotion::ReachComponentPrivate::RecheckClearance;
	Clearance.ForearmRadius *= HumanMotion::ReachComponentPrivate::RecheckClearance;
	Clearance.UpperArmRadius *= HumanMotion::ReachComponentPrivate::RecheckClearance;
	if (Status.bTouching || HandMove.IsDone())
	{
		// Em contato a mão encosta no que a conferência chamaria de obstáculo. Conta o que surgiu no lugar do braço.
		const FTransform BodyToWorld = GetBodyToWorld();
		const FVector Wrist = BodyToWorld.TransformPosition(Solution.Wrist);
		return Queries.IsArmClear(BodyToWorld.TransformPosition(Solution.Shoulder), BodyToWorld.TransformPosition(Solution.Elbow), Wrist, Wrist, false, Clearance, TargetActor)
			? EHMReachReason::None : EHMReachReason::ArmObstructed;
	}
	return HumanMotion::Reach::CheckReach(Queries, HumanMotion::ReachComponentPrivate::MakeSweep(Body, Solution, Path, HandAtStart, GetBodyToWorld(), TargetActor), Clearance,
		FMath::Clamp(HandMove.GetValue(), 0.0, 1.0));
}

// --- Ação ---

bool UHMReachComponent::BeginReach(const FHMReachRequest& Request)
{
	using namespace HumanMotion::ReachComponentPrivate;

	if (!Body.bValid || !BodyControl.IsValid() || !Request.Solution.IsReachable() || Request.Solution.Hand == EHMHand::None
		|| IsActive())
	{
		return false;
	}
	const UHMReachProfile& Style = GetProfile();
	FHMBodyControlRequest Control;
	Control.Priority = Style.BodyPriority;
	Control.BlendInTime = ControlBlend;
	Control.BlendOutTime = Style.Timing.UrgentCancelTime;
	Control.Requester = this;
	Control.Label = TEXT("Alcance");
	Control.Region = GetArmRegion(Request.Solution.Hand);
	if (BodyControl->RequestControl(Control, ArmHandle) != EHMBodyControlResult::Accepted)
	{
		ReleaseBody(0.0);
		return false;
	}
	RequestTrunk();
	HandMove.Reset(0.0);
	TrunkMove.Reset(0.0);

	FTransform HandNow;
	GetContactTransform(Request.Solution.Hand, EHMHandContact::Palm, HandNow);
	HandAtStart = HandNow.GetRotation();

	Solution = Request.Solution;
	Contact = Request.Goal.Contact;
	Tolerance = Request.Tolerance > 0.0 ? Request.Tolerance : Style.Contact.Tolerance;
	Goal = Request.Goal;
	bGoalLeft = false;
	PreviousGoal = Goal.Location;
	GoalVelocity = FVector::ZeroVector;
	HandRotation = GetBodyToWorld().GetRotation() * Solution.HandRotation;
	WristGoal = GetWrist(Goal.Location, Goal.Normal, HandRotation);
	GoalLag.Reset(FVector::ZeroVector);
	TrunkTurn.Reset(Solution.TrunkTurn);
	PelvisOffset.Reset(Solution.PelvisOffset);
	ElbowDirection.Reset(Solution.ElbowDirection);
	ShoulderOffset.Reset(Solution.Shoulder - HumanMotion::Reach::PoseTrunk(Body, Solution.TrunkTurn, Solution.PelvisOffset).GetArm(Solution.Hand).Shoulder);

	SolvedGoal = ToBody(Goal);
	SolvedShoulder = Body.GetArm(Solution.Hand).Shoulder;
	const FHMReachLimits Limits = GetLimits();
	SolvedTwist = Limits.MaxTwist;
	SolvedShift = Limits.MaxPelvisShift;

	Duration = HumanMotion::Reach::GetReachDuration(Style.Timing, Request.Path.GetLength(), Solution.Effort);
	const double Lead = FMath::Lerp(MinLeadScale, 1.0, FMath::Clamp(2.0 * Solution.Effort, 0.0, 1.0));
	HandDelay = Style.Timing.GazeLead * Lead;
	TrunkDelay = FMath::Max(0.0, Style.Timing.GazeLead - Style.Timing.TrunkLead) * Lead;
	Path = Request.Path;
	PathCarry.Reset(FVector::ZeroVector);

	Elapsed = 0.0;
	ArrivedTime = 0.0;
	bHandStarted = false;
	bTrunkStarted = false;
	bRetracting = false;
	Trace.Reset();
	Status = FHMReachStatus();
	Status.Hand = Solution.Hand;
	Status.Phase = EHMInteractionState::Preparing;
	LookAt(Goal.Location);
	return true;
}

void UHMReachComponent::SetGoal(const FHMReachGoal& WorldGoal, const FVector& Velocity)
{
	if (!IsActive() || bRetracting || WorldGoal.Location.ContainsNaN() || WorldGoal.Normal.ContainsNaN() || WorldGoal.Fingers.ContainsNaN())
	{
		return;
	}
	Goal = WorldGoal;
	GoalVelocity = Velocity.ContainsNaN() ? FVector::ZeroVector : Velocity;
	bGoalLeft = false;
	LookAt(Goal.Location);
}

void UHMReachComponent::StopFollowing(float DeltaTime)
{
	if (!IsActive() || bRetracting)
	{
		return;
	}
	GoalVelocity *= FMath::Exp(-DeltaTime / HumanMotion::ReachComponentPrivate::StopTime);
	Goal.Location += GoalVelocity * DeltaTime;
	bGoalLeft = true;
}

void UHMReachComponent::FollowGoal(double DeltaTime)
{
	// O que a velocidade medida explica a mão acompanha sem atraso. O resto é um salto, e entra pela mola.
	const FVector Jump = Goal.Location - (PreviousGoal + GoalVelocity * DeltaTime);
	PreviousGoal = Goal.Location;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		GoalLag.Axes[Axis].Value -= Jump[Axis];
	}
	GoalLag.Update(FVector::ZeroVector, GetProfile().Contact.FollowFrequency, DeltaTime);
}

FVector UHMReachComponent::GetWrist(const FVector& ContactPoint, const FVector& Normal, const FQuat& ContactRotation) const
{
	return ContactPoint + Normal.GetSafeNormal() * GetProfile().Contact.SurfaceMargin - ContactRotation.RotateVector(Body.GetArm(Solution.Hand).GetContactOffset(Contact));
}

FVector UHMReachComponent::GetPathOffset(double S) const
{
	return Path.GetOffset(S) + PathCarry.Get();
}

void UHMReachComponent::SwapPath(const HumanMotion::Reach::FHandPath& NewPath, double BlendTime)
{
	// Tempos próprios em que uma mola crítica apaga o que carrega: sobra menos de 2%.
	constexpr double SettleTimes = 6.0;
	constexpr double Step = 1.0e-3;
	const double S = FMath::Clamp(HandMove.GetValue(), 0.0, 1.0);
	const double From = FMath::Max(0.0, S - Step);
	const double To = FMath::Min(1.0, S + Step);
	const double Rate = HandMove.GetVelocity() / (To - From);
	const FVector Offset = Path.GetOffset(S) - NewPath.GetOffset(S);
	const FVector Velocity = ((Path.GetOffset(To) - Path.GetOffset(From)) - (NewPath.GetOffset(To) - NewPath.GetOffset(From))) * Rate;
	// Soma ao que já se carregava: quem é interrompido duas vezes seguidas ainda está saindo do primeiro caminho.
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		PathCarry.Axes[Axis].Value += Offset[Axis];
		PathCarry.Axes[Axis].Velocity += Velocity[Axis];
	}
	PathCarryFrequency = SettleTimes / FMath::Max(BlendTime, UE_DOUBLE_KINDA_SMALL_NUMBER);
	Path = NewPath;
}

void UHMReachComponent::AdvanceReach(double DeltaTime)
{
	using namespace HumanMotion::ReachComponentPrivate;

	const UHMReachProfile& Style = GetProfile();
	Elapsed += DeltaTime;
	HandMove.Update(DeltaTime);
	TrunkMove.Update(DeltaTime);
	PathCarry.Update(FVector::ZeroVector, PathCarryFrequency, DeltaTime);
	if (!bRetracting)
	{
		// O que passou do atraso já conta como movimento: senão a partida dependeria da taxa de quadros.
		if (!bTrunkStarted && Elapsed >= TrunkDelay)
		{
			bTrunkStarted = true;
			TrunkMove.Start(1.0, Duration + HandDelay - TrunkDelay, Style.Timing.VelocityPeak);
			TrunkMove.Update(Elapsed - TrunkDelay);
		}
		if (!bHandStarted && Elapsed >= HandDelay)
		{
			bHandStarted = true;
			HandMove.Start(1.0, Duration, Style.Timing.VelocityPeak);
			HandMove.Update(Elapsed - HandDelay);
		}

		FollowGoal(DeltaTime);
		FHMReachGoal Smoothed = Goal;
		Smoothed.Location += GoalLag.Get();
		const FHMReachGoal BodyGoal = ToBody(Smoothed);
		const FVector& RestShoulder = Body.GetArm(Solution.Hand).Shoulder;
		// Outro sistema pode tomar o tronco ou a pelve no meio do caminho.
		const FHMReachLimits Limits = GetLimits();
		if (FVector::Dist(BodyGoal.Location, SolvedGoal.Location) > ResolveDistance || FVector::Dist(RestShoulder, SolvedShoulder) > ResolveDistance
			|| (!BodyGoal.Normal.IsNearlyZero() && (BodyGoal.Normal.GetSafeNormal() | SolvedGoal.Normal.GetSafeNormal()) < ResolveCosine)
			|| (!BodyGoal.Fingers.IsNearlyZero() && (BodyGoal.Fingers.GetSafeNormal() | SolvedGoal.Fingers.GetSafeNormal()) < ResolveCosine)
			|| Limits.MaxTwist != SolvedTwist || Limits.MaxPelvisShift != SolvedShift)
		{
			SolvedGoal = BodyGoal;
			SolvedShoulder = RestShoulder;
			if (Limits.MaxTwist != SolvedTwist || Limits.MaxPelvisShift != SolvedShift)
			{
				// Quem o recusou no começo pode ter acabado de sair.
				RequestTrunk();
			}
			SolvedTwist = Limits.MaxTwist;
			SolvedShift = Limits.MaxPelvisShift;
			HumanMotion::Reach::FQuery Query;
			Query.Limits = &Limits;
			Query.StepDistance = Style.Approach.StepDistance;
			Query.Previous = &Solution;
			Query.bFindReposition = false;
			const FHMBodyReachSolution Next = HumanMotion::Reach::Solve(Body, BodyGoal, Solution.Hand, Query);
			Status.Lost = Next.IsReachable() ? EHMReachReason::None : Next.Reason;
			if (Next.IsReachable())
			{
				Solution = Next;
			}
		}
		TrunkTurn.Update(Solution.TrunkTurn, SolutionFrequency, DeltaTime);
		PelvisOffset.Update(Solution.PelvisOffset, SolutionFrequency, DeltaTime);
		ElbowDirection.Update(Solution.ElbowDirection, SolutionFrequency, DeltaTime);
		ShoulderOffset.Update(Solution.Shoulder - HumanMotion::Reach::PoseTrunk(Body, Solution.TrunkTurn, Solution.PelvisOffset).GetArm(Solution.Hand).Shoulder, SolutionFrequency, DeltaTime);
		const FQuat WantedRotation = GetBodyToWorld().GetRotation() * Solution.HandRotation;
		HandRotation = FQuat::Slerp(HandRotation, WantedRotation, 1.0 - FMath::Exp(-Style.Contact.FollowFrequency * DeltaTime)).GetNormalized();
		// O punho sai da orientação já suavizada: a palma fica no alvo mesmo enquanto a mão ainda gira.
		WristGoal = GetWrist(Smoothed.Location, Goal.Normal, HandRotation);
		// O desvio lateral do caminho se mede contra a reta de agora, não contra a de quando ele foi feito.
		Path.Span = Body.GetArm(Solution.Hand).Wrist - GetBodyToWorld().InverseTransformPosition(WristGoal);
		ArrivedTime = bHandStarted && HandMove.IsDone() ? ArrivedTime + DeltaTime : 0.0;
	}
	else if (HandMove.IsDone() && TrunkMove.IsDone())
	{
		ReleaseBody(ControlBlend);
		return;
	}
	else
	{
		// Quem sai correndo ou pula leva o tronco para longe dos próprios pés: presa só ao chão do corpo, a mão acabaria dentro do ombro.
		const FVector& Shoulder = Body.GetArm(Status.Hand).Shoulder;
		WristGoal += Shoulder - RetractShoulder;
		RetractShoulder = Shoulder;
	}
	Status.Progress = static_cast<float>(HandMove.GetValue());
	Status.Phase = FindPhase();
	ApplyReach();
}

EHMInteractionState UHMReachComponent::FindPhase() const
{
	using namespace HumanMotion::ReachComponentPrivate;

	if (bRetracting)
	{
		return HandMove.IsDone() ? EHMInteractionState::Recovering : EHMInteractionState::Retracting;
	}
	if (!bHandStarted)
	{
		return EHMInteractionState::Preparing;
	}
	// O toque é medido, e chega antes do último centésimo do caminho.
	if (!Status.bTouching)
	{
		const double Distance = FVector::Dist(Body.GetArm(Solution.Hand).Wrist, Solution.Wrist);
		return HandMove.GetValue() >= Path.GetPreContactStart(Distance) ? EHMInteractionState::PreContact : EHMInteractionState::Reaching;
	}
	return ArrivedTime < SettleTime ? EHMInteractionState::Contact : EHMInteractionState::Holding;
}

void UHMReachComponent::ApplyReach()
{
	using namespace HumanMotion::ReachComponentPrivate;

	const double S = FMath::Clamp(HandMove.GetValue(), 0.0, 1.0);
	const double Trunk = FMath::Clamp(TrunkMove.GetValue(), 0.0, 1.0);
	// O referencial do ator multiplica pela escala dele; o nosso já está em cm do mundo.
	const FVector ActorScale = GetOwner()->GetActorScale3D();
	const double ToActor = 1.0 / FMath::Max(FMath::Abs(ActorScale.Z), UE_DOUBLE_KINDA_SMALL_NUMBER);
	// Na pose, a mão em repouso vai com o tronco: quem se abaixa para alcançar a leva para baixo, e o caminho passaria por dentro da borda que
	// foi conferida. No começo do movimento ela ainda pende do ombro; daí em diante, vale o caminho.
	const FVector Carried = HumanMotion::Reach::PoseTrunk(Body, TrunkTurn.Get() * Trunk, PelvisOffset.Get() * Trunk).GetArm(Status.Hand).Wrist;
	const FVector Uncarried = (Body.GetArm(Status.Hand).Wrist - Carried) * ((1.0 - S) * FMath::SmoothStep(0.0, CarryEnd, S));
	const FVector Offset = GetPathOffset(S) + Uncarried;

	FHMBodyControlTarget Arm;
	Arm.bUseEffector = true;
	Arm.bWorldSpace = !bRetracting;
	Arm.EffectorLocation = bRetracting ? WristGoal * ToActor : WristGoal;
	Arm.EffectorOffset = bRetracting ? Offset * ToActor : GetBodyToWorld().TransformVector(Offset);
	Arm.bUseEffectorRotation = true;
	Arm.EffectorRotation = (HandRotation * GetFrame(Status.Hand).ContactInBone.Inverse()).Rotator();
	Arm.EffectorAlpha = static_cast<float>(S);
	Arm.EffectorRotationAlpha = static_cast<float>(HumanMotion::Reach::GetHandTurn(S));
	Arm.FingerAxis = GetFrame(Status.Hand).ContactInBone.GetAxisX();
	Arm.WristRange = static_cast<float>(FMath::RadiansToDegrees(HumanMotion::Reach::GetWristRange(Solution.Wrist - Solution.Elbow, Solution.HandRotation.GetAxisX())));
	Arm.ElbowDirection = ElbowDirection.Get();
	// A mão fecha na chegada e abre assim que solta.
	Arm.FingerCurl = FMath::Clamp(Goal.Grip, 0.0f, 1.0f) * static_cast<float>(FMath::SmoothStep(0.72, 1.0, S));
	Arm.bUseShoulderOffset = true;
	Arm.ShoulderOffset = ShoulderOffset.Get() * ToActor;
	BodyControl->SetControlTarget(ArmHandle, Arm);

	FHMBodyControlTarget Spine;
	Spine.TrunkTurn = TrunkTurn.Get() * Trunk;
	BodyControl->SetControlTarget(TrunkHandle, Spine);

	FHMBodyControlTarget Pelvis;
	Pelvis.PelvisOffset = PelvisOffset.Get() * (Trunk * ToActor);
	Pelvis.bPlantFeet = CanPlantFeet();
	BodyControl->SetControlTarget(PelvisHandle, Pelvis);
}

bool UHMReachComponent::CanPlantFeet() const
{
	const FHMLocomotionState& Motion = Locomotion->GetState();
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Motion.bGrounded && !Motion.bHasInput && Motion.CurrentSpeed < HumanMotion::ReachComponentPrivate::PlantSpeed && !Locomotion->IsTurningInPlace()
		&& Character && !MovementBaseUtility::IsDynamicBase(Character->GetMovementBaseInterfaceData());
}

HumanMotion::Reach::FHandPath UHMReachComponent::PlanReturn(const FVector& ShoulderNow, const FVector& HandNow, FHMSpatialQueries* Queries, const AActor* TargetActor) const
{
	using namespace HumanMotion::ReachComponentPrivate;

	const FHMArmGeometry& Rest = Body.GetArm(Status.Hand);
	const FVector Normal = GetBodyToWorld().InverseTransformVector(Goal.Normal.GetSafeNormal());
	using HumanMotion::Reach::EReturnRoute;
	const auto MakeReturn = [&](EReturnRoute Route)
	{
		return HumanMotion::Reach::MakeRetractPath(GetProfile().Timing, Status.Hand, ShoulderNow, HandNow, Rest.Shoulder, Rest.Wrist, Normal, Route);
	};
	if (!Queries)
	{
		return MakeReturn(EReturnRoute::OverEdge);
	}
	// Interrompida no meio, a mão não volta pelo que ainda não percorreu.
	const double From = FMath::Clamp(HandMove.GetValue(), 0.0, 1.0);
	// 0 = bate, 1 = só os dedos raspam, 2 = livre.
	const auto Rate = [this, Queries, TargetActor, From](HumanMotion::Reach::FHandPath Candidate, double Sag)
	{
		Candidate.Arc -= FVector::UpVector * Sag;
		bool bFingersClear = true;
		const EHMReachReason Reason = HumanMotion::Reach::CheckReach(*Queries, MakeSweep(Body, Solution, Candidate, HandAtStart, GetBodyToWorld(), TargetActor), GetProfile().Clearance,
			0.0, &bFingersClear, From);
		return Reason != EHMReachReason::None ? 0 : bFingersClear ? 2 : 1;
	};
	// Primeiro os que não erguem o cotovelo. O da ida serve ao fundo de um vão: sai-se por onde se entrou.
	const HumanMotion::Reach::FHandPath Options[] = { MakeReturn(EReturnRoute::Direct), MakeReturn(EReturnRoute::InFront), Path, MakeReturn(EReturnRoute::OverEdge) };
	constexpr int32 Safe = UE_ARRAY_COUNT(Options) - 1;
	int32 Best = Safe;
	int32 Free = -1;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Options) && Free < 2; ++Index)
	{
		// Tudo bate: por cima da borda é o que menos entra nela.
		const int32 Rating = Rate(Options[Index], Index == Safe ? 0.0 : ReturnSag);
		if (Rating > Free && (Rating > 0 || Index == Safe))
		{
			Free = Rating;
			Best = Index;
		}
	}
	return Options[Best];
}

void UHMReachComponent::Retract(bool bUrgent, bool bCancelled, FHMSpatialQueries* Queries, const AActor* TargetActor)
{
	using namespace HumanMotion::ReachComponentPrivate;

	const FHMReachTiming& Timing = GetProfile().Timing;
	if (!IsActive() || (bRetracting && !bUrgent))
	{
		return;
	}
	const double S = FMath::Clamp(HandMove.GetValue(), 0.0, 1.0);
	// Daqui em diante o alvo é do corpo: quem sai andando leva o braço junto, em vez de deixá-lo preso ao objeto.
	const FTransform WorldToBody = GetBodyToWorld().Inverse();
	const FVector HandNow = bRetracting ? WristGoal : WorldToBody.TransformPosition(WristGoal);
	const FHMArmGeometry& Rest = Body.GetArm(Status.Hand);
	const double Trunk = FMath::Clamp(TrunkMove.GetValue(), 0.0, 1.0);
	const FVector ShoulderNow = HumanMotion::Reach::PoseTrunk(Body, TrunkTurn.Get() * Trunk, PelvisOffset.Get() * Trunk).GetArm(Status.Hand).Shoulder + ShoulderOffset.Get() * S;
	const HumanMotion::Reach::FHandPath Back = bRetracting ? Path : PlanReturn(ShoulderNow, HandNow, Queries, TargetActor);
	// Pela curva, e não em linha reta: a volta por cima de uma mesa é mais longa, e a pressa a levaria a mais de 9 m/s.
	const double ToGo = S * Back.GetLength();
	double Time = bUrgent ? FMath::Max<double>(Timing.UrgentCancelTime, ToGo / UrgentHandSpeed) : FMath::Max(MinRetractTime, bCancelled ? FMath::Min<double>(Timing.CancelTime, Duration * Timing.RetractScale) : Duration * Timing.RetractScale);
	if (!bRetracting)
	{
		WristGoal = HandNow;
		RetractShoulder = Rest.Shoulder;
		HandRotation = (WorldToBody.GetRotation() * HandRotation).GetNormalized();
		// Interrompida no meio, a mão ainda está fora da reta pelo caminho da ida: um dá lugar ao outro.
		SwapPath(Back, 0.4 * Time);
		bRetracting = true;
	}
	else
	{
		Time = FMath::Min(Time, FMath::Max(HandMove.GetRemaining(), MinRetractTime));
	}
	if (S <= UE_KINDA_SMALL_NUMBER && !bHandStarted)
	{
		HandMove.Reset(0.0);
	}
	else
	{
		HandMove.Start(0.0, Time);
	}
	if (!bTrunkStarted && TrunkMove.GetValue() <= 0.0)
	{
		// O tronco nem saiu do lugar: não há volta a esperar.
		TrunkMove.Reset(0.0);
	}
	else
	{
		TrunkMove.Start(0.0, Time + (bUrgent ? 0.0 : Timing.RecoveryTime));
	}
	StopLooking(bUrgent ? Time : Time * 0.8 + Timing.RecoveryTime);
	Status.bTouching = false;
	Status.Phase = FindPhase();
}

void UHMReachComponent::RequestTrunk()
{
	const UHMReachProfile& Style = GetProfile();
	FHMBodyControlRequest Control;
	Control.Mode = EHMBodyControlMode::Additive;
	Control.Priority = Style.BodyPriority;
	Control.BlendInTime = HumanMotion::ReachComponentPrivate::ControlBlend;
	Control.BlendOutTime = Style.Timing.UrgentCancelTime;
	Control.Requester = this;
	Control.Label = TEXT("Alcance");
	if (!TrunkHandle.IsValid())
	{
		Control.Region = EHMBodyRegion::Spine;
		BodyControl->RequestControl(Control, TrunkHandle);
	}
	if (!PelvisHandle.IsValid())
	{
		Control.Region = EHMBodyRegion::Pelvis;
		BodyControl->RequestControl(Control, PelvisHandle);
	}
}

void UHMReachComponent::ReleaseBody(double BlendTime)
{
	if (BodyControl.IsValid())
	{
		if (PelvisHandle.IsValid())
		{
			// O último alvo vale enquanto o controle se desfaz, e os pés não podem ficar presos a ele.
			FHMBodyControlTarget Pelvis;
			Pelvis.PelvisOffset = PelvisOffset.Get() * (FMath::Clamp(TrunkMove.GetValue(), 0.0, 1.0) / FMath::Max(FMath::Abs(GetOwner()->GetActorScale3D().Z), UE_DOUBLE_KINDA_SMALL_NUMBER));
			BodyControl->SetControlTarget(PelvisHandle, Pelvis);
		}
		for (FHMBodyControlHandle* Handle : { &ArmHandle, &TrunkHandle, &PelvisHandle })
		{
			BodyControl->ReleaseControl(*Handle, static_cast<float>(BlendTime));
			*Handle = FHMBodyControlHandle();
		}
	}
	Status = FHMReachStatus();
	bRetracting = false;
	if (!bBodyStill && StandingBody.bValid)
	{
		// Quem saiu andando com o braço voltando deixaria as proporções no meio de uma passada até parar de novo.
		Body = StandingBody;
	}
}

void UHMReachComponent::Abort()
{
	StopLooking(GetProfile().Timing.UrgentCancelTime);
	ReleaseBody(GetProfile().Timing.UrgentCancelTime);
}

bool UHMReachComponent::IsInterrupted() const
{
	if (!IsActive())
	{
		return false;
	}
	FHMBodyControlStatus Control;
	return !BodyControl.IsValid() || !BodyControl->GetControlStatus(ArmHandle, Control) || Control.Phase == EHMBodyControlPhase::Waiting || Control.Phase == EHMBodyControlPhase::BlendingOut;
}

// --- Olhar ---

void UHMReachComponent::LookAt(const FVector& WorldLocation)
{
	if (WorldLocation.ContainsNaN() || !Body.bValid || !BodyControl.IsValid())
	{
		return;
	}
	GazeLocation = WorldLocation;
	const double Now = GetWorld()->GetTimeSeconds();
	if ((bGazing && BodyControl->IsControlAlive(HeadHandle)) || Now < NextGazeTry)
	{
		return;
	}
	// O olhar parte de onde o rosto está, e não de frente.
	const FRotator Current = Facing.Rotation();
	GazeYaw.Reset(Current.Yaw);
	GazePitch.Reset(Current.Pitch);
	FHMBodyControlRequest Control;
	Control.Region = EHMBodyRegion::Head;
	Control.Priority = GetProfile().BodyPriority;
	Control.Weight = GetProfile().Gaze.Weight;
	Control.BlendInTime = GetProfile().Timing.GazeLead + HumanMotion::ReachComponentPrivate::ControlBlend;
	Control.BlendOutTime = GetProfile().Timing.RecoveryTime;
	Control.Requester = this;
	Control.Label = TEXT("Olhar");
	Control.Target.bUseGaze = true;
	Control.Target.GazeLocation = FaceLocation + Facing * 100.0;
	BodyControl->RequestControl(Control, HeadHandle);
	// Recusado, tenta de novo daqui a pouco: quem tem a cabeça pode soltá-la no meio do caminho.
	bGazing = HeadHandle.IsValid();
	NextGazeTry = bGazing ? 0.0 : Now + HumanMotion::ReachComponentPrivate::GazeRetryTime;
}

void UHMReachComponent::StopLooking(double BlendTime)
{
	if (bGazing && BodyControl.IsValid())
	{
		BodyControl->ReleaseControl(HeadHandle, static_cast<float>(BlendTime >= 0.0 ? BlendTime : GetProfile().Timing.RecoveryTime));
	}
	bGazing = false;
	HeadHandle = FHMBodyControlHandle();
}

void UHMReachComponent::UpdateGaze(double DeltaTime)
{
	if (!bGazing)
	{
		return;
	}
	const FHMGazeSettings& Gaze = GetProfile().Gaze;
	const FVector Wanted = GetBodyToWorld().InverseTransformPosition(GazeLocation) - FaceLocation;
	const FRotator Goal2D = Wanted.Rotation();
	// O pico de velocidade de uma mola crítica é ω·Δ/e: limitar o que falta limita a velocidade.
	const double Frequency = Gaze.Frequency;
	const double MaxDelta = Gaze.MaxSpeed * UE_DOUBLE_EULERS_NUMBER / Frequency;
	// Ninguém acompanha com os olhos o que passa pelas costas: a cabeça volta pela frente. O caminho mais curto a faria virar de um ombro ao
	// outro num quadro, ao passar dos 180 graus.
	const double Behind = FMath::Abs(Goal2D.Yaw) > 180.0 - HumanMotion::ReachComponentPrivate::GazeBehind && Goal2D.Yaw * GazeYaw.Value < 0.0 ? -Goal2D.Yaw : Goal2D.Yaw;
	const double YawLimit = FMath::Abs(Gaze.MaxYaw) + HumanMotion::ReachComponentPrivate::GazeSlack;
	const double YawDelta = FMath::Clamp(FMath::Clamp(Behind, -YawLimit, YawLimit) - GazeYaw.Value, -MaxDelta, MaxDelta);
	const double PitchDelta = FMath::Clamp(Goal2D.Pitch - GazePitch.Value, -MaxDelta, MaxDelta);
	GazeYaw.Update(GazeYaw.Value + YawDelta, Frequency, DeltaTime);
	GazePitch.Update(GazePitch.Value + PitchDelta, Frequency, DeltaTime);

	const double ToActor = 1.0 / FMath::Max(FMath::Abs(GetOwner()->GetActorScale3D().Z), UE_DOUBLE_KINDA_SMALL_NUMBER);
	FHMBodyControlTarget Target;
	Target.bUseGaze = true;
	// À distância real: quando o tronco levar a cabeça, o rosto ainda aponta para o objeto, e não para o lado dele.
	Target.GazeLocation = (FaceLocation + FRotator(GazePitch.Value, GazeYaw.Value, 0.0).Vector() * FMath::Max(Wanted.Size(), 1.0)) * ToActor;
	Target.GazeLimits = FVector(Gaze.MaxYaw, Gaze.MaxPitchUp, Gaze.MaxPitchDown);
	BodyControl->SetControlTarget(HeadHandle, Target);
}

// --- Medida ---

bool UHMReachComponent::GetContactTransform(EHMHand Hand, EHMHandContact InContact, FTransform& OutTransform) const
{
	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	const FHandFrame& Frame = GetFrame(Hand);
	if (!MeshComponent || Hand == EHMHand::None || !MeshComponent->GetComponentSpaceTransforms().IsValidIndex(Frame.BoneIndex))
	{
		return false;
	}
	const FTransform Bone = MeshComponent->GetComponentSpaceTransforms()[Frame.BoneIndex] * MeshComponent->GetComponentTransform();
	const FHMHandContactSetup& Setup = GetSetup(Hand);
	const FQuat Rotation = (Bone.GetRotation() * Frame.ContactInBone).GetNormalized();
	const FVector Offset = (InContact == EHMHandContact::Palm ? Setup.PalmOffset : Setup.FingertipOffset) * MeshComponent->GetComponentScale().Z;
	OutTransform = FTransform(Rotation, Bone.GetLocation() + Rotation.RotateVector(Offset));
	return true;
}

bool UHMReachComponent::MakeHandTarget(EHMHand Hand, EHMHandContact InContact, const FTransform& World, FHMBodyControlTarget& Out) const
{
	const USkeletalMeshComponent* MeshComponent = Mesh.Get();
	const FHandFrame& Frame = GetFrame(Hand);
	if (!MeshComponent || Hand == EHMHand::None || Frame.BoneIndex == INDEX_NONE)
	{
		return false;
	}
	const FHMHandContactSetup& Setup = GetSetup(Hand);
	const FQuat Rotation = World.GetRotation();
	const FVector Offset = (InContact == EHMHandContact::Palm ? Setup.PalmOffset : Setup.FingertipOffset) * MeshComponent->GetComponentScale().Z;
	Out.bUseEffector = true;
	Out.bWorldSpace = true;
	Out.EffectorLocation = World.GetLocation() - Rotation.RotateVector(Offset);
	Out.bUseEffectorRotation = true;
	Out.EffectorRotation = (Rotation * Frame.ContactInBone.Inverse()).Rotator();
	Out.FingerAxis = Frame.ContactInBone.GetAxisX();
	return true;
}

void UHMReachComponent::HandlePoseFinalized()
{
	FTransform Hand;
	if (!IsActive() || !GetContactTransform(Status.Hand, Contact, Hand))
	{
		return;
	}
	Status.ContactPoint = Hand.GetLocation();
	Status.LocationError = static_cast<float>(FVector::Dist(Hand.GetLocation(), Goal.Location));
	Status.AngleError = Goal.Normal.IsNearlyZero() ? 0.0f
		: static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hand.GetUnitAxis(EAxis::Z) | -Goal.Normal.GetSafeNormal(), -1.0, 1.0))));
	// Chega com metade da tolerância e só perde o toque com ela inteira. Declarado antes, o toque viria com a mão ainda descendo.
	const double Allowed = Status.bTouching || HandMove.IsDone() ? Tolerance : 0.5 * Tolerance;
	Status.bTouching = !bRetracting && !bGoalLeft && HandMove.GetValue() >= HumanMotion::ReachComponentPrivate::ArrivedProgress && Status.LocationError <= Allowed;
	if (bHandStarted && Trace.Num() < HumanMotion::ReachComponentPrivate::MaxTrace)
	{
		Trace.Add(Status.ContactPoint);
	}
}

void UHMReachComponent::GetPlannedPath(TArray<FVector>& OutPoints, int32 NumSamples) const
{
	OutPoints.Reset();
	if (!IsActive() || bRetracting || NumSamples < 2)
	{
		return;
	}
	const FTransform BodyToWorld = GetBodyToWorld();
	const FVector From = BodyToWorld.TransformPosition(Body.GetArm(Status.Hand).Wrist);
	const FVector ContactOffset = HandRotation.RotateVector(Body.GetArm(Status.Hand).GetContactOffset(Contact));
	for (int32 Index = 0; Index < NumSamples; ++Index)
	{
		const double S = static_cast<double>(Index) / (NumSamples - 1);
		OutPoints.Add(FMath::Lerp(From, WristGoal, S) + BodyToWorld.TransformVector(Path.GetOffset(S)) + ContactOffset);
	}
}
