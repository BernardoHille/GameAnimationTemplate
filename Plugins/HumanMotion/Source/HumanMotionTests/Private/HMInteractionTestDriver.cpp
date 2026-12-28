// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMInteractionTestDriver.h"

#include "BodyControl/HMBodyControlComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HMReachMeasures.h"
#include "HMTestTypes.h"
#include "HumanMotionLog.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Lab/HMLabZone.h"
#include "Lab/HMTouchTarget.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "Telemetry/HMCharacterTelemetryComponent.h"
#include "Telemetry/HMSkeletonProfile.h"
#include "Telemetry/HMTelemetryExporter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMInteractionTestDriver)

namespace HumanMotion::InteractionDriverPrivate
{
	const TCHAR* const ObstacleMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	/** Lado do cubo da Epic. cm. */
	constexpr double CubeSize = 100.0;

	/** Sem interação e sem controle corporal por este tempo, o passo acabou. Um quadro só não distingue o fim de uma troca de alvo. s. */
	constexpr double FreeHold = 0.15;
	/** Um controle corporal que não sai não pode prender o passo: passado este tempo ele termina, e a verificação acusa o vazamento. s. */
	constexpr double LeakPatience = 1.0;
	/** Abaixo desta velocidade os ajustes do CharacterMovement são os do personagem parado. cm/s. */
	constexpr double StandingSpeed = 5.0;

	const FName SelectedEvent(TEXT("OnTargetSelected"));
	/** O osso que o nó de pose também usa por padrão. */
	const FName HeadBone(TEXT("head"));

	/**
	 * Quanto do trecho está dentro da colisão simples do mundo: o que sobra entre a primeira entrada vista de cada ponta. Com dois
	 * obstáculos separados, o vão entre eles também conta, o que só exagera a medida.
	 */
	double GetLengthInside(const UWorld& World, const FVector& Start, const FVector& End, const ECollisionChannel Channel, const FCollisionQueryParams& Parameters)
	{
		const double Length = FVector::Dist(Start, End);
		FHitResult Entry;
		if (Length < UE_KINDA_SMALL_NUMBER || !World.LineTraceSingleByChannel(Entry, Start, End, Channel, Parameters))
		{
			return 0.0;
		}
		FHitResult Exit;
		World.LineTraceSingleByChannel(Exit, End, Start, Channel, Parameters);
		const double Before = Entry.bStartPenetrating ? 0.0 : Entry.Distance;
		const double After = Exit.bStartPenetrating ? 0.0 : Exit.Distance;
		return FMath::Max(0.0, Length - Before - After);
	}

	template <typename EnumType>
	FString NameOf(const EnumType Value)
	{
		return StaticEnum<EnumType>()->GetNameStringByValue(static_cast<int64>(Value));
	}

	FName GetTargetId(const FHMInteractionPointRef& Ref)
	{
		const UHMInteractionTargetComponent* Component = Ref.Target.Get();
		const AActor* Owner = Component ? Component->GetOwner() : nullptr;
		const AHMTouchTarget* Target = Cast<AHMTouchTarget>(Owner);
		return Target ? Target->TargetId : Owner ? Owner->GetFName() : FName();
	}

	bool IsRequest(const EHMInteractionTestAction Action)
	{
		return Action == EHMInteractionTestAction::Touch || Action == EHMInteractionTestAction::Interact;
	}

	TSharedPtr<FJsonValue> ToJson(const TOptional<double>& Value)
	{
		if (Value.IsSet() && FMath::IsFinite(Value.GetValue()))
		{
			return MakeShared<FJsonValueNumber>(Value.GetValue());
		}
		return MakeShared<FJsonValueNull>();
	}

	TSharedPtr<FJsonValue> ToJson(const FName Value)
	{
		if (Value.IsNone())
		{
			return MakeShared<FJsonValueNull>();
		}
		return MakeShared<FJsonValueString>(Value.ToString());
	}

	/** Uma linha de tabela: os eventos e os passos são muitos, e repetir o nome dos campos dobraria o arquivo. */
	TSharedPtr<FJsonValue> MakeRow(std::initializer_list<TSharedPtr<FJsonValue>> Cells)
	{
		return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>(Cells));
	}

	TSharedPtr<FJsonValue> Text(const FString& Value)
	{
		return MakeShared<FJsonValueString>(Value);
	}

	TSharedPtr<FJsonValue> Number(const double Value)
	{
		return MakeShared<FJsonValueNumber>(Value);
	}

	void AppendVector(FString& Csv, const FVector& Value)
	{
		Csv += FString::Printf(TEXT(",%.2f,%.2f,%.2f"), Value.X, Value.Y, Value.Z);
	}

	FString BuildCsv(const TArray<FHMReachSample>& Samples)
	{
		FString Csv;
		Csv.Reserve(320 * (Samples.Num() + 1));
		Csv += TEXT("time_s,dt_s,valid,interaction,state,outcome,hand,touching,error_cm,angle_deg,contact_x,contact_y,contact_z,goal_x,goal_y,goal_z,")
			TEXT("shoulder_x,shoulder_y,shoulder_z,elbow_x,elbow_y,elbow_z,wrist_x,wrist_y,wrist_z,foot_l_x,foot_l_y,foot_l_z,foot_r_x,foot_r_y,foot_r_z,")
			TEXT("ball_l_x,ball_l_y,ball_l_z,ball_r_x,ball_r_y,ball_r_z,knee_l_x,knee_l_y,knee_l_z,knee_r_x,knee_r_y,knee_r_z,")
			TEXT("pelvis_x,pelvis_y,pelvis_z,actor_x,actor_y,actor_z,actor_yaw_deg,speed_cms,trunk_x_deg,trunk_y_deg,trunk_z_deg,arm_inside_cm,wrist_bend_deg,")
			TEXT("moving_to,controls,selected\n");
		for (const FHMReachSample& Sample : Samples)
		{
			Csv += FString::Printf(TEXT("%.4f,%.5f,%d,%d,%s,%s,%s,%d,%.3f,%.2f"), Sample.Time, Sample.DeltaTime, Sample.bValid ? 1 : 0, Sample.Interaction,
				*NameOf(Sample.State), *NameOf(Sample.Outcome), *NameOf(Sample.Hand), Sample.bTouching ? 1 : 0, Sample.LocationError, Sample.AngleError);
			AppendVector(Csv, Sample.ContactPoint);
			if (Sample.bHasGoal)
			{
				AppendVector(Csv, Sample.Goal);
			}
			else
			{
				Csv += TEXT(",,,");
			}
			if (Sample.Hand != EHMHand::None)
			{
				const int32 Side = Sample.Hand == EHMHand::Left ? 0 : 1;
				AppendVector(Csv, Sample.Shoulders[Side]);
				AppendVector(Csv, Sample.Elbows[Side]);
				AppendVector(Csv, Sample.Wrists[Side]);
			}
			else
			{
				Csv += TEXT(",,,,,,,,,");
			}
			AppendVector(Csv, Sample.Feet[0]);
			AppendVector(Csv, Sample.Feet[1]);
			AppendVector(Csv, Sample.Balls[0]);
			AppendVector(Csv, Sample.Balls[1]);
			AppendVector(Csv, Sample.Knees[0]);
			AppendVector(Csv, Sample.Knees[1]);
			AppendVector(Csv, Sample.Pelvis);
			AppendVector(Csv, Sample.ActorLocation);
			Csv += FString::Printf(TEXT(",%.2f,%.1f"), Sample.ActorYaw, Sample.Speed);
			AppendVector(Csv, Sample.TrunkTurn);
			Csv += FString::Printf(TEXT(",%.2f,%.1f,%d,%d,%s\n"), Sample.ArmInside, Sample.WristBend, Sample.bMovingTo ? 1 : 0, Sample.NumControls, Sample.Selected.IsNone() ? TEXT("") : *Sample.Selected.ToString());
		}
		return Csv;
	}

	TSharedRef<FJsonObject> ToJson(const FHMInteractionObservation& Observation, const FHMInteractionAttempt& Attempt)
	{
		using namespace HumanMotion::ReachMeasures;

		const FHMInteractionRecord& Record = Attempt.Record;
		const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("step"), Attempt.Step.ToString());
		Item->SetField(TEXT("target"), ToJson(Attempt.Target));
		Item->SetField(TEXT("point"), ToJson(Attempt.Point));
		Item->SetStringField(TEXT("handRule"), NameOf(Attempt.Options.Hand));
		Item->SetStringField(TEXT("mode"), NameOf(Attempt.Options.Mode));
		Item->SetNumberField(TEXT("priority"), Attempt.Options.Priority);
		Item->SetField(TEXT("style"), ToJson(Attempt.Style));
		Item->SetStringField(TEXT("expected"), NameOf(Attempt.Expected));
		Item->SetStringField(TEXT("verdict"), ToString(JudgeReach(Attempt)));
		Item->SetStringField(TEXT("result"), ToString(Classify(Attempt)));
		Item->SetNumberField(TEXT("requestTime"), Attempt.RequestTime);
		Item->SetBoolField(TEXT("accepted"), Attempt.bAccepted);
		if (Attempt.bHasGoal && Attempt.Body.bValid)
		{
			const FVector ToGoal = Attempt.Goal - Attempt.Body.Feet;
			Item->SetNumberField(TEXT("goalDistance"), ToGoal.Size2D());
			Item->SetNumberField(TEXT("goalHeight"), ToGoal.Z);
			Item->SetNumberField(TEXT("goalBearing"), FMath::RadiansToDegrees(FMath::Atan2((Attempt.Body.Forward ^ ToGoal).Z, Attempt.Body.Forward | ToGoal)));
		}
		if (!Attempt.HasStarted())
		{
			return Item;
		}

		Item->SetNumberField(TEXT("id"), Record.Id);
		Item->SetStringField(TEXT("outcome"), NameOf(Record.Outcome));
		Item->SetStringField(TEXT("reason"), NameOf(Record.Reason));
		Item->SetStringField(TEXT("endedIn"), NameOf(Attempt.LastState));
		// Quem foi recusado antes da avaliação não tem classe: o valor inicial do registro diria que o alvo é inválido.
		Item->SetField(TEXT("firstClass"), Record.FirstClass == EHMReachClass::InvalidTarget && Record.Reason == EHMReachReason::PlayerMoved
			? MakeShared<FJsonValueNull>() : Text(NameOf(Record.FirstClass)));
		Item->SetStringField(TEXT("hand"), NameOf(Record.Hand));
		Item->SetBoolField(TEXT("touched"), Record.bTouched);
		Item->SetNumberField(TEXT("elapsed"), Record.Elapsed);
		Item->SetNumberField(TEXT("approaches"), Record.NumApproaches);
		Item->SetNumberField(TEXT("approachDistance"), Record.ApproachDistance);
		Item->SetNumberField(TEXT("contactLosses"), Record.NumContactLosses);
		Item->SetField(TEXT("planQueries"), Attempt.PlanQueries >= 0 ? Number(Attempt.PlanQueries) : MakeShared<FJsonValueNull>());
		Item->SetField(TEXT("planCostMs"), Attempt.PlanQueries >= 0 ? Number(Attempt.PlanCostMs) : MakeShared<FJsonValueNull>());
		Item->SetField(TEXT("timeToContact"), ToJson(Record.bTouched ? TOptional<double>(Record.TimeToContact) : TOptional<double>()));

		const FMetrics Metrics = Measure(Observation, Attempt);
		const TSharedRef<FJsonObject> Measured = MakeShared<FJsonObject>();
		Measured->SetNumberField(TEXT("contactSamples"), Metrics.NumContactSamples);
		Measured->SetField(TEXT("errorMean"), ToJson(Metrics.MeanError));
		Measured->SetField(TEXT("errorP95"), ToJson(Metrics.P95Error));
		Measured->SetField(TEXT("errorMax"), ToJson(Metrics.MaxError));
		Measured->SetField(TEXT("angleMax"), ToJson(Metrics.MaxAngle));
		Measured->SetField(TEXT("wristError"), ToJson(Metrics.WristError));
		Measured->SetField(TEXT("extension"), ToJson(Metrics.MaxExtension));
		Measured->SetField(TEXT("footDrift"), ToJson(Metrics.FootDrift));
		Measured->SetField(TEXT("heelRise"), ToJson(Metrics.HeelRise));
		Measured->SetField(TEXT("ankleBend"), ToJson(Metrics.AnkleBend));
		Measured->SetField(TEXT("pelvisTravel"), ToJson(Metrics.PelvisTravel));
		Measured->SetField(TEXT("trunkTurn"), ToJson(Metrics.MaxTrunkTurn));
		Measured->SetField(TEXT("footLift"), ToJson(Metrics.FootLift));
		Measured->SetField(TEXT("chestTurn"), ToJson(Metrics.ChestTurn));
		Measured->SetField(TEXT("headTurn"), ToJson(Metrics.HeadTurn));
		Measured->SetField(TEXT("wristBend"), ToJson(Metrics.WristBend));
		Measured->SetField(TEXT("elbowRate"), ToJson(Metrics.ElbowRate));
		Measured->SetField(TEXT("handRate"), ToJson(Metrics.HandRate));
		Measured->SetField(TEXT("headRate"), ToJson(Metrics.HeadRate));
		Measured->SetField(TEXT("elbowRaise"), ToJson(Metrics.ElbowRaise));
		Measured->SetField(TEXT("handSpeed"), ToJson(Metrics.HandSpeed));
		Measured->SetField(TEXT("handJump"), ToJson(Metrics.HandJump));
		Measured->SetField(TEXT("boneStretch"), ToJson(Metrics.BoneStretch));
		Measured->SetField(TEXT("penetration"), ToJson(Metrics.Penetration));
		Measured->SetField(TEXT("approachSpeed"), ToJson(Metrics.ApproachSpeed));
		Measured->SetNumberField(TEXT("evaluationTime"), Metrics.EvaluationTime);
		Measured->SetNumberField(TEXT("approachTime"), Metrics.ApproachTime);
		Measured->SetNumberField(TEXT("preparationTime"), Metrics.PreparationTime);
		Measured->SetNumberField(TEXT("reachTime"), Metrics.ReachTime);
		Measured->SetNumberField(TEXT("holdTime"), Metrics.HoldTime);
		Measured->SetField(TEXT("returnTime"), ToJson(Metrics.ReturnTime));
		Item->SetObjectField(TEXT("measured"), Measured);

		if (Attempt.bClosed)
		{
			const TSharedRef<FJsonObject> Closure = MakeShared<FJsonObject>();
			Closure->SetBoolField(TEXT("idle"), Attempt.bIdleAtClose);
			Closure->SetBoolField(TEXT("movingTo"), Attempt.bMovingToAtClose);
			Closure->SetField(TEXT("reservations"), Attempt.ReservationsAtClose >= 0 ? Number(Attempt.ReservationsAtClose) : MakeShared<FJsonValueNull>());
			Closure->SetNumberField(TEXT("controls"), Attempt.ControlsAtClose);
			Closure->SetNumberField(TEXT("touches"), Attempt.TouchesAfter - Attempt.TouchesBefore);
			Closure->SetField(TEXT("movementChange"), Attempt.HasMovement() ? Text(Attempt.MovementBefore.DescribeChange(Attempt.MovementAfter)) : MakeShared<FJsonValueNull>());
			Item->SetObjectField(TEXT("closure"), Closure);
		}
		return Item;
	}
}

TArray<FString> UHMInteractionTestDriver::FindMissing(const UWorld* World, const FHMTestDefinition& Definition)
{
	TArray<FString> Missing;
	TSet<FName> Copies;
	for (const FHMTestStep& Item : Definition.Steps)
	{
		if (!Item.Marker.IsNone() && !AHMLabMarker::Find(World, Item.Marker))
		{
			Missing.AddUnique(FString::Printf(TEXT("marcador %s"), *Item.Marker.ToString()));
		}
		for (const FHMInteractionTestStep& Action : Item.Interaction)
		{
			const AHMTouchTarget* Target = AHMTouchTarget::Find(World, Action.Target);
			if (!Action.Target.IsNone() && !Copies.Contains(Action.Target)
				&& (!Target || (Action.Action == EHMInteractionTestAction::Touch && !Target->Target->FindPoint(Action.Point))))
			{
				Missing.AddUnique(FString::Printf(TEXT("alvo %s"), *Action.Target.ToString()));
			}
			if (Action.Action == EHMInteractionTestAction::CopyTarget)
			{
				Copies.Add(Action.Name);
			}
		}
	}
	return Missing;
}

bool UHMInteractionTestDriver::Attach(APawn& Pawn, const UHMSkeletonProfile& Skeleton)
{
	Character = Cast<ACharacter>(&Pawn);
	Interaction = Pawn.FindComponentByClass<UHMInteractionComponent>();
	Reach = Pawn.FindComponentByClass<UHMReachComponent>();
	Awareness = Pawn.FindComponentByClass<UHMSpatialAwarenessComponent>();
	BodyControl = Pawn.FindComponentByClass<UHMBodyControlComponent>();
	Locomotion = Pawn.FindComponentByClass<UHMLocomotionComponent>();
	const USkeletalMeshComponent* Mesh = Character.IsValid() ? Character->GetMesh() : nullptr;
	if (!Mesh || !Interaction.IsValid() || !Reach.IsValid() || !Awareness.IsValid() || !BodyControl.IsValid() || !Locomotion.IsValid())
	{
		return false;
	}

	Bones.Pelvis = Skeleton.PelvisBone;
	const FName Hands[2] = { Reach->LeftHand.HandBone, Reach->RightHand.HandBone };
	const FName Feet[2] = { Skeleton.LeftLeg.FootBone, Skeleton.RightLeg.FootBone };
	const FName Balls[2] = { Skeleton.LeftLeg.BallBone, Skeleton.RightLeg.BallBone };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Bones.Wrist[Side] = Hands[Side];
		Bones.Elbow[Side] = Mesh->GetParentBone(Hands[Side]);
		Bones.Shoulder[Side] = Mesh->GetParentBone(Bones.Elbow[Side]);
		Bones.Foot[Side] = Feet[Side];
		Bones.Ball[Side] = Balls[Side];
		Bones.Knee[Side] = Mesh->GetParentBone(Feet[Side]);
		Bones.Hip[Side] = Mesh->GetParentBone(Bones.Knee[Side]);
		if (Bones.Shoulder[Side].IsNone() || Bones.Hip[Side].IsNone() || Mesh->GetBoneIndex(Bones.Ball[Side]) == INDEX_NONE)
		{
			return false;
		}
	}
	SavedDefaults = Interaction->Defaults;
	SavedStyle = Reach->Profile;
	bSavedPerception = Awareness->IsPerceptionEnabled();
	bSavedBodyControl = Locomotion->IsFeatureEnabled(EHMLocomotionFeature::BodyControl);
	return Mesh->GetBoneIndex(Bones.Pelvis) != INDEX_NONE;
}

void UHMInteractionTestDriver::BeginSession(UHMCharacterTelemetryComponent& InTelemetry, const FHMTestDefinition& InDefinition)
{
	Observation.Reset();
	Telemetry = &InTelemetry;
	SessionStart = GetWorld()->GetTimeSeconds();
	LastTickTime = 0.0;
	SampleHandle = InTelemetry.OnSample.AddUObject(this, &UHMInteractionTestDriver::RecordSample);

	for (const FHMTestStep& Item : InDefinition.Steps)
	{
		if (Item.BodyAction == EHMBodyTestAction::Request || Item.BodyAction == EHMBodyTestAction::RequestWithoutRequester)
		{
			OwnControls.Add(Item.Body.Label);
		}
		const bool bObstacle = Item.Interaction.ContainsByPredicate([](const FHMInteractionTestStep& Action) { return Action.Action == EHMInteractionTestAction::PlaceObstacle; });
		if (bObstacle && !ObstacleMesh)
		{
			// Agora, e não no passo: carregar no meio de um alcance daria um engasgo na medição.
			ObstacleMesh = LoadObject<UStaticMesh>(nullptr, HumanMotion::InteractionDriverPrivate::ObstacleMeshPath);
		}
	}

	Interaction->OnTargetSelected.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleTargetSelected);
	Interaction->OnInteractionStarted.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleStarted);
	Interaction->OnApproachStarted.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleApproachStarted);
	Interaction->OnReachStarted.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleReachStarted);
	Interaction->OnContact.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleContact);
	Interaction->OnContactLost.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleContactLost);
	Interaction->OnInteractionCancelled.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleCancelled);
	Interaction->OnInteractionFailed.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleFailed);
	Interaction->OnInteractionCompleted.AddUniqueDynamic(this, &UHMInteractionTestDriver::HandleCompleted);
}

double UHMInteractionTestDriver::GetTime() const
{
	return GetWorld()->GetTimeSeconds() - SessionStart;
}

// --- Passos ---

void UHMInteractionTestDriver::PrepareReposition(const FName StepLabel)
{
	RefreshAttempt();
	if (Interaction.IsValid() && Interaction->IsInteracting())
	{
		const FHMInteractionAttempt* Attempt = FindAttempt(Interaction->GetRecord());
		if (Attempt && Attempt->Expected == EHMReachExpectation::Interrupted)
		{
			// O teste corta esta interação renascendo em outro lugar, como faz o laboratório. O corpo ainda volta, já lá.
			RepositionedIn = Interaction->GetRecord().State;
			Interaction->Interrupt();
			CloseAttempts(false);
			return;
		}
		Anomalies.Add(FString::Printf(TEXT("O passo %s começou com a interação anterior ainda na etapa %s: ela foi cancelada."), *StepLabel.ToString(),
			*HumanMotion::InteractionDriverPrivate::NameOf(Interaction->GetRecord().State)));
		Interaction->Cancel();
	}
	CloseAttempts(true);
}

void UHMInteractionTestDriver::CloseStep()
{
	RecordCandidates();
	for (const FScheduled& Item : Schedule)
	{
		if (!Item.bDone)
		{
			FHMInteractionActionRecord& Entry = Observation.Actions.AddDefaulted_GetRef();
			Entry.Step = Step->Label;
			Entry.Action = Item.Action.Action;
			Entry.Target = Item.Action.Target;
			Entry.Time = GetTime();
		}
	}
	Schedule.Reset();
	Step = nullptr;
}

void UHMInteractionTestDriver::BeginStep(const FHMTestStep& InStep, const FTransform& Placement)
{
	CloseStep();
	RefreshAttempt();
	CloseAttempts(false);

	Step = &InStep;
	Frame = Placement;
	StepAttempt = INDEX_NONE;
	NumStepSamples = 0;
	IdleTime = 0.0;
	FreeTime = 0.0;
	for (const FHMInteractionTestStep& Action : InStep.Interaction)
	{
		Schedule.AddDefaulted_GetRef().Action = Action;
	}
	FHMInteractionStepRecord& Entry = Observation.Steps.AddDefaulted_GetRef();
	Entry.Step = InStep.Label;
	Entry.Time = GetTime();
	if (Interaction.IsValid())
	{
		Entry.State = RepositionedIn.Get(Interaction->GetRecord().State);
		Entry.Interaction = Interaction->GetRecord().Id;
	}
	RepositionedIn.Reset();
}

void UHMInteractionTestDriver::Tick(const double StepTime)
{
	const double Now = GetTime();
	const double Elapsed = FMath::Max(0.0, Now - LastTickTime);
	LastTickTime = Now;
	if (!Step || !Interaction.IsValid())
	{
		return;
	}
	RefreshAttempt();
	FireDueActions(StepTime);

	const bool bIdle = !Interaction->IsBusy() && !HasPendingRequest();
	IdleTime = bIdle ? IdleTime + Elapsed : 0.0;
	FreeTime = bIdle && CountControls() == 0 ? FreeTime + Elapsed : 0.0;
}

bool UHMInteractionTestDriver::IsStepOver() const
{
	using namespace HumanMotion::InteractionDriverPrivate;

	if (!Step || Step->Until == EHMStepEnd::Duration || NumStepSamples == 0 || !Interaction.IsValid())
	{
		return false;
	}
	// Uma ação com hora marcada ainda vem. A que espera uma etapa pode nunca vir, e é anotada como não executada.
	if (Schedule.ContainsByPredicate([](const FScheduled& Item) { return !Item.bDone && (Item.Action.When == EHMInteractionState::Idle || Item.ReachedAt >= 0.0); }))
	{
		return false;
	}
	const bool bOver = FreeTime >= FreeHold || IdleTime >= LeakPatience;
	if (Step->Until == EHMStepEnd::InteractionOver)
	{
		return bOver;
	}
	const FHMInteractionRecord& Record = Interaction->GetRecord();
	return bOver || (Record.Outcome == EHMInteractionOutcome::InProgress ? Record.State >= Step->UntilState : Record.State == Step->UntilState);
}

void UHMInteractionTestDriver::FireDueActions(const double StepTime)
{
	using namespace HumanMotion::InteractionDriverPrivate;

	for (int32 Index = 0; Index < Schedule.Num(); ++Index)
	{
		if (Schedule[Index].bDone)
		{
			continue;
		}
		const FHMInteractionRecord& Record = Interaction->GetRecord();
		const FHMInteractionTestStep Action = Schedule[Index].Action;
		if (Schedule[Index].ReachedAt < 0.0)
		{
			// Passar da etapa também serve: ela pode durar menos que um quadro. O registro da ação diz em qual ela caiu.
			const bool bReturning = Action.When >= EHMInteractionState::Retracting;
			const bool bActive = bReturning ? Record.Outcome != EHMInteractionOutcome::None : Record.Outcome == EHMInteractionOutcome::InProgress;
			if (Action.When != EHMInteractionState::Idle && !(bActive && Record.State >= Action.When && !HasPendingRequest()))
			{
				continue;
			}
			Schedule[Index].ReachedAt = Action.When == EHMInteractionState::Idle ? 0.0 : StepTime;
		}
		if (StepTime - Schedule[Index].ReachedAt < Action.ActionDelay)
		{
			continue;
		}
		Schedule[Index].bDone = true;
		const int32 Entry = Observation.Actions.AddDefaulted();
		Observation.Actions[Entry].Step = Step->Label;
		Observation.Actions[Entry].Action = Action.Action;
		Observation.Actions[Entry].Target = Action.Target;
		Observation.Actions[Entry].Time = GetTime();
		Observation.Actions[Entry].State = Record.State;
		Observation.Actions[Entry].bExecuted = true;
		const bool bSucceeded = Execute(Action);
		Observation.Actions[Entry].bSucceeded = bSucceeded;
		if (!bSucceeded && !IsRequest(Action.Action))
		{
			Anomalies.Add(FString::Printf(TEXT("A ação %s (%s) do passo %s não teve efeito."), *NameOf(Action.Action), *Action.Target.ToString(), *Step->Label.ToString()));
		}
	}
}

bool UHMInteractionTestDriver::Execute(const FHMInteractionTestStep& Action)
{
	switch (Action.Action)
	{
	case EHMInteractionTestAction::Touch:
	case EHMInteractionTestAction::Interact:
		return Request(Action);
	case EHMInteractionTestAction::Cancel:
		Interaction->Cancel();
		return true;
	case EHMInteractionTestAction::Release:
		Interaction->Release();
		return true;
	case EHMInteractionTestAction::SetMode:
		Interaction->SetMode(Action.Options.Mode);
		return true;
	case EHMInteractionTestAction::SetReachProfile:
		return Reach->SetProfileByName(Action.Name);
	case EHMInteractionTestAction::SetPerception:
		Awareness->SetPerceptionEnabled(Action.Value > 0.0f);
		return true;
	case EHMInteractionTestAction::SetBodyControl:
		Locomotion->SetFeatureEnabled(EHMLocomotionFeature::BodyControl, Action.Value > 0.0f);
		ChangedFeatures = Locomotion->GetFeatureMask();
		return true;
	case EHMInteractionTestAction::CopyTarget:
		return CopyTarget(Action);
	case EHMInteractionTestAction::PlaceObstacle:
		return PlaceObstacle(Action);
	case EHMInteractionTestAction::RemoveObstacles:
		RemoveObstacles();
		return true;
	default:
		break;
	}

	AHMTouchTarget* Target = UseTarget(Action.Target);
	if (!Target)
	{
		return false;
	}
	switch (Action.Action)
	{
	case EHMInteractionTestAction::VanishTarget:
		Target->Vanish();
		return true;
	case EHMInteractionTestAction::FleeTarget:
		Target->Flee();
		return true;
	case EHMInteractionTestAction::ResetTarget:
		// O contador de toques volta a zero: quem o lê precisa ler antes.
		CloseAttempts(false);
		Target->ResetTarget();
		return true;
	case EHMInteractionTestAction::SetTargetMoving:
		Target->SetMotionEnabled(Action.Value > 0.0f);
		return true;
	case EHMInteractionTestAction::SetTargetSpeed:
		Target->SetMotionSpeed(Action.Value);
		return true;
	case EHMInteractionTestAction::DestroyCopy:
		if (!TargetCopies.Contains(Target))
		{
			return false;
		}
		Target->Vanish(true);
		return true;
	default:
		return false;
	}
}

bool UHMInteractionTestDriver::Request(const FHMInteractionTestStep& Action)
{
	using namespace HumanMotion::InteractionDriverPrivate;

	CloseAttempts(false);
	const bool bSelected = Action.Action == EHMInteractionTestAction::Interact;
	FHMInteractionPointRef Ref;
	if (bSelected)
	{
		Ref = Awareness->GetSelected();
	}
	else if (const AHMTouchTarget* Named = UseTarget(Action.Target))
	{
		Ref.Target = Named->Target;
		Ref.Point = Action.Point;
	}

	FHMInteractionAttempt Attempt;
	Attempt.Step = Step->Label;
	Attempt.Target = GetTargetId(Ref);
	Attempt.Point = Ref.Point;
	Attempt.Options = bSelected ? Interaction->Defaults : Action.Options;
	Attempt.Expected = Action.Expected;
	Attempt.Style = Reach->GetProfile().ProfileName;
	Attempt.RequestTime = GetTime();
	Attempt.Body = Standing;
	Attempt.MovementBefore = ReadMovement();
	UHMInteractionTargetComponent* Component = Ref.Target.Get();
	FHMInteractionPointState Point;
	if (Component && Component->GetPointState(Ref.Point, Point))
	{
		Attempt.bHasGoal = true;
		Attempt.Goal = Point.World.GetLocation();
		Attempt.GoalHeight = Attempt.Goal.Z - Standing.Feet.Z;
		Attempt.bFingertips = Point.Point.Contact == EHMHandContact::Fingertips;
		Attempt.bOriented = Point.Point.bUseNormal;
		const FHMApproachSettings& Settings = Reach->GetProfile().Approach;
		if (Attempt.Options.Mode != EHMApproachMode::Manual && Point.Point.bAllowApproach && !Action.bFixedStance)
		{
			const bool bAutomatic = Attempt.Options.Mode == EHMApproachMode::Automatic;
			Attempt.Travel = bAutomatic ? Settings.AutomaticDistance : Settings.AssistedDistance;
			Attempt.Turn = bAutomatic ? 180.0 : Settings.AssistedTurn;
		}
	}
	if (const AHMTouchTarget* Owner = Component ? Cast<AHMTouchTarget>(Component->GetOwner()) : nullptr)
	{
		Attempt.TouchesBefore = Owner->GetNumTouches();
		if (bSelected)
		{
			UseTarget(Owner->TargetId);
		}
	}

	RequestingAttempt = Observation.Attempts.Add(Attempt);
	StepAttempt = RequestingAttempt;
	const bool bAccepted = bSelected ? Interaction->Interact() : Interaction->InteractWith(Ref, Action.Options);
	Observation.Attempts[RequestingAttempt].bAccepted = bAccepted;
	RequestingAttempt = INDEX_NONE;
	RefreshAttempt();
	return bAccepted;
}

bool UHMInteractionTestDriver::CopyTarget(const FHMInteractionTestStep& Action)
{
	const AHMTouchTarget* Source = AHMTouchTarget::Find(GetWorld(), Action.Target);
	if (!Source || Action.Name.IsNone() || AHMTouchTarget::Find(GetWorld(), Action.Name))
	{
		return false;
	}
	FTransform Transform = Source->GetActorTransform();
	Transform.AddToTranslation(Frame.TransformVectorNoScale(Action.Location));
	AHMTouchTarget* Copy = GetWorld()->SpawnActorDeferred<AHMTouchTarget>(AHMTouchTarget::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Copy)
	{
		return false;
	}
	Copy->SetFlags(RF_Transient);
	Copy->TargetId = Action.Name;
	Copy->Mesh->SetStaticMesh(Source->Mesh->GetStaticMesh());
	Copy->Mesh->SetMaterial(0, Source->Mesh->GetMaterial(0));
	Copy->Mesh->SetCollisionProfileName(Source->Mesh->GetCollisionProfileName());
	Copy->Target->SetRelativeTransform(Source->Target->GetRelativeTransform());
	Copy->Target->Points = Source->Target->Points;
	Copy->FinishSpawning(Transform);
	TargetCopies.Add(Copy);
	Awareness->RequestRefresh();
	return true;
}

bool UHMInteractionTestDriver::PlaceObstacle(const FHMInteractionTestStep& Action)
{
	using namespace HumanMotion::InteractionDriverPrivate;

	const AHMTouchTarget* Target = UseTarget(Action.Target);
	FHMInteractionPointState Point;
	if (!Target || !ObstacleMesh || !Character.IsValid() || !Target->Target->GetPointState(Action.Point, Point))
	{
		return false;
	}
	const FVector Origin = Point.World.GetLocation();
	const FVector ToBody = (Character->GetActorLocation() - Origin).GetSafeNormal2D();
	const FTransform View(FRotationMatrix::MakeFromXZ(ToBody.IsNearlyZero() ? FVector::ForwardVector : ToBody, FVector::UpVector).ToQuat(), Origin);
	const FTransform Place(View.GetRotation(), View.TransformPosition(Action.Location), Action.Size / CubeSize);

	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Box = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Place, Parameters);
	if (!Box)
	{
		return false;
	}
	UStaticMeshComponent* Mesh = Box->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(ObstacleMesh);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Obstacles.Add(Box);
	return true;
}

void UHMInteractionTestDriver::RemoveObstacles()
{
	for (const TWeakObjectPtr<AStaticMeshActor>& Box : Obstacles)
	{
		if (Box.IsValid())
		{
			Box->Destroy();
		}
	}
	Obstacles.Reset();
}

AHMTouchTarget* UHMInteractionTestDriver::UseTarget(const FName Id)
{
	const FHMInteractionPointRef Selected = Id.IsNone() && Awareness.IsValid() ? Awareness->GetSelected() : FHMInteractionPointRef();
	AHMTouchTarget* Target = Id.IsNone()
		? Selected.Target.IsValid() ? Cast<AHMTouchTarget>(Selected.Target->GetOwner()) : nullptr
		: AHMTouchTarget::Find(GetWorld(), Id);
	if (Target && !TargetCopies.Contains(Target) && !UsedTargets.Contains(Target))
	{
		UsedTargets.Add(Target, Target->MotionSpeed);
	}
	return Target;
}

// --- Observação ---

void UHMInteractionTestDriver::RecordSample(const FHMFrameSample& Sampled)
{
	const ACharacter* Subject = Character.Get();
	const USkeletalMeshComponent* Mesh = Subject ? Subject->GetMesh() : nullptr;
	if (!Mesh || !Interaction.IsValid() || !Reach.IsValid() || !Awareness.IsValid() || !Locomotion.IsValid() || !Telemetry.IsValid() || !Telemetry->IsRecording())
	{
		return;
	}
	const FHMInteractionRecord& Record = Interaction->GetRecord();
	const FHMReachStatus& Status = Reach->GetStatus();

	FHMReachSample& Sample = Observation.Samples.AddDefaulted_GetRef();
	Sample.Time = Sampled.Time;
	Sample.DeltaTime = Sampled.DeltaTime;
	Sample.bValid = Sampled.bValid;
	Sample.Interaction = Record.Id;
	Sample.State = Record.State;
	Sample.Outcome = Record.Outcome;
	Sample.Hand = Status.Hand;
	Sample.bTouching = Status.bTouching;
	Sample.LocationError = Status.LocationError;
	Sample.AngleError = Status.AngleError;
	Sample.ContactPoint = Status.ContactPoint;
	FHMInteractionPointState Point;
	if (const UHMInteractionTargetComponent* Target = Record.Target.Target.Get(); Target && Target->GetPointState(Record.Target.Point, Point))
	{
		Sample.bHasGoal = true;
		Sample.Goal = Point.World.GetLocation();
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Sample.Shoulders[Side] = Mesh->GetBoneLocation(Bones.Shoulder[Side]);
		Sample.Elbows[Side] = Mesh->GetBoneLocation(Bones.Elbow[Side]);
		Sample.Wrists[Side] = Mesh->GetBoneLocation(Bones.Wrist[Side]);
		Sample.Feet[Side] = Mesh->GetBoneLocation(Bones.Foot[Side]);
		Sample.Balls[Side] = Mesh->GetBoneLocation(Bones.Ball[Side]);
		Sample.Knees[Side] = Mesh->GetBoneLocation(Bones.Knee[Side]);
	}
	Sample.Pelvis = Mesh->GetBoneLocation(Bones.Pelvis);
	const FName ChestBone = Mesh->GetParentBone(Mesh->GetParentBone(Bones.Shoulder[0]));
	const FQuat Chest = Mesh->GetBoneQuaternion(ChestBone);
	Sample.HeadInChest = Chest.Inverse() * Mesh->GetBoneQuaternion(HumanMotion::InteractionDriverPrivate::HeadBone);
	Sample.ChestInPelvis = Mesh->GetBoneQuaternion(Bones.Pelvis).Inverse() * Chest;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Sample.HandsInChest[Side] = Chest.Inverse() * Mesh->GetBoneQuaternion(Bones.Wrist[Side]);
	}
	FTransform Contact;
	FTransform Fingertips;
	if (Status.Hand != EHMHand::None && Reach->GetContactTransform(Status.Hand, EHMHandContact::Palm, Contact)
		&& Reach->GetContactTransform(Status.Hand, EHMHandContact::Fingertips, Fingertips))
	{
		const int32 Side = Status.Hand == EHMHand::Left ? 0 : 1;
		const FVector Points[] = { Sample.Shoulders[Side], Sample.Elbows[Side], Sample.Wrists[Side], Contact.GetLocation(), Fingertips.GetLocation() };
		const FCollisionQueryParams Parameters(SCENE_QUERY_STAT(HMReachPenetration), false, Subject);
		for (int32 Index = 0; Index + 1 < UE_ARRAY_COUNT(Points); ++Index)
		{
			Sample.ArmInside += HumanMotion::InteractionDriverPrivate::GetLengthInside(*GetWorld(), Points[Index], Points[Index + 1], Awareness->SightChannel, Parameters);
		}
		const FVector Forearm = (Sample.Wrists[Side] - Sample.Elbows[Side]).GetSafeNormal();
		Sample.WristBend = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Forearm | Contact.GetUnitAxis(EAxis::X), -1.0, 1.0)));
	}
	Sample.ActorLocation = Sampled.ActorLocation;
	Sample.ActorYaw = Sampled.ActorRotation.Yaw;
	Sample.Speed = Sampled.HorizontalSpeed;
	Sample.TrunkTurn = Reach->IsActive() ? Reach->GetSolution().TrunkTurn : FVector::ZeroVector;
	Sample.bMovingTo = Locomotion->IsMovingTo();
	Sample.NumControls = CountControls();
	Sample.Selected = HumanMotion::InteractionDriverPrivate::GetTargetId(Awareness->GetSelected());
	if (Sampled.bValid)
	{
		++NumStepSamples;
		ReadStandingBody();
	}

	RefreshAttempt();
	if (FHMInteractionAttempt* Attempt = FindAttempt(Record))
	{
		if (!Attempt->bEnded && Record.Outcome != EHMInteractionOutcome::InProgress && Record.Outcome != EHMInteractionOutcome::None)
		{
			// Terminou sem evento. O passo não pode esperar por ele; quem acusa a falta é a verificação dos eventos.
			Attempt->bEnded = true;
			Attempt->EndTime = Sample.Time;
			Attempt->Record = Record;
		}
		if (Attempt->bEnded && !Attempt->bReturned && Record.State == EHMInteractionState::Idle && Sample.NumControls == 0)
		{
			Attempt->bReturned = true;
			Attempt->ReturnTime = Sample.Time;
		}
	}
}

void UHMInteractionTestDriver::ReadStandingBody()
{
	const ACharacter* Subject = Character.Get();
	const USkeletalMeshComponent* Mesh = Subject->GetMesh();
	FVector Hips[2];
	FVector Feet[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Hips[Side] = Mesh->GetBoneLocation(Bones.Hip[Side]);
		Feet[Side] = Mesh->GetBoneLocation(Bones.Foot[Side]);
		Standing.Shoulders[Side] = Mesh->GetBoneLocation(Bones.Shoulder[Side]);
		const FVector Elbow = Mesh->GetBoneLocation(Bones.Elbow[Side]);
		Standing.ArmLength[Side] = FVector::Dist(Standing.Shoulders[Side], Elbow) + FVector::Dist(Elbow, Mesh->GetBoneLocation(Bones.Wrist[Side]));
	}
	Standing.Hip = 0.5 * (Hips[0] + Hips[1]);
	Standing.Feet = 0.5 * (Feet[0] + Feet[1]);
	Standing.Feet.Z = Subject->GetActorLocation().Z - Subject->GetSimpleCollisionHalfHeight();
	// Em repouso, quadril e ombros se torcem em sentidos opostos: a frente do corpo é a média das duas linhas.
	const FVector Right = (Hips[1] - Hips[0]).GetSafeNormal2D() + (Standing.Shoulders[1] - Standing.Shoulders[0]).GetSafeNormal2D();
	Standing.Forward = (Right ^ FVector::UpVector).GetSafeNormal2D();
	Standing.PalmLength = Reach->RightHand.PalmOffset.Size();
	Standing.FingertipLength = Reach->RightHand.FingertipOffset.Size();
	Standing.bValid = !Standing.Forward.IsNearlyZero() && !Standing.Hip.ContainsNaN() && Standing.ArmLength[0] > 0.0 && Standing.ArmLength[1] > 0.0;
}

FHMMovementSettings UHMInteractionTestDriver::ReadMovement() const
{
	FHMMovementSettings Settings;
	const ACharacter* Subject = Character.Get();
	const UCharacterMovementComponent* Movement = Subject ? Subject->GetCharacterMovement() : nullptr;
	if (Movement)
	{
		Settings.bValid = Subject->GetVelocity().Size() < HumanMotion::InteractionDriverPrivate::StandingSpeed && Movement->IsMovingOnGround();
		Settings.MaxWalkSpeed = Movement->MaxWalkSpeed;
		Settings.StairAlpha = Locomotion.IsValid() ? Locomotion->GetState().StairAlpha : 0.0;
		Settings.YawRotationRate = Movement->RotationRate.Yaw;
		Settings.bOrientToMovement = Movement->bOrientRotationToMovement;
		Settings.bFollowController = Movement->bUseControllerDesiredRotation;
		Settings.bUseControllerYaw = Subject->bUseControllerRotationYaw;
	}
	return Settings;
}

int32 UHMInteractionTestDriver::CountControls() const
{
	int32 Count = 0;
	if (BodyControl.IsValid())
	{
		for (const FHMBodyControlStatus& Control : BodyControl->GetAllControls())
		{
			Count += Control.Phase != EHMBodyControlPhase::Finished && !OwnControls.Contains(Control.Label) ? 1 : 0;
		}
	}
	return Count;
}

void UHMInteractionTestDriver::RecordCandidates()
{
	if (!Step || !Awareness.IsValid())
	{
		return;
	}
	const FHMInteractionPointRef Selected = Awareness->GetSelected();
	for (const FHMInteractionCandidate& Candidate : Awareness->GetCandidates())
	{
		FHMCandidateRecord& Entry = Observation.Candidates.AddDefaulted_GetRef();
		Entry.Step = Step->Label;
		Entry.Target = HumanMotion::InteractionDriverPrivate::GetTargetId(Candidate.Ref);
		Entry.bSelected = Selected.IsSet() && Candidate.Ref == Selected;
		Entry.bVisible = Candidate.bVisibilityKnown && Candidate.bVisible;
		Entry.Score = Candidate.Score;
		Entry.Distance = Candidate.Distance;
		Entry.CameraAngle = Candidate.CameraAngle;
		Entry.Rejection = Candidate.Rejection;
	}
}

FHMInteractionAttempt* UHMInteractionTestDriver::FindAttempt(const FHMInteractionRecord& Record)
{
	if (Record.Id <= 0)
	{
		return nullptr;
	}
	TArray<FHMInteractionAttempt>& Attempts = Observation.Attempts;
	if (FHMInteractionAttempt* Known = Attempts.FindByPredicate([&Record](const FHMInteractionAttempt& Attempt) { return Attempt.Record.Id == Record.Id; }))
	{
		return Known;
	}
	const FName Target = HumanMotion::InteractionDriverPrivate::GetTargetId(Record.Target);
	for (int32 Index = Attempts.Num() - 1; Index >= 0; --Index)
	{
		FHMInteractionAttempt& Attempt = Attempts[Index];
		const bool bExpected = Attempt.bAccepted || Index == RequestingAttempt;
		// O registro de antes do teste, ou de quem interrompeu o próprio pedido, não é deste.
		if (bExpected && !Attempt.HasStarted() && Attempt.Target == Target && Attempt.Point == Record.Target.Point)
		{
			Attempt.Record = Record;
			return &Attempt;
		}
	}
	return nullptr;
}

void UHMInteractionTestDriver::RefreshAttempt()
{
	if (!Interaction.IsValid() || !Interaction->IsInteracting())
	{
		return;
	}
	const FHMInteractionRecord& Record = Interaction->GetRecord();
	FHMInteractionAttempt* Attempt = FindAttempt(Record);
	if (Attempt && !Attempt->bEnded)
	{
		Attempt->Record = Record;
		Attempt->LastState = Record.State;
		if (Record.NumApproaches > 0)
		{
			Attempt->PlanQueries = Interaction->GetLastPlanQueries();
			Attempt->PlanCostMs = Interaction->GetLastPlanCostMs();
		}
	}
}

bool UHMInteractionTestDriver::HasPendingRequest() const
{
	return Observation.Attempts.IsValidIndex(StepAttempt) && Observation.Attempts[StepAttempt].bAccepted && !Observation.Attempts[StepAttempt].HasStarted();
}

void UHMInteractionTestDriver::CloseAttempts(const bool bForce)
{
	for (FHMInteractionAttempt& Attempt : Observation.Attempts)
	{
		if (Attempt.bClosed || !(bForce || Attempt.bReturned))
		{
			continue;
		}
		const FHMMovementSettings Now = ReadMovement();
		if (!bForce && !Now.bValid && Attempt.MovementBefore.bValid)
		{
			// Andando, os ajustes são os da marcha. Espera-se ele parar para comparar.
			continue;
		}
		Attempt.bClosed = true;
		Attempt.bIdleAtClose = Interaction.IsValid() && !Interaction->IsBusy();
		Attempt.bMovingToAtClose = Locomotion.IsValid() && Locomotion->IsMovingTo();
		Attempt.ControlsAtClose = CountControls();
		Attempt.MovementAfter = Now;
		Attempt.TouchesAfter = Attempt.TouchesBefore;
		if (const AHMTouchTarget* Target = AHMTouchTarget::Find(GetWorld(), Attempt.Target))
		{
			Attempt.ReservationsAtClose = Target->Target->GetNumReservations();
			Attempt.TouchesAfter = Target->GetNumTouches();
		}
	}
}

void UHMInteractionTestDriver::RecordEvent(const FName Name, const FHMInteractionRecord& Record)
{
	FHMInteractionEventRecord& Entry = Observation.Events.AddDefaulted_GetRef();
	Entry.Time = GetTime();
	Entry.Name = Name;
	Entry.Interaction = Record.Id;
	Entry.Outcome = Record.Outcome;
	Entry.Reason = Record.Reason;
	FHMInteractionAttempt* Attempt = FindAttempt(Record);
	Entry.Target = Attempt ? Attempt->Target : HumanMotion::InteractionDriverPrivate::GetTargetId(Record.Target);
	if (Attempt && !Attempt->bEnded)
	{
		Attempt->Record = Record;
		if (Record.Outcome != EHMInteractionOutcome::InProgress)
		{
			Attempt->bEnded = true;
			Attempt->EndTime = Entry.Time;
		}
	}
}

void UHMInteractionTestDriver::HandleTargetSelected(const FHMInteractionPointRef& Target)
{
	FHMInteractionEventRecord& Entry = Observation.Events.AddDefaulted_GetRef();
	Entry.Time = GetTime();
	Entry.Name = HumanMotion::InteractionDriverPrivate::SelectedEvent;
	Entry.Target = HumanMotion::InteractionDriverPrivate::GetTargetId(Target);
}

void UHMInteractionTestDriver::HandleStarted(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnInteractionStarted"), Record);
}

void UHMInteractionTestDriver::HandleApproachStarted(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnApproachStarted"), Record);
}

void UHMInteractionTestDriver::HandleReachStarted(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnReachStarted"), Record);
}

void UHMInteractionTestDriver::HandleContact(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnContact"), Record);
}

void UHMInteractionTestDriver::HandleContactLost(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnContactLost"), Record);
}

void UHMInteractionTestDriver::HandleCancelled(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnInteractionCancelled"), Record);
}

void UHMInteractionTestDriver::HandleFailed(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnInteractionFailed"), Record);
}

void UHMInteractionTestDriver::HandleCompleted(const FHMInteractionRecord& Record)
{
	RecordEvent(TEXT("OnInteractionCompleted"), Record);
}

// --- Fim ---

void UHMInteractionTestDriver::EndSession()
{
	RefreshAttempt();
	CloseStep();
	CloseAttempts(true);
}

void UHMInteractionTestDriver::Release()
{
	if (bReleased)
	{
		return;
	}
	bReleased = true;
	Step = nullptr;
	Schedule.Reset();
	if (Telemetry.IsValid() && SampleHandle.IsValid())
	{
		Telemetry->OnSample.Remove(SampleHandle);
	}
	SampleHandle.Reset();
	if (Interaction.IsValid())
	{
		Interaction->OnTargetSelected.RemoveAll(this);
		Interaction->OnInteractionStarted.RemoveAll(this);
		Interaction->OnApproachStarted.RemoveAll(this);
		Interaction->OnReachStarted.RemoveAll(this);
		Interaction->OnContact.RemoveAll(this);
		Interaction->OnContactLost.RemoveAll(this);
		Interaction->OnInteractionCancelled.RemoveAll(this);
		Interaction->OnInteractionFailed.RemoveAll(this);
		Interaction->OnInteractionCompleted.RemoveAll(this);
	}

	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		// Tudo que resta desfazer acaba junto com o mundo.
		return;
	}
	if (Interaction.IsValid())
	{
		// Interrupt também descarta um pedido travado que ainda espera o braço.
		Interaction->Interrupt();
		if (Interaction->IsInteracting())
		{
			// Uma interação travada ignora Cancel; perder o corpo e o deslocamento ela não ignora.
			if (Locomotion.IsValid())
			{
				Locomotion->CancelMoveTo(true);
			}
			if (BodyControl.IsValid())
			{
				BodyControl->CancelAll();
			}
		}
		Interaction->Defaults = SavedDefaults;
	}
	if (Reach.IsValid())
	{
		Reach->SetProfile(SavedStyle);
	}
	if (Awareness.IsValid() && Awareness->HasBegunPlay())
	{
		Awareness->SetPerceptionEnabled(bSavedPerception);
	}
	if (Locomotion.IsValid())
	{
		Locomotion->SetFeatureEnabled(EHMLocomotionFeature::BodyControl, bSavedBodyControl);
	}
	RemoveObstacles();
	for (const TWeakObjectPtr<AHMTouchTarget>& Copy : TargetCopies)
	{
		if (Copy.IsValid())
		{
			Copy->Destroy();
		}
	}
	TargetCopies.Reset();
	for (const TPair<TWeakObjectPtr<AHMTouchTarget>, float>& Used : UsedTargets)
	{
		if (AHMTouchTarget* Target = Used.Key.Get())
		{
			Target->SetMotionSpeed(Used.Value);
			Target->ResetTarget();
		}
	}
	UsedTargets.Reset();
}

TSharedRef<FJsonObject> UHMInteractionTestDriver::Describe(const FHMInteractionTestStep& Action)
{
	using namespace HumanMotion::InteractionDriverPrivate;

	const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
	Item->SetStringField(TEXT("action"), NameOf(Action.Action));
	if (!Action.Target.IsNone())
	{
		Item->SetStringField(TEXT("target"), Action.Target.ToString());
	}
	if (!Action.Name.IsNone())
	{
		Item->SetStringField(TEXT("name"), Action.Name.ToString());
	}
	if (Action.ActionDelay > 0.0f)
	{
		Item->SetNumberField(TEXT("delay"), Action.ActionDelay);
	}
	if (Action.When != EHMInteractionState::Idle)
	{
		Item->SetStringField(TEXT("when"), NameOf(Action.When));
	}
	switch (Action.Action)
	{
	case EHMInteractionTestAction::Touch:
		Item->SetStringField(TEXT("point"), Action.Point.ToString());
		Item->SetStringField(TEXT("handRule"), NameOf(Action.Options.Hand));
		Item->SetStringField(TEXT("mode"), NameOf(Action.Options.Mode));
		Item->SetNumberField(TEXT("priority"), Action.Options.Priority);
		Item->SetStringField(TEXT("interrupt"), NameOf(Action.Options.Interrupt));
		Item->SetNumberField(TEXT("holdTime"), Action.Options.HoldTime);
		Item->SetBoolField(TEXT("holdUntilReleased"), Action.Options.bHoldUntilReleased);
		Item->SetStringField(TEXT("expected"), NameOf(Action.Expected));
		break;
	case EHMInteractionTestAction::Interact:
		Item->SetStringField(TEXT("expected"), NameOf(Action.Expected));
		break;
	case EHMInteractionTestAction::SetMode:
		Item->SetStringField(TEXT("mode"), NameOf(Action.Options.Mode));
		break;
	case EHMInteractionTestAction::CopyTarget:
	case EHMInteractionTestAction::PlaceObstacle:
		Item->SetStringField(TEXT("location"), Action.Location.ToCompactString());
		Item->SetStringField(TEXT("size"), Action.Size.ToCompactString());
		break;
	case EHMInteractionTestAction::SetPerception:
	case EHMInteractionTestAction::SetBodyControl:
	case EHMInteractionTestAction::SetTargetMoving:
	case EHMInteractionTestAction::SetTargetSpeed:
		Item->SetNumberField(TEXT("value"), Action.Value);
		break;
	default:
		break;
	}
	return Item;
}

void UHMInteractionTestDriver::WriteEvidence(FJsonObject& Result, const FString& SessionDirectory) const
{
	using namespace HumanMotion::InteractionDriverPrivate;

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), 1);

	TArray<TSharedPtr<FJsonValue>> Attempts;
	for (const FHMInteractionAttempt& Attempt : Observation.Attempts)
	{
		Attempts.Add(MakeShared<FJsonValueObject>(ToJson(Observation, Attempt)));
	}
	Root->SetArrayField(TEXT("attempts"), MoveTemp(Attempts));

	// Tabelas: a ordem das colunas está escrita ao lado de cada uma.
	const auto Columns = [&Root](const TCHAR* Field, std::initializer_list<const TCHAR*> Names)
	{
		TArray<TSharedPtr<FJsonValue>> Cells;
		for (const TCHAR* Name : Names)
		{
			Cells.Add(MakeShared<FJsonValueString>(Name));
		}
		Root->SetArrayField(Field, MoveTemp(Cells));
	};
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (const FHMInteractionEventRecord& Event : Observation.Events)
	{
		Rows.Add(MakeRow({ Number(Event.Time), ToJson(Event.Name), Number(Event.Interaction), ToJson(Event.Target), Text(NameOf(Event.Outcome)), Text(NameOf(Event.Reason)) }));
	}
	Columns(TEXT("eventColumns"), { TEXT("time"), TEXT("event"), TEXT("id"), TEXT("target"), TEXT("outcome"), TEXT("reason") });
	Root->SetArrayField(TEXT("events"), MoveTemp(Rows));

	Rows.Reset();
	for (const FHMInteractionActionRecord& Action : Observation.Actions)
	{
		Rows.Add(MakeRow({ Text(Action.Step.ToString()), Text(NameOf(Action.Action)), ToJson(Action.Target), Number(Action.Time), Text(NameOf(Action.State)),
			MakeShared<FJsonValueBoolean>(Action.bExecuted), MakeShared<FJsonValueBoolean>(Action.bSucceeded) }));
	}
	Columns(TEXT("actionColumns"), { TEXT("step"), TEXT("action"), TEXT("target"), TEXT("time"), TEXT("state"), TEXT("executed"), TEXT("succeeded") });
	Root->SetArrayField(TEXT("actions"), MoveTemp(Rows));

	Rows.Reset();
	for (const FHMInteractionStepRecord& Entry : Observation.Steps)
	{
		Rows.Add(MakeRow({ Text(Entry.Step.ToString()), Number(Entry.Time), Text(NameOf(Entry.State)), Number(Entry.Interaction) }));
	}
	Columns(TEXT("stepColumns"), { TEXT("step"), TEXT("time"), TEXT("state"), TEXT("id") });
	Root->SetArrayField(TEXT("steps"), MoveTemp(Rows));

	Rows.Reset();
	for (const FHMCandidateRecord& Candidate : Observation.Candidates)
	{
		Rows.Add(MakeRow({ Text(Candidate.Step.ToString()), ToJson(Candidate.Target), MakeShared<FJsonValueBoolean>(Candidate.bSelected),
			MakeShared<FJsonValueBoolean>(Candidate.bVisible), Number(Candidate.Score), Number(Candidate.Distance), Number(Candidate.CameraAngle), Text(NameOf(Candidate.Rejection)) }));
	}
	Columns(TEXT("candidateColumns"), { TEXT("step"), TEXT("target"), TEXT("selected"), TEXT("visible"), TEXT("score"), TEXT("distance"), TEXT("cameraAngle"), TEXT("rejection") });
	Root->SetArrayField(TEXT("candidates"), MoveTemp(Rows));

	const FString FileName(TEXT("reach.csv"));
	const bool bSaved = !SessionDirectory.IsEmpty() && !Observation.Samples.IsEmpty()
		&& HumanMotion::Json::SaveAtomically(BuildCsv(Observation.Samples), SessionDirectory / FileName);
	Root->SetField(TEXT("frames"), bSaved ? Text(FileName) : MakeShared<FJsonValueNull>());
	Root->SetNumberField(TEXT("numFrames"), Observation.Samples.Num());
	Result.SetObjectField(TEXT("interaction"), Root);
}
