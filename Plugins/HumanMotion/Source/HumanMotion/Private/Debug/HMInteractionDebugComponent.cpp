// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Debug/HMInteractionDebugComponent.h"

#include "AnimationRuntime.h"
#include "BodyControl/HMBodyControlComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HumanMotionLog.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Locomotion/HMLocomotionComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMInteractionDebugComponent)

#define LOCTEXT_NAMESPACE "HMInteractionDebugComponent"

namespace HumanMotion::InteractionDebugPrivate
{
	using EFlags = EHMInteractionDrawFlags;

	/** Na ordem de CycleView. */
	constexpr EFlags Views[] =
	{
		EFlags::None,
		EFlags::Candidates | EFlags::Contact | EFlags::Path,
		EFlags::Reach | EFlags::Stances | EFlags::Queries,
		EFlags::Arm | EFlags::Balance | EFlags::Gaze | EFlags::Contact,
		EFlags::All
	};

	FText GetViewName(int32 View)
	{
		switch (View)
		{
		case 1: return LOCTEXT("ViewEssential", "essencial");
		case 2: return LOCTEXT("ViewApproach", "aproximação");
		case 3: return LOCTEXT("ViewBody", "corpo");
		case 4: return LOCTEXT("ViewAll", "tudo");
		case 0:
		default: return LOCTEXT("ViewNone", "nenhuma");
		}
	}

	bool HasFlag(int32 Flags, EFlags Flag)
	{
		return (Flags & static_cast<int32>(Flag)) != 0;
	}

#if ENABLE_DRAW_DEBUG
	/** Evita que linhas no plano do piso disputem profundidade com ele. cm. */
	constexpr double GroundLift = 1.0;
	/** Folga entre um ponto e o texto dele. cm. */
	constexpr double TextLift = 6.0;
	constexpr double NormalLength = 12.0;
	constexpr double FaceLength = 40.0;

	constexpr FColor GoodColor(56, 180, 139);
	constexpr FColor CautionColor(238, 179, 58);
	constexpr FColor BadColor(238, 90, 74);
	constexpr FColor MutedColor(140, 147, 158);
	constexpr FColor PlannedColor(70, 205, 220);
	constexpr FColor ExecutedColor(178, 132, 245);
	constexpr FColor BodyColor(79, 157, 247);
	constexpr FColor NormalColor(200, 206, 214);

	FColor GetClassColor(EHMReachClass Class)
	{
		switch (Class)
		{
		case EHMReachClass::DirectReach:
			return GoodColor;
		case EHMReachClass::UpperBodyReach:
			return PlannedColor;
		case EHMReachClass::FullBodyReach:
			return BodyColor;
		case EHMReachClass::RequiresTurn:
		case EHMReachClass::RequiresStep:
		case EHMReachClass::RequiresApproach:
			return CautionColor;
		case EHMReachClass::Blocked:
		case EHMReachClass::OutOfReach:
			return BadColor;
		case EHMReachClass::InvalidTarget:
		default:
			return MutedColor;
		}
	}

	/** Vírgula decimal, como no HUD. */
	FString Number(double Value, int32 Decimals)
	{
		FString Out = FString::Printf(TEXT("%.*f"), Decimals, Value);
		Out.ReplaceCharInline(TEXT('.'), TEXT(','));
		return Out;
	}

	void PaintLine(const UWorld& World, const FVector& Start, const FVector& End, const FColor& Color, float Thickness)
	{
		DrawDebugLine(&World, Start, End, Color, false, 0.0f, SDPG_Foreground, Thickness);
	}

	void PaintPoint(const UWorld& World, const FVector& Position, const FColor& Color, float Size)
	{
		DrawDebugPoint(&World, Position, Size, Color, false, 0.0f, SDPG_Foreground);
	}

	void PaintArrow(const UWorld& World, const FVector& Start, const FVector& Offset, const FColor& Color, float Thickness)
	{
		if (Offset.SizeSquared() > 1.0)
		{
			DrawDebugDirectionalArrow(&World, Start, Start + Offset, 20.0f, Color, false, 0.0f, SDPG_Foreground, Thickness);
		}
	}

	/** Meia volta em torno de Forward, no plano que ele forma com Side. */
	void PaintHalfCircle(const UWorld& World, const FVector& Center, const FVector& Forward, const FVector& Side, double Radius, const FColor& Color, float Thickness)
	{
		constexpr int32 NumSegments = 16;
		FVector Previous = Center - Side * Radius;
		for (int32 Index = 1; Index <= NumSegments; ++Index)
		{
			const double Angle = UE_DOUBLE_PI * (static_cast<double>(Index) / NumSegments - 0.5);
			const FVector Next = Center + (Forward * FMath::Cos(Angle) + Side * FMath::Sin(Angle)) * Radius;
			PaintLine(World, Previous, Next, Color, Thickness);
			Previous = Next;
		}
	}

	void PaintPolyline(const UWorld& World, TConstArrayView<FVector> Points, const FColor& Color, float Thickness)
	{
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			PaintLine(World, Points[Index - 1], Points[Index], Color, Thickness);
		}
	}

	constexpr UWorld::ELineBatcherType BatcherTypes[] = { UWorld::ELineBatcherType::World, UWorld::ELineBatcherType::Foreground };

	/**
	 * O batcher só esvazia quando a viewport é desenhada; em pausa, nada expira. Repetir o desenho com a janela minimizada acumularia
	 * memória sem mostrar nada, então cada desenho deixa uma primitiva marcada. Aqui um quadro pode ter só pontos, sem nenhuma linha.
	 */
	bool IsPreviousDrawPending(const UWorld& World, uint32 Mark)
	{
		for (const UWorld::ELineBatcherType Type : BatcherTypes)
		{
			const ULineBatchComponent* Batcher = World.GetLineBatcher(Type);
			if (Batcher && (Batcher->BatchedLines.ContainsByPredicate([Mark](const FBatchedLine& Line) { return Line.BatchID == Mark; })
				|| Batcher->BatchedPoints.ContainsByPredicate([Mark](const FBatchedPoint& Point) { return Point.BatchID == Mark; })))
			{
				return true;
			}
		}
		return false;
	}
#endif
}

UHMInteractionDebugComponent::UHMInteractionDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHMInteractionDebugComponent::BeginPlay()
{
	Super::BeginPlay();
	if (DrawFlags != 0)
	{
		Bind();
	}
}

void UHMInteractionDebugComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Unbind();
	Super::EndPlay(EndPlayReason);
}

void UHMInteractionDebugComponent::SetDrawFlags(int32 NewFlags)
{
	DrawFlags = NewFlags & static_cast<int32>(EHMInteractionDrawFlags::All);
	// Antes do BeginPlay basta guardar a intenção.
	if (!HasBegunPlay())
	{
		return;
	}
	if (DrawFlags == 0)
	{
		Unbind();
	}
	else if (TickEndHandle.IsValid())
	{
		UpdateRecording(DrawFlags);
	}
	else
	{
		Bind();
	}
}

FText UHMInteractionDebugComponent::CycleView()
{
	using namespace HumanMotion::InteractionDebugPrivate;

	int32 Current = INDEX_NONE;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Views); ++Index)
	{
		if (static_cast<int32>(Views[Index]) == DrawFlags)
		{
			Current = Index;
		}
	}
	const int32 Next = (Current + 1) % UE_ARRAY_COUNT(Views);
	SetDrawFlags(static_cast<int32>(Views[Next]));
	return GetViewName(Next);
}

void UHMInteractionDebugComponent::SetCharacter(AActor* NewCharacter)
{
	Unbind();
	Character = NewCharacter;
	if (DrawFlags != 0 && HasBegunPlay())
	{
		Bind();
	}
}

void UHMInteractionDebugComponent::Bind()
{
	Unbind();
#if ENABLE_DRAW_DEBUG
	// Um personagem escolhido e já destruído não é trocado pelo dono.
	const AActor* Observed = Character.IsExplicitlyNull() ? GetOwner() : Character.Get();
	Interaction = Observed ? Observed->FindComponentByClass<UHMInteractionComponent>() : nullptr;
	Reach = Observed ? Observed->FindComponentByClass<UHMReachComponent>() : nullptr;
	Awareness = Observed ? Observed->FindComponentByClass<UHMSpatialAwarenessComponent>() : nullptr;
	Locomotion = Observed ? Observed->FindComponentByClass<UHMLocomotionComponent>() : nullptr;
	BodyControl = Observed ? Observed->FindComponentByClass<UHMBodyControlComponent>() : nullptr;
	if (!Interaction.IsValid() && !Reach.IsValid() && !Awareness.IsValid())
	{
		UE_LOG(LogHumanMotion, Warning, TEXT("%s: visuais da interação ligados sem os componentes dela em %s; nada será desenhado."), *GetPathNameSafe(this), *GetNameSafe(Observed));
		return;
	}
	TickEndHandle = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &UHMInteractionDebugComponent::HandleWorldTickEnd);
	UpdateRecording(DrawFlags);
#endif
}

void UHMInteractionDebugComponent::Unbind()
{
	UpdateRecording(0);
	FWorldDelegates::OnWorldTickEnd.Remove(TickEndHandle);
	TickEndHandle.Reset();
	ClearTexts();
}

void UHMInteractionDebugComponent::UpdateRecording(int32 Flags)
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const bool bStances = HasFlag(Flags, EFlags::Stances);
	if (bStances != bRecordingStances)
	{
		bRecordingStances = bStances;
		if (UHMInteractionComponent* Source = Interaction.Get())
		{
			Source->SetRecordStances(bStances);
		}
	}
	const bool bQueries = HasFlag(Flags, EFlags::Queries);
	if (bQueries != bRecordingQueries)
	{
		bRecordingQueries = bQueries;
		if (UHMSpatialAwarenessComponent* Source = Awareness.Get())
		{
			Source->SetRecordQueries(bQueries);
		}
	}
}

void UHMInteractionDebugComponent::ClearTexts()
{
	if (AHUD* HUD = TextHUD.Get())
	{
		// Só os que não expiram: os que outro sistema pôs no mesmo ator, com prazo, ficam.
		HUD->RemoveDebugText(GetOwner(), true);
	}
	TextHUD.Reset();
}

void UHMInteractionDebugComponent::HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
#if ENABLE_DRAW_DEBUG
	using namespace HumanMotion::InteractionDebugPrivate;

	if (!World || World != GetWorld())
	{
		return;
	}
	const uint32 Mark = PointerHash(this);
	if (IsPreviousDrawPending(*World, Mark))
	{
		return;
	}

	ClearTexts();
	const APlayerController* Controller = World->GetFirstPlayerController();
	TextHUD = Controller ? Controller->GetHUD() : nullptr;

	int32 LinesBefore[UE_ARRAY_COUNT(BatcherTypes)] = {};
	int32 PointsBefore[UE_ARRAY_COUNT(BatcherTypes)] = {};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(BatcherTypes); ++Index)
	{
		const ULineBatchComponent* Batcher = World->GetLineBatcher(BatcherTypes[Index]);
		LinesBefore[Index] = Batcher ? Batcher->BatchedLines.Num() : 0;
		PointsBefore[Index] = Batcher ? Batcher->BatchedPoints.Num() : 0;
	}

	if (HasFlag(DrawFlags, EFlags::Queries))
	{
		DrawQueries(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Stances))
	{
		DrawStances(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Reach))
	{
		DrawReach(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Candidates))
	{
		DrawCandidates(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Path))
	{
		DrawPath(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Balance))
	{
		DrawBalance(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Arm))
	{
		DrawArm(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Contact))
	{
		DrawContact(*World);
	}
	if (HasFlag(DrawFlags, EFlags::Gaze))
	{
		DrawGaze(*World);
	}

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(BatcherTypes); ++Index)
	{
		ULineBatchComponent* Batcher = World->GetLineBatcher(BatcherTypes[Index]);
		if (Batcher && Batcher->BatchedLines.Num() > LinesBefore[Index])
		{
			Batcher->BatchedLines.Last().BatchID = Mark;
		}
		if (Batcher && Batcher->BatchedPoints.Num() > PointsBefore[Index])
		{
			Batcher->BatchedPoints.Last().BatchID = Mark;
		}
	}
#endif
}

#if ENABLE_DRAW_DEBUG

void UHMInteractionDebugComponent::PaintText(const FVector& Location, const FString& Text, const FColor& Color) const
{
	if (AHUD* HUD = TextHUD.Get())
	{
		// Sem prazo: um texto que expirasse sumiria em pausa, quando as linhas do quadro anterior ainda estão na tela.
		HUD->AddDebugText(Text, GetOwner(), -1.0f, Location, Location, Color, true, true, false, nullptr, 1.0f, true);
	}
}

FHMInteractionPointRef UHMInteractionDebugComponent::GetFocus() const
{
	const UHMInteractionComponent* Source = Interaction.Get();
	if (Source && Source->IsInteracting())
	{
		return Source->GetRecord().Target;
	}
	return Awareness.IsValid() ? Awareness->GetSelected() : FHMInteractionPointRef();
}

const FHMBodyReachSolution* UHMInteractionDebugComponent::FindSolution(FTransform& OutBodyToWorld) const
{
	const UHMReachComponent* Body = Reach.Get();
	if (!Body || !Body->HasBody())
	{
		return nullptr;
	}
	if (Body->IsActive())
	{
		OutBodyToWorld = Body->GetBodyToWorld();
		return Body->GetSolution().IsReachable() ? &Body->GetSolution() : nullptr;
	}
	const FHMInteractionCandidate* Candidate = Awareness.IsValid() ? Awareness->FindCandidate(GetFocus()) : nullptr;
	if (!Candidate || !Candidate->Reach.IsReachable())
	{
		return nullptr;
	}
	OutBodyToWorld = Awareness->GetBodyFrame();
	return &Candidate->Reach;
}

bool UHMInteractionDebugComponent::GetFace(FVector& OutLocation, FVector& OutDirection) const
{
	const ACharacter* Observed = Locomotion.IsValid() ? Cast<ACharacter>(Locomotion->GetOwner()) : nullptr;
	const USkeletalMeshComponent* Mesh = Observed ? Observed->GetMesh() : nullptr;
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const int32 Bone = Asset ? Asset->GetRefSkeleton().FindBoneIndex(HeadBone) : INDEX_NONE;
	if (Bone == INDEX_NONE || !Mesh->GetComponentSpaceTransforms().IsValidIndex(Bone))
	{
		return false;
	}
	const FTransform Head = Mesh->GetComponentSpaceTransforms()[Bone] * Mesh->GetComponentTransform();
	// Pela convenção da engine, a malha de referência olha para +Y. O eixo do osso muda de um esqueleto para outro.
	const FQuat Reference = FAnimationRuntime::GetComponentSpaceTransformRefPose(Asset->GetRefSkeleton(), Bone).GetRotation();
	OutLocation = Head.GetLocation();
	OutDirection = Head.GetRotation().RotateVector(Reference.UnrotateVector(FVector::YAxisVector));
	return true;
}

void UHMInteractionDebugComponent::DrawCandidates(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const UHMSpatialAwarenessComponent* Source = Awareness.Get();
	if (!Source)
	{
		return;
	}
	const FHMInteractionPointRef Focus = GetFocus();
	for (const FHMInteractionCandidate& Candidate : Source->GetCandidates())
	{
		const bool bRejected = Candidate.Rejection != EHMReachReason::None;
		const FColor Color = bRejected ? MutedColor : GetClassColor(Candidate.Reach.Class);
		PaintPoint(World, Candidate.Location, Color, Candidate.Ref == Focus ? 14.0f : 8.0f);

		const FString Distance = Number(Candidate.Distance, 0) + TEXT(" cm");
		const FString Class = HumanMotion::Reach::ToString(Candidate.Reach.Class);
		// A nota de um rejeitado é sempre zero: no lugar dela vai o motivo.
		const FString Text = bRejected
			? Distance + TEXT(" · ") + Class + TEXT("\n") + HumanMotion::Reach::ToString(Candidate.Rejection)
			: Number(Candidate.Score, 2) + TEXT(" · ") + Distance + TEXT("\n") + Class;
		PaintText(Candidate.Location + FVector(0.0, 0.0, TextLift), Text, Color);
	}
}

void UHMInteractionDebugComponent::DrawReach(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const UHMReachComponent* Source = Reach.Get();
	if (!Source || !Source->HasBody())
	{
		return;
	}
	const FHMInteractionCandidate* Candidate = Awareness.IsValid() ? Awareness->FindCandidate(GetFocus()) : nullptr;
	const FColor Color = GetClassColor(Candidate ? Candidate->Reach.Class : EHMReachClass::InvalidTarget);
	const FTransform BodyToWorld = Source->GetBodyToWorld();
	const FVector Forward = BodyToWorld.GetUnitAxis(EAxis::X);
	const FVector Right = BodyToWorld.GetUnitAxis(EAxis::Y);
	const FVector Up = BodyToWorld.GetUnitAxis(EAxis::Z);
	const FHMReachLimits& Limits = Source->GetProfile().Limits;

	for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
	{
		const FHMArmGeometry& Arm = Source->GetBody().GetArm(Hand);
		if (!Arm.bValid)
		{
			continue;
		}
		// Do ombro ao punho: a mão ainda leva o contato mais longe.
		const FVector Shoulder = BodyToWorld.TransformPosition(Arm.Shoulder);
		const double Functional = Arm.GetLength() * Limits.MaxExtension;
		const double Comfortable = Arm.GetLength() * Limits.ComfortableExtension;
		PaintPoint(World, Shoulder, Color, 9.0f);
		PaintHalfCircle(World, Shoulder, Forward, Right, Functional, Color, 1.5f);
		PaintHalfCircle(World, Shoulder, Forward, Up, Functional, Color, 1.5f);
		PaintHalfCircle(World, Shoulder, Forward, Right, Comfortable, MutedColor, 0.5f);
		PaintHalfCircle(World, Shoulder, Forward, Up, Comfortable, MutedColor, 0.5f);
		if (Candidate && Candidate->Reach.Hand == Hand)
		{
			PaintLine(World, Shoulder, Candidate->Location, Color, 1.0f);
		}
	}
}

void UHMInteractionDebugComponent::DrawStances(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const UHMInteractionComponent* Source = Interaction.Get();
	if (!Source)
	{
		return;
	}
	const FVector Lift(0.0, 0.0, GroundLift);
	for (const HumanMotion::Reach::FStance& Stance : Source->GetStanceCandidates())
	{
		const bool bReachable = Stance.Reach.IsReachable();
		// Só as melhores são conferidas no mundo. Uma alcançável sem motivo pode não ter sido: por isso não é verde.
		const bool bRefused = bReachable && Stance.Rejection != EHMReachReason::None;
		const FColor Color = bRefused ? BadColor : bReachable ? BodyColor : MutedColor;
		const FVector Place = Stance.Location + Lift;
		PaintPoint(World, Place, Color, bReachable ? 8.0f : 4.0f);
		if (bReachable)
		{
			PaintLine(World, Place, Place + FRotator(0.0, Stance.Yaw, 0.0).Vector() * 10.0, Color, 1.0f);
		}
		if (bRefused)
		{
			PaintText(Place, HumanMotion::Reach::ToString(Stance.Rejection), Color);
		}
	}
	if (const HumanMotion::Reach::FStance* Chosen = Source->GetStance().GetPtrOrNull())
	{
		const FVector Place = Chosen->Location + Lift;
		DrawDebugCircle(&World, Place, 18.0, 24, GoodColor, false, 0.0f, SDPG_Foreground, 2.5f, FVector::XAxisVector, FVector::YAxisVector, false);
		PaintArrow(World, Place, FRotator(0.0, Chosen->Yaw, 0.0).Vector() * 35.0, GoodColor, 2.5f);
		PaintText(Place + FVector(0.0, 0.0, TextLift), Number(Chosen->Distance, 0) + TEXT(" cm · ") + Number(FMath::Abs(Chosen->Turn), 0) + TEXT("° · ")
			+ HumanMotion::Reach::ToString(Chosen->Reach.Class), GoodColor);
	}
}

void UHMInteractionDebugComponent::DrawPath(const UWorld& World)
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const UHMReachComponent* Source = Reach.Get();
	if (!Source)
	{
		return;
	}
	Source->GetPlannedPath(PathPoints);
	PaintPolyline(World, PathPoints, PlannedColor, 1.5f);
	PaintPolyline(World, Source->GetTrace(), ExecutedColor, 2.5f);
}

void UHMInteractionDebugComponent::DrawContact(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const FHMInteractionPointRef Focus = GetFocus();
	const UHMInteractionTargetComponent* Target = Focus.Target.Get();
	FHMInteractionPointState Point;
	const bool bHasTarget = Target && Target->GetPointState(Focus.Point, Point);
	const FVector Goal = Point.World.GetLocation();
	if (bHasTarget)
	{
		PaintPoint(World, Goal, NormalColor, 10.0f);
		if (Point.Point.bUseNormal)
		{
			PaintArrow(World, Goal, Point.GetNormal() * NormalLength, NormalColor, 1.5f);
		}
	}

	const UHMReachComponent* Source = Reach.Get();
	FTransform Palm;
	if (!Source || !Source->IsActive() || !Source->GetContactTransform(Source->GetStatus().Hand, Point.Point.Contact, Palm))
	{
		return;
	}
	const FHMReachStatus& Status = Source->GetStatus();
	const FColor Color = Status.bTouching ? GoodColor : CautionColor;
	PaintPoint(World, Palm.GetLocation(), Color, 10.0f);
	PaintArrow(World, Palm.GetLocation(), Palm.GetUnitAxis(EAxis::Z) * NormalLength, Color, 1.5f);
	// Na volta a mão se afasta de propósito: a distância até o alvo não é um erro.
	if (bHasTarget && Status.Phase >= EHMInteractionState::Reaching && Status.Phase < EHMInteractionState::Retracting)
	{
		PaintLine(World, Palm.GetLocation(), Goal, Color, 1.0f);
		PaintText(Palm.GetLocation() - FVector(0.0, 0.0, TextLift), Number(Status.LocationError, 1) + TEXT(" cm · ") + Number(Status.AngleError, 0) + TEXT("°"), Color);
	}
}

void UHMInteractionDebugComponent::DrawArm(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	FTransform BodyToWorld;
	const FHMBodyReachSolution* Solution = FindSolution(BodyToWorld);
	if (!Solution)
	{
		return;
	}
	const FColor Color = GetClassColor(Solution->Class);
	const FVector Joints[] =
	{
		BodyToWorld.TransformPosition(Solution->Shoulder),
		BodyToWorld.TransformPosition(Solution->Elbow),
		BodyToWorld.TransformPosition(Solution->Wrist)
	};
	PaintPolyline(World, Joints, Color, 3.0f);
	for (const FVector& Joint : Joints)
	{
		PaintPoint(World, Joint, Color, 9.0f);
	}
	PaintArrow(World, (Joints[0] + Joints[2]) * 0.5, BodyToWorld.TransformVectorNoScale(Solution->ElbowDirection) * 15.0, NormalColor, 1.0f);

	const FQuat Hand = BodyToWorld.GetRotation() * Solution->HandRotation;
	PaintArrow(World, Joints[2], Hand.GetAxisX() * 15.0, Color, 1.5f);
	PaintArrow(World, Joints[2], Hand.GetAxisZ() * 8.0, NormalColor, 1.0f);
}

void UHMInteractionDebugComponent::DrawBalance(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const UHMReachComponent* Source = Reach.Get();
	if (!Source || !Source->HasBody())
	{
		return;
	}
	const HumanMotion::Reach::FSupport Support = HumanMotion::Reach::MakeSupport(Source->GetBody());
	FTransform BodyToWorld = Source->GetBodyToWorld();
	const FHMBodyReachSolution* Solution = FindSolution(BodyToWorld);
	const FVector Mass = Solution ? Solution->CenterOfMass : HumanMotion::Reach::EstimateCenterOfMass(Source->GetBody());
	const double Margin = Solution ? Solution->BalanceMargin : Support.GetMargin(FVector2D(Mass));
	const FColor Color = Margin < 0.0 ? BadColor : Margin < Source->GetProfile().Limits.MinBalanceMargin ? CautionColor : GoodColor;

	const auto ToFloor = [&BodyToWorld](const FVector2D& Point) { return BodyToWorld.TransformPosition(FVector(Point, GroundLift)); };
	for (int32 Index = 0; Index < Support.Hull.Num(); ++Index)
	{
		PaintLine(World, ToFloor(Support.Hull[Index]), ToFloor(Support.Hull[(Index + 1) % Support.Hull.Num()]), Color, 2.0f);
	}
	const FVector Center = BodyToWorld.TransformPosition(Mass);
	const FVector Projection = ToFloor(FVector2D(Mass));
	PaintPoint(World, Center, Color, 12.0f);
	PaintPoint(World, Projection, Color, 10.0f);
	PaintLine(World, Center, Projection, Color, 1.0f);
	PaintText(Projection, (Solution ? TEXT("previsto: ") : TEXT("em pé: ")) + Number(Margin, 1) + TEXT(" cm"), Color);
}

void UHMInteractionDebugComponent::DrawGaze(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	FVector Head;
	FVector Direction;
	if (!GetFace(Head, Direction))
	{
		return;
	}
	PaintPoint(World, Head, ExecutedColor, 8.0f);
	PaintArrow(World, Head, Direction * FaceLength, ExecutedColor, 2.0f);

	const UHMBodyControlComponent* Control = BodyControl.Get();
	const FHMInteractionPointRef Focus = GetFocus();
	const UHMInteractionTargetComponent* Target = Focus.Target.Get();
	FHMInteractionPointState Point;
	if (!Control || !Interaction.IsValid() || !Interaction->IsInteracting() || !Target || !Target->GetPointState(Focus.Point, Point))
	{
		return;
	}
	float Weight = 0.0f;
	for (const FHMBodyControlStatus& Status : Control->GetAllControls())
	{
		if (Status.Region == EHMBodyRegion::Head)
		{
			Weight = FMath::Max(Weight, Status.AppliedWeight);
		}
	}
	if (Weight > 0.0f)
	{
		const FVector ToTarget = Point.World.GetLocation() - Head;
		const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Direction | ToTarget.GetSafeNormal(), -1.0, 1.0)));
		PaintLine(World, Head, Point.World.GetLocation(), PlannedColor, 1.0f);
		PaintText(Head + FVector(0.0, 0.0, 4.0 * TextLift), TEXT("olhar ") + Number(Weight * 100.0, 0) + TEXT("% · a ") + Number(Angle, 0) + TEXT("° do alvo"), PlannedColor);
	}
}

void UHMInteractionDebugComponent::DrawQueries(const UWorld& World) const
{
	using namespace HumanMotion::InteractionDebugPrivate;

	const UHMSpatialAwarenessComponent* Source = Awareness.Get();
	if (!Source)
	{
		return;
	}
	for (const FHMSpatialQueryRecord& Query : Source->GetQueryRecords())
	{
		const FColor Color = Query.bBlocked ? BadColor : GoodColor;
		PaintLine(World, Query.Start, Query.End, Color, 0.5f);
		PaintPoint(World, Query.End, Color, 5.0f);
	}
}

#endif

#undef LOCTEXT_NAMESPACE
