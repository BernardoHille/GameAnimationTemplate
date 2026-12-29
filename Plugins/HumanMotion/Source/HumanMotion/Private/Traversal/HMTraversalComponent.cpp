// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Traversal/HMTraversalComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HumanMotionLog.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "MotionWarpingComponent.h"

UHMTraversalComponent::UHMTraversalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UHMTraversalComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreCollision();
	Super::EndPlay(EndPlayReason);
}

FHMObstacle UHMTraversalComponent::Look(FVector Direction) const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	FHMObstacle Obstacle;
	if (!Character || !GetWorld())
	{
		return Obstacle;
	}
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FVector Facing = Direction.IsNearlyZero() ? Character->GetActorForwardVector() : Direction;
	Obstacle = HumanMotion::Traversal::Measure(*GetWorld(), Character, Character->GetCharacterMovement()->GetActorFeetLocation(), Facing, Capsule->GetScaledCapsuleRadius(),
		Capsule->GetScaledCapsuleHalfHeight(), Limits);
	if (Obstacle.IsUsable() && !Choose(Obstacle, static_cast<float>(Character->GetVelocity().Size2D())))
	{
		Obstacle.Refusal = EHMTraversalRefusal::NoAnimation;
	}
	return Obstacle;
}

const FHMTraversalAnimation* UHMTraversalComponent::Choose(const FHMObstacle& Obstacle, float Speed) const
{
	const FHMTraversalAnimation* Best = nullptr;
	double BestScore = UE_DOUBLE_BIG_NUMBER;
	for (const FHMTraversalAnimation& Animation : Set ? Set->Animations : TArray<FHMTraversalAnimation>())
	{
		const auto IsIn = [](const FVector2D& Range, double Value) { return Value >= Range.X && Value <= Range.Y; };
		if (!Animation.Montage || Animation.Kind != Obstacle.Kind || !IsIn(Animation.Height, Obstacle.Height) || !IsIn(Animation.Speed, Speed)
			|| Animation.Clearance > Obstacle.Headroom || (Obstacle.Kind != EHMTraversalKind::Mantle && !IsIn(Animation.Depth, Obstacle.Depth)))
		{
			continue;
		}
		// Serve a mais de uma: a que foi feita para uma altura mais parecida.
		const double Score = FMath::Abs(0.5 * (Animation.Height.X + Animation.Height.Y) - Obstacle.Height);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = &Animation;
		}
	}
	return Best;
}

void UHMTraversalComponent::SetWarpTargets(UMotionWarpingComponent& Warping, const FHMTraversalAnimation& Animation) const
{
	const FHMObstacle& Obstacle = Report.Obstacle;
	const FRotator Facing = Obstacle.Direction.Rotation();
	// Quanto a raiz da animação já passou da borda quando a janela do alvo termina.
	const auto GetDistance = [this, &Animation](FName Target)
	{
		TArray<FMotionWarpingWindowData> Windows;
		UMotionWarpingUtilities::GetMotionWarpingWindowsForWarpTargetFromAnimation(Animation.Montage, Target, Windows);
		float Value = 0.0f;
		if (!Windows.IsEmpty())
		{
			Value = Animation.Montage->EvaluateCurveData(Set->LedgeDistanceCurve, FAnimExtractContext(static_cast<double>(Windows.Last().EndTime)));
		}
		return static_cast<double>(Value);
	};
	Warping.AddOrUpdateWarpTargetFromLocationAndRotation(Set->FrontLedgeTarget, Obstacle.FrontLedge, Facing);
	if (Obstacle.Kind == EHMTraversalKind::Mantle)
	{
		return;
	}
	Warping.AddOrUpdateWarpTargetFromLocationAndRotation(Set->BackLedgeTarget, Obstacle.BackLedge + Obstacle.Direction * GetDistance(Set->BackLedgeTarget), Facing);
	if (Obstacle.Kind == EHMTraversalKind::Hurdle)
	{
		const FVector Floor = Obstacle.BackLedge + Obstacle.Direction * GetDistance(Set->BackFloorTarget);
		Warping.AddOrUpdateWarpTargetFromLocationAndRotation(Set->BackFloorTarget, FVector(Floor.X, Floor.Y, Obstacle.Landing.Z), Facing);
	}
}

bool UHMTraversalComponent::TryTraverse(FVector Direction)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	UMotionWarpingComponent* Warping = Character ? Character->FindComponentByClass<UMotionWarpingComponent>() : nullptr;
	Report = FHMTraversalReport();
	if (!Set || !Anim || !Warping || IsTraversing() || !Character->GetCharacterMovement()->IsMovingOnGround() || Character->IsPlayingRootMotion())
	{
		Report.Obstacle.Refusal = EHMTraversalRefusal::Busy;
		return false;
	}
	Report.Obstacle = Look(Direction);
	const FHMTraversalAnimation* Animation = Report.Obstacle.IsUsable() ? Choose(Report.Obstacle, static_cast<float>(Character->GetVelocity().Size2D())) : nullptr;
	if (!Animation)
	{
		return false;
	}
	if (UHMInteractionComponent* Interaction = Character->FindComponentByClass<UHMInteractionComponent>())
	{
		Interaction->Interrupt();
	}
	if (UHMLocomotionComponent* Locomotion = Character->FindComponentByClass<UHMLocomotionComponent>())
	{
		Locomotion->CancelMoveTo(true);
	}
	Character->UnCrouch();
	Report.Animation = Animation->Montage->GetFName();
	SetWarpTargets(*Warping, *Animation);
	if (Anim->Montage_Play(Animation->Montage, Animation->PlayRate) <= 0.0f)
	{
		Report.Obstacle.Refusal = EHMTraversalRefusal::NoAnimation;
		return false;
	}
	Montage = Animation->Montage;
	FOnMontageBlendingOutStarted BlendingOut;
	BlendingOut.BindUObject(this, &UHMTraversalComponent::HandleBlendingOut);
	Anim->Montage_SetBlendingOutDelegate(BlendingOut, Animation->Montage);
	// Voando, o movimento de raiz também leva o corpo para cima.
	Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	IgnoreObstacles();
	SetComponentTickEnabled(true);
	UE_LOG(LogHumanMotion, Display, TEXT("Travessia: %s. Altura %.0f, espessura %.0f, vão %.0f, distância %.0f cm."), *Report.Animation.ToString(), Report.Obstacle.Height,
		Report.Obstacle.Depth, Report.Obstacle.Headroom, Report.Obstacle.Distance);
	OnStarted.Broadcast(Report);
	return true;
}

void UHMTraversalComponent::IgnoreObstacles()
{
	const ACharacter* Character = CastChecked<ACharacter>(GetOwner());
	UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FHMObstacle& Obstacle = Report.Obstacle;
	const double Radius = Capsule->GetScaledCapsuleRadius();
	// Do lugar de onde se sai ao pouso, do topo do obstáculo até onde a cabeça da cápsula em pé chegaria.
	const FVector Start = Obstacle.FrontLedge - Obstacle.Direction * (Radius + 4.0);
	const FVector End = Obstacle.BackLedge + Obstacle.Direction * (Radius + 4.0);
	const double Height = Obstacle.Height + 2.0 * Capsule->GetScaledCapsuleHalfHeight() + 12.0;
	const FVector Center = 0.5 * (Start + End) + FVector::UpVector * (0.5 * Height - Obstacle.Height + 6.0);
	const FCollisionShape Box = FCollisionShape::MakeBox(FVector(0.5 * FVector::Dist2D(Start, End), Radius + 2.0, 0.5 * Height - 8.0));
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByChannel(Overlaps, Center, Obstacle.Direction.ToOrientationQuat(), Capsule->GetCollisionObjectType(), Box,
		FCollisionQueryParams(SCENE_QUERY_STAT(HMTraversalIgnore), false, Character), FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Component = Overlap.GetComponent();
		// Outros personagens continuam a ser obstáculo.
		if (Component && Overlap.bBlockingHit && Component->GetCollisionObjectType() != ECC_Pawn && !Capsule->GetMoveIgnoreComponents().Contains(Component))
		{
			Capsule->IgnoreComponentWhenMoving(Component, true);
			IgnoredComponents.Add(Component);
		}
	}
}

void UHMTraversalComponent::RestoreCollision()
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr)
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& Component : IgnoredComponents)
		{
			if (Component.IsValid())
			{
				Capsule->IgnoreComponentWhenMoving(Component.Get(), false);
			}
		}
	}
	IgnoredComponents.Reset();
}

void UHMTraversalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Montage.IsValid() || !Character)
	{
		SetComponentTickEnabled(false);
		return;
	}
	Report.Time += DeltaTime;
	const FHMObstacle& Obstacle = Report.Obstacle;
	const double Along = (Character->GetActorLocation() - Obstacle.FrontLedge) | Obstacle.Direction;
	if (const UHMReachComponent* Reach = Character->FindComponentByClass<UHMReachComponent>())
	{
		for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
		{
			FTransform Palm;
			if (Reach->GetContactTransform(Hand, EHMHandContact::Palm, Palm))
			{
				const FVector Local = Palm.GetLocation() - Obstacle.FrontLedge;
				const double Outside = FMath::Max3(0.0, -(Local | Obstacle.Direction), (Local | Obstacle.Direction) - Obstacle.Depth);
				Report.HandDistance = FMath::Min(Report.HandDistance, static_cast<float>(FVector2D(Outside, Local.Z).Size()));
			}
		}
	}
	if (Along > -20.0 && Along < Obstacle.Depth + 20.0 && Character->GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		// O osso da cabeça fica na base do crânio: o topo está uns 17 cm acima.
		const double Crown = Character->GetMesh()->GetBoneLocation(TEXT("head")).Z + 17.0;
		Report.HeadClearance = FMath::Min(Report.HeadClearance, static_cast<float>(Obstacle.FrontLedge.Z + Obstacle.Headroom - Crown));
	}
}

void UHMTraversalComponent::HandleBlendingOut(UAnimMontage* Ended, bool bInterrupted)
{
	if (Ended != Montage.Get())
	{
		return;
	}
	Montage.Reset();
	RestoreCollision();
	SetComponentTickEnabled(false);
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character)
	{
		return;
	}
	const FVector Feet = Character->GetCharacterMovement()->GetActorFeetLocation();
	const double Past = (Feet - Report.Obstacle.BackLedge) | Report.Obstacle.Direction;
	Report.bCompleted = Report.Obstacle.Kind == EHMTraversalKind::Mantle ? Feet.Z > Report.Obstacle.FrontLedge.Z - 15.0 : Past > 0.0;
	Report.LandingError = static_cast<float>(FMath::Abs(Feet.Z - Report.Obstacle.Landing.Z));
	Character->GetCharacterMovement()->SetMovementMode(Report.Obstacle.Kind == EHMTraversalKind::Vault || !Report.bCompleted ? MOVE_Falling : MOVE_Walking);
	UE_LOG(LogHumanMotion, Display, TEXT("Travessia %s em %.2f s. Pouso a %.1f cm do piso, mão a %.1f cm da borda, folga da cabeça %.0f cm."),
		Report.bCompleted ? TEXT("concluída") : TEXT("interrompida"), Report.Time, Report.LandingError, Report.HandDistance, Report.HeadClearance);
	OnFinished.Broadcast(Report);
}
