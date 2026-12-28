// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Lab/HMLabZone.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMLabZone)

AHMLabZone::AHMLabZone()
{
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// O diretor enumera as zonas uma única vez; nenhuma pode depender de streaming.
	bIsSpatiallyLoaded = false;
#endif

	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	Bounds->SetCanEverAffectNavigation(false);
	Bounds->InitBoxExtent(FVector(800.0, 800.0, 400.0));
	Bounds->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Bounds->SetGenerateOverlapEvents(false);
	Bounds->SetHiddenInGame(true);
	SetRootComponent(Bounds);

	Entry = CreateDefaultSubobject<UArrowComponent>(TEXT("Entry"));
	Entry->SetupAttachment(Bounds);
	Entry->ArrowColor = FColor(60, 200, 90);
	Entry->ArrowSize = 1.5f;
}

FTransform AHMLabZone::GetEntryTransform() const
{
	return FTransform(FRotator(0.0, Entry->GetComponentRotation().Yaw, 0.0), Entry->GetComponentLocation());
}

bool AHMLabZone::ContainsPoint(const FVector& WorldPoint) const
{
	const FVector Local = Bounds->GetComponentTransform().InverseTransformPosition(WorldPoint).GetAbs();
	const FVector Extent = Bounds->GetUnscaledBoxExtent();
	return Local.X <= Extent.X && Local.Y <= Extent.Y && Local.Z <= Extent.Z;
}

AHMLabMarker::AHMLabMarker()
{
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;
#endif

	Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	Arrow->ArrowColor = FColor(70, 130, 255);
	Arrow->ArrowSize = 1.5f;
	SetRootComponent(Arrow);
}

AHMLabMarker* AHMLabMarker::Find(const UWorld* World, FName InMarkerId)
{
	if (!World || InMarkerId.IsNone())
	{
		return nullptr;
	}
	for (TActorIterator<AHMLabMarker> It(World); It; ++It)
	{
		if (It->MarkerId == InMarkerId)
		{
			return *It;
		}
	}
	return nullptr;
}
