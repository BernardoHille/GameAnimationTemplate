// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMMechanismComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMMechanismComponent)

namespace HumanMotion::MechanismPrivate
{
	/** A cápsula encosta na porta sem que isso a segure: conta o que entra mais que isto. cm. */
	constexpr float CharacterSkin = 1.5f;
	/** Amostras do arco ao procurar o que está no caminho. */
	constexpr int32 SweepSamples = 7;
	/** Folga entre portas vizinhas. cm. */
	constexpr double NeighbourGap = 2.5;
	/** Da borda ao meio da mão. cm. */
	constexpr double HandInset = 7.0;
	constexpr double LeafInset = 0.17;
	constexpr double MaxLeafInset = 16.0;
	constexpr double TraceReach = 30.0;
	/** Peça menor que isto é tocada no meio. cm. */
	constexpr double SmallPart = 24.0;
	/** Quanto uma peça empurrada espera quem está no caminho sair. s. */
	constexpr double MaxHeldUp = 2.5;
	/** Corpo contra uma folha de vaivém: acompanha quem anda, com um limite e uma inércia. graus/s, graus/s², s. */
	constexpr double MaxBodySpeed = 260.0;
	constexpr double BodyAcceleration = 1100.0;
	constexpr double BodyHold = 0.12;
}

UHMMechanismComponent::UHMMechanismComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UHMMechanismComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!bReady)
	{
		Setup();
	}
}

void UHMMechanismComponent::Setup(USceneComponent* NewMoved)
{
	Moved = NewMoved ? NewMoved : GetOwner() ? GetOwner()->GetRootComponent() : nullptr;
	bReady = Moved.IsValid() && Range > 0.0f && !Axis.IsNearlyZero();
	if (!bReady)
	{
		return;
	}
	Axis = Axis.GetSafeNormal();
	Rest = Moved->GetComponentTransform();
	Motion = FHMMechanismMotion();
	if (Moved->Mobility != EComponentMobility::Movable)
	{
		Moved->SetMobility(EComponentMobility::Movable);
	}
	Neighbours.Reset();
	CloseNeighbours.Reset();
	TArray<UPrimitiveComponent*, TInlineAllocator<4>> Solids;
	GetSolids(Solids);
	for (UPrimitiveComponent* Solid : Solids)
	{
		if (bSwingsBothWays && Kind == EHMMechanismKind::Hinge)
		{
			Solid->OnComponentHit.AddUniqueDynamic(this, &UHMMechanismComponent::HandleBodyHit);
		}
		TArray<FOverlapResult> Found;
		FComponentQueryParams Params(SCENE_QUERY_STAT(HMMechanismRest), GetOwner());
		FCollisionObjectQueryParams Objects(ECC_WorldDynamic);
		Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
		GetWorld()->ComponentOverlapMulti(Found, Solid, Solid->GetComponentLocation(), Solid->GetComponentQuat(), Params, Objects);
		for (const FOverlapResult& Entry : Found)
		{
			Neighbours.AddUnique(Entry.Component);
		}
		// Portas de um mesmo armário têm folga de milímetros e se roçam no giro. Só contam como vizinhas enquanto estão em repouso: aberta, a do
		// lado barra o caminho como qualquer outra coisa.
		for (const FVector& Way : { FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector })
		{
			for (const double Side : { -HumanMotion::MechanismPrivate::NeighbourGap, HumanMotion::MechanismPrivate::NeighbourGap })
			{
				Found.Reset();
				GetWorld()->ComponentOverlapMulti(Found, Solid, Solid->GetComponentLocation() + Solid->GetComponentQuat().RotateVector(Way * Side), Solid->GetComponentQuat(), Params, Objects);
				for (const FOverlapResult& Entry : Found)
				{
					if (const UPrimitiveComponent* Other = Entry.Component.Get(); Other && !Neighbours.Contains(Entry.Component))
					{
						CloseNeighbours.FindOrAdd(Entry.Component, Other->GetComponentTransform());
					}
				}
			}
		}
	}
}

void UHMMechanismComponent::SetupFromDelta(const FRotator& Rotation, const FVector& Translation, USceneComponent* NewMoved)
{
	if (Translation.IsNearlyZero(0.01))
	{
		// Pelo valor dado, e não pelo quatérnio: um giro de mais de meia volta teria o sentido trocado.
		const FVector Degrees(-Rotation.Roll, -Rotation.Pitch, Rotation.Yaw);
		const int32 Used = FMath::Abs(Degrees.X) > FMath::Abs(Degrees.Y) ? (FMath::Abs(Degrees.X) > FMath::Abs(Degrees.Z) ? 0 : 2) : (FMath::Abs(Degrees.Y) > FMath::Abs(Degrees.Z) ? 1 : 2);
		FVector Turn = FVector::ZeroVector;
		Turn[Used] = Degrees[Used] < 0.0 ? -1.0 : 1.0;
		// Só um eixo de cada vez no caso comum; com mais de um, o caminho mais curto entre os dois.
		const bool bSingle = FMath::IsNearlyEqual(Degrees.Size(), FMath::Abs(Degrees[Used]), 0.01);
		FVector QuatAxis;
		double Angle = 0.0;
		Rotation.Quaternion().GetShortestArcWith(FQuat::Identity).ToAxisAndAngle(QuatAxis, Angle);
		Kind = EHMMechanismKind::Hinge;
		Axis = bSingle ? Turn : QuatAxis;
		Range = static_cast<float>(bSingle ? FMath::Abs(Degrees[Used]) : FMath::RadiansToDegrees(Angle));
	}
	else
	{
		Kind = EHMMechanismKind::Slide;
		Axis = Translation.GetSafeNormal();
		Range = static_cast<float>(Translation.Size());
	}
	Setup(NewMoved);
}

FTransform UHMMechanismComponent::GetTransformAt(double Position) const
{
	const FTransform Local = Kind == EHMMechanismKind::Hinge ? FTransform(FQuat(Axis, FMath::DegreesToRadians(Position))) : FTransform(Axis * Position);
	return Local * Rest;
}

FTransform UHMMechanismComponent::Predict(const FTransform& World, double Position) const
{
	return Carry(World, Motion.Position, FMath::Clamp(Position, 0.0, static_cast<double>(Range)));
}

FTransform UHMMechanismComponent::Carry(const FTransform& World, double From, double To) const
{
	return World * GetTransformAt(From).Inverse() * GetTransformAt(To);
}

FVector UHMMechanismComponent::GetPointVelocity(const FVector& World) const
{
	const FVector WorldAxis = Rest.TransformVectorNoScale(Axis);
	return Kind == EHMMechanismKind::Hinge ? (WorldAxis * FMath::DegreesToRadians(Motion.Velocity)) ^ (World - Rest.GetLocation()) : WorldAxis * Motion.Velocity;
}

void UHMMechanismComponent::GetSolids(TArray<UPrimitiveComponent*, TInlineAllocator<4>>& OutSolids) const
{
	if (const USceneComponent* Root = Moved.Get())
	{
		const auto Add = [&OutSolids](USceneComponent* Component)
		{
			UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component);
			if (Primitive && Primitive->IsQueryCollisionEnabled())
			{
				OutSolids.Add(Primitive);
			}
		};
		Add(Moved.Get());
		TArray<USceneComponent*> Children;
		Root->GetChildrenComponents(true, Children);
		for (USceneComponent* Child : Children)
		{
			Add(Child);
		}
	}
}

// --- Obstrução ---

EHMMechanismBlock UHMMechanismComponent::FindBlock(double Position, const AActor* Ignored, AActor** OutOther) const
{
	if (!bReady || !GetWorld())
	{
		return EHMMechanismBlock::None;
	}
	const FTransform Now = GetTransformAt(Motion.Position);
	const FTransform Then = GetTransformAt(Position);
	const FTransform Step = Now.Inverse() * Then;
	TArray<UPrimitiveComponent*, TInlineAllocator<4>> Solids;
	GetSolids(Solids);
	for (const UPrimitiveComponent* Solid : Solids)
	{
		const FTransform Placed = Solid->GetComponentTransform() * Step;
		FComponentQueryParams Params(SCENE_QUERY_STAT(HMMechanismBlock), GetOwner());
		if (Ignored)
		{
			Params.AddIgnoredActor(Ignored);
		}
		FCollisionObjectQueryParams Objects(ECC_Pawn);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
		TArray<FOverlapResult> Found;
		GetWorld()->ComponentOverlapMulti(Found, Solid, Placed.GetLocation(), Placed.GetRotation(), Params, Objects);
		for (const FOverlapResult& Entry : Found)
		{
			UPrimitiveComponent* Other = Entry.Component.Get();
			AActor* Actor = Entry.GetActor();
			if (!Other || !Actor || Neighbours.Contains(Entry.Component))
			{
				continue;
			}
			if (const FTransform* AtRest = CloseNeighbours.Find(Entry.Component); AtRest && AtRest->Equals(Other->GetComponentTransform(), 0.1))
			{
				continue;
			}
			const bool bCharacter = Actor->IsA<APawn>();
			if (bCharacter && Other != Actor->GetRootComponent())
			{
				// A malha e o que ela carrega não seguram uma porta; a cápsula, sim.
				continue;
			}
			if (Other->GetCollisionResponseToComponent(const_cast<UPrimitiveComponent*>(Solid)) != ECR_Block || Solid->GetCollisionResponseToComponent(Other) != ECR_Block)
			{
				continue;
			}
			if (bCharacter)
			{
				// Encostado não é no caminho: a cápsula é conferida mais estreita, no lugar relativo em que a peça a encontraria.
				FCollisionShape Shape = Other->GetCollisionShape();
				if (Shape.IsCapsule())
				{
					Shape = FCollisionShape::MakeCapsule(FMath::Max(1.0f, Shape.GetCapsuleRadius() - HumanMotion::MechanismPrivate::CharacterSkin), Shape.GetCapsuleHalfHeight());
				}
				const FTransform Relative = Other->GetComponentTransform() * Step.Inverse();
				if (!const_cast<UPrimitiveComponent*>(Solid)->OverlapComponent(Relative.GetLocation(), Relative.GetRotation(), Shape))
				{
					continue;
				}
			}
			if (OutOther)
			{
				*OutOther = Actor;
			}
			return bCharacter ? EHMMechanismBlock::Character : EHMMechanismBlock::Object;
		}
	}
	return EHMMechanismBlock::None;
}

bool UHMMechanismComponent::IsInSweep(const FVector& Feet, double Radius, double HalfHeight, double Goal) const
{
	using namespace HumanMotion::MechanismPrivate;

	TArray<UPrimitiveComponent*, TInlineAllocator<4>> Solids;
	GetSolids(Solids);
	const FTransform Body(Feet + FVector::UpVector * (HalfHeight + 2.0));
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(static_cast<float>(Radius), static_cast<float>(HalfHeight));
	const FTransform Now = GetTransformAt(Motion.Position);
	for (int32 Sample = 0; Sample <= SweepSamples; ++Sample)
	{
		const FTransform Step = Now.Inverse() * GetTransformAt(FMath::Lerp(Motion.Position, Goal, static_cast<double>(Sample) / SweepSamples));
		const FTransform Relative = Body * Step.Inverse();
		for (UPrimitiveComponent* Solid : Solids)
		{
			if (Solid->OverlapComponent(Relative.GetLocation(), Relative.GetRotation(), Shape))
			{
				return true;
			}
		}
	}
	return false;
}

EHMMechanismBlock UHMMechanismComponent::Apply(const FHMMechanismMotion& Previous)
{
	AActor* Other = nullptr;
	const FHMMechanismMotion Next = Motion;
	// O caminho se mede de onde a peça está de fato, e não de onde ela quer ir.
	Motion = Previous;
	const EHMMechanismBlock Block = Next.Position != Previous.Position ? FindBlock(Next.Position, nullptr, &Other) : EHMMechanismBlock::None;
	if (Block != EHMMechanismBlock::None)
	{
		// Quem já está dentro dela pode sair: só o que a aperta mais a segura.
		Blocker = Other;
		LastBlock = Block;
		Motion.Velocity = 0.0;
		return Block;
	}
	Motion = Next;
	LastBlock = EHMMechanismBlock::None;
	if (USceneComponent* Component = Moved.Get())
	{
		Component->SetWorldTransform(GetTransformAt(Motion.Position));
	}
	return EHMMechanismBlock::None;
}

// --- Mão ---

void UHMMechanismComponent::FaceUser(const FVector& UserLocation, const FVector& Contact)
{
	if (!bSwingsBothWays || Kind != EHMMechanismKind::Hinge || Motion.Position > 0.02 * Range || IsMoving())
	{
		return;
	}
	const FVector Opening = Rest.TransformVectorNoScale(Axis) ^ (Contact - Rest.GetLocation());
	if ((Opening | (UserLocation - Contact)) > 0.0)
	{
		Axis = -Axis;
		Motion = FHMMechanismMotion();
	}
}

bool UHMMechanismComponent::BeginDrive(AActor* User)
{
	if (!bReady)
	{
		return false;
	}
	if (Hold != EHMMechanismBlock::None)
	{
		OnRefused.Broadcast(this, User, Hold);
		return false;
	}
	DriveGoal = GetGoal();
	DriveStart = Motion.Position;
	// Quem segura uma peça que ainda andava a detém antes de levá-la.
	Motion.Velocity = 0.0;
	SelfGoal = PushGoal = -1.0;
	Driver = User;
	bDriven = true;
	SetComponentTickEnabled(false);
	OnDriven.Broadcast(this, User);
	return true;
}

EHMMechanismBlock UHMMechanismComponent::Drive(const FVector& Contact, double Grip, double DeltaTime)
{
	if (!bDriven || DeltaTime <= 0.0)
	{
		return EHMMechanismBlock::None;
	}
	double Speed = Settings.DriveSpeed;
	if (Kind == EHMMechanismKind::Hinge)
	{
		// Longe do eixo o mesmo giro leva a mão mais depressa.
		const FVector Arm = Rest.InverseTransformVectorNoScale(Contact - Rest.GetLocation());
		const double Radius = FVector::VectorPlaneProject(Arm, Axis).Size();
		Speed = FMath::Min(Speed, FMath::RadiansToDegrees(Settings.MaxHandSpeed / FMath::Max(Radius, 1.0)));
	}
	else
	{
		Speed = FMath::Min<double>(Speed, Settings.MaxHandSpeed);
	}
	const FHMMechanismMotion Previous = Motion;
	const bool bToEnd = Settings.ReleaseFraction >= 1.0f;
	Motion.Drive(DriveGoal, Speed * FMath::Clamp(Grip, 0.0, 1.0), Settings.DriveAcceleration, bToEnd, Range, DeltaTime);
	return Apply(Previous);
}

void UHMMechanismComponent::EndDrive(bool bPush)
{
	if (!bDriven)
	{
		return;
	}
	bDriven = false;
	const double Final = FMath::Lerp(DriveStart, DriveGoal, static_cast<double>(Settings.PushFraction));
	HeldUpTime = 0.0;
	PushGoal = bPush && (Final - Motion.Position) * (DriveGoal - DriveStart) > 0.0 ? Final : -1.0;
	if (Motion.IsMoving() || PushGoal >= 0.0)
	{
		SetComponentTickEnabled(true);
	}
	else
	{
		OnSettled.Broadcast(this, Driver.Get());
	}
}

double UHMMechanismComponent::GetDriveProgress() const
{
	const double Whole = DriveGoal - DriveStart;
	return FMath::Abs(Whole) > UE_DOUBLE_KINDA_SMALL_NUMBER ? FMath::Clamp((Motion.Position - DriveStart) / Whole, 0.0, 1.0) : 1.0;
}

bool UHMMechanismComponent::ShouldRelease() const
{
	const double Whole = FMath::Max<double>(Range, UE_DOUBLE_KINDA_SMALL_NUMBER);
	const double Done = FMath::Abs(DriveGoal - Motion.Position) / Whole;
	return Done <= FMath::Max(1.0 - Settings.ReleaseFraction, 0.002);
}

// --- Movimento próprio ---

void UHMMechanismComponent::SetFraction(float NewFraction)
{
	if (!bReady)
	{
		return;
	}
	bDriven = false;
	SelfGoal = PushGoal = -1.0;
	Motion.Position = FMath::Clamp(static_cast<double>(NewFraction), 0.0, 1.0) * Range;
	Motion.Velocity = 0.0;
	SetComponentTickEnabled(false);
	if (USceneComponent* Component = Moved.Get())
	{
		Component->SetWorldTransform(GetTransformAt(Motion.Position), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void UHMMechanismComponent::MoveTo(float NewFraction)
{
	if (bReady && !bDriven)
	{
		SelfGoal = FMath::Clamp(static_cast<double>(NewFraction), 0.0, 1.0) * Range;
		SetComponentTickEnabled(true);
	}
}

void UHMMechanismComponent::HandleBodyHit(UPrimitiveComponent* Solid, AActor* Other, UPrimitiveComponent* OtherComponent, FVector Impulse, const FHitResult& Hit)
{
	using namespace HumanMotion::MechanismPrivate;

	const ACharacter* Character = Cast<ACharacter>(Other);
	if (!bReady || bDriven || Hold != EHMMechanismBlock::None || !Character)
	{
		return;
	}
	const FVector Going = Character->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
	const FVector Arm = FVector::VectorPlaneProject(Hit.ImpactPoint - Rest.GetLocation(), Rest.TransformVectorNoScale(Axis));
	double Along = (Rest.TransformVectorNoScale(Axis) ^ Arm).GetSafeNormal() | Going;
	if (FMath::Abs(Along) < 0.2)
	{
		return;
	}
	if (Along < 0.0 && Motion.Position < 0.02 * Range)
	{
		Axis = -Axis;
		Motion = FHMMechanismMotion();
		Along = -Along;
	}
	BodyGoal = Along > 0.0 ? Range : 0.0;
	BodySpeed = FMath::Min(MaxBodySpeed, FMath::RadiansToDegrees(Character->GetCharacterMovement()->GetMaxSpeed() * FMath::Abs(Along) / FMath::Max(Arm.Size(), 15.0)));
	BodyTime = BodyHold;
	SelfGoal = PushGoal = -1.0;
	Driver = Other;
	SetComponentTickEnabled(true);
}

void UHMMechanismComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bReady || bDriven || DeltaTime <= 0.0f)
	{
		return;
	}
	const FHMMechanismMotion Previous = Motion;
	if (SelfGoal >= 0.0)
	{
		Motion.Drive(SelfGoal, Settings.DriveSpeed, Settings.DriveAcceleration, true, Range, DeltaTime);
		if (Motion.Position == SelfGoal)
		{
			SelfGoal = -1.0;
			Motion.Velocity = 0.0;
		}
	}
	else if (BodyTime > 0.0)
	{
		BodyTime -= DeltaTime;
		Motion.Drive(BodyGoal, BodySpeed, HumanMotion::MechanismPrivate::BodyAcceleration, false, Range, DeltaTime);
	}
	else if (PushGoal < 0.0 || !Motion.Push(Settings, PushGoal, DeltaTime))
	{
		Motion.Coast(Settings, Range, DeltaTime);
	}
	const EHMMechanismBlock Block = Apply(Previous);
	if (Block == EHMMechanismBlock::Character && PushGoal >= 0.0 && HeldUpTime < HumanMotion::MechanismPrivate::MaxHeldUp)
	{
		// Encosta em quem puxou e espera o passo para trás.
		HeldUpTime += DeltaTime;
		return;
	}
	if (Block != EHMMechanismBlock::None)
	{
		// O que está no caminho gasta o impulso.
		PushGoal = -1.0;
	}
	if (Block == EHMMechanismBlock::None ? !Motion.IsMoving() && SelfGoal < 0.0 && BodyTime <= 0.0 : SelfGoal < 0.0 && BodyTime <= 0.0)
	{
		SetComponentTickEnabled(false);
		OnSettled.Broadcast(this, Driver.Get());
	}
}

// --- Pontos de contato ---

int32 UHMMechanismComponent::BuildContactPoints(UHMInteractionTargetComponent& Target, double Height, const FHMContactHint& Hint) const
{
	using namespace HumanMotion::MechanismPrivate;

	TArray<UPrimitiveComponent*, TInlineAllocator<4>> Solids;
	GetSolids(Solids);
	if (!bReady || Solids.IsEmpty())
	{
		return 0;
	}
	const FTransform Now = GetTransformAt(Motion.Position);
	FBox Box(ForceInit);
	for (const UPrimitiveComponent* Solid : Solids)
	{
		Box += Solid->CalcBounds(Solid->GetComponentTransform().GetRelativeTransform(Now)).GetBox();
	}
	const FVector Size = Box.GetSize();
	const FVector Center = Box.GetCenter();

	// Direção da face, na peça: a mais fina que não seja o eixo do giro. Numa gaveta, a que ela segue ao abrir.
	FVector Face = FVector::ZeroVector;
	FVector Place = Center;
	if (Kind == EHMMechanismKind::Slide)
	{
		const FVector Along = bRestIsOpen ? -Axis : Axis;
		const int32 Main = FMath::Abs(Along.X) > 0.7 ? 0 : FMath::Abs(Along.Y) > 0.7 ? 1 : 2;
		if (Main == 2)
		{
			// O que sobe e desce é segurado pela frente, e não por cima.
			Face[Size.X < Size.Y ? 0 : 1] = 1.0;
		}
		else
		{
			// Uma porta de correr se empurra pela face, perto da borda; uma gaveta se puxa pela frente.
			const int32 Side = 1 - Main;
			const bool bPanel = Size[Main] > 3.0 * Size[Side] && Size.Z > 1.5 * Size[Side];
			Face[bPanel ? Side : Main] = FMath::Sign(bPanel ? 1.0 : Along[Main]);
		}
	}
	else
	{
		const int32 Pivot = FMath::Abs(Axis.X) > 0.7 ? 0 : FMath::Abs(Axis.Y) > 0.7 ? 1 : 2;
		const int32 A = (Pivot + 1) % 3;
		const int32 B = (Pivot + 2) % 3;
		const int32 Thin = Size[A] < Size[B] ? A : B;
		const int32 Wide = Thin == A ? B : A;
		Face[Thin] = 1.0;
		const double Far = FMath::Abs(Box.Max[Wide]) > FMath::Abs(Box.Min[Wide]) ? Box.Max[Wide] : Box.Min[Wide];
		if (Size[Wide] > SmallPart)
		{
			// Numa folha inteira a mão fica mais para dentro: rente à borda ela bateria no batente.
			Place[Wide] = Far - FMath::Sign(Far) * FMath::Clamp(Size[Wide] * LeafInset, HandInset, MaxLeafInset);
		}
	}
	const bool bHinted = !Hint.Face.IsNearlyZero();
	if (bHinted)
	{
		Face = Hint.Face.GetSafeNormal();
	}
	Place += Hint.Offset;
	const FVector WorldCenter = Now.TransformPosition(Place);
	FVector Wanted = WorldCenter;
	const double Tall = FMath::Abs(Now.TransformVectorNoScale(FVector(0.0, 0.0, 1.0)).Z) > 0.7 ? Size.Z : 0.0;
	if (Tall > 2.0 * SmallPart)
	{
		// Height conta do piso da peça: uma folha inteira vai até ele, e um armário alto é tocado na parte de baixo.
		const double Low = WorldCenter.Z - 0.5 * Tall;
		Wanted.Z = FMath::Clamp(Low + (Tall > 150.0 ? Height : 0.5 * Tall), Low + 12.0, Low + Tall - 12.0);
	}

	TArray<FHMInteractionPoint> Points;
	const FHMInteractionPoint Pattern = Target.Points.IsEmpty() ? FHMInteractionPoint() : Target.Points[0];
	const double Depth = FVector::DotProduct(Size, Face.GetAbs());
	const bool bOneSide = bHinted || (Kind == EHMMechanismKind::Slide && FMath::Abs(Axis.Z) < 0.7 && FMath::Abs(Axis | Face) > 0.7);
	for (int32 Side = 0; Side < (bOneSide ? 1 : 2); ++Side)
	{
		const FVector Outward = Now.TransformVectorNoScale(Face * (Side == 0 ? 1.0 : -1.0)).GetSafeNormal();
		const FVector Start = Wanted + Outward * (0.5 * Depth + TraceReach);
		const FVector End = Wanted - Outward * 0.5 * Depth;
		FHitResult Best;
		double BestDistance = UE_DOUBLE_BIG_NUMBER;
		for (UPrimitiveComponent* Solid : Solids)
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(HMMechanismPoint), true);
			if (Solid->LineTraceComponent(Hit, Start, End, Params) && Hit.Distance < BestDistance)
			{
				Best = Hit;
				BestDistance = Hit.Distance;
			}
		}
		if (BestDistance == UE_DOUBLE_BIG_NUMBER)
		{
			continue;
		}
		FHMInteractionPoint Point = Pattern;
		Point.Id = Side == 0 ? TEXT("Frente") : TEXT("Verso");
		// A normal da peça, e não a do triângulo: um puxador ou uma quina arredondada viraria a palma de lado.
		// Deitada, os dedos apontam para o eixo.
		const FVector Fingers = bHinted ? Now.TransformVectorNoScale(Hint.Fingers) : FMath::Abs(Outward.Z) < 0.7 ? FVector::UpVector
			: (Now.GetLocation() - Best.ImpactPoint).GetSafeNormal2D();
		const FTransform World(FRotationMatrix::MakeFromZX(Outward, Fingers.IsNearlyZero() ? FVector::ForwardVector : Fingers).ToQuat(), Best.ImpactPoint);
		Point.Transform = World.GetRelativeTransform(Target.GetComponentTransform());
		Points.Add(Point);
	}
	if (!Points.IsEmpty())
	{
		Target.Points = Points;
	}
	return Points.Num();
}
