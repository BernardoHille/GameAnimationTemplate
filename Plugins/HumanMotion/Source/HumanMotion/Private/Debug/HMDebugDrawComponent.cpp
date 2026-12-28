// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Debug/HMDebugDrawComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HumanMotionLog.h"
#include "Telemetry/HMCharacterTelemetryComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMDebugDrawComponent)

namespace HumanMotion::DebugDrawPrivate
{
	/** Limita o rastro a ~66 pontos por segundo: acima disso só aumentaria o custo de desenho. s. */
	constexpr double MinTrailSpacing = 0.015;
	constexpr float MaxHistorySeconds = 30.0f;

	double GetHalfHeight(const UHMCharacterTelemetryComponent* Source)
	{
		const AActor* Observed = Source ? Source->GetObservedActor() : nullptr;
		return Observed ? Observed->GetSimpleCollisionHalfHeight() : 0.0;
	}

	EHMFootSlideState Worst(EHMFootSlideState A, EHMFootSlideState B)
	{
		return static_cast<uint8>(A) > static_cast<uint8>(B) ? A : B;
	}

#if ENABLE_DRAW_DEBUG
	/** As setas de velocidade mostram o deslocamento previsto neste intervalo. s. */
	constexpr double ArrowSeconds = 0.25;
	/** Comprimento das setas que só têm direção. cm. */
	constexpr double UnitArrowLength = 60.0;
	/** Evita que linhas no plano do piso disputem profundidade com ele. cm. */
	constexpr double GroundLift = 1.0;

	constexpr FColor VelocityColor(79, 157, 247);
	constexpr FColor DesiredColor(235, 238, 242);
	constexpr FColor FacingColor(178, 132, 245);
	constexpr FColor PredictedColor(70, 205, 220);
	constexpr FColor ActualColor(128, 150, 190);
	constexpr FColor CapsuleColor(120, 130, 146);
	constexpr FColor BodyColor(240, 150, 205);
	constexpr FColor NormalColor(200, 206, 214);

	void PaintLine(const UWorld& World, const FVector& Start, const FVector& End, const FColor& Color, float Thickness, uint8 Depth = SDPG_Foreground)
	{
		DrawDebugLine(&World, Start, End, Color, false, 0.0f, Depth, Thickness);
	}

	void PaintPoint(const UWorld& World, const FVector& Position, const FColor& Color, float Size)
	{
		DrawDebugPoint(&World, Position, Size, Color, false, 0.0f, SDPG_Foreground);
	}

	void PaintArrow(const UWorld& World, const FVector& Start, const FVector& Offset, const FColor& Color, float Thickness)
	{
		if (Offset.SizeSquared() > 1.0)
		{
			DrawDebugDirectionalArrow(&World, Start, Start + Offset, 60.0f, Color, false, 0.0f, SDPG_Foreground, Thickness);
		}
	}

	constexpr UWorld::ELineBatcherType BatcherTypes[] = { UWorld::ELineBatcherType::World, UWorld::ELineBatcherType::Foreground };

	/**
	 * O batcher só esvazia quando a viewport é desenhada; em pausa, as linhas nem sequer expiram. Repetir o desenho com
	 * a janela minimizada acumularia memória sem mostrar nada, então cada desenho deixa uma linha marcada.
	 */
	bool IsPreviousDrawPending(const UWorld& World, uint32 Mark)
	{
		for (const UWorld::ELineBatcherType Type : BatcherTypes)
		{
			const ULineBatchComponent* Batcher = World.GetLineBatcher(Type);
			if (Batcher && Batcher->BatchedLines.ContainsByPredicate([Mark](const FBatchedLine& Batched) { return Batched.BatchID == Mark; }))
			{
				return true;
			}
		}
		return false;
	}
#endif
}

UHMDebugDrawComponent::UHMDebugDrawComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FColor UHMDebugDrawComponent::GetSlideColor(EHMFootSlideState State)
{
	// Tons separados também para daltonismo; mesmo assim a interface sempre acompanha a cor com a palavra.
	switch (State)
	{
	case EHMFootSlideState::Stable:
		return FColor(56, 180, 139);
	case EHMFootSlideState::Moderate:
		return FColor(238, 179, 58);
	case EHMFootSlideState::Severe:
		return FColor(238, 90, 74);
	case EHMFootSlideState::Unavailable:
	default:
		return FColor(140, 147, 158);
	}
}

void UHMDebugDrawComponent::BeginPlay()
{
	Super::BeginPlay();
	if (bDrawEnabled)
	{
		Bind();
	}
}

void UHMDebugDrawComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Unbind();
	Super::EndPlay(EndPlayReason);
}

void UHMDebugDrawComponent::SetDrawEnabled(bool bEnabled)
{
	if (bDrawEnabled == bEnabled)
	{
		return;
	}
	bDrawEnabled = bEnabled;

	// Antes do BeginPlay basta guardar a intenção.
	if (HasBegunPlay())
	{
		if (bDrawEnabled)
		{
			Bind();
		}
		else
		{
			Unbind();
		}
	}
}

void UHMDebugDrawComponent::SetTelemetry(UHMCharacterTelemetryComponent* InTelemetry)
{
	if (Telemetry.Get() == InTelemetry && SampleHandle.IsValid())
	{
		return;
	}
	Unbind();
	Telemetry = InTelemetry;
	if (bDrawEnabled && HasBegunPlay())
	{
		Bind();
	}
}

void UHMDebugDrawComponent::Bind()
{
	Unbind();
#if ENABLE_DRAW_DEBUG
	UHMCharacterTelemetryComponent* Source = Telemetry.Get();
	if (!Source)
	{
		const AActor* Owner = GetOwner();
		Source = Owner ? Owner->FindComponentByClass<UHMCharacterTelemetryComponent>() : nullptr;
		Telemetry = Source;
	}
	if (!Source)
	{
		UE_LOG(LogHumanMotion, Warning, TEXT("%s: visuais de depuração ligados sem componente de telemetria; nada será desenhado."), *GetPathNameSafe(this));
		return;
	}
	SampleHandle = Source->OnSample.AddUObject(this, &UHMDebugDrawComponent::HandleSample);
	TickEndHandle = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &UHMDebugDrawComponent::HandleWorldTickEnd);
#endif
}

void UHMDebugDrawComponent::Unbind()
{
	if (UHMCharacterTelemetryComponent* Source = Telemetry.Get())
	{
		Source->OnSample.Remove(SampleHandle);
	}
	SampleHandle.Reset();
	FWorldDelegates::OnWorldTickEnd.Remove(TickEndHandle);
	TickEndHandle.Reset();

	TrailStart = 0;
	TrailCount = 0;
	bTrailBroken = true;
	LeftStance = FStanceMark();
	RightStance = FStanceMark();
}

void UHMDebugDrawComponent::FStanceMark::Update(const FHMFootFrame& Foot)
{
	if (!Foot.Slide.bInContact)
	{
		bActive = false;
	}
	else if (Foot.Slide.StanceTime <= 0.0)
	{
		// O analisador zera StanceTime no primeiro quadro de cada apoio, inclusive após mudança de estado.
		Start = Foot.Ball;
		bActive = true;
	}
}

void UHMDebugDrawComponent::HandleSample(const FHMFrameSample& Sample)
{
	TrailTime += FMath::Max(Sample.DeltaTime, 0.0);

	// Teleporte, inicialização ou quadro sem pose: ligar os pontos dos dois lados inventaria um percurso.
	if (!Sample.bValid)
	{
		bTrailBroken = true;
		LeftStance.bActive = false;
		RightStance.bActive = false;
		return;
	}

	LeftStance.Update(Sample.FootLeft);
	RightStance.Update(Sample.FootRight);

	FTrailPoint Point;
	Point.Actor = Sample.ActorLocation - FVector(0.0, 0.0, HumanMotion::DebugDrawPrivate::GetHalfHeight(Telemetry.Get()));
	Point.LeftBall = Sample.FootLeft.Ball;
	Point.RightBall = Sample.FootRight.Ball;
	Point.LeftState = Sample.FootLeft.Slide.State;
	Point.RightState = Sample.FootRight.Slide.State;
	Point.bLeftContact = Sample.FootLeft.Slide.bInContact;
	Point.bRightContact = Sample.FootRight.Slide.bInContact;
	Point.bBreak = bTrailBroken;
	Point.Time = TrailTime;
	bTrailBroken = false;
	PushTrailPoint(Point);
}

void UHMDebugDrawComponent::PushTrailPoint(FTrailPoint Point)
{
	using namespace HumanMotion::DebugDrawPrivate;

	const double History = FMath::Clamp(HistorySeconds, 0.0f, MaxHistorySeconds);
	const int32 Capacity = FMath::CeilToInt32(History / MinTrailSpacing) + 2;
	if (Trail.Num() != Capacity)
	{
		Trail.Reset(Capacity);
		Trail.SetNum(Capacity);
		TrailStart = 0;
		TrailCount = 0;
	}

	while (TrailCount > 0 && TrailAt(0).Time < TrailTime - History)
	{
		TrailStart = (TrailStart + 1) % Capacity;
		--TrailCount;
	}

	// Enquanto o último ponto estiver perto demais do anterior, ele acompanha o personagem em vez de gerar outro.
	if (TrailCount >= 2 && !Point.bBreak)
	{
		FTrailPoint& Last = TrailAt(TrailCount - 1);
		if (!Last.bBreak && Last.Time - TrailAt(TrailCount - 2).Time < MinTrailSpacing)
		{
			Point.LeftState = Worst(Point.LeftState, Last.LeftState);
			Point.RightState = Worst(Point.RightState, Last.RightState);
			Last = Point;
			return;
		}
	}

	if (TrailCount == Capacity)
	{
		TrailStart = (TrailStart + 1) % Capacity;
		--TrailCount;
	}
	++TrailCount;
	TrailAt(TrailCount - 1) = Point;
}

void UHMDebugDrawComponent::HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
#if ENABLE_DRAW_DEBUG
	if (!World || World != GetWorld())
	{
		return;
	}
	const UHMCharacterTelemetryComponent* Source = Telemetry.Get();
	if (!Source || Source->GetTelemetryLevel() == EHMTelemetryLevel::Off || !Source->HasSample())
	{
		return;
	}

	using namespace HumanMotion::DebugDrawPrivate;
	const uint32 Mark = PointerHash(this);
	if (IsPreviousDrawPending(*World, Mark))
	{
		return;
	}

	int32 LinesBefore[UE_ARRAY_COUNT(BatcherTypes)] = {};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(BatcherTypes); ++Index)
	{
		const ULineBatchComponent* Batcher = World->GetLineBatcher(BatcherTypes[Index]);
		LinesBefore[Index] = Batcher ? Batcher->BatchedLines.Num() : 0;
	}
	DrawSample(*World, Source->GetLatestSample());
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(BatcherTypes); ++Index)
	{
		ULineBatchComponent* Batcher = World->GetLineBatcher(BatcherTypes[Index]);
		if (Batcher && Batcher->BatchedLines.Num() > LinesBefore[Index])
		{
			Batcher->BatchedLines.Last().BatchID = Mark;
		}
	}
#endif
}

void UHMDebugDrawComponent::DrawSample(const UWorld& World, const FHMFrameSample& Sample) const
{
#if ENABLE_DRAW_DEBUG
	using namespace HumanMotion::DebugDrawPrivate;

	const EHMDebugDrawFlags Flags = static_cast<EHMDebugDrawFlags>(DrawFlags);
	const UHMCharacterTelemetryComponent* Source = Telemetry.Get();
	const FVector Base = Sample.ActorLocation - FVector(0.0, 0.0, GetHalfHeight(Source) - GroundLift);

	if (EnumHasAnyFlags(Flags, EHMDebugDrawFlags::Capsule))
	{
		const AActor* Observed = Source ? Source->GetObservedActor() : nullptr;
		if (const UCapsuleComponent* Capsule = Observed ? Cast<UCapsuleComponent>(Observed->GetRootComponent()) : nullptr)
		{
			DrawDebugCapsule(&World, Sample.ActorLocation, Capsule->GetScaledCapsuleHalfHeight(), Capsule->GetScaledCapsuleRadius(),
				Capsule->GetComponentQuat(), CapsuleColor, false, 0.0f, SDPG_World, 0.0f);
		}
	}

	if (EnumHasAnyFlags(Flags, EHMDebugDrawFlags::Directions))
	{
		// O corpo pode estar girado em relação à cápsula (Offset Root Bone); sem osso raiz, resta a frente do ator.
		const bool bHasRoot = Sample.bValid && Sample.Has(EHMDataField::Root);
		const double FacingYaw = bHasRoot ? Sample.RootYaw : Sample.ActorRotation.Yaw;
		PaintArrow(World, Base, FRotator(0.0, FacingYaw, 0.0).Vector() * UnitArrowLength, FacingColor, 1.5f);
		if (Sample.Has(EHMDataField::DesiredDirection))
		{
			const double Length = Sample.Has(EHMDataField::DesiredSpeed) ? Sample.DesiredSpeed * ArrowSeconds : UnitArrowLength;
			PaintArrow(World, Base, Sample.DesiredDirection * Length, DesiredColor, 1.5f);
		}
		PaintArrow(World, Base, Sample.Velocity * ArrowSeconds, VelocityColor, 2.5f);
	}

	const bool bActorPath = EnumHasAnyFlags(Flags, EHMDebugDrawFlags::ActualTrajectory);
	const bool bFootPaths = EnumHasAnyFlags(Flags, EHMDebugDrawFlags::FootHistory);
	if (bActorPath || bFootPaths)
	{
		DrawTrail(World, bActorPath, bFootPaths);
	}

	// Daqui em diante tudo depende da pose deste quadro.
	if (!Sample.bValid)
	{
		return;
	}

	if (EnumHasAnyFlags(Flags, EHMDebugDrawFlags::PredictedTrajectory) && Sample.Has(EHMDataField::PredictedTrajectory))
	{
		const FVector Lift(0.0, 0.0, GroundLift);
		const TConstArrayView<FVector> Points = Sample.Animation.PredictedTrajectory;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			PaintPoint(World, Points[Index] + Lift, PredictedColor, 6.0f);
			if (Index > 0)
			{
				PaintLine(World, Points[Index - 1] + Lift, Points[Index] + Lift, PredictedColor, 1.5f);
			}
		}
	}

	if (EnumHasAnyFlags(Flags, EHMDebugDrawFlags::Body))
	{
		if (Sample.Has(EHMDataField::Pelvis))
		{
			// A linha horizontal até o eixo da cápsula é o afastamento mostrado no HUD.
			PaintPoint(World, Sample.Pelvis, BodyColor, 9.0f);
			PaintLine(World, Sample.Pelvis, FVector(Sample.ActorLocation.X, Sample.ActorLocation.Y, Sample.Pelvis.Z), BodyColor, 1.0f);
		}
		if (Sample.Has(EHMDataField::Hands))
		{
			PaintPoint(World, Sample.HandLeft, BodyColor, 7.0f);
			PaintPoint(World, Sample.HandRight, BodyColor, 7.0f);
		}
	}

	if (EnumHasAnyFlags(Flags, EHMDebugDrawFlags::Feet))
	{
		DrawFoot(World, Sample.FootLeft, LeftStance);
		DrawFoot(World, Sample.FootRight, RightStance);
	}
#endif
}

void UHMDebugDrawComponent::DrawTrail(const UWorld& World, bool bActorPath, bool bFootPaths) const
{
#if ENABLE_DRAW_DEBUG
	using namespace HumanMotion::DebugDrawPrivate;

	const double History = FMath::Max(static_cast<double>(HistorySeconds), UE_DOUBLE_KINDA_SMALL_NUMBER);
	for (int32 Index = 1; Index < TrailCount; ++Index)
	{
		const FTrailPoint& From = TrailAt(Index - 1);
		const FTrailPoint& To = TrailAt(Index);
		if (To.bBreak)
		{
			continue;
		}

		const double Remaining = FMath::Clamp(1.0 - (TrailTime - To.Time) / History, 0.0, 1.0);
		const uint8 Alpha = static_cast<uint8>(FMath::RoundToInt32(FMath::Lerp(50.0, 255.0, Remaining)));
		if (bActorPath)
		{
			const FVector Lift(0.0, 0.0, GroundLift);
			PaintLine(World, From.Actor + Lift, To.Actor + Lift, ActualColor.WithAlpha(Alpha), 1.5f, SDPG_World);
		}
		// Pé na origem do mundo: os ossos não foram avaliados neste quadro.
		if (bFootPaths && From.bLeftContact && To.bLeftContact && !From.LeftBall.IsZero() && !To.LeftBall.IsZero())
		{
			PaintLine(World, From.LeftBall, To.LeftBall, GetSlideColor(To.LeftState).WithAlpha(Alpha), 2.0f);
		}
		if (bFootPaths && From.bRightContact && To.bRightContact && !From.RightBall.IsZero() && !To.RightBall.IsZero())
		{
			PaintLine(World, From.RightBall, To.RightBall, GetSlideColor(To.RightState).WithAlpha(Alpha), 2.0f);
		}
	}
#endif
}

void UHMDebugDrawComponent::DrawFoot(const UWorld& World, const FHMFootFrame& Foot, const FStanceMark& Stance) const
{
#if ENABLE_DRAW_DEBUG
	using namespace HumanMotion::DebugDrawPrivate;

	// Esqueleto sem os ossos do perfil: os campos nunca foram preenchidos.
	if (Foot.Position.IsZero() && Foot.Ball.IsZero())
	{
		return;
	}

	const FColor Color = GetSlideColor(Foot.Slide.State);
	const float Thickness = Foot.Slide.bInContact ? 3.0f : 1.0f;
	PaintPoint(World, Foot.Position, Color, 7.0f);
	PaintPoint(World, Foot.Ball, Color, 7.0f);
	PaintLine(World, Foot.Position, Foot.Ball, Color, 1.0f);

	// Sem altura da sola não há superfície conhecida sob o pé, e SurfacePoint não significa nada.
	if (Foot.Slide.bHasSoleHeight)
	{
		const FVector Normal = Foot.SurfaceNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		// A amostra não traz os pontos de calcanhar e ponta usados na medição: a sola aparece como a projeção dos ossos.
		const FVector AnkleOnFloor = FVector::PointPlaneProject(Foot.Position, Foot.SurfacePoint, Normal) + Normal * GroundLift;
		const FVector BallOnFloor = FVector::PointPlaneProject(Foot.Ball, Foot.SurfacePoint, Normal) + Normal * GroundLift;
		PaintPoint(World, AnkleOnFloor, Color, 10.0f);
		PaintPoint(World, BallOnFloor, Color, 10.0f);
		PaintLine(World, AnkleOnFloor, BallOnFloor, Color, Thickness);
		PaintArrow(World, Foot.SurfacePoint, Normal * 18.0, NormalColor, 1.0f);
	}

	if (Stance.bActive && Foot.Slide.bInContact)
	{
		PaintPoint(World, Stance.Start, NormalColor, 6.0f);
		PaintLine(World, Stance.Start, Foot.Ball, Color, 2.0f);
	}
#endif
}
