// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMSpatialAwarenessComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Interaction/HMInteractionSubsystem.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMSpatialAwarenessComponent)

UHMSpatialAwarenessComponent::UHMSpatialAwarenessComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UHMSpatialAwarenessComponent::BeginPlay()
{
	Super::BeginPlay();
	// Números seguidos, como os de personagens criados juntos, caem longe uns dos outros nesta sequência.
	constexpr double GoldenRatio = 0.6180339887498949;
	Clock.Reset(FMath::Frac(GetUniqueID() * GoldenRatio));
	SetComponentTickEnabled(bPerceptionEnabled);
}

void UHMSpatialAwarenessComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetComponentTickEnabled(false);
	Perception.Reset();
	Super::EndPlay(EndPlayReason);
}

void UHMSpatialAwarenessComponent::SetProfile(const UHMReachProfile* NewProfile)
{
	if (Profile == NewProfile)
	{
		return;
	}
	Profile = NewProfile;
	HumanMotion::Reach::FHandChoice Choice = Perception.GetHandChoice();
	Choice.Dominant = GetProfile().DominantHand;
	Choice.Bias = GetProfile().DominantBias;
	Perception.SetHandChoice(Choice);
	Perception.ExpireReach();
}

void UHMSpatialAwarenessComponent::SetLimits(const FHMReachLimits& NewLimits)
{
	if (!Limits || !FHMReachLimits::StaticStruct()->CompareScriptStruct(&Limits.GetValue(), &NewLimits, PPF_None))
	{
		Limits = NewLimits;
		Perception.ExpireReach();
	}
}

void UHMSpatialAwarenessComponent::SetBody(const FHMBodyGeometry& Body, const FVector& Forward)
{
	Perception.SetBody(Body);
	BodyForward = Forward.ContainsNaN() ? FVector::ZeroVector : Forward.GetSafeNormal2D();
}

void UHMSpatialAwarenessComponent::SetApproachMode(EHMApproachMode NewMode)
{
	Mode = NewMode;
}

void UHMSpatialAwarenessComponent::SetPerceptionEnabled(bool bNewEnabled)
{
	if (bPerceptionEnabled == bNewEnabled)
	{
		return;
	}
	bPerceptionEnabled = bNewEnabled;
	if (!HasBegunPlay())
	{
		// O BeginPlay liga o tick, se for o caso.
		return;
	}
	SetComponentTickEnabled(bNewEnabled);
	const FHMInteractionPointRef Previous = Perception.GetSelected();
	Perception.Reset();
	Stats.UpdatesPerSecond = 0.0f;
	RateWindow = 0.0;
	UpdatesInWindow = 0;
	if (Previous.IsSet())
	{
		OnSelectionChanged.Broadcast(Previous, FHMInteractionPointRef());
	}
}

void UHMSpatialAwarenessComponent::RequestRefresh()
{
	Perception.ExpireSight();
	Clock.RequestNow();
}

const FHMInteractionCandidate* UHMSpatialAwarenessComponent::FindCandidate(const FHMInteractionPointRef& Ref) const
{
	// Duas referências a objetos destruídos são iguais entre si, mesmo de objetos diferentes.
	return Ref.Target.IsValid() ? Perception.GetCandidates().FindByPredicate([&Ref](const FHMInteractionCandidate& Entry) { return Entry.Ref == Ref; }) : nullptr;
}

void UHMSpatialAwarenessComponent::SetRecordQueries(bool bNewRecord)
{
	bRecordQueries = bNewRecord;
	if (!bNewRecord)
	{
		QueryRecords.Empty();
	}
}

const UHMReachProfile& UHMSpatialAwarenessComponent::GetProfile() const
{
	return Profile ? *Profile : *GetDefault<UHMReachProfile>();
}

FTransform UHMSpatialAwarenessComponent::GetBodyFrame() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FTransform::Identity;
	}
	FVector Feet = Owner->GetActorLocation();
	const ACharacter* Character = Cast<ACharacter>(Owner);
	if (const UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr)
	{
		Feet = Capsule->GetComponentLocation() - FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight());
	}
	const double Yaw = BodyForward.IsZero() ? Owner->GetActorRotation().Yaw : BodyForward.Rotation().Yaw;
	return FTransform(FRotator(0.0, Yaw, 0.0), Feet);
}

FHMSpatialQueries UHMSpatialAwarenessComponent::MakeQueries(ECollisionChannel Channel, int32 Budget) const
{
	TArray<const AActor*, TInlineAllocator<8>> Ignored;
	if (const AActor* Owner = GetOwner())
	{
		Ignored.Add(Owner);
	}
	// O que está preso ao que está preso também: um acessório na arma que a mão segura.
	for (int32 Index = 0; Index < Ignored.Num(); ++Index)
	{
		const AActor* Current = Ignored[Index];
		Current->ForEachAttachedActors([&Ignored](AActor* Attached)
		{
			Ignored.AddUnique(Attached);
			return true;
		});
	}
	return FHMSpatialQueries(*GetWorld(), Ignored, Channel, Budget);
}

FVector UHMSpatialAwarenessComponent::GetEyes(const FTransform& Frame) const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	double Height = Frame.GetLocation().Z + Perception.GetBody().Head.Z;
	if (Pawn)
	{
		// A do pawn desce quando ele se agacha; a do corpo é a certa em quem é menor que o padrão da classe. A mais baixa vale nos dois casos.
		Height = FMath::Min(Height, Pawn->GetPawnViewLocation().Z);
	}
	return FVector(Frame.GetLocation().X, Frame.GetLocation().Y, Height);
}

bool UHMSpatialAwarenessComponent::HasLostTarget() const
{
	for (const FHMInteractionCandidate& Candidate : Perception.GetCandidates())
	{
		const UHMInteractionTargetComponent* Target = Candidate.Ref.Target.Get();
		if (!Target || !Target->IsRegistered())
		{
			return true;
		}
	}
	return false;
}

void UHMSpatialAwarenessComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	RateWindow += DeltaTime;
	if (RateWindow >= 1.0)
	{
		Stats.UpdatesPerSecond = static_cast<float>(UpdatesInWindow / RateWindow);
		RateWindow = 0.0;
		UpdatesInWindow = 0;
	}

	const UHMInteractionSubsystem* Subsystem = UWorld::GetSubsystem<UHMInteractionSubsystem>(GetWorld());
	if (Subsystem && Subsystem->GetRevision() != SeenRevision)
	{
		// Um alvo que chega espera a vez; um candidato que se foi sai já, para ninguém continuar a mostrá-lo.
		SeenRevision = Subsystem->GetRevision();
		if (HasLostTarget())
		{
			Clock.RequestNow();
		}
	}

	const FHMTargetScoring& Scoring = GetProfile().Scoring;
	double Elapsed = 0.0;
	if (Clock.Advance(DeltaTime, bInteracting ? Scoring.ActiveRate : Perception.GetCandidates().IsEmpty() ? Scoring.IdleRate : Scoring.NearRate, Elapsed))
	{
		UpdatePerception(Elapsed);
	}
}

void UHMSpatialAwarenessComponent::CopyPoints(const FTransform& Frame, float Radius)
{
	Points.Reset();
	const AActor* Owner = GetOwner();
	const UHMInteractionSubsystem* Subsystem = UWorld::GetSubsystem<UHMInteractionSubsystem>(GetWorld());
	const FHMBodyGeometry& Body = Perception.GetBody();
	if (!Subsystem || !Owner || !Body.bValid)
	{
		return;
	}
	// O raio vale no plano: a esfera precisa conter o cilindro de uma altura do corpo para cada lado que a percepção aceita.
	Subsystem->FindNear(Frame.GetLocation() + FVector(0.0, 0.0, Body.Height * 0.5), static_cast<float>(FMath::Sqrt(FMath::Square(Radius) + FMath::Square(Body.Height))), NearTargets);
	for (UHMInteractionTargetComponent* Target : NearTargets)
	{
		if (Target->GetOwner() == Owner)
		{
			// Um personagem pode ser alvo dos outros, não de si mesmo.
			continue;
		}
		for (const FHMInteractionPoint& Point : Target->Points)
		{
			HumanMotion::Perception::FPoint Copy;
			// De dois pontos com o mesmo nome, só o primeiro existe para quem procura.
			if (Point.Id.IsNone() || Target->FindPoint(Point.Id) != &Point || !Target->GetPointState(Point.Id, Copy.State))
			{
				continue;
			}
			Copy.Ref.Target = Target;
			Copy.Ref.Point = Point.Id;
			Copy.bReserved = Target->IsReservedByOther(Point.Id, Owner);
			Copy.bAllowed = Point.RequiredTag.IsNone() || Owner->ActorHasTag(Point.RequiredTag);
			Points.Add(Copy);
		}
	}
	NearTargets.Reset();
}

void UHMSpatialAwarenessComponent::UpdatePerception(double Elapsed)
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::Perception);

	const AActor* Owner = GetOwner();
	if (!Owner || !GetWorld())
	{
		return;
	}
	const UHMReachProfile& Current = GetProfile();

	HumanMotion::Perception::FView View;
	View.Body = GetBodyFrame();
	const FVector Eyes = GetEyes(View.Body);
	FRotator CameraRotation = FRotator::ZeroRotator;
	const APawn* Pawn = Cast<APawn>(Owner);
	if (const APlayerController* Player = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr)
	{
		Player->GetPlayerViewPoint(View.CameraLocation, CameraRotation);
	}
	else
	{
		// Só a direção: a posição, para um ator que não é um peão, seria a da raiz dele, no chão.
		Owner->GetActorEyesViewPoint(View.CameraLocation, CameraRotation);
		View.CameraLocation = Eyes;
	}
	View.CameraDirection = CameraRotation.Vector();

	HumanMotion::Perception::FSettings Settings;
	Settings.Scoring = &Current.Scoring;
	Settings.Limits = Limits ? &*Limits : &Current.Limits;
	Settings.Approach = &Current.Approach;
	Settings.Mode = Mode;

	CopyPoints(View.Body, Current.Scoring.Radius);
	FHMSpatialQueries Queries = MakeQueries(SightChannel, Current.Scoring.MaxQueries);
	if (bRecordQueries)
	{
		QueryRecords.Reset();
		Queries.Records = &QueryRecords;
	}
	const FHMInteractionPointRef Previous = Perception.GetSelected();
	Perception.Update(Points, View, Settings, Elapsed, [&Queries, &Eyes](const HumanMotion::Perception::FPoint& Point)
	{
		const UHMInteractionTargetComponent* Target = Point.Ref.Target.Get();
		return Queries.IsVisible(Eyes, Point.State.World.GetLocation(), Point.State.MakeGoal().Normal, Target ? Target->GetOwner() : nullptr);
	});

	++UpdatesInWindow;
	++Stats.TotalUpdates;
	Stats.Queries = Queries.GetNumQueries();
	Stats.TotalQueries += Stats.Queries;
	Stats.Solves = Perception.GetNumSolved();
	Stats.UpdateTime = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles));

	const FHMInteractionPointRef Selected = Perception.GetSelected();
	if (!(Previous == Selected))
	{
		OnSelectionChanged.Broadcast(Previous, Selected);
	}
}
