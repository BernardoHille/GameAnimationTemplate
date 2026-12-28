// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMInteractionTargetComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Interaction/HMInteractionSubsystem.h"

#if WITH_EDITOR
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMInteractionTargetComponent)

namespace HumanMotion::InteractionTargetPrivate
{
	/** Sem mudança de lugar por mais que isto, o objeto está parado, e a última velocidade medida não vale mais. s. */
	constexpr double MotionLifetime = 0.1;
	/** Mais rápido que isto é um teleporte, e não um movimento. cm/s. */
	constexpr double TeleportSpeed = 5000.0;
}

UHMInteractionTargetComponent::UHMInteractionTargetComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// Só os componentes desenhados recebem OnUpdateTransform sem pedir; sem isto, a velocidade medida seria sempre zero.
	bWantsOnUpdateTransform = true;
	Points.AddDefaulted();
}

void UHMInteractionTargetComponent::OnRegister()
{
	Super::OnRegister();
	Motion = FMotion();
	if (UHMInteractionSubsystem* Subsystem = UWorld::GetSubsystem<UHMInteractionSubsystem>(GetWorld()))
	{
		Subsystem->Register(*this);
	}
}

void UHMInteractionTargetComponent::OnUnregister()
{
	if (UHMInteractionSubsystem* Subsystem = UWorld::GetSubsystem<UHMInteractionSubsystem>(GetWorld()))
	{
		Subsystem->Unregister(*this);
	}
	Reservations.Reset();
	Super::OnUnregister();
}

void UHMInteractionTargetComponent::OnUpdateTransform(EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport)
{
	using namespace HumanMotion::InteractionTargetPrivate;

	Super::OnUpdateTransform(UpdateTransformFlags, Teleport);

	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const FTransform Current = GetComponentTransform();
	const double Elapsed = Now - Motion.PreviousTime;
	if (Motion.PreviousTime >= 0.0 && Elapsed <= UE_KINDA_SMALL_NUMBER)
	{
		// Mais de uma mudança no mesmo quadro: vale a primeira, a não ser que o objeto tenha sido posto noutro lugar. Sem isto, a velocidade
		// de antes do salto continuaria valendo, e o salto entraria na do quadro seguinte.
		if (Teleport != ETeleportType::None)
		{
			Motion.Linear = FVector::ZeroVector;
			Motion.Angular = FVector::ZeroVector;
			Motion.Previous = Current;
		}
		return;
	}
	Motion.Linear = FVector::ZeroVector;
	Motion.Angular = FVector::ZeroVector;
	if (Motion.PreviousTime >= 0.0 && Elapsed < MotionLifetime * 5.0 && Teleport == ETeleportType::None)
	{
		const FVector Linear = (Current.GetLocation() - Motion.Previous.GetLocation()) / Elapsed;
		if (Linear.Size() < TeleportSpeed)
		{
			Motion.Linear = Linear;
			Motion.Angular = (Current.GetRotation() * Motion.Previous.GetRotation().Inverse()).GetShortestArcWith(FQuat::Identity).ToRotationVector() / Elapsed;
		}
	}
	Motion.Previous = Current;
	Motion.PreviousTime = Now;
}

void UHMInteractionTargetComponent::SetTargetEnabled(bool bNewEnabled)
{
	bTargetEnabled = bNewEnabled;
}

bool UHMInteractionTargetComponent::SetPointEnabled(FName Point, bool bNewEnabled)
{
	FHMInteractionPoint* Found = Points.FindByPredicate([Point](const FHMInteractionPoint& Entry) { return Entry.Id == Point; });
	if (!Found)
	{
		return false;
	}
	Found->bEnabled = bNewEnabled;
	return true;
}

const FHMInteractionPoint* UHMInteractionTargetComponent::FindPoint(FName Point) const
{
	return Points.FindByPredicate([Point](const FHMInteractionPoint& Entry) { return Entry.Id == Point; });
}

bool UHMInteractionTargetComponent::GetPointState(FName Point, FHMInteractionPointState& OutState) const
{
	const FHMInteractionPoint* Found = FindPoint(Point);
	if (!Found)
	{
		return false;
	}
	OutState.Point = *Found;
	OutState.Point.bEnabled = Found->bEnabled && bTargetEnabled;
	OutState.World = Found->Transform * GetComponentTransform();
	// Um objeto espelhado ou achatado não pode espelhar a mão.
	OutState.World.SetScale3D(FVector::OneVector);
	OutState.Velocity = GetPointVelocity(OutState.World.GetLocation());
	return !OutState.World.ContainsNaN() && !OutState.Velocity.ContainsNaN();
}

FVector UHMInteractionTargetComponent::GetPointVelocity(const FVector& WorldLocation) const
{
	const UWorld* World = GetWorld();
	if (!World || Motion.PreviousTime < 0.0 || World->GetTimeSeconds() - Motion.PreviousTime > HumanMotion::InteractionTargetPrivate::MotionLifetime)
	{
		return FVector::ZeroVector;
	}
	return Motion.Linear + (Motion.Angular ^ (WorldLocation - Motion.Previous.GetLocation()));
}

bool UHMInteractionTargetComponent::Reserve(FName Point, const UObject* User)
{
	if (!User || !FindPoint(Point) || IsReservedByOther(Point, User))
	{
		return false;
	}
	Reservations.RemoveAll([Point](const FReservation& Entry) { return Entry.Point == Point; });
	Reservations.Add({ Point, User });
	return true;
}

void UHMInteractionTargetComponent::Release(FName Point, const UObject* User)
{
	Reservations.RemoveAll([Point, User](const FReservation& Entry) { return Entry.Point == Point && (Entry.User == User || !Entry.User.IsValid()); });
}

bool UHMInteractionTargetComponent::IsReservedByOther(FName Point, const UObject* User) const
{
	return Reservations.ContainsByPredicate([Point, User](const FReservation& Entry) { return Entry.Point == Point && Entry.User.IsValid() && Entry.User != User; });
}

int32 UHMInteractionTargetComponent::GetNumReservations() const
{
	int32 Num = 0;
	for (const FReservation& Entry : Reservations)
	{
		Num += Entry.User.IsValid() ? 1 : 0;
	}
	return Num;
}

void UHMInteractionTargetComponent::NotifyContact(FName Point, AActor* Character, EHMHand Hand)
{
	OnTouched.Broadcast(Point, Character, Hand);
}

void UHMInteractionTargetComponent::NotifyContactEnded(FName Point, AActor* Character, EHMHand Hand)
{
	OnTouchEnded.Broadcast(Point, Character, Hand);
}

float UHMInteractionTargetComponent::GetPointsRadius() const
{
	double Radius = 0.0;
	for (const FHMInteractionPoint& Point : Points)
	{
		Radius = FMath::Max(Radius, Point.Transform.GetLocation().Size());
	}
	return static_cast<float>(Radius * GetComponentTransform().GetMaximumAxisScale());
}

#if WITH_EDITOR
void UHMInteractionTargetComponent::CheckForErrors()
{
	Super::CheckForErrors();
	TSet<FName> Seen;
	for (const FHMInteractionPoint& Point : Points)
	{
		bool bRepeated = false;
		Seen.Add(Point.Id, &bRepeated);
		if (Point.Id.IsNone() || bRepeated)
		{
			FMessageLog(TEXT("MapCheck")).Warning()
				->AddToken(FUObjectToken::Create(GetOwner()))
				->AddToken(FTextToken::Create(FText::FromString(FString::Printf(TEXT("Ponto de interação sem nome ou com nome repetido: '%s'. Só o primeiro será encontrado."), *Point.Id.ToString()))));
		}
	}
}
#endif
