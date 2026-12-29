// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMInteractionComponent.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "HAL/PlatformTime.h"
#include "HumanMotionLog.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Interaction/HMMechanismComponent.h"
#include "Interaction/HMPerception.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Interaction/HMSpatialQueries.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMInteractionComponent)

namespace HumanMotion::InteractionPrivate
{
	/** Quem pede ainda andando tem este tempo para soltar o movimento antes de o pedido ser desfeito. s. */
	constexpr float InputGrace = 0.40f;
	/** Pedido à espera de o braço anterior voltar. s. */
	constexpr float PendingTimeout = 2.0f;
	/** Acima deste esforço vale a pena procurar um lugar melhor. */
	constexpr float HighEffort = 0.55f;
	/** Reposicionamentos por pedido, contando a correção depois de chegar. */
	constexpr int32 MaxApproaches = 3;
	constexpr int32 MaxReplans = 8;
	/** Alvo que saiu daqui durante a aproximação pede outro lugar. cm e graus. */
	constexpr double ReplanDistance = 6.0;
	constexpr double ReplanAngle = 12.0;
	constexpr float ReplanInterval = 0.25f;
	/** Corpo assentado: velocidade e tempo parado. */
	constexpr float SettledSpeed = 3.0f;
	constexpr float SettledTime = 0.05f;
	/** Giro do corpo abaixo do qual ele está parado, e por quanto tempo. graus/s e s. */
	constexpr double SettledTurnRate = 12.0;
	constexpr float SettledTurnTime = 0.08f;
	/** Daqui em diante o alvo saiu de onde estava quando a mão partiu. cm. */
	constexpr double TargetLeftDistance = 1.5;
	constexpr float AlignTimeout = 1.6f;
	/** Braço que não chega ao contato depois deste tempo além do previsto. s. */
	constexpr float ReachTimeout = 1.0f;
	/** Conferências seguidas com o caminho obstruído antes de desistir. */
	constexpr int32 BlockedChecksNeeded = 2;
	/** Consultas por conferência do caminho, e por planejamento de posição. */
	constexpr int32 PathBudget = 300;
	constexpr int32 PlanBudget = 1000;
	/** Desvios tentados ao conferir uma posição de longe. De perto valem os do perfil. */
	constexpr int32 StanceDetours = 3;
	/** De longe, olhar para o alvo não muda nada na pose além de travar o pescoço. cm. */
	constexpr double GazeDistance = 220.0;
	constexpr float UrgentSpeed = 420.0f;
	constexpr float FloorSearch = 45.0f;
	/** Desnível entre onde se está e onde se para que não chama atenção: um degrau. cm. */
	constexpr double MaxCasualStep = 24.0;
	/** Mais perto do que isto, é o mesmo lugar em que já se falhou. cm. */
	constexpr double SameStance = 12.0;
	/** A mão se acomoda antes de fazer força, e insiste um pouco numa peça trancada. s. */
	constexpr float GripTime = 0.12f;
	constexpr float RefusedTime = 0.5f;
	/** Fora do ponto por GripSlack a força começa a faltar; por GripLost, não há mais nenhuma. cm. */
	constexpr double GripSlack = 1.0;
	constexpr double GripLost = 3.0;
	/** Antecedência com que se confere se a mão ainda alcança a peça. s. */
	constexpr double ReleaseLead = 0.10;
	/** Peça parada contra alguma coisa: depois disto a mão desiste. s. */
	constexpr float ObstructedTimeout = 0.45f;
	/** A antecedência com que a mão larga se mede pela velocidade da peça, nunca menos que esta parte da pretendida. */
	constexpr double MinLeadSpeed = 0.2;
	/** Quanto do curso a mão deve acompanhar, da melhor para a pior, quando a peça vem para o corpo. */
	constexpr double PullShares[] = { 0.35, 0.25, 0.18, 0.13 };
	/** Recuo de quem puxou uma peça para si: passo, alcance e direções, a partir de trás. cm e graus. */
	constexpr double AsideStep = 20.0;
	constexpr double AsideReach = 120.0;
	constexpr double AsideTurns[] = { 0.0, 30.0, -30.0, 60.0, -60.0, 90.0, -90.0 };
	/** Quem abre uma porta para si pode ter de sair de onde ela passa. cm. */
	constexpr double MechanismTravel = 115.0;
	constexpr float LargeError = 4.0f;

	double GetAngleBetween(const FVector& A, const FVector& B)
	{
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(A.GetSafeNormal() | B.GetSafeNormal(), -1.0, 1.0)));
	}
}

UHMInteractionComponent::UHMInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UHMInteractionComponent::BeginPlay()
{
	Super::BeginPlay();

	Character = Cast<ACharacter>(GetOwner());
	Body = GetOwner()->FindComponentByClass<UHMReachComponent>();
	Awareness = GetOwner()->FindComponentByClass<UHMSpatialAwarenessComponent>();
	Locomotion = GetOwner()->FindComponentByClass<UHMLocomotionComponent>();
	if (!Character.IsValid() || !Body.IsValid() || !Awareness.IsValid() || !Locomotion.IsValid())
	{
		UE_LOG(LogHumanMotion, Warning, TEXT("%s: a interação precisa de um Character com HM Locomotion, HM Reach e HM Spatial Awareness. Desligada."),
			*GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}
	Body->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	// Direto, e não só pela corrente Reach > BodyControl > Locomotion: o tick do controle corporal fica desligado sem pedidos, e a engine
	// ignora um pré-requisito desligado. Rodando depois da locomoção, a entrada posta por MoveTo passaria pela do jogador.
	Locomotion->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	Awareness->OnSelectionChanged.AddDynamic(this, &UHMInteractionComponent::HandleSelectionChanged);
	Awareness->SetProfile(&Body->GetProfile());
	Awareness->SetApproachMode(Defaults.Mode);
}

void UHMInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DropPending(EHMReachReason::Interrupted);
	if (IsInteracting())
	{
		Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::Interrupted, true);
	}
	// Quem ouviu o fim pode ter pedido outra coisa.
	Pending.Reset();
	if (Awareness.IsValid())
	{
		Awareness->OnSelectionChanged.RemoveDynamic(this, &UHMInteractionComponent::HandleSelectionChanged);
	}
	if (Body.IsValid())
	{
		Body->PrimaryComponentTick.RemovePrerequisite(this, PrimaryComponentTick);
	}
	if (Locomotion.IsValid())
	{
		Locomotion->PrimaryComponentTick.RemovePrerequisite(this, PrimaryComponentTick);
		Locomotion->SetIdleBreaksHeld(false);
		Locomotion->SetPlayerInputHeld(false);
	}
	if (AController* Controller = KnownController.Get())
	{
		PrimaryComponentTick.RemovePrerequisite(Controller, Controller->PrimaryActorTick);
	}
	// Se o nível voltar, o pré-requisito é posto de novo.
	KnownController.Reset();
	Super::EndPlay(EndPlayReason);
}

const UHMReachProfile& UHMInteractionComponent::GetProfile() const
{
	return Body->GetProfile();
}

void UHMInteractionComponent::SyncTickOrder()
{
	AController* Controller = Character->GetController();
	if (Controller == KnownController.Get())
	{
		return;
	}
	if (AController* Previous = KnownController.Get())
	{
		PrimaryComponentTick.RemovePrerequisite(Previous, Previous->PrimaryActorTick);
	}
	KnownController = Controller;
	if (Controller)
	{
		PrimaryComponentTick.AddPrerequisite(Controller, Controller->PrimaryActorTick);
	}
}

void UHMInteractionComponent::HandleSelectionChanged(const FHMInteractionPointRef& /*Previous*/, const FHMInteractionPointRef& Current)
{
	if (Current.IsSet())
	{
		OnTargetSelected.Broadcast(Current);
	}
}

void UHMInteractionComponent::UpdatePerception()
{
	Awareness->SetProfile(&Body->GetProfile());
	Awareness->SetApproachMode(Defaults.Mode);
	Awareness->SetHandChoice(Body->MakeHandChoice(Defaults.Hand));
	Awareness->SetLimits(Body->GetLimits());
	Awareness->SetInteracting(IsInteracting());
	if (Body->HasBody())
	{
		Awareness->SetBody(Body->GetBody(), Body->GetBodyToWorld().GetUnitAxis(EAxis::X));
	}
}

// --- Pedidos ---

void UHMInteractionComponent::SetMode(EHMApproachMode NewMode)
{
	Defaults.Mode = NewMode;
}

void UHMInteractionComponent::SetHand(EHMHandRule NewHand)
{
	Defaults.Hand = NewHand;
}

bool UHMInteractionComponent::Interact()
{
	if (IsInteracting() && bInContact)
	{
		Release();
		return true;
	}
	return Awareness.IsValid() && InteractWith(Awareness->GetSelected(), Defaults);
}

bool UHMInteractionComponent::InteractWith(const FHMInteractionPointRef& Target, const FHMInteractionOptions& NewOptions)
{
	if (!Character.IsValid() || !Body.IsValid() || !Awareness.IsValid() || !Locomotion.IsValid() || !Target.IsSet())
	{
		return false;
	}
	if (IsInteracting())
	{
		const bool bReplaces = NewOptions.Priority > Record.Priority || (NewOptions.Priority == Record.Priority && Record.Interrupt == EHMInterruptPolicy::Anytime);
		if (Record.Target == Target || !bReplaces)
		{
			return false;
		}
		Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::Interrupted);
		if (IsInteracting())
		{
			// Quem ouviu o cancelamento já pediu outra coisa.
			return false;
		}
	}
	FHMInteractionOptions Wanted = NewOptions;
	const UHMInteractionTargetComponent* Component = Target.Target.Get();
	const FHMInteractionPoint* Point = Component ? Component->FindPoint(Target.Point) : nullptr;
	if (Point && !Point->bCancellable)
	{
		Wanted.Interrupt = EHMInterruptPolicy::Locked;
	}
	if (Pending)
	{
		// A espera segue a regra da interação em andamento: senão a prioridade se perderia justamente durante a troca.
		const FHMInteractionOptions& Waiting = Pending->Value;
		const bool bReplaces = NewOptions.Priority > Waiting.Priority || (NewOptions.Priority == Waiting.Priority && Waiting.Interrupt == EHMInterruptPolicy::Anytime);
		if (Pending->Key == Target && Body->IsActive())
		{
			// O mesmo pedido outra vez não cancela nada, e não adia o prazo.
			if (bReplaces)
			{
				Pending->Value = Wanted;
			}
			return true;
		}
		// Quem ouve um descarte não descarta quem o causou: um devolveria o outro sem fim.
		if (!bReplaces || bReportingDrop)
		{
			return false;
		}
	}
	if (Body->IsActive())
	{
		const TOptional<TPair<FHMInteractionPointRef, FHMInteractionOptions>> Replaced = Pending;
		const float Waited = PendingTime;
		Pending.Emplace(Target, Wanted);
		PendingTime = 0.0f;
		if (Replaced)
		{
			ReportDropped(*Replaced, Waited, EHMInteractionOutcome::Cancelled, EHMReachReason::Interrupted);
		}
		return true;
	}
	if (Pending && !(Pending->Key == Target))
	{
		DropPending(EHMReachReason::Interrupted);
		if (IsInteracting())
		{
			return false;
		}
	}
	Pending.Reset();
	Begin(Target, NewOptions);
	return Record.Outcome != EHMInteractionOutcome::Refused;
}

void UHMInteractionComponent::Begin(const FHMInteractionPointRef& Target, const FHMInteractionOptions& NewOptions)
{
	Record = FHMInteractionRecord();
	Record.Id = ++LastId;
	Record.Target = Target;
	ResetPlan();
	if (!(Target == LostTarget))
	{
		FailedStances.Reset();
	}
	LostTarget.Reset();
	Record.State = EHMInteractionState::Evaluating;
	Record.Outcome = EHMInteractionOutcome::InProgress;
	Record.Priority = NewOptions.Priority;
	Record.Interrupt = NewOptions.Interrupt;
	Record.StartTime = GetWorld()->GetTimeSeconds();
	Options = NewOptions;
	bAccepted = false;
	bOwnsMove = false;
	bInContact = false;
	StateTime = 0.0f;
	ContactTime = 0.0f;
	LostTime = 0.0f;
	UnreachableTime = 0.0f;
	FleeingTime = 0.0f;
	RecheckTime = 0.0f;
	NumBlockedChecks = 0;
	ErrorSum = 0.0;
	AngleSum = 0.0;
	NumSamples = 0;
	NumReplans = 0;
	bDriving = false;
	bRefused = false;
	ObstructedTime = 0.0f;
	LargeErrorTime = 0.0f;
	TrackingSum = 0.0;
	TrackingAngleSum = 0.0;
	Mechanism.Reset();
	Stance.Reset();
	StanceCandidates.Reset();

	FHMInteractionPointState Point;
	const EHMReachReason Reason = ReadTarget(Point);
	if (Reason != EHMReachReason::None)
	{
		Finish(EHMInteractionOutcome::Refused, Reason);
		return;
	}
	if (!Point.Point.bCancellable)
	{
		Record.Interrupt = EHMInterruptPolicy::Locked;
	}
	if (!HumanMotion::Perception::CombineHandRules(Point.Point.Hand, Options.Hand, HandRule))
	{
		Finish(EHMInteractionOutcome::Refused, EHMReachReason::HandNotAllowed);
		return;
	}
	Mechanism = Target.Target->GetOwner()->FindComponentByClass<UHMMechanismComponent>();
	if (UHMMechanismComponent* Part = Mechanism.Get())
	{
		Part->FaceUser(Character->GetActorLocation(), Point.World.GetLocation());
		Record.StartFraction = Record.ReleaseFraction = static_cast<float>(Part->GetFraction());
	}
	Evaluate(Point, 0.0f);
}

void UHMInteractionComponent::ReportDropped(const TPair<FHMInteractionPointRef, FHMInteractionOptions>& Dropped, float Waited, EHMInteractionOutcome Outcome, EHMReachReason Reason)
{
	// O registro atual segue sendo o da interação anterior: esta nunca chegou a existir.
	FHMInteractionRecord Lost;
	Lost.Id = ++LastId;
	Lost.Target = Dropped.Key;
	Lost.Outcome = Outcome;
	Lost.Reason = Reason;
	Lost.Priority = Dropped.Value.Priority;
	Lost.Interrupt = Dropped.Value.Interrupt;
	Lost.Elapsed = Waited;
	Lost.StartTime = GetWorld()->GetTimeSeconds() - Waited;
	TGuardValue<bool> Guard(bReportingDrop, true);
	(Outcome == EHMInteractionOutcome::Cancelled ? OnInteractionCancelled : OnInteractionFailed).Broadcast(Lost);
}

void UHMInteractionComponent::DropPending(EHMReachReason Reason)
{
	if (Pending)
	{
		const TPair<FHMInteractionPointRef, FHMInteractionOptions> Dropped = *Pending;
		Pending.Reset();
		ReportDropped(Dropped, PendingTime, EHMInteractionOutcome::Cancelled, Reason);
	}
}

void UHMInteractionComponent::Interrupt()
{
	DropPending(EHMReachReason::Interrupted);
	Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::Interrupted, true);
	if (!IsInteracting() && Body.IsValid() && Body->IsActive())
	{
		// O braço que já voltava também se apressa.
		Body->Retract(true, true);
	}
}

void UHMInteractionComponent::Cancel()
{
	if (Pending && Pending->Value.Interrupt != EHMInterruptPolicy::Locked)
	{
		DropPending(EHMReachReason::PlayerCancelled);
	}
	if (IsInteracting() && Record.Interrupt != EHMInterruptPolicy::Locked)
	{
		Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::PlayerCancelled);
	}
}

void UHMInteractionComponent::Release()
{
	if (IsInteracting() && bInContact)
	{
		Finish(EHMInteractionOutcome::Completed, EHMReachReason::None);
	}
}

// --- Leitura do mundo ---

EHMReachReason UHMInteractionComponent::ReadTarget(FHMInteractionPointState& OutState) const
{
	const UHMInteractionTargetComponent* Target = Record.Target.Target.Get();
	if (!Target || !Target->GetOwner() || Target->GetOwner()->IsActorBeingDestroyed())
	{
		return EHMReachReason::TargetDestroyed;
	}
	const FHMInteractionPoint* Point = Target->FindPoint(Record.Target.Point);
	if (!Point)
	{
		// O alvo existe; quem não existe é o ponto.
		return EHMReachReason::InvalidData;
	}
	if (!Target->IsTargetEnabled() || !Point->bEnabled)
	{
		return EHMReachReason::TargetDisabled;
	}
	if (!Point->RequiredTag.IsNone() && !GetOwner()->ActorHasTag(Point->RequiredTag))
	{
		return EHMReachReason::MissingRequirement;
	}
	if (Target->IsReservedByOther(Record.Target.Point, GetOwner()))
	{
		return EHMReachReason::TargetReserved;
	}
	return Target->GetPointState(Record.Target.Point, OutState) ? EHMReachReason::None : EHMReachReason::InvalidData;
}

bool UHMInteractionComponent::HasPlayerInput() const
{
	// Depois do Controller e antes de MoveTo pôr a entrada dele: o que está pendente é só do jogador.
	return Locomotion->GetPlayerInput() >= GetProfile().Approach.CancelInput;
}

FTransform UHMInteractionComponent::GetRestingFrame() const
{
	const FHMLocomotionState& Motion = Locomotion->GetState();
	FTransform Frame = Body->GetBodyToWorld();
	if (Motion.CurrentSpeed > HumanMotion::InteractionPrivate::SettledSpeed)
	{
		Frame.AddToTranslation(Character->GetVelocity().GetSafeNormal2D() * Motion.PredictedStopDistance);
		// A cápsula termina de virar antes de a raiz animada chegar a ela.
		Frame.SetRotation(FRotationMatrix::MakeFromXZ(Character->GetActorForwardVector().GetSafeNormal2D(), FVector::UpVector).ToQuat());
	}
	return Frame;
}

bool UHMInteractionComponent::IsSettled() const
{
	using namespace HumanMotion::InteractionPrivate;

	const FHMLocomotionState& Motion = Locomotion->GetState();
	// O corpo parado pode ficar torcido em relação à cápsula: o template só o vira a partir de certo ângulo. O que importa é ter parado de
	// girar, porque o alcance se avalia da frente do corpo.
	return Motion.bGrounded && Motion.CurrentSpeed < SettledSpeed && Motion.IdleTime > SettledTime && TurnlessTime > SettledTurnTime && !Locomotion->IsTurningInPlace()
		&& Body->AreFeetStill();
}

FHMBodyReachSolution UHMInteractionComponent::Assess(const FHMInteractionPointState& Point, EHMHandRule Rule, FHMBodyReachSolution* OutOther) const
{
	const FTransform Frame = GetRestingFrame();
	const FHMReachGoal Goal = Point.MakeGoal();
	FHMBodyReachSolution Other;
	FHMBodyReachSolution Solution = Body->EvaluateFrom(Frame, Goal, Rule, &Other);
	const FVector ToBody = Frame.GetLocation() - Goal.Location;
	const float StepDistance = GetProfile().Approach.StepDistance;
	HumanMotion::Perception::ApplyPointLimits(Point.Point, ToBody, Point.GetNormal(), StepDistance, Solution);
	if (OutOther)
	{
		HumanMotion::Perception::ApplyPointLimits(Point.Point, ToBody, Point.GetNormal(), StepDistance, Other);
		*OutOther = Other;
	}
	return Solution;
}

FString UHMInteractionComponent::Explain(const FHMInteractionPointRef& Target) const
{
	const UHMInteractionTargetComponent* Component = Target.Target.Get();
	FHMInteractionPointState Point;
	if (!Component || !Component->GetPointState(Target.Point, Point) || !Body.IsValid() || !Locomotion.IsValid() || !Body->HasBody())
	{
		return TEXT("Sem alvo ou sem corpo.");
	}
	EHMHandRule Rule = EHMHandRule::Any;
	if (!HumanMotion::Perception::CombineHandRules(Point.Point.Hand, Defaults.Hand, Rule))
	{
		return TEXT("O ponto não aceita a mão pedida.");
	}
	const auto NameOf = [](const FString& Value)
	{
		return Value.RightChop(Value.Find(TEXT("::")) + 2);
	};
	const auto Describe = [&NameOf](const FHMBodyReachSolution& Solution)
	{
		return FString::Printf(TEXT("%s/%s mão %s, esforço %.2f, tronco (%.0f, %.0f, %.0f), pelve (%.0f, %.0f, %.0f), equilíbrio %.1f cm, falta girar %.0f e andar %.0f"),
			*NameOf(UEnum::GetValueAsString(Solution.Class)), *NameOf(UEnum::GetValueAsString(Solution.Reason)), *NameOf(UEnum::GetValueAsString(Solution.Hand)),
			Solution.Effort, Solution.TrunkTurn.X, Solution.TrunkTurn.Y, Solution.TrunkTurn.Z, Solution.PelvisOffset.X, Solution.PelvisOffset.Y, Solution.PelvisOffset.Z,
			Solution.BalanceMargin, Solution.TurnNeeded, Solution.StepNeeded);
	};
	const FTransform Frame = GetRestingFrame();
	const FVector Local = Frame.InverseTransformPosition(Point.World.GetLocation());
	FString Text = FString::Printf(TEXT("alvo em (%.0f, %.0f, %.0f) do corpo, torcido %.0f graus da cápsula; daqui: %s"), Local.X, Local.Y, Local.Z,
		FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, Frame.Rotator().Yaw), *Describe(Assess(Point, Rule)));
	TMap<EHMReachReason, int32> Counts;
	for (const HumanMotion::Reach::FStance& Candidate : StanceCandidates)
	{
		++Counts.FindOrAdd(Candidate.Rejection);
	}
	for (const TPair<EHMReachReason, int32>& Count : Counts)
	{
		Text += FString::Printf(TEXT("; %d posições: %s"), Count.Value, *NameOf(UEnum::GetValueAsString(Count.Key)));
	}
	return Text;
}

float UHMInteractionComponent::GetHoldTime(const FHMInteractionPointState& Point) const
{
	if (Options.bHoldUntilReleased)
	{
		return MAX_flt;
	}
	return Options.HoldTime >= 0.0f ? Options.HoldTime : Point.Point.HoldTime >= 0.0f ? Point.Point.HoldTime : GetProfile().Timing.HoldTime;
}

// --- Etapas ---

void UHMInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	const uint64 StartCycles = FPlatformTime::Cycles64();
	TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::Interaction);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Character.IsValid() || !Body.IsValid() || !Awareness.IsValid() || !Locomotion.IsValid() || DeltaTime <= 0.0f)
	{
		return;
	}
	SyncTickOrder();
	bPlayerMoving = HasPlayerInput();
	UpdatePerception();

	const FVector Facing = Locomotion->GetBodyForward().GetSafeNormal2D();
	const bool bTurning = HumanMotion::InteractionPrivate::GetAngleBetween(Facing, LastFacing) > HumanMotion::InteractionPrivate::SettledTurnRate * DeltaTime;
	TurnlessTime = bTurning ? 0.0f : TurnlessTime + DeltaTime;
	LastFacing = Facing;

	if (IsInteracting())
	{
		StateTime += DeltaTime;
		Record.Elapsed = static_cast<float>(GetWorld()->GetTimeSeconds() - Record.StartTime);
		FHMInteractionPointState Point;
		const EHMReachReason Reason = ReadTarget(Point);
		if (Reason != EHMReachReason::None)
		{
			Finish(EHMInteractionOutcome::Failed, Reason);
		}
		else if (!CheckInterruptions(Point))
		{
			switch (Record.State)
			{
			case EHMInteractionState::Evaluating:
				Evaluate(Point, DeltaTime);
				break;
			case EHMInteractionState::Approaching:
				Approach(Point, DeltaTime);
				break;
			case EHMInteractionState::Aligning:
				Align(Point, DeltaTime);
				break;
			default:
				Reach(Point, DeltaTime);
				break;
			}
		}
	}
	else
	{
		Record.State = Body->GetStatus().Phase;
	}

	if (Pending && !IsInteracting())
	{
		PendingTime += DeltaTime;
		if (!Body->IsActive())
		{
			const TPair<FHMInteractionPointRef, FHMInteractionOptions> Next = *Pending;
			Pending.Reset();
			Begin(Next.Key, Next.Value);
		}
		else if (PendingTime > HumanMotion::InteractionPrivate::PendingTimeout)
		{
			const TPair<FHMInteractionPointRef, FHMInteractionOptions> Dropped = *Pending;
			Pending.Reset();
			ReportDropped(Dropped, PendingTime, EHMInteractionOutcome::Refused, EHMReachReason::HandBusy);
		}
	}
	Locomotion->SetIdleBreaksHeld(IsInteracting() || Body->IsActive());
	// Quem não pode ser interrompido também não pode sair andando com a mão no objeto. Na aproximação, isso é de MoveTo.
	Locomotion->SetPlayerInputHeld(IsInteracting() && Record.Interrupt == EHMInterruptPolicy::Locked && Record.State != EHMInteractionState::Approaching);
	LastTickCostMs = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles));
}

bool UHMInteractionComponent::CheckInterruptions(const FHMInteractionPointState& Point)
{
	using namespace HumanMotion::InteractionPrivate;

	// O pulo pedido neste quadro só acontece no CharacterMovement, depois daqui. Esperar por ele deixaria a mão presa ao objeto no quadro em
	// que o corpo sobe.
	if (!Character->GetCharacterMovement()->IsMovingOnGround() || (Character->bPressedJump && Character->CanJump()))
	{
		Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::Falling, true);
		return true;
	}
	if (Body->IsInterrupted())
	{
		Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::Interrupted, true);
		return true;
	}
	// Quem pediu andando ainda está soltando o movimento; isso é resolvido na avaliação. Uma interação já aceita só volta a ela para refazer o plano.
	if ((bAccepted || Record.State != EHMInteractionState::Evaluating) && Record.Interrupt != EHMInterruptPolicy::Locked && HasPlayerInput())
	{
		const FHMLocomotionState& Motion = Locomotion->GetState();
		Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::PlayerMoved, Motion.Gait == EHMGait::Sprint || Motion.CurrentSpeed > UrgentSpeed);
		return true;
	}
	// O que a própria mão causa não é fuga.
	const UHMMechanismComponent* Part = bDriving ? Mechanism.Get() : nullptr;
	const FVector Unexpected = Point.Velocity - (Part ? Part->GetPointVelocity(Point.World.GetLocation()) : FVector::ZeroVector);
	FleeingTime = Unexpected.Size() > GetProfile().Contact.MaxTargetSpeed ? FleeingTime + GetWorld()->GetDeltaSeconds() : 0.0f;
	if (FleeingTime > GetProfile().Contact.LostContactTime)
	{
		Finish(EHMInteractionOutcome::Failed, EHMReachReason::TargetMoved);
		return true;
	}
	return false;
}

void UHMInteractionComponent::Accept()
{
	if (bAccepted)
	{
		return;
	}
	bAccepted = true;
	if (UHMInteractionTargetComponent* Target = Record.Target.Target.Get())
	{
		Target->Reserve(Record.Target.Point, GetOwner());
	}
	Broadcast(OnInteractionStarted);
}

void UHMInteractionComponent::Evaluate(const FHMInteractionPointState& Point, float /*DeltaTime*/)
{
	using namespace HumanMotion::InteractionPrivate;

	const int32 Id = Record.Id;
	if (!Body->HasBody())
	{
		if (StateTime > InputGrace)
		{
			Finish(EHMInteractionOutcome::Refused, EHMReachReason::InvalidData);
		}
		return;
	}
	if (!Character->GetCharacterMovement()->IsMovingOnGround())
	{
		Finish(EHMInteractionOutcome::Refused, EHMReachReason::Falling);
		return;
	}
	// O pedido pode chegar antes de a entrada deste quadro ser lida: vale também a do quadro anterior.
	if ((bPlayerMoving || HasPlayerInput()) && Record.Interrupt != EHMInterruptPolicy::Locked)
	{
		if (StateTime > InputGrace)
		{
			Finish(EHMInteractionOutcome::Refused, EHMReachReason::PlayerMoved);
		}
		return;
	}

	FHMBodyReachSolution Other;
	const FHMBodyReachSolution Solution = Assess(Point, HandRule, &Other);
	if (Record.FirstClass == EHMReachClass::InvalidTarget)
	{
		Record.FirstClass = Solution.Class;
	}
	const bool bCanMove = Options.Mode != EHMApproachMode::Manual && Point.Point.bAllowApproach && Record.NumApproaches < MaxApproaches;
	EHMReachReason Reason = Solution.Reason;
	if (Solution.IsReachable())
	{
		// Longe demais para ser confortável, e ainda não procurou coisa melhor.
		if (bCanMove && Record.NumApproaches == 0 && Solution.Effort > HighEffort)
		{
			if (PlanApproach(Point) == EHMReachReason::None)
			{
				return;
			}
		}
		else if (bCanMove && Record.NumApproaches == 0 && Mechanism.IsValid()
			&& (IsFailedStance(GetRestingFrame().GetLocation()) || CheckMechanismStance(GetRestingFrame(), Point, 0.75 * Mechanism->Settings.ReleaseFraction, true) != EHMReachReason::None))
		{
			// Daqui se toca a peça, mas não se acompanha o movimento dela, ou ela bateria no corpo.
			if (PlanApproach(Point) == EHMReachReason::None)
			{
				return;
			}
		}
		if (!IsSettled())
		{
			Accept();
			if (IsCurrent(Id))
			{
				Record.State = EHMInteractionState::Aligning;
				StateTime = 0.0f;
			}
			return;
		}
		Reason = StartReach(Point, Solution);
		if (Reason != EHMReachReason::None && Other.IsReachable())
		{
			// A outra mão talvez tenha o caminho livre.
			Reason = StartReach(Point, Other) == EHMReachReason::None ? EHMReachReason::None : Reason;
		}
		if (Reason == EHMReachReason::None)
		{
			return;
		}
		if (Record.NumApproaches > 0 && Reason != EHMReachReason::HandBusy && PlanPass == 0)
		{
			FailedStances.Add(GetRestingFrame().GetLocation());
		}
		if (Record.NumApproaches == 0 && Reason != EHMReachReason::HandBusy)
		{
			Record.FirstClass = EHMReachClass::Blocked;
		}
	}
	if (!bCanMove || Solution.Class == EHMReachClass::InvalidTarget)
	{
		Finish(EHMInteractionOutcome::Refused, Reason);
		return;
	}
	const EHMReachReason PlanReason = PlanApproach(Point, Reason);
	if (PlanReason != EHMReachReason::None)
	{
		Finish(EHMInteractionOutcome::Refused, PlanReason);
	}
}

EHMReachReason UHMInteractionComponent::StartReach(const FHMInteractionPointState& Point, const FHMBodyReachSolution& Solution)
{
	using namespace HumanMotion::InteractionPrivate;

	FHMReachRequest Request;
	Request.Goal = Point.MakeGoal();
	Request.Solution = Solution;
	Request.Tolerance = Point.Point.Tolerance;
	FHMSpatialQueries Queries = Awareness->MakeQueries(Awareness->SightChannel, PathBudget);
	const AActor* TargetActor = Record.Target.Target->GetOwner();
	const EHMReachReason Reason = Body->PlanPath(Request.Goal, Solution, Queries, TargetActor, Request.Path);
	if (Reason != EHMReachReason::None)
	{
		WarnIfExhausted(Queries);
		LogBlockers(Point, Queries);
		return Reason;
	}
	const int32 Id = Record.Id;
	Accept();
	if (!IsCurrent(Id) || !Record.Target.Target.IsValid())
	{
		// Alguém desistiu ao ouvir que começou, ou destruiu o alvo: isso o próximo quadro vê.
		return EHMReachReason::None;
	}
	if (!Body->BeginReach(Request))
	{
		return EHMReachReason::HandBusy;
	}
	ReachStart = Request.Goal.Location;
	Record.Hand = Solution.Hand;
	Record.State = EHMInteractionState::Preparing;
	StateTime = 0.0f;
	RecheckTime = 0.0f;
	NumBlockedChecks = 0;
	UnreachableTime = 0.0f;
	Broadcast(OnReachStarted);
	return EHMReachReason::None;
}

void UHMInteractionComponent::ResetPlan()
{
	PlanPass = 0;
	PlanVerdict = EHMReachReason::None;
	bStayIsBest = false;
}

EHMReachReason UHMInteractionComponent::PlanApproach(const FHMInteractionPointState& Point, EHMReachReason InPlace)
{
	using namespace HumanMotion::InteractionPrivate;
	namespace Reaching = HumanMotion::Reach;

	const bool bDeciding = Record.State == EHMInteractionState::Evaluating;
	if (bDeciding && PlanVerdict != EHMReachReason::None)
	{
		// Já se procurou por toda parte, e quem pergunta de novo só quer saber se vale tentar daqui. Procurar outra vez não acabaria nunca.
		return bStayIsBest && InPlace != EHMReachReason::None ? InPlace : PlanVerdict;
	}
	const uint64 StartCycles = FPlatformTime::Cycles64();
	TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::InteractionPlan);

	const UHMReachProfile& Style = GetProfile();
	const FHMApproachSettings& Settings = Style.Approach;
	const FTransform Frame = GetRestingFrame();
	const bool bAutomatic = Options.Mode == EHMApproachMode::Automatic;

	Reaching::FStanceRequest Request;
	Request.Body = &Body->GetBody();
	const FHMReachLimits Limits = Body->GetLimits();
	Request.Limits = &Limits;
	Request.Settings = &Settings;
	Request.Hands = Body->MakeHandChoice(HandRule);
	Request.Goal = Point.MakeGoal();
	Request.MinDistance = Point.Point.MinDistance;
	Request.MaxDistance = Point.Point.MaxDistance;
	Request.MaxAngle = Point.Point.MaxAngle;
	Request.Location = Frame.GetLocation();
	Request.Yaw = Frame.Rotator().Yaw;
	Request.MaxTravel = bAutomatic ? Settings.AutomaticDistance : Settings.AssistedDistance;
	if (Mechanism.IsValid())
	{
		Request.MaxTravel = FMath::Max<double>(Request.MaxTravel, MechanismTravel);
	}
	Request.MaxTurn = bAutomatic ? 180.0 : Settings.AssistedTurn;

	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	const FVector Feet = Frame.GetLocation();
	const AActor* TargetActor = Record.Target.Target->GetOwner();
	TOptional<FHMSpatialQueries> BodyQueries(Awareness->MakeQueries(Awareness->BodyChannel, PlanBudget));
	TOptional<FHMSpatialQueries> ArmQueries(Awareness->MakeQueries(Awareness->SightChannel, PlanBudget));
	const bool bRecord = bRecordStances || FHMSpatialQueries::IsLoggingBlockers();
	StanceCandidates.Reset();
	bool bMindMechanism = Mechanism.IsValid();
	bool bAllowClimbing = false;
	double Follow = bMindMechanism ? 0.75 * Mechanism->Settings.ReleaseFraction : 0.0;
	bool bClear = true;
	const auto Validate = [&](Reaching::FStance& Candidate)
	{
		FVector Floor;
		FVector FloorNormal;
		if (IsFailedStance(Candidate.Location))
		{
			// Já se foi até ali, e na hora não deu: insistir no mesmo lugar daria no mesmo.
			Candidate.Rejection = EHMReachReason::NoStance;
			return false;
		}
		// Quem já está lá só vai girar: a folga vale para onde se chega, não para onde se está.
		const bool bHere = Candidate.Distance <= UE_KINDA_SMALL_NUMBER;
		if (!BodyQueries->FindFloor(Candidate.Location, FloorSearch, FloorSearch, Movement->GetWalkableFloorZ(), Floor, FloorNormal)
			|| (!bHere && !BodyQueries->HasRoom(Floor, Radius + Settings.BodyClearance, HalfHeight)))
		{
			Candidate.Rejection = EHMReachReason::NoStance;
			return false;
		}
		if (!bHere && !BodyQueries->IsPathClear(Feet, Floor, Radius, HalfHeight, Movement->MaxStepHeight))
		{
			Candidate.Rejection = EHMReachReason::PathObstructed;
			return false;
		}
		// O piso de lá pode estar em outra altura: o alcance é o de quem está em pé nele.
		const bool bLevel = FMath::Abs(Floor.Z - Candidate.Location.Z) < 1.0;
		// Subir num caixote para alcançar o que já se alcança do chão não é o que uma pessoa faz: só sem outro jeito.
		if (!bAllowClimbing && FMath::Abs(Floor.Z - Feet.Z) > MaxCasualStep)
		{
			Candidate.Rejection = EHMReachReason::NoStance;
			return false;
		}
		Candidate.Location = Floor;
		const FTransform There(FRotator(0.0, Candidate.Yaw, 0.0), Floor);
		if (!bLevel)
		{
			Candidate.Reach = Body->EvaluateFrom(There, Request.Goal, HandRule);
			if (!Candidate.Reach.IsReachable())
			{
				Candidate.Rejection = Candidate.Reach.Reason;
				return false;
			}
		}
		if (bMindMechanism)
		{
			Candidate.Rejection = CheckMechanismStance(There, Point, Follow, bClear);
			if (Candidate.Rejection != EHMReachReason::None)
			{
				return false;
			}
		}
		Reaching::FHandPath Path;
		Candidate.Rejection = Body->PlanPathFrom(There, Request.Goal, Candidate.Reach, *ArmQueries, TargetActor, StanceDetours, Path);
		if (Candidate.Rejection == EHMReachReason::PathObstructed)
		{
			// Para a busca, esse motivo é o do caminho dos pés; o da mão é do braço, e a outra ainda pode passar.
			Candidate.Rejection = EHMReachReason::ArmObstructed;
		}
		return Candidate.Rejection == EHMReachReason::None;
	};
	// Da melhor maneira de ficar para a mais tolerante. Cada uma custa alguns milissegundos: quem ainda está parado a decidir tenta uma por
	// quadro, e quem já está a caminho não pode esperar.
	const int32 NumPulls = UE_ARRAY_COUNT(PullShares);
	const int32 LastPass = Mechanism.IsValid() ? NumPulls + 3 : 1;
	Reaching::FStancePlan Plan;
	for (int32 Pass = bDeciding ? PlanPass : 0;; ++Pass)
	{
		// Subir em alguma coisa, só se do chão não deu.
		bAllowClimbing = Pass > 0;
		if (Pass > 1 && Pass < NumPulls + 2)
		{
			// Puxar para si: a mão a traz até perto do corpo, e um passo para trás a deixa passar.
			bClear = false;
			Follow = PullShares[Pass - 2];
		}
		else if (Pass > 1)
		{
			// Basta estar fora do caminho dela: a mão a leva até onde alcança, e o impulso faz o resto. Num canto apertado não há nem isso: a
			// peça anda até onde a mão for, ou até encostar em alguém, e para.
			bClear = true;
			Follow = 0.0;
			bMindMechanism = Pass < LastPass;
		}
		BodyQueries.Emplace(Awareness->MakeQueries(Awareness->BodyChannel, PlanBudget));
		ArmQueries.Emplace(Awareness->MakeQueries(Awareness->SightChannel, PlanBudget));
		Plan = Reaching::PlanStance(Request, Validate, bRecord ? &StanceCandidates : nullptr);
		if (Plan.bFound || Pass >= LastPass)
		{
			PlanPass = 0;
			break;
		}
		if (bDeciding)
		{
			PlanPass = Pass + 1;
			LastPlanQueries = BodyQueries->GetNumQueries() + ArmQueries->GetNumQueries();
			LastPlanCostMs = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles));
			return EHMReachReason::None;
		}
	}
	LastPlanQueries = BodyQueries->GetNumQueries() + ArmQueries->GetNumQueries();
	LastPlanCostMs = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles));
	if (!Plan.bFound)
	{
		WarnIfExhausted(*BodyQueries);
		WarnIfExhausted(*ArmQueries);
		LogBlockers(Point, *BodyQueries);
		LogBlockers(Point, *ArmQueries);
		LogRejections();
		PlanVerdict = Plan.Reason == EHMReachReason::None ? EHMReachReason::NoStance : Plan.Reason;
		return PlanVerdict;
	}
	if (bDeciding && Plan.Best.Distance <= UE_KINDA_SMALL_NUMBER && FMath::Abs(Plan.Best.Turn) <= UE_KINDA_SMALL_NUMBER)
	{
		// O melhor lugar é este. Se foi daqui que o braço não passou, não há outro, e o motivo daqui diz mais do que "não há posição".
		bStayIsBest = true;
		PlanVerdict = EHMReachReason::NoStance;
		return InPlace != EHMReachReason::None ? InPlace : EHMReachReason::NoStance;
	}

	if (FHMSpatialQueries::IsLoggingBlockers())
	{
		UE_LOG(LogHumanMotion, Log, TEXT("%s: posição %s, frente %.0f, a %.0f cm. Acompanha %.2f do curso%s"), *Record.Target.Point.ToString(), *Plan.Best.Location.ToCompactString(), Plan.Best.Yaw,
			Plan.Best.Distance, Follow, Mechanism.IsValid() && !bMindMechanism ? TEXT(", sem posição livre dela") : TEXT(""));
	}
	FHMPreciseMoveRequest Move;
	Move.Location = FVector2D(Plan.Best.Location);
	Move.Yaw = Plan.Best.Yaw;
	Move.MaxSpeed = Settings.MaxSpeed;
	Move.TimeLimit = Settings.Timeout;
	Move.PosturalDistance = Settings.PosturalDistance;
	Move.StepDistance = Settings.StepDistance;
	Move.BodyTurnAngle = Settings.MinBodyTurn;
	if (!Locomotion->MoveTo(Move, Record.Interrupt == EHMInterruptPolicy::Locked ? MAX_flt : Settings.CancelInput))
	{
		return EHMReachReason::ApproachFailed;
	}
	bOwnsMove = true;
	Stance = Plan.Best;
	PlannedGoal = Request.Goal;
	StateTime = 0.0f;
	if (Record.State != EHMInteractionState::Approaching)
	{
		const bool bFirst = Record.NumApproaches == 0;
		++Record.NumApproaches;
		Record.ApproachDistance += static_cast<float>(Plan.Best.Distance);
		Record.State = EHMInteractionState::Approaching;
		const int32 Id = Record.Id;
		Accept();
		if (bFirst && IsCurrent(Id))
		{
			Broadcast(OnApproachStarted);
		}
	}
	return EHMReachReason::None;
}

void UHMInteractionComponent::Approach(const FHMInteractionPointState& Point, float /*DeltaTime*/)
{
	using namespace HumanMotion::InteractionPrivate;

	const FHMReachGoal Goal = Point.MakeGoal();
	if (FVector::Dist2D(Goal.Location, Character->GetActorLocation()) < GazeDistance)
	{
		Body->LookAt(Goal.Location);
	}
	if (Locomotion->IsMovingTo())
	{
		const bool bMoved = FVector::Dist(Goal.Location, PlannedGoal.Location) > ReplanDistance
			|| (!Goal.Normal.IsNearlyZero() && GetAngleBetween(Goal.Normal, PlannedGoal.Normal) > ReplanAngle);
		if (bMoved && StateTime > ReplanInterval)
		{
			const EHMReachReason Reason = ++NumReplans > MaxReplans ? EHMReachReason::TargetMoved : PlanApproach(Point);
			if (Reason != EHMReachReason::None)
			{
				Finish(EHMInteractionOutcome::Failed, Reason);
			}
		}
		return;
	}
	// Acabou: um deslocamento que comece daqui em diante é de outro sistema.
	bOwnsMove = false;
	switch (Locomotion->GetMoveToResult().Outcome)
	{
	case EHMPreciseOutcome::Arrived:
	case EHMPreciseOutcome::Postural:
		Record.State = EHMInteractionState::Aligning;
		StateTime = 0.0f;
		break;
	case EHMPreciseOutcome::Cancelled:
		// O jogador e a queda já foram vistos antes: foi outro sistema.
		Finish(EHMInteractionOutcome::Cancelled, EHMReachReason::Interrupted);
		break;
	default:
		if (Record.NumApproaches < MaxApproaches)
		{
			// De onde parou talvez já alcance, ou haja outro lugar.
			ResetPlan();
			Record.State = EHMInteractionState::Evaluating;
			StateTime = 0.0f;
		}
		else
		{
			Finish(EHMInteractionOutcome::Failed, EHMReachReason::ApproachFailed);
		}
		break;
	}
}

void UHMInteractionComponent::Align(const FHMInteractionPointState& Point, float DeltaTime)
{
	Body->LookAt(Point.World.GetLocation());
	if (IsSettled())
	{
		ResetPlan();
		Record.State = EHMInteractionState::Evaluating;
		Evaluate(Point, DeltaTime);
	}
	else if (Locomotion->IsTurningInPlace())
	{
		// O giro parado tem o próprio limite de tempo.
		StateTime = 0.0f;
	}
	else if (StateTime > HumanMotion::InteractionPrivate::AlignTimeout)
	{
		Finish(EHMInteractionOutcome::Failed, EHMReachReason::TimedOut);
	}
}

EHMReachReason UHMInteractionComponent::CheckMechanismStance(const FTransform& Frame, const FHMInteractionPointState& Point, double Follow, bool bClear) const
{
	const UHMMechanismComponent* Part = Mechanism.Get();
	if (!Part || Part->Hold != EHMMechanismBlock::None)
	{
		// Trancada, ela não sai do lugar.
		return EHMReachReason::None;
	}
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const double Goal = Part->GetGoal();
	const double Clear = bClear ? Goal : FMath::Lerp(Part->GetPosition(), Goal, Follow + 0.04);
	if (Part->IsInSweep(Frame.GetLocation(), Capsule->GetScaledCapsuleRadius() + 1.0, Capsule->GetScaledCapsuleHalfHeight(), Clear))
	{
		return EHMReachReason::BodyObstructed;
	}
	if (Follow <= 0.0)
	{
		return EHMReachReason::None;
	}
	// A mão que toca é a que conduz, e o caminho inteiro tem de servir: no limite do pulso, o fim pode estar ao alcance e o primeiro centímetro não.
	const FHMBodyReachSolution Start = Body->EvaluateFrom(Frame, Point.MakeGoal(), HandRule);
	if (!Start.IsReachable())
	{
		return Start.Reason;
	}
	const EHMHandRule SameHand = Start.Hand == EHMHand::Left ? EHMHandRule::OnlyLeft : EHMHandRule::OnlyRight;
	for (const double Share : { 1.0, 0.15, 0.5 })
	{
		FHMInteractionPointState Later = Point;
		Later.World = Part->Predict(Point.World, FMath::Lerp(Part->GetPosition(), Goal, Follow * Share));
		const FHMBodyReachSolution Then = Body->EvaluateFrom(Frame, Later.MakeGoal(), SameHand);
		if (!Then.IsReachable())
		{
			return Then.Reason;
		}
	}
	return EHMReachReason::None;
}

bool UHMInteractionComponent::IsFailedStance(const FVector& Location) const
{
	return FailedStances.ContainsByPredicate([&Location](const FVector& Failed) { return FVector::Dist2D(Failed, Location) < HumanMotion::InteractionPrivate::SameStance; });
}

void UHMInteractionComponent::LetGo(EHMReachReason Reason)
{
	const UHMMechanismComponent* Part = Mechanism.Get();
	const bool bUseful = Part && (FMath::Abs(Part->GetFraction() - Record.StartFraction) >= Part->Settings.MinUsefulFraction || Part->ShouldRelease());
	if (!bUseful)
	{
		// Quem tentar de novo a mesma peça não insiste daqui.
		FailedStances.Add(GetRestingFrame().GetLocation());
		LostTarget = Record.Target;
	}
	Finish(bUseful ? EHMInteractionOutcome::Completed : EHMInteractionOutcome::Failed, bUseful ? EHMReachReason::None : Reason);
}

bool UHMInteractionComponent::Manipulate(FHMInteractionPointState& Point, float DeltaTime)
{
	using namespace HumanMotion::InteractionPrivate;

	UHMMechanismComponent* Part = Mechanism.Get();
	const FHMReachStatus& Status = Body->GetStatus();
	const int32 Id = Record.Id;
	if (bRefused)
	{
		if (ContactTime > RefusedTime)
		{
			Finish(EHMInteractionOutcome::Failed, EHMReachReason::TargetLocked);
			return false;
		}
		return true;
	}
	if (!bDriving)
	{
		if (ContactTime < GripTime)
		{
			return true;
		}
		// Antes de avisar: quem ouve pode desistir, e Finish precisa saber que há o que soltar.
		bDriving = true;
		const bool bStarted = Part->BeginDrive(GetOwner());
		if (!IsCurrent(Id))
		{
			return false;
		}
		if (!bStarted)
		{
			bDriving = false;
			bRefused = true;
			return true;
		}
		Record.bManipulated = true;
		Record.GripError = Status.LocationError;
	}
	else
	{
		// Medido na pose do quadro anterior, contra o ponto daquele quadro.
		++Record.NumTrackedFrames;
		Record.NumLostFrames += Status.bTouching ? 0 : 1;
		Record.ManipulationTime += DeltaTime;
		TrackingSum += Status.LocationError;
		TrackingAngleSum += Status.AngleError;
		Record.MeanTrackingError = static_cast<float>(TrackingSum / Record.NumTrackedFrames);
		Record.MeanTrackingAngle = static_cast<float>(TrackingAngleSum / Record.NumTrackedFrames);
		Record.MaxTrackingError = FMath::Max(Record.MaxTrackingError, Status.LocationError);
		LargeErrorTime = Status.LocationError > LargeError ? LargeErrorTime + DeltaTime : 0.0f;
		Record.SustainedErrorTime = FMath::Max(Record.SustainedErrorTime, LargeErrorTime);
	}
	if (Part->ShouldRelease())
	{
		LetGo(EHMReachReason::None);
		return false;
	}

	// A peça leva a mão até onde o braço vai. Quem solta pouco antes disso nunca a perde.
	const double Direction = FMath::Sign(Part->GetDriveGoal() - Part->GetPosition());
	const double Lead = FMath::Max(FMath::Abs(Part->GetVelocity()), MinLeadSpeed * Part->Settings.DriveSpeed) * ReleaseLead;
	FHMInteractionPointState Next = Point;
	Next.World = Part->Predict(Point.World, Part->GetPosition() + Direction * Lead);
	const FHMBodyReachSolution Ahead = Body->Evaluate(Next.MakeGoal(), Record.Hand == EHMHand::Left ? EHMHandRule::OnlyLeft : EHMHandRule::OnlyRight);
	if (!Ahead.IsReachable())
	{
		if (FHMSpatialQueries::IsLoggingBlockers())
		{
			const FTransform Frame = GetRestingFrame();
			UE_LOG(LogHumanMotion, Log, TEXT("%s: o braço não segue além de %.2f do curso. Corpo em %s, frente %.0f, mão em %s, seguinte %s, %d aproximações"), *Record.Target.Point.ToString(),
				Part->GetFraction(), *Frame.GetLocation().ToCompactString(), Frame.Rotator().Yaw, *Point.World.GetLocation().ToCompactString(), *Next.World.GetLocation().ToCompactString(), Record.NumApproaches);
		}
		LetGo(Ahead.Reason);
		return false;
	}

	const double Grip = 1.0 - FMath::SmoothStep(GripSlack, GripLost, static_cast<double>(Status.LocationError));
	const double Before = Part->GetPosition();
	const FTransform Held = Point.World;
	const EHMMechanismBlock Block = Part->Drive(Held.GetLocation(), Grip, DeltaTime);
	// O que a mão causou deixa de contar como afastamento do alvo.
	ReachStart += Part->Carry(Held, Before, Part->GetPosition()).GetLocation() - Held.GetLocation();
	ObstructedTime = Block != EHMMechanismBlock::None ? ObstructedTime + DeltaTime : 0.0f;
	if (Block == EHMMechanismBlock::Character && Part->GetBlocker() == GetOwner())
	{
		// Puxou até a peça encostar no próprio corpo: larga, dá um passo para trás e ela termina sozinha.
		Record.ReleaseFraction = static_cast<float>(Part->GetFraction());
		Finish(EHMInteractionOutcome::Completed, EHMReachReason::None);
		return false;
	}
	if (ObstructedTime > ObstructedTimeout)
	{
		LetGo(EHMReachReason::TargetObstructed);
		return false;
	}
	Record.ReleaseFraction = static_cast<float>(Part->GetFraction());
	const EHMReachReason Reason = ReadTarget(Point);
	if (Reason != EHMReachReason::None)
	{
		Finish(EHMInteractionOutcome::Failed, Reason);
		return false;
	}
	return true;
}

void UHMInteractionComponent::Reach(const FHMInteractionPointState& Seen, float DeltaTime)
{
	using namespace HumanMotion::InteractionPrivate;

	FHMInteractionPointState Point = Seen;
	const UHMReachProfile& Style = GetProfile();
	const FHMReachStatus& Status = Body->GetStatus();
	if (!Body->IsActive())
	{
		Finish(EHMInteractionOutcome::Failed, EHMReachReason::Interrupted, true);
		return;
	}
	Record.State = Status.Phase;
	if (bInContact && Mechanism.IsValid() && !Manipulate(Point, DeltaTime))
	{
		return;
	}
	if (FleeingTime > 0.0f)
	{
		// Persegui-lo dobraria o corpo até o limite atrás de quem já se foi.
		Body->StopFollowing(DeltaTime);
	}
	else
	{
		Body->SetGoal(Point.MakeGoal(), Point.Velocity);
	}

	// Com o alvo no lugar, deixar de ser alcançável é a conta no limite reagindo ao corpo que ainda assenta: a mão segue na solução anterior,
	// e quem decide é o contato medido.
	const bool bTargetLeft = FVector::Dist(Point.World.GetLocation(), ReachStart) > TargetLeftDistance;
	UnreachableTime = Status.Lost == EHMReachReason::None || !bTargetLeft ? 0.0f : UnreachableTime + DeltaTime;
	if (UnreachableTime > Style.Contact.LostContactTime)
	{
		// Alcançável quando começou, então foi o alvo que saiu.
		LetGo(EHMReachReason::TargetMoved);
		return;
	}

	if (Status.bTouching)
	{
		LostTime = 0.0f;
		if (!bInContact)
		{
			bInContact = true;
			// A fase lida no começo do quadro é anterior à pose que encostou.
			Record.State = EHMInteractionState::Contact;
			const int32 Id = Record.Id;
			if (!Record.bTouched)
			{
				Record.bTouched = true;
				Record.TimeToContact = Record.Elapsed;
				Record.FirstError = Status.LocationError;
			}
			if (UHMInteractionTargetComponent* Target = Record.Target.Target.Get())
			{
				Target->NotifyContact(Record.Target.Point, GetOwner(), Record.Hand);
			}
			// Quem ouve pode ter desistido, e até começado outra.
			if (IsCurrent(Id))
			{
				Broadcast(OnContact);
			}
			if (!IsCurrent(Id))
			{
				return;
			}
		}
		else
		{
			// O quadro da chegada ainda é da trajetória; os seguintes são da permanência.
			++NumSamples;
			ErrorSum += Status.LocationError;
			AngleSum += Status.AngleError;
			Record.MeanError = static_cast<float>(ErrorSum / NumSamples);
			Record.MeanAngle = static_cast<float>(AngleSum / NumSamples);
			Record.MaxError = FMath::Max(Record.MaxError, Status.LocationError);
			Record.MaxAngle = FMath::Max(Record.MaxAngle, Status.AngleError);
		}
		ContactTime += DeltaTime;
		// Quem move uma peça fica com ela o tempo que o movimento durar.
		if (!Mechanism.IsValid() && ContactTime >= GetHoldTime(Point))
		{
			Finish(EHMInteractionOutcome::Completed, EHMReachReason::None);
			return;
		}
		RecheckPath(DeltaTime);
		return;
	}

	if (bInContact || Record.bTouched)
	{
		LostTime += DeltaTime;
		if (bInContact && LostTime > Style.Contact.LostContactTime)
		{
			const int32 Id = Record.Id;
			++Record.NumContactLosses;
			EndContact();
			if (IsCurrent(Id))
			{
				Broadcast(OnContactLost);
			}
		}
		else if (LostTime > 2.0f * Style.Contact.LostContactTime + 0.1f)
		{
			LetGo(EHMReachReason::TargetMoved);
		}
		return;
	}
	if (StateTime > Body->GetReachDuration() + Style.Timing.GazeLead + ReachTimeout)
	{
		Finish(EHMInteractionOutcome::Failed, EHMReachReason::TimedOut);
		return;
	}

	RecheckPath(DeltaTime);
}

void UHMInteractionComponent::RecheckPath(float DeltaTime)
{
	using namespace HumanMotion::InteractionPrivate;

	if (!Record.Target.Target.IsValid())
	{
		// Quem ouviu o toque destruiu o alvo: isso o próximo quadro vê.
		return;
	}
	const float Rate = GetProfile().Clearance.RecheckRate;
	RecheckTime += DeltaTime;
	if (Rate > 0.0f && RecheckTime >= 1.0f / Rate)
	{
		RecheckTime = 0.0f;
		FHMSpatialQueries Queries = Awareness->MakeQueries(Awareness->SightChannel, PathBudget);
		const EHMReachReason Reason = Body->CheckPath(Queries, Record.Target.Target->GetOwner());
		NumBlockedChecks = Reason == EHMReachReason::None || Queries.IsExhausted() ? 0 : NumBlockedChecks + 1;
		if (NumBlockedChecks >= BlockedChecksNeeded)
		{
			LetGo(Reason);
		}
	}
}

// --- Fim ---

void UHMInteractionComponent::EndContact()
{
	if (!bInContact)
	{
		return;
	}
	bInContact = false;
	if (UHMInteractionTargetComponent* Target = Record.Target.Target.Get())
	{
		Target->NotifyContactEnded(Record.Target.Point, GetOwner(), Record.Hand);
	}
}

void UHMInteractionComponent::Finish(EHMInteractionOutcome Outcome, EHMReachReason Reason, bool bUrgent)
{
	if (!IsInteracting())
	{
		return;
	}
	// Recusa é de quem não chegou a começar; quem já avisou que começou só pode falhar.
	if (Outcome == EHMInteractionOutcome::Refused || Outcome == EHMInteractionOutcome::Failed)
	{
		Outcome = bAccepted ? EHMInteractionOutcome::Failed : EHMInteractionOutcome::Refused;
	}
	Record.Outcome = Outcome;
	Record.Reason = Reason;
	Record.Elapsed = static_cast<float>(GetWorld()->GetTimeSeconds() - Record.StartTime);
	const UHMMechanismComponent* Pushed = nullptr;
	if (bDriving)
	{
		bDriving = false;
		if (UHMMechanismComponent* Part = Mechanism.Get())
		{
			Pushed = Outcome == EHMInteractionOutcome::Completed ? Part : nullptr;
			Record.ReleaseFraction = static_cast<float>(Part->GetFraction());
			Part->EndDrive(Outcome == EHMInteractionOutcome::Completed);
		}
	}
	// O corpo primeiro: um aviso ao alvo pode destruí-lo, e até este personagem.
	if (Locomotion.IsValid())
	{
		if (bOwnsMove)
		{
			// Só o deslocamento pedido daqui: o de outro sistema não tem culpa.
			Locomotion->CancelMoveTo(bUrgent || Reason == EHMReachReason::PlayerMoved);
			bOwnsMove = false;
		}
		Locomotion->SetPlayerInputHeld(false);
	}
	if (Body.IsValid())
	{
		if (!Body->IsActive())
		{
			Body->StopLooking(bUrgent ? GetProfile().Timing.UrgentCancelTime : -1.0);
		}
		else if (Reason == EHMReachReason::Interrupted && Body->IsInterrupted())
		{
			Body->Abort();
		}
		else
		{
			// Com pressa não há tempo para escolher: a mão volta pelo caminho natural.
			TOptional<FHMSpatialQueries> Queries;
			if (!bUrgent && Awareness.IsValid())
			{
				Queries.Emplace(Awareness->MakeQueries(Awareness->SightChannel, HumanMotion::InteractionPrivate::PathBudget));
			}
			const UHMInteractionTargetComponent* Source = Record.Target.Target.Get();
			Body->Retract(bUrgent, Outcome != EHMInteractionOutcome::Completed, Queries.GetPtrOrNull(), Source ? Source->GetOwner() : nullptr);
		}
		Record.State = Body->GetStatus().Phase;
	}
	else
	{
		Record.State = EHMInteractionState::Idle;
	}
	if (Pushed && !bUrgent)
	{
		StepAside(*Pushed);
	}
	if (Awareness.IsValid())
	{
		Awareness->SetInteracting(false);
	}
	if (UHMInteractionTargetComponent* Target = Record.Target.Target.Get())
	{
		Target->Release(Record.Target.Point, GetOwner());
	}
	// Antes de avisar o alvo: quem o ouve pode pedir outra interação, e o fim desta sairia com o registro dela.
	const FHMInteractionRecord Final = Record;
	EndContact();
	(Outcome == EHMInteractionOutcome::Completed ? OnInteractionCompleted : Outcome == EHMInteractionOutcome::Cancelled ? OnInteractionCancelled : OnInteractionFailed).Broadcast(Final);
}

void UHMInteractionComponent::StepAside(const UHMMechanismComponent& Part)
{
	using namespace HumanMotion::InteractionPrivate;

	if (!Locomotion.IsValid() || !Awareness.IsValid())
	{
		return;
	}
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const double Radius = Capsule->GetScaledCapsuleRadius();
	const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Feet = Character->GetActorLocation() - FVector(0.0, 0.0, HalfHeight);
	const double Goal = Part.GetDriveGoal();
	if (!Part.IsInSweep(Feet, Radius + 1.0, HalfHeight, Goal))
	{
		return;
	}
	// Quem puxa uma porta para si recua para ela passar. O recuo mais curto que a libere e que caiba no lugar.
	FHMSpatialQueries Queries = Awareness->MakeQueries(Awareness->BodyChannel, PlanBudget);
	const float StepHeight = Character->GetCharacterMovement()->MaxStepHeight;
	const double Yaw = Character->GetActorRotation().Yaw;
	for (double Distance = AsideStep; Distance <= AsideReach; Distance += AsideStep)
	{
		for (const double Turn : AsideTurns)
		{
			const FVector Place = Feet + FRotator(0.0, Yaw + 180.0 + Turn, 0.0).Vector() * Distance;
			FVector Floor;
			FVector Normal;
			if (!Part.IsInSweep(Place, Radius + 2.0, HalfHeight, Goal) && Queries.FindFloor(Place, StepHeight, StepHeight, Character->GetCharacterMovement()->GetWalkableFloorZ(), Floor, Normal)
				&& Queries.HasRoom(Floor, static_cast<float>(Radius) + 1.0f, static_cast<float>(HalfHeight))
				&& Queries.IsPathClear(Feet, Floor, static_cast<float>(Radius), static_cast<float>(HalfHeight), StepHeight))
			{
				FHMPreciseMoveRequest Move;
				Move.Location = FVector2D(Floor);
				Move.Yaw = Yaw;
				Move.LocationTolerance = 6.0;
				Move.StepDistance = AsideReach + 1.0;
				Move.TimeLimit = 2.5;
				Locomotion->MoveTo(Move, GetProfile().Approach.CancelInput);
				return;
			}
		}
	}
}

void UHMInteractionComponent::LogBlockers(const FHMInteractionPointState& Point, const FHMSpatialQueries& Queries) const
{
	if (const FString Text = Queries.DescribeBlockers(); !Text.IsEmpty())
	{
		const FHMReachGoal Goal = Point.MakeGoal();
		UE_LOG(LogHumanMotion, Log, TEXT("%s, em %s com normal %s: %s"), *Point.Point.Id.ToString(), *Goal.Location.ToCompactString(), *Goal.Normal.ToCompactString(), *Text);
	}
}

void UHMInteractionComponent::LogRejections() const
{
	if (!FHMSpatialQueries::IsLoggingBlockers())
	{
		return;
	}
	for (int32 Index = 0; Index < StanceCandidates.Num(); ++Index)
	{
		const HumanMotion::Reach::FStance& Candidate = StanceCandidates[Index];
		UE_LOG(LogHumanMotion, Log, TEXT("  candidato %d: %s, a %.0f cm e %.0f graus: %s"), Index, *Candidate.Location.ToCompactString(), Candidate.Distance, Candidate.Turn,
			*StaticEnum<EHMReachReason>()->GetNameStringByValue(static_cast<int64>(Candidate.Rejection)));
	}
}

void UHMInteractionComponent::WarnIfExhausted(const FHMSpatialQueries& Queries) const
{
	if (Queries.IsExhausted())
	{
		// O motivo que sai daqui culparia um obstáculo que ninguém viu.
		UE_LOG(LogHumanMotion, Warning, TEXT("%s: o orçamento de consultas ao mundo acabou antes da resposta; %s pode ter sido recusado à toa."), *GetNameSafe(GetOwner()),
			*Record.Target.Point.ToString());
	}
}

void UHMInteractionComponent::Broadcast(const FHMInteractionSignature& Event) const
{
	const FHMInteractionRecord Copy = Record;
	Event.Broadcast(Copy);
}
