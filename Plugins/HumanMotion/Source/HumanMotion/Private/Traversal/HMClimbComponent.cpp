// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Traversal/HMClimbComponent.h"

#include "AnimationRuntime.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BodyControl/HMBodyControlComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HumanMotionLog.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "Traversal/HMLadderComponent.h"

namespace HumanMotion::ClimbPrivate
{
	constexpr float BlendIn = 0.22f;
	constexpr float BlendOut = 0.35f;
	/** A pelve segue o plano com esta frequência. Hz. */
	constexpr double PelvisFrequency = 3.2;
	/** Velocidade com que a cápsula sobe e desce para vencer a borda. cm/s. */
	constexpr double CapsuleLiftSpeed = 240.0;
	/** Desvio entre a cápsula e o corpo a partir do qual ele espera por ela. cm. */
	constexpr double CapsuleSlack = 14.0;
	constexpr float ApproachTimeout = 7.0f;
	constexpr double LostContact = 6.0;
	constexpr float BlockedTimeout = 4.0f;
	constexpr double MaxApproachHeight = 45.0;

	enum EPart { LeftHandPart, RightHandPart, LeftFootPart, RightFootPart, PelvisPart, SpinePart, HeadPart };
	constexpr EHMBodyRegion Regions[] = { EHMBodyRegion::LeftArm, EHMBodyRegion::RightArm, EHMBodyRegion::LeftLeg, EHMBodyRegion::RightLeg, EHMBodyRegion::Pelvis,
		EHMBodyRegion::Spine, EHMBodyRegion::Head };
}

UHMClimbComponent::UHMClimbComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UHMClimbComponent::BeginPlay()
{
	Super::BeginPlay();
	Resolve();
}

void UHMClimbComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (BodyControl.IsValid())
	{
		BodyControl->ReleaseAllFrom(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool UHMClimbComponent::Resolve()
{
	if (!Character.IsValid())
	{
		Character = Cast<ACharacter>(GetOwner());
		Mesh = Character.IsValid() ? Character->GetMesh() : nullptr;
		BodyControl = GetOwner()->FindComponentByClass<UHMBodyControlComponent>();
		Reach = GetOwner()->FindComponentByClass<UHMReachComponent>();
		Locomotion = GetOwner()->FindComponentByClass<UHMLocomotionComponent>();
		for (UActorComponent* Later : { static_cast<UActorComponent*>(BodyControl.Get()), static_cast<UActorComponent*>(Reach.Get()), static_cast<UActorComponent*>(Locomotion.Get()) })
		{
			if (Later)
			{
				// Os alvos são deste quadro: quem os leva à pose vem depois.
				Later->AddTickPrerequisiteComponent(this);
			}
		}
	}
	return Character.IsValid() && Mesh.IsValid() && BodyControl.IsValid() && Reach.IsValid() && Locomotion.IsValid();
}

bool UHMClimbComponent::CanStart(const UHMLadderComponent* InLadder, bool& bOutFromTop) const
{
	using namespace HumanMotion::ClimbPrivate;

	if (!InLadder || !Character.IsValid() || IsClimbing() || !Character->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}
	const FHMLadderShape Candidate = InLadder->MakeShape();
	if (!Candidate.IsValid())
	{
		return false;
	}
	const FVector Feet = InLadder->GetFrame().InverseTransformPosition(Character->GetCharacterMovement()->GetActorFeetLocation());
	const auto IsNear = [this, &Feet](const FVector& Stand)
	{
		return FMath::Abs(Feet.Z - Stand.Z) < MaxApproachHeight && FVector::Dist2D(Feet, Stand) < MaxApproach;
	};
	if (InLadder->bCanDescend && IsNear(Candidate.TopStand))
	{
		bOutFromTop = true;
		return true;
	}
	if (InLadder->bCanAscend && IsNear(HumanMotion::Climb::GetBottomStand(Candidate, FHMClimberBody())))
	{
		bOutFromTop = false;
		return true;
	}
	return false;
}

bool UHMClimbComponent::Start(UHMLadderComponent* InLadder)
{
	using namespace HumanMotion::ClimbPrivate;

	bool bFromTop = false;
	if (!Resolve() || !CanStart(InLadder, bFromTop))
	{
		return false;
	}
	Report = FHMClimbReport();
	Report.bFromTop = bFromTop;
	Ladder = InLadder;
	Frame = InLadder->GetFrame();
	Shape = InLadder->MakeShape();
	Body = FHMClimberBody();
	Plan = HumanMotion::Climb::MakePlan(Shape, Body);
	MeasureFeet();
	if (Plan.Num() < 4 || !bSolesValid)
	{
		Report.Result = EHMClimbResult::Unsupported;
		return false;
	}

	// O corpo cabe no poço, do primeiro degrau ao último? Uma tampa fechada ou alguém no caminho aparecem aqui.
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FHMClimbPose* Highest = Plan.FindByPredicate([](const FHMClimbPose& Candidate) { return Candidate.bRest; });
	const auto GetCenter = [&](const FVector& PelvisAt) { return Frame.TransformPosition(FVector(PelvisAt.X, PelvisAt.Y, PelvisAt.Z - Body.PelvisHeight + HalfHeight + 3.0)); };
	const FVector Top = GetCenter(Highest->Pelvis);
	const FVector Bottom = GetCenter(Plan.Last().Pelvis);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(HMClimbRoom), false, GetOwner());
	const FCollisionShape Shrunk = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 2.0f, HalfHeight - 2.0f);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Top, Bottom, FQuat::Identity, Capsule->GetCollisionObjectType(), Shrunk, Query, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())))
	{
		UE_LOG(LogHumanMotion, Display, TEXT("Escada %s bloqueada por %s em %s."), *GetNameSafe(InLadder->GetOwner()), *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToCompactString());
		Report.Result = EHMClimbResult::Blocked;
		return false;
	}

	if (UHMInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UHMInteractionComponent>())
	{
		Interaction->Interrupt();
	}
	FHMPreciseMoveRequest Move;
	Move.Location = FVector2D(Frame.TransformPosition(bFromTop ? Shape.TopStand : HumanMotion::Climb::GetBottomStand(Shape, Body)));
	Move.Yaw = (Frame.GetRotation() * FQuat(FVector::UpVector, FMath::DegreesToRadians(bFromTop ? 90.0 : 180.0))).Rotator().Yaw;
	Move.LocationTolerance = 5.0;
	Move.YawTolerance = 8.0;
	Move.TimeLimit = ApproachTimeout;
	if (!Locomotion->MoveTo(Move))
	{
		Report.Result = EHMClimbResult::Blocked;
		return false;
	}
	State = EHMClimbState::Approaching;
	StateTime = 0.0f;
	HandErrorSum = FootErrorSum = 0.0;
	NumHandSamples = NumFootSamples = 0;
	SetComponentTickEnabled(true);
	OnStarted.Broadcast(Report);
	return true;
}

void UHMClimbComponent::SetInput(float InVertical, bool bInFast)
{
	Vertical = InVertical;
	bFast = bInFast;
}

void UHMClimbComponent::Abort()
{
	if (IsClimbing())
	{
		Finish(EHMClimbResult::Interrupted);
	}
}

FVector UHMClimbComponent::GetPelvisLocation() const
{
	return State == EHMClimbState::Climbing ? Frame.TransformPosition(Pelvis) : GetOwner()->GetActorLocation();
}

void UHMClimbComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	using namespace HumanMotion::ClimbPrivate;

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Resolve() || (IsClimbing() && !Ladder.IsValid()))
	{
		Finish(EHMClimbResult::Interrupted);
		return;
	}
	StateTime += DeltaTime;
	Report.Time += DeltaTime;
	if (State == EHMClimbState::Approaching)
	{
		if (Locomotion->IsMovingTo())
		{
			return;
		}
		const FHMPreciseMoveResult& Move = Locomotion->GetMoveToResult();
		if (Move.Outcome == EHMPreciseOutcome::Cancelled)
		{
			Finish(EHMClimbResult::Cancelled);
		}
		else if (Move.Residual.Size() > 14.0)
		{
			Finish(EHMClimbResult::Blocked);
		}
		else
		{
			BeginClimb();
		}
		return;
	}
	if (State != EHMClimbState::Climbing || DeltaTime <= 0.0f)
	{
		return;
	}
	MeasureContacts();
	Advance(DeltaTime);
	if (State == EHMClimbState::Climbing)
	{
		MoveCapsule(DeltaTime);
		ApplyPose();
	}
}

void UHMClimbComponent::MeasureFeet()
{
	bSolesValid = false;
	const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
	if (!Asset)
	{
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 FootBone = Skeleton.FindBoneIndex(Side == 0 ? TEXT("foot_l") : TEXT("foot_r"));
		const int32 BallBone = Skeleton.FindBoneIndex(Side == 0 ? TEXT("ball_l") : TEXT("ball_r"));
		if (FootBone == INDEX_NONE || BallBone == INDEX_NONE)
		{
			return;
		}
		const FTransform Foot = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, FootBone);
		const FTransform Ball = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, BallBone);
		const FVector Forward = (Ball.GetLocation() - Foot.GetLocation()).GetSafeNormal2D();
		// O chão debaixo da bola: a mesma sola do nó de pose.
		const FTransform Sole(FRotationMatrix::MakeFromXZ(Forward, FVector::UpVector).ToQuat(), FVector(Ball.GetLocation().X, Ball.GetLocation().Y, 0.0));
		SoleInFoot[Side] = Sole.GetRelativeTransform(Foot);
	}
	bSolesValid = true;
}

bool UHMClimbComponent::GetSole(int32 Side, FTransform& Out) const
{
	const FName Bone = Side == 0 ? TEXT("foot_l") : TEXT("foot_r");
	if (!bSolesValid || Mesh->GetBoneIndex(Bone) == INDEX_NONE)
	{
		return false;
	}
	Out = SoleInFoot[Side] * Mesh->GetBoneTransform(Bone);
	return true;
}

FHMClimbPose UHMClimbComponent::CapturePose(const FHMClimbPose& Model) const
{
	FHMClimbPose Captured = Model;
	Captured.Pelvis = Frame.InverseTransformPosition(Mesh->GetBoneLocation(TEXT("pelvis")));
	Captured.Pitch = 0.0;
	Captured.Yaw = Model.Yaw + FMath::FindDeltaAngleDegrees(Model.Yaw, Frame.InverseTransformVectorNoScale(Locomotion->GetBodyForward()).Rotation().Yaw);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FTransform Contact;
		FHMClimbLimb& Hand = Captured.Limbs[Side];
		if (Reach->GetContactTransform(Side == 0 ? EHMHand::Left : EHMHand::Right, EHMHandContact::Palm, Contact))
		{
			const FTransform Local = Contact.GetRelativeTransform(Frame);
			Hand.Location = Local.GetLocation();
			Hand.Rotation = Local.GetRotation();
			Hand.Grip = 0.0;
			Hand.bHeld = false;
		}
		FHMClimbLimb& Foot = Captured.Limbs[2 + Side];
		if (GetSole(Side, Contact))
		{
			const FTransform Local = Contact.GetRelativeTransform(Frame);
			Foot.Location = Local.GetLocation();
			Foot.Rotation = Local.GetRotation();
		}
	}
	return Captured;
}

void UHMClimbComponent::BeginClimb()
{
	using namespace HumanMotion::ClimbPrivate;

	const bool bDown = Report.bFromTop;
	Index = bDown ? 0 : Plan.Num() - 1;
	FHMClimbPose& First = Plan[Index];
	First = CapturePose(First);
	if (bDown)
	{
		// O segundo quadro do plano deixa os pés onde estavam no primeiro: agora são os pés de verdade.
		for (const EHMClimbLimb Foot : { EHMClimbLimb::LeftFoot, EHMClimbLimb::RightFoot })
		{
			Plan[1].Get(Foot) = First.Get(Foot);
		}
		Plan[2].Get(EHMClimbLimb::RightFoot) = First.Get(EHMClimbLimb::RightFoot);
	}
	Direction = bDown ? 1 : -1;
	Alpha = 0.0;
	Pose = First;
	Pelvis = First.Pelvis;
	PelvisVelocity = FVector::ZeroVector;
	State = EHMClimbState::Climbing;
	StateTime = 0.0f;

	Character->StopJumping();
	Character->GetCharacterMovement()->StopMovementImmediately();
	// Sem modo de movimento, ninguém além daqui move a cápsula, e a locomoção não procura chão para os pés.
	Character->GetCharacterMovement()->SetMovementMode(MOVE_None);
	if (UAnimInstance* Anim = BasePose ? Mesh->GetAnimInstance() : nullptr)
	{
		Montage = Anim->PlaySlotAnimationAsDynamicMontage(BasePose, SlotName, BlendIn, BlendOut, 1.0f, 10000);
	}
	for (int32 Part = 0; Part < UE_ARRAY_COUNT(Regions); ++Part)
	{
		FHMBodyControlRequest Request;
		Request.Region = Regions[Part];
		// A coluna contém os braços e a cabeça: um segundo dono dela esperaria por eles para sempre. Como soma, os três convivem.
		Request.Mode = Regions[Part] == EHMBodyRegion::Spine ? EHMBodyControlMode::Additive : EHMBodyControlMode::Override;
		Request.Priority = BodyPriority;
		Request.BlendInTime = BlendIn;
		Request.BlendOutTime = BlendOut;
		Request.Requester = this;
		Request.Label = TEXT("Escada");
		BodyControl->RequestControl(Request, Handles[Part]);
	}
	for (bool& bHeld : bGivenHeld)
	{
		bHeld = false;
	}
	ApplyPose();
}

void UHMClimbComponent::Advance(float DeltaTime)
{
	if (Direction == 0)
	{
		const int32 Wanted = Vertical < -0.35f ? 1 : Vertical > 0.35f ? -1 : 0;
		if (Wanted == 0)
		{
			return;
		}
		Direction = Wanted;
		Alpha = 0.0;
	}
	const auto GetDuration = [this]() { return Direction > 0 ? Plan[Index + 1].Duration : Plan[Index].Duration / FMath::Max(0.2f, AscendRate); };
	// O corpo espera a cápsula: alguém no caminho para os dois.
	const FVector Wanted = Frame.TransformPosition(Pelvis);
	const double Lag = FVector::Dist2D(Character->GetActorLocation(), Wanted);
	if (Lag > HumanMotion::ClimbPrivate::CapsuleSlack)
	{
		Report.BlockedTime += DeltaTime;
		if (Report.BlockedTime > HumanMotion::ClimbPrivate::BlockedTimeout)
		{
			UE_LOG(LogHumanMotion, Warning, TEXT("Escada: a cápsula ficou %.0f cm atrás do corpo por %.1f s."), Lag, Report.BlockedTime);
			Finish(EHMClimbResult::Blocked);
		}
		return;
	}
	Alpha += DeltaTime * (bFast ? FastRate : 1.0f) / GetDuration();
	while (Alpha >= 1.0)
	{
		const double Extra = (Alpha - 1.0) * GetDuration();
		Index += Direction;
		if (Plan[Index].bRest)
		{
			++Report.NumSteps;
		}
		if (!Plan.IsValidIndex(Index + Direction))
		{
			Pose = Plan[Index];
			Report.bToTop = Direction < 0;
			ApplyPose();
			Finish(EHMClimbResult::Completed);
			return;
		}
		if (Plan[Index].bRest)
		{
			const int32 Next = Vertical < -0.35f ? 1 : Vertical > 0.35f ? -1 : 0;
			Direction = Next;
			if (Next == 0)
			{
				Alpha = 0.0;
				break;
			}
		}
		Alpha = Extra / GetDuration();
	}
	Pose = Direction == 0 ? Plan[Index] : HumanMotion::Climb::Blend(Plan[Index], Plan[Index + Direction], Alpha, Direction > 0);
}

void UHMClimbComponent::MoveCapsule(float DeltaTime)
{
	using namespace HumanMotion::ClimbPrivate;

	// Mola criticamente amortecida: as poses mudam de velocidade nas junções, o corpo não.
	const double Omega = 2.0 * UE_DOUBLE_PI * PelvisFrequency;
	const double Decay = FMath::Exp(-Omega * DeltaTime);
	const FVector Error = Pelvis - Pose.Pelvis;
	const FVector Carry = (PelvisVelocity + Error * Omega) * DeltaTime;
	Pelvis = Pose.Pelvis + (Error + Carry) * Decay;
	PelvisVelocity = (PelvisVelocity - Carry * Omega) * Decay;

	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const double Radius = Capsule->GetScaledCapsuleRadius();
	const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	double Feet = FMath::Max(Pelvis.Z - Body.PelvisHeight, Shape.BottomFloor + 2.5);
	const bool bOutside = Pelvis.X + Radius <= Shape.EdgeOuter;
	const bool bInside = Pelvis.X - Radius >= FMath::Max(Shape.EdgeInner, Shape.WallX);
	if (Shape.bEdge && !bInside)
	{
		// Por cima da mureta a cápsula passa inteira, com as pernas que ela representa encolhidas.
		Feet = FMath::Max(Feet, bOutside ? Shape.TopStand.Z + 2.5 : Shape.EdgeTop + 2.0);
	}
	const FVector Now = Frame.InverseTransformPosition(Character->GetActorLocation());
	const double Height = FMath::FInterpConstantTo(Now.Z, Feet + HalfHeight, DeltaTime, CapsuleLiftSpeed);
	const FQuat Facing = Frame.GetRotation() * FQuat(FVector::UpVector, FMath::DegreesToRadians(Pose.Yaw));
	const FQuat Upright = FRotator(0.0, Facing.Rotator().Yaw, 0.0).Quaternion();
	// Subindo, primeiro a altura; descendo, primeiro o lugar.
	FHitResult Hit;
	const FVector Vertically = Frame.TransformPosition(FVector(Now.X, Now.Y, Height));
	const FVector Goal = Frame.TransformPosition(FVector(Pelvis.X, Pelvis.Y, Height));
	if (Height >= Now.Z)
	{
		Character->SetActorLocationAndRotation(Vertically, Upright, true, &Hit);
	}
	else
	{
		Character->SetActorLocationAndRotation(Frame.TransformPosition(FVector(Pelvis.X, Pelvis.Y, Now.Z)), Upright, true, &Hit);
	}
	Character->SetActorLocationAndRotation(Goal, Upright, true, &Hit);
	if (Hit.bBlockingHit)
	{
		UE_LOG(LogHumanMotion, Verbose, TEXT("Escada: %s no caminho da cápsula em %s."), *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToCompactString());
	}
	int32 NumHeld = 0;
	for (const FHMClimbLimb& Limb : Pose.Limbs)
	{
		NumHeld += Limb.bHeld ? 1 : 0;
	}
	Report.NumLooseFrames += NumHeld < 2 ? 1 : 0;
}

void UHMClimbComponent::ApplyPose()
{
	using namespace HumanMotion::ClimbPrivate;

	const FQuat Facing = Frame.GetRotation() * FQuat(FVector::UpVector, FMath::DegreesToRadians(Pose.Yaw));
	// A direção dos cotovelos e joelhos é lida a partir da frente que o corpo tem na animação, que pode não ser a do plano.
	const FQuat ToBody = FRotationMatrix::MakeFromXZ(Locomotion->GetBodyForward().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector), FVector::UpVector).ToQuat().Inverse() * Facing;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const double Outward = Side == 0 ? -1.0 : 1.0;
		const FHMClimbLimb& Hand = Pose.Limbs[Side];
		const FTransform HandWorld = FTransform(Hand.Rotation, Hand.Location) * Frame;
		FHMBodyControlTarget Arm;
		if (Reach->MakeHandTarget(Side == 0 ? EHMHand::Left : EHMHand::Right, EHMHandContact::Palm, HandWorld, Arm))
		{
			Arm.ElbowDirection = ToBody.RotateVector(FVector(-0.25, 0.55 * Outward, -0.8));
			Arm.FingerCurl = static_cast<float>(FMath::Clamp(Hand.Grip, 0.0, 1.0));
			BodyControl->SetControlTarget(Handles[LeftHandPart + Side], Arm);
		}
		const FHMClimbLimb& Foot = Pose.Limbs[2 + Side];
		const FTransform FootWorld = FTransform(Foot.Rotation, Foot.Location) * Frame;
		FHMBodyControlTarget Leg;
		Leg.bUseEffector = true;
		Leg.bWorldSpace = true;
		Leg.EffectorLocation = FootWorld.GetLocation();
		Leg.bUseEffectorRotation = true;
		Leg.EffectorRotation = FootWorld.Rotator();
		Leg.ElbowDirection = ToBody.RotateVector(FVector(0.85, 0.45 * Outward, 0.25));
		BodyControl->SetControlTarget(Handles[LeftFootPart + Side], Leg);
		GivenTargets[Side] = HandWorld;
		GivenTargets[2 + Side] = FootWorld;
		bGivenHeld[Side] = Hand.bHeld;
		bGivenHeld[2 + Side] = Foot.bHeld;
	}

	FHMBodyControlTarget Hips;
	Hips.bWorldSpace = true;
	Hips.bUsePelvisLocation = true;
	Hips.PelvisLocation = Frame.TransformPosition(Pelvis);
	Hips.BodyFacing = Facing.GetForwardVector();
	BodyControl->SetControlTarget(Handles[PelvisPart], Hips);

	FHMBodyControlTarget Trunk;
	Trunk.TrunkTurn = FVector(0.0, Pose.Pitch, 0.0);
	BodyControl->SetControlTarget(Handles[SpinePart], Trunk);

	// O olhar vai para onde se está indo: os próximos degraus, e a mureta ao entrar.
	FHMBodyControlTarget Gaze;
	Gaze.bUseGaze = true;
	Gaze.bWorldSpace = true;
	const double Drop = Direction > 0 ? -70.0 : Direction < 0 ? 95.0 : 35.0;
	Gaze.GazeLocation = Frame.TransformPosition(Pose.bRest ? FVector(0.0, 12.0, Pelvis.Z + Drop) : FMath::Lerp(Pose.Limbs[0].Location, Pose.Limbs[1].Location, 0.5));
	Gaze.GazeLimits = FVector(55.0, 30.0, 40.0);
	BodyControl->SetControlTarget(Handles[HeadPart], Gaze);
}

void UHMClimbComponent::MeasureContacts()
{
	// A pose que está na malha é a do quadro anterior, e os alvos guardados também.
	if (StateTime < HumanMotion::ClimbPrivate::BlendIn + 0.05f)
	{
		return;
	}
	for (int32 Limb = 0; Limb < 4; ++Limb)
	{
		FTransform Contact;
		const bool bHand = Limb < 2;
		const bool bFound = bHand ? Reach->GetContactTransform(Limb == 0 ? EHMHand::Left : EHMHand::Right, EHMHandContact::Palm, Contact) : GetSole(Limb - 2, Contact);
		if (!bGivenHeld[Limb] || !bFound)
		{
			continue;
		}
		const double Error = FVector::Dist(Contact.GetLocation(), GivenTargets[Limb].GetLocation());
		double& Sum = bHand ? HandErrorSum : FootErrorSum;
		int32& Num = bHand ? NumHandSamples : NumFootSamples;
		float& Mean = bHand ? Report.MeanHandError : Report.MeanFootError;
		float& Max = bHand ? Report.MaxHandError : Report.MaxFootError;
		Sum += Error;
		++Num;
		Mean = static_cast<float>(Sum / Num);
		Max = FMath::Max(Max, static_cast<float>(Error));
		// Contato que se perde é defeito do plano ou da pose: o registro diz em que ponto dela.
		if (Error > HumanMotion::ClimbPrivate::LostContact)
		{
			UE_LOG(LogHumanMotion, Verbose, TEXT("Escada: membro %d a %.1f cm do apoio, pose %d de %d, fração %.2f, alvo %s, quadril %s (pedido %s), ombro %s."), Limb, Error, Index, Plan.Num(), Alpha,
				*Frame.InverseTransformPosition(GivenTargets[Limb].GetLocation()).ToCompactString(), *Frame.InverseTransformPosition(Mesh->GetBoneLocation(TEXT("pelvis"))).ToCompactString(),
				*Pelvis.ToCompactString(), *Frame.InverseTransformPosition(Mesh->GetBoneLocation(Limb % 2 == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r"))).ToCompactString());
		}
	}
}

void UHMClimbComponent::Finish(EHMClimbResult Result)
{
	using namespace HumanMotion::ClimbPrivate;

	const EHMClimbState Previous = State;
	State = EHMClimbState::Idle;
	Direction = 0;
	Vertical = 0.0f;
	SetComponentTickEnabled(false);
	Report.Result = Result;
	if (Previous == EHMClimbState::Idle || !Character.IsValid())
	{
		return;
	}
	if (Previous == EHMClimbState::Approaching && Locomotion.IsValid())
	{
		Locomotion->CancelMoveTo();
	}
	if (Previous == EHMClimbState::Climbing)
	{
		if (BodyControl.IsValid())
		{
			BodyControl->ReleaseAllFrom(this);
		}
		UAnimInstance* Anim = Mesh.IsValid() ? Mesh->GetAnimInstance() : nullptr;
		if (Anim && Montage.IsValid())
		{
			Anim->Montage_Stop(BlendOut, Montage.Get());
		}
		Character->GetCharacterMovement()->SetMovementMode(Result == EHMClimbResult::Completed ? MOVE_Walking : MOVE_Falling);
	}
	UE_LOG(LogHumanMotion, Display, TEXT("Escada: %s em %.1f s, %d degraus. Mãos %.2f cm (máx. %.2f), pés %.2f cm (máx. %.2f)."), *UEnum::GetValueAsString(Result), Report.Time,
		Report.NumSteps, Report.MeanHandError, Report.MaxHandError, Report.MeanFootError, Report.MaxFootError);
	OnFinished.Broadcast(Report);
}
