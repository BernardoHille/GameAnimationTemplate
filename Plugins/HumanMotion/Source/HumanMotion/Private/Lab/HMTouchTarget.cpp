// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Lab/HMTouchTarget.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMTouchTarget)

namespace HumanMotion::TouchTargetPrivate
{
	/** Parâmetros de M_HM_Surface e M_HM_Signal. */
	const FName TintParameter(TEXT("Tint"));
	const FName GlowParameter(TEXT("Glow"));

	/** O objeto só se tinge um pouco: a cor cheia fica no aro, que a mão não cobre. */
	constexpr float MeshTint = 0.35f;
	constexpr float SelectedGlow = 0.8f;
	constexpr float TouchedGlow = 1.2f;

	/** Devagar o bastante para não parecer outra fuga. cm/s. */
	constexpr double ReturnSpeed = 25.0;

	/** Uma ida do vai e vem, já com as rampas que cabem nela. */
	struct FShuttle
	{
		double Length = 0.0;
		double Speed = 0.0;
		double Ramp = 0.0;
		double TravelTime = 0.0;

		FShuttle(double InLength, double InSpeed, double RampTime)
		{
			// Escrito pela afirmativa: um valor que não é número também cai fora.
			if (InLength > 0.0 && InSpeed > 0.0 && FMath::IsFinite(InLength) && FMath::IsFinite(InSpeed))
			{
				Length = InLength;
				Speed = InSpeed;
				Ramp = RampTime > 0.0 ? FMath::Min(RampTime, Length / Speed) : 0.0;
				TravelTime = Length / Speed + Ramp;
			}
		}

		bool IsValid() const { return TravelTime > 0.0; }

		/** Distância coberta em Time enquanto a velocidade sobe de zero por 3u² - 2u³. */
		double GetRampDistance(double Time) const
		{
			const double U = Ramp > 0.0 ? FMath::Clamp(Time / Ramp, 0.0, 1.0) : 0.0;
			return Speed * Ramp * U * U * U * (1.0 - 0.5 * U);
		}

		double GetPosition(double Time) const
		{
			if (Time < Ramp)
			{
				return GetRampDistance(Time);
			}
			if (Time > TravelTime - Ramp)
			{
				return Length - GetRampDistance(TravelTime - Time);
			}
			return Speed * (Time - 0.5 * Ramp);
		}

		double GetSpeed(double Time) const
		{
			const double U = Ramp > 0.0 ? FMath::Clamp(FMath::Min(Time, TravelTime - Time) / Ramp, 0.0, 1.0) : 1.0;
			return Speed * U * U * (3.0 - 2.0 * U);
		}

		/** O instante da ida em que ele está no mesmo lugar que em Time, que pode ser de qualquer ciclo. */
		double GetPhase(double Time) const
		{
			const double Period = 2.0 * TravelTime;
			const double Phase = Time - Period * FMath::FloorToDouble(Time / Period);
			return Phase <= TravelTime ? Phase : Period - Phase;
		}
	};

	/** Cria a instância na primeira vez que ela é necessária: um alvo que ninguém escolheu continua com o material comum. */
	UMaterialInstanceDynamic* MakeMaterial(UStaticMeshComponent& Component, FLinearColor& OutColor)
	{
		const UMaterialInterface* Material = Component.GetStaticMesh() ? Component.GetMaterial(0) : nullptr;
		if (!Material)
		{
			return nullptr;
		}
		Material->GetVectorParameterValue(TintParameter, OutColor);
		return Component.CreateDynamicMaterialInstance(0);
	}
}

namespace HumanMotion::Lab
{
	using HumanMotion::TouchTargetPrivate::FShuttle;

	double GetShuttlePosition(double Time, double Length, double Speed, double RampTime)
	{
		const FShuttle Shuttle(Length, Speed, RampTime);
		return Shuttle.IsValid() && FMath::IsFinite(Time) ? Shuttle.GetPosition(Shuttle.GetPhase(Time)) : 0.0;
	}

	double GetShuttleSpeed(double Time, double Length, double Speed, double RampTime)
	{
		const FShuttle Shuttle(Length, Speed, RampTime);
		return Shuttle.IsValid() && FMath::IsFinite(Time) ? Shuttle.GetSpeed(Shuttle.GetPhase(Time)) : 0.0;
	}

	double GetShuttleTravelTime(double Length, double Speed, double RampTime)
	{
		return FShuttle(Length, Speed, RampTime).TravelTime;
	}

	double FindShuttleTime(double Position, bool bReturning, double Length, double Speed, double RampTime)
	{
		const FShuttle Shuttle(Length, Speed, RampTime);
		if (!Shuttle.IsValid() || !FMath::IsFinite(Position))
		{
			return 0.0;
		}
		// A posição só cresce durante a ida, e a rampa não tem inversa simples.
		double Low = 0.0;
		double High = Shuttle.TravelTime;
		for (int32 Step = 0; Step < 48; ++Step)
		{
			const double Middle = 0.5 * (Low + High);
			(Shuttle.GetPosition(Middle) < Position ? Low : High) = Middle;
		}
		return bReturning ? 2.0 * Shuttle.TravelTime - High : High;
	}

	double AdvanceClock(double& Rate, double TargetRate, double Slope, double DeltaTime)
	{
		// A rampa é integrada até onde ela termina, e não até o fim do quadro: um quadro longo dá o mesmo que vários curtos.
		const double Start = Rate;
		const double Gap = FMath::Abs(TargetRate - Start);
		const double RampTime = Slope > 0.0 ? FMath::Min(DeltaTime, Gap / Slope) : 0.0;
		const bool bArrived = Slope <= 0.0 || Slope * DeltaTime >= Gap;
		Rate = bArrived ? TargetRate : Start + FMath::Sign(TargetRate - Start) * Slope * DeltaTime;
		return 0.5 * (Start + Rate) * RampTime + TargetRate * (DeltaTime - RampTime);
	}
}

AHMTouchTarget::AHMTouchTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
#if WITH_EDITORONLY_DATA
	// Os testes procuram o alvo pelo nome; ele não pode depender de streaming.
	bIsSpatiallyLoaded = false;
#endif

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	SetRootComponent(Mesh);

	Light = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Light"));
	Light->SetupAttachment(Mesh);
	Light->SetCanEverAffectNavigation(false);
	Light->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Light->SetCastShadow(false);

	Target = CreateDefaultSubobject<UHMInteractionTargetComponent>(TEXT("Target"));
	Target->SetupAttachment(Mesh);
}

AHMTouchTarget* AHMTouchTarget::Find(const UWorld* World, FName InTargetId)
{
	if (!World || InTargetId.IsNone())
	{
		return nullptr;
	}
	for (TActorIterator<AHMTouchTarget> It(World); It; ++It)
	{
		if (It->TargetId == InTargetId)
		{
			return *It;
		}
	}
	return nullptr;
}

void AHMTouchTarget::BeginPlay()
{
	Super::BeginPlay();
	Target->OnTouched.AddUniqueDynamic(this, &AHMTouchTarget::HandleTouched);
	Target->OnTouchEnded.AddUniqueDynamic(this, &AHMTouchTarget::HandleTouchEnded);
	Rest = GetActorTransform();
	ResetTarget();
}

void AHMTouchTarget::ResetTarget()
{
	MotionTime = Motion == EHMTouchMotion::Line ? HumanMotion::Lab::FindShuttleTime(0.5 * MotionSize, false, MotionSize, MotionSpeed, MotionRampTime) : 0.0;
	ClockRate = 0.0;
	bMotionEnabled = false;
	LastTouchTime = 0.0;
	NumTouches = 0;
	NumContacts = 0;
	bSelected = false;
	SetPhase(EPhase::Ready);
	SetPresent(true);
	UpdatePlace(ETeleportType::TeleportPhysics);
	SetMotionEnabled(bMoveOnBeginPlay);
	UpdateLight();
}

void AHMTouchTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdatePhase(DeltaSeconds);
	MotionTime += HumanMotion::Lab::AdvanceClock(ClockRate, bMotionEnabled ? 1.0 : 0.0, ClockSlope, DeltaSeconds);
	UpdatePlace(ETeleportType::None);
	UpdateLight();
	UpdateTickEnabled();
}

// --- Estado e luz ---

void AHMTouchTarget::SetSelected(bool bNewSelected)
{
	if (bSelected != bNewSelected)
	{
		bSelected = bNewSelected;
		UpdateLight();
	}
}

EHMTouchState AHMTouchTarget::GetState() const
{
	if (NumContacts > 0)
	{
		return EHMTouchState::Touched;
	}
	return bSelected ? EHMTouchState::Selected : EHMTouchState::Idle;
}

float AHMTouchTarget::GetSecondsSinceTouch() const
{
	if (NumTouches == 0)
	{
		return -1.0f;
	}
	const UWorld* World = GetWorld();
	return NumContacts > 0 || !World ? 0.0f : static_cast<float>(World->GetTimeSeconds() - LastTouchTime);
}

void AHMTouchTarget::HandleTouched(FName Point, AActor* Character, EHMHand Hand)
{
	++NumTouches;
	++NumContacts;
	UpdateLight();
}

void AHMTouchTarget::HandleTouchEnded(FName Point, AActor* Character, EHMHand Hand)
{
	// Um contato que começou antes de ResetTarget pode terminar depois dele.
	NumContacts = FMath::Max(0, NumContacts - 1);
	LastTouchTime = GetWorld()->GetTimeSeconds();
	UpdateLight();
	UpdateTickEnabled();
}

void AHMTouchTarget::UpdateLight()
{
	using namespace HumanMotion::TouchTargetPrivate;

	const float Seconds = GetSecondsSinceTouch();
	const bool bFading = Seconds >= 0.0f && Seconds < TouchFadeTime;
	const float Touch = NumContacts > 0 ? 1.0f : bFading ? 1.0f - Seconds / TouchFadeTime : 0.0f;
	const float Activity = FMath::Max(Touch, bSelected ? 1.0f : 0.0f);
	if (Activity <= 0.0f && !MeshMaterial && !LightMaterial)
	{
		return;
	}
	if (!MeshMaterial)
	{
		MeshMaterial = MakeMaterial(*Mesh, MeshColor);
	}
	if (!LightMaterial)
	{
		LightMaterial = MakeMaterial(*Light, LightColor);
	}
	if (MeshMaterial)
	{
		const FLinearColor Base = bSelected ? FMath::Lerp(MeshColor, SelectedColor, MeshTint) : MeshColor;
		MeshMaterial->SetVectorParameterValue(TintParameter, FMath::Lerp(Base, FMath::Lerp(MeshColor, TouchedColor, MeshTint), Touch));
	}
	if (LightMaterial)
	{
		LightMaterial->SetVectorParameterValue(TintParameter, FMath::Lerp(bSelected ? SelectedColor : LightColor, TouchedColor, Touch));
		LightMaterial->SetScalarParameterValue(GlowParameter, FMath::Lerp(bSelected ? SelectedGlow : 0.0f, TouchedGlow, Touch));
	}
}

// --- Movimento ---

void AHMTouchTarget::SetMotionEnabled(bool bNewEnabled)
{
	bMotionEnabled = bNewEnabled && Motion != EHMTouchMotion::None;
	ClockSlope = MotionRampTime > 0.0f ? FMath::Abs((bMotionEnabled ? 1.0 : 0.0) - ClockRate) / MotionRampTime : 0.0;
	UpdateTickEnabled();
}

void AHMTouchTarget::SetMotionSpeed(float NewSpeed)
{
	using namespace HumanMotion::Lab;

	if (!FMath::IsFinite(NewSpeed) || NewSpeed <= 0.0f || NewSpeed == MotionSpeed)
	{
		return;
	}
	double Ratio = MotionSpeed / NewSpeed;
	if (Motion == EHMTouchMotion::Line)
	{
		const double Travel = GetShuttleTravelTime(MotionSize, MotionSpeed, MotionRampTime);
		const bool bReturning = FMath::Fmod(MotionTime, 2.0 * Travel) > Travel;
		const double Before = GetShuttleSpeed(MotionTime, MotionSize, MotionSpeed, MotionRampTime);
		MotionTime = FindShuttleTime(GetShuttlePosition(MotionTime, MotionSize, MotionSpeed, MotionRampTime), bReturning, MotionSize, NewSpeed, MotionRampTime);
		// Perto de uma ponta, o mesmo lugar fica noutra altura da rampa: vale a rapidez que o alvo tinha ali, e não a do meio do curso.
		const double After = GetShuttleSpeed(MotionTime, MotionSize, NewSpeed, MotionRampTime);
		Ratio = After > UE_DOUBLE_KINDA_SMALL_NUMBER ? Before / After : Ratio;
	}
	else
	{
		MotionTime *= Ratio;
	}
	// O relógio assume a diferença: o alvo segue à velocidade de antes e chega à nova na rampa de sempre.
	ClockRate *= Ratio;
	MotionSpeed = NewSpeed;
	SetMotionEnabled(bMotionEnabled);
}

FVector AHMTouchTarget::GetOffset() const
{
	using namespace HumanMotion::Lab;

	FVector Offset = FVector::ZeroVector;
	if (Motion == EHMTouchMotion::Line)
	{
		Offset = MotionAxis.GetSafeNormal() * (GetShuttlePosition(MotionTime, MotionSize, MotionSpeed, MotionRampTime) - 0.5 * MotionSize);
	}
	else if (Motion == EHMTouchMotion::Circle && MotionSize > 0.0f)
	{
		// Sempre no plano da superfície, qualquer que seja o eixo pedido.
		const FVector Radial = MotionAxis.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::YAxisVector);
		const double Angle = MotionTime * MotionSpeed / MotionSize;
		Offset = MotionSize * ((FMath::Cos(Angle) - 1.0) * Radial + FMath::Sin(Angle) * (FVector::UpVector ^ Radial));
	}

	if (Phase == EPhase::Fled || Phase == EPhase::Returning)
	{
		const double Distance = FleeOffset.Size();
		const double Speed = Phase == EPhase::Fled ? FleeSpeed : HumanMotion::TouchTargetPrivate::ReturnSpeed;
		const double Travel = GetShuttleTravelTime(Distance, Speed, MotionRampTime);
		const double Time = FMath::Min(PhaseTime, Travel) + (Phase == EPhase::Fled ? 0.0 : Travel);
		Offset += FleeOffset.GetSafeNormal() * GetShuttlePosition(Time, Distance, Speed, MotionRampTime);
	}
	return Offset;
}

void AHMTouchTarget::UpdatePlace(ETeleportType Teleport)
{
	const FVector Offset = GetOffset();
	if (!Offset.ContainsNaN())
	{
		SetActorLocation(Rest.TransformPositionNoScale(Offset), false, nullptr, Teleport);
	}
}

// --- Imprevistos ---

void AHMTouchTarget::Vanish(bool bDestroy)
{
	if (bDestroy)
	{
		Destroy();
		return;
	}
	SetPhase(EPhase::Vanished);
	SetPresent(false);
	UpdateTickEnabled();
}

void AHMTouchTarget::Flee()
{
	if (Phase == EPhase::Ready || Phase == EPhase::Triggered)
	{
		SetPhase(EPhase::Fled);
		UpdateTickEnabled();
	}
}

void AHMTouchTarget::SetPhase(EPhase NewPhase)
{
	Phase = NewPhase;
	PhaseTime = 0.0;
}

void AHMTouchTarget::SetPresent(bool bPresent)
{
	SetActorHiddenInGame(!bPresent);
	SetActorEnableCollision(bPresent);
	Target->SetTargetEnabled(bPresent);
}

void AHMTouchTarget::UpdatePhase(float DeltaSeconds)
{
	using namespace HumanMotion::Lab;

	const bool bInUse = Target->GetNumReservations() > 0;
	PhaseTime += DeltaSeconds;
	switch (Phase)
	{
	case EPhase::Ready:
		if (bInUse && Surprise != EHMTouchSurprise::None)
		{
			SetPhase(EPhase::Triggered);
		}
		break;

	case EPhase::Triggered:
		if (!bInUse)
		{
			SetPhase(EPhase::Ready);
		}
		else if (PhaseTime >= SurpriseDelay)
		{
			if (Surprise == EHMTouchSurprise::Vanish)
			{
				Vanish();
			}
			else
			{
				Flee();
			}
		}
		break;

	case EPhase::Vanished:
		if (ReturnDelay > 0.0f && PhaseTime >= ReturnDelay && !bInUse)
		{
			SetPhase(EPhase::Ready);
			SetPresent(true);
		}
		break;

	case EPhase::Fled:
		if (ReturnDelay > 0.0f && PhaseTime >= GetShuttleTravelTime(FleeOffset.Size(), FleeSpeed, MotionRampTime) + ReturnDelay && !bInUse)
		{
			SetPhase(EPhase::Returning);
		}
		break;

	case EPhase::Returning:
		if (PhaseTime >= GetShuttleTravelTime(FleeOffset.Size(), HumanMotion::TouchTargetPrivate::ReturnSpeed, MotionRampTime))
		{
			SetPhase(EPhase::Ready);
		}
		break;
	}
}

void AHMTouchTarget::UpdateTickEnabled()
{
	const float Seconds = GetSecondsSinceTouch();
	const bool bFading = NumContacts == 0 && Seconds >= 0.0f && Seconds < TouchFadeTime;
	SetActorTickEnabled(bMotionEnabled || ClockRate > 0.0 || Phase != EPhase::Ready || Surprise != EHMTouchSurprise::None || bFading);
}
