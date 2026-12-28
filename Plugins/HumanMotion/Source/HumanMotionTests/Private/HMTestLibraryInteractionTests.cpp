// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "HMReachMeasures.h"
#include "HMTestLibrary.h"
#include "HMTestTypes.h"
#include "Input/HMInputProfile.h"
#include "Misc/AutomationTest.h"
#include "Telemetry/HMTelemetryTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * As definições da fase 3 e as verificações delas, sobre interações fabricadas: um personagem ideal, que tem de passar em tudo, e o mesmo
 * personagem com um defeito de cada vez, que tem de ser acusado pela verificação certa e só por ela. Nada aqui consulta o solver.
 */
namespace HumanMotion::InteractionLibraryTestsPrivate
{
	using EState = EHMInteractionState;
	using EAction = EHMInteractionTestAction;
	using EReason = EHMReachReason;
	using EOutcome = EHMInteractionOutcome;

	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstTest = 87;
	constexpr int32 LastTest = 119;

	const FHMTestDefinition* FindTest(const int32 Number)
	{
		return FHMTestLibrary::Find(*FString::Printf(TEXT("HM_%03d"), Number));
	}

	const UHMInputProfile& OriginalSpeeds()
	{
		UHMInputProfile* Input = NewObject<UHMInputProfile>();
		Input->WalkSpeed = 200.0f;
		Input->RunSpeed = 500.0f;
		Input->SprintSpeed = 700.0f;
		return *Input;
	}

	// --- O corpo e o laboratório, em números ---

	constexpr double UpperArm = 26.65;
	constexpr double Forearm = 22.35;
	constexpr double PalmLength = 7.84;
	constexpr double FingertipLength = 17.02;

	/** O corpo medido, em pé na origem. X = frente, Y = direita. */
	FHMStandingBody MakeBody()
	{
		FHMStandingBody Out;
		Out.bValid = true;
		Out.Hip = FVector(0.0, 0.0, 92.0);
		Out.Shoulders[0] = FVector(0.0, -17.5, 133.0);
		Out.Shoulders[1] = FVector(0.0, 17.5, 133.0);
		Out.ArmLength[0] = Out.ArmLength[1] = UpperArm + Forearm;
		Out.PalmLength = PalmLength;
		Out.FingertipLength = FingertipLength;
		return Out;
	}

	/** O ponto de um alvo do laboratório visto do marcador de onde o teste parte. Tools/Unreal/build_lab.py é a fonte. */
	bool FindGoal(const FName Marker, const FName Target, const FName Point, FVector& Out)
	{
		const FString From = Marker.ToString();
		FString Name = Target.ToString();
		FString Last;
		FString Rest;
		Name.Split(TEXT("_"), &Rest, &Last, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		const double Number = FCString::Atod(*Last);
		if (From == TEXT("Reach.Table") && Name.StartsWith(TEXT("Touch_A_")))
		{
			Out = FVector(36.0 + Number, 0.0, 77.0);
			return true;
		}
		if (From == TEXT("Reach.Heights") && Name.StartsWith(TEXT("Touch_B_")))
		{
			Out = FVector(43.0, 0.0, Number);
			return true;
		}
		if (From == TEXT("Reach.Lateral") && Name.StartsWith(TEXT("Touch_C_")))
		{
			const double Sign = Last[0] == TEXT('L') ? -1.0 : 1.0;
			const double Angle = FMath::DegreesToRadians(Sign * FCString::Atod(FChar::IsAlpha(Last[0]) ? *Last.Mid(1) : *Last));
			Out = FVector(50.0 * FMath::Cos(Angle), 50.0 * FMath::Sin(Angle), 105.0);
			return true;
		}
		if (From.StartsWith(TEXT("Reach.Distance.")) && Name == TEXT("Touch_D"))
		{
			Out = FVector(FCString::Atod(*From.RightChop(15)), 0.0, 100.0);
			return true;
		}
		if (From.StartsWith(TEXT("Reach.Moving.")) && !From.EndsWith(TEXT("Circle")) && Name.StartsWith(TEXT("Touch_G_")))
		{
			Out = FVector(50.0, 0.0, 100.0);
			return From.EndsWith(TEXT(".") + Last);
		}
		if (From.StartsWith(TEXT("Reach.Cancel.")) && Name == TEXT("Touch_H_") + From.RightChop(13))
		{
			Out = FVector(52.0, 0.0, 100.0);
			return true;
		}

		struct FPlace
		{
			const TCHAR* Marker;
			const TCHAR* Target;
			FVector Location;
		};
		static const FPlace Places[] = {
			{ TEXT("Reach.Obstacle.Panel"), TEXT("Touch_E_Panel"), FVector(104.0, 0.0, 100.0) },
			{ TEXT("Reach.Obstacle.Shelf"), TEXT("Touch_E_Shelf"), FVector(56.0, 0.0, 77.0) },
			{ TEXT("Reach.Obstacle.Niche"), TEXT("Touch_E_Niche"), FVector(63.0, 0.0, 118.0) },
			{ TEXT("Reach.Obstacle.Bar"), TEXT("Touch_E_Bar"), FVector(65.0, 0.0, 100.0) },
			{ TEXT("Reach.Obstacle.Wall"), TEXT("Touch_E_Wall"), FVector(55.0, 22.0, 100.0) },
			{ TEXT("Reach.Obstacle.Column"), TEXT("Touch_E_Column"), FVector(200.0, 0.0, 100.0) },
			{ TEXT("Reach.Selection"), TEXT("Touch_F_1"), FVector(60.0, 0.0, 83.0) },
			{ TEXT("Reach.Selection"), TEXT("Touch_F_2"), FVector(49.0, -12.5, 83.0) },
			{ TEXT("Reach.Selection"), TEXT("Touch_F_3"), FVector(49.0, 12.5, 83.0) },
			{ TEXT("Reach.Moving.Circle"), TEXT("Touch_G_Circle"), FVector(61.0, 16.0, 100.0) },
			{ TEXT("Reach.Approach"), TEXT("Touch_I_100"), FVector(64.3, -76.6, 100.0) },
			{ TEXT("Reach.Approach"), TEXT("Touch_I_200"), FVector(163.8, 114.7, 100.0) },
			{ TEXT("Reach.Approach"), TEXT("Touch_I_300"), FVector(300.0, 0.0, 115.0) },
			{ TEXT("Reach.Approach.Narrow"), TEXT("Touch_I_Narrow"), FVector(260.0, 0.0, 100.0) },
			{ TEXT("Reach.Natural"), TEXT("Touch_J_Cabinet"), FVector(180.0, 119.0, 60.0) },
			{ TEXT("Reach.Natural"), TEXT("Touch_J_Can"), FVector(196.0, 180.0, 108.0) },
			{ TEXT("Reach.Natural"), TEXT("Touch_J_Box"), FVector(200.0, 62.0, 116.0) },
			{ TEXT("Reach.Natural"), TEXT("Touch_J_Switch"), FVector(241.0, -75.0, 120.0) },
			{ TEXT("Reach.Natural"), TEXT("Touch_J_Shelf"), FVector(217.0, -225.0, 157.0) },
			{ TEXT("Reach.Natural"), TEXT("Touch_J_Rail"), FVector(-25.0, -310.0, 97.0) },
			{ TEXT("Reach.Natural"), TEXT("Touch_J_Cup"), FVector(-50.0, 303.0, 86.0) } };
		for (const FPlace& Place : Places)
		{
			if (From == Place.Marker && Name == Place.Target)
			{
				Out = Place.Location;
				if (Point == TEXT("Front"))
				{
					Out -= FVector(10.0, 0.0, 10.0);
				}
				return true;
			}
		}
		return false;
	}

	/** Uma cópia, onde foi criada, no referencial do marcador que estava em uso. */
	struct FCopy
	{
		FName Name;
		FName Source;
		FVector Offset = FVector::ZeroVector;
	};

	/** Como a percepção ideal vê os três testes que a conferem. */
	FName GetSelection(const FName Test, const FString& Step, const double Time)
	{
		constexpr double Reaction = 0.2;
		const bool bSeen = Time >= Reaction;
		if (Test == TEXT("HM_100"))
		{
			return Step == TEXT("Observe") ? (bSeen ? TEXT("Touch_F_2") : FName()) : Step == TEXT("Removed") ? (bSeen ? TEXT("Touch_F_3") : TEXT("Touch_F_2")) : TEXT("Touch_F_3");
		}
		if (Test == TEXT("HM_101"))
		{
			if (Step == TEXT("Front") || (Step == TEXT("TurnRight") && Time < 0.6))
			{
				return TEXT("Touch_C_0");
			}
			if (Step == TEXT("TurnRight") || Step == TEXT("Right") || (Step == TEXT("TurnLeft") && Time < 0.3))
			{
				return TEXT("Touch_C_R45");
			}
			return Step == TEXT("TurnLeft") && Time < 0.8 ? TEXT("Touch_C_0") : TEXT("Touch_C_L45");
		}
		if (Test == TEXT("HM_102"))
		{
			if (Step == TEXT("Covered"))
			{
				return bSeen ? FName() : TEXT("Touch_D");
			}
			if (Step == TEXT("Replaced"))
			{
				return bSeen ? TEXT("Touch_Copy") : FName();
			}
			const bool bNothing = Step == TEXT("Destroyed") || Step == TEXT("Disabled") || Step == TEXT("TooFar") || Step == TEXT("Behind");
			return bSeen && !bNothing ? TEXT("Touch_D") : FName();
		}
		return FName();
	}

	// --- O personagem ideal ---

	/** O que ele fez, nos formatos que a telemetria e o executor entregam. */
	struct FRecording
	{
		TArray<FHMFrameSample> Frames;
		TArray<FHMTelemetryEvent> Events;
		FHMInteractionObservation Data;
	};

	class FPerformer
	{
	public:
		FPerformer(const FHMTestDefinition& InTest, const double InDelta) : Test(InTest), Delta(InDelta), Standing(MakeBody()) {}

		FRecording Run()
		{
			Marker = Test.StartMarker;
			Record();
			for (const FHMTestStep& Next : Test.Steps)
			{
				BeginStep(Next);
				do
				{
					StepTime += Delta;
					Time += Delta;
					FireActions();
					MoveBody();
					Advance();
					Record();
				}
				while (StepTime + 0.5 * Delta < Step->Duration && !IsStepOver());
			}
			CloseStep();
			CloseAttempts(true);
			return MoveTemp(Out);
		}

	private:
		// Tempos de cada etapa. s.
		static constexpr double AlignTime = 0.1;
		static constexpr double PrepareTime = 0.15;
		static constexpr double ReachTime = 0.6;
		static constexpr double SettleTime = 0.1;
		static constexpr double DefaultHold = 0.6;
		static constexpr double ReturnTime = 0.45;
		static constexpr double RecoverTime = 0.25;
		/** Onde ele prefere parar. cm. */
		static constexpr double Stand = 45.0;
		static constexpr double WalkSpeed = 100.0;

		FVector ToWorld(const FVector& Local) const { return Location + FRotator(0.0, Yaw, 0.0).RotateVector(Local); }

		FHMInteractionAttempt* Active() { return Out.Data.Attempts.IsValidIndex(Current) ? &Out.Data.Attempts[Current] : nullptr; }
		bool IsInteracting() const { return Outcome == EOutcome::InProgress; }

		void Emit(const TCHAR* Name)
		{
			FHMInteractionEventRecord& Event = Out.Data.Events.AddDefaulted_GetRef();
			Event.Time = Time;
			Event.Name = Name;
			Event.Interaction = Id;
			Event.Outcome = Outcome;
		}

		void BeginStep(const FHMTestStep& Next)
		{
			CloseStep();
			FHMTelemetryEvent& Event = Out.Events.AddDefaulted_GetRef();
			Event.Time = Time;
			if (!Next.Marker.IsNone())
			{
				Event.Name = TEXT("Reposition");
				StateBefore = State;
				if (IsInteracting() && Active()->Expected == EHMReachExpectation::Interrupted)
				{
					Stop(EOutcome::Cancelled, EReason::Interrupted);
					CloseAttempts(false);
				}
				else
				{
					CloseAttempts(true);
				}
				Marker = Next.Marker;
				Location = Next.MarkerOffset.GetLocation();
				Yaw = Next.MarkerOffset.Rotator().Yaw;
				Velocity = FVector::ZeroVector;
				bTeleported = true;
				FHMTelemetryEvent& Begun = Out.Events.AddDefaulted_GetRef();
				Begun.Time = Time;
				Begun.Name = TEXT("Step");
			}
			else
			{
				Event.Name = TEXT("Step");
				StateBefore = State;
				CloseAttempts(false);
			}
			Step = &Next;
			StepTime = 0.0;
			FreeTime = 0.0;
			Reached.Init(-1.0, Next.Interaction.Num());
			Done.Init(false, Next.Interaction.Num());
			FHMInteractionStepRecord& Entry = Out.Data.Steps.AddDefaulted_GetRef();
			Entry.Step = Next.Label;
			Entry.Time = Time;
			Entry.State = StateBefore;
			Entry.Interaction = Id;
			if (Next.BodyAction == EHMBodyTestAction::Request && IsInteracting())
			{
				Stop(EOutcome::Cancelled, EReason::Interrupted);
			}
			if (Next.bJump && IsInteracting())
			{
				Stop(EOutcome::Cancelled, EReason::Falling);
			}
		}

		void CloseStep()
		{
			if (Step && Test.Id == TEXT("HM_100") && Step->Label == TEXT("Observe"))
			{
				AddCandidate(TEXT("Touch_F_2"), true, 0.8, EReason::None);
				AddCandidate(TEXT("Touch_F_3"), false, 0.7, EReason::None);
				AddCandidate(TEXT("Touch_F_5"), false, 0.0, EReason::Occluded);
			}
			if (Step && Test.Id == TEXT("HM_102") && Step->Label == TEXT("Covered"))
			{
				AddCandidate(TEXT("Touch_D"), false, 0.0, EReason::Occluded);
			}
		}

		void AddCandidate(const FName Target, const bool bSelected, const double Score, const EReason Rejection)
		{
			FHMCandidateRecord& Entry = Out.Data.Candidates.AddDefaulted_GetRef();
			Entry.Step = Step->Label;
			Entry.Target = Target;
			Entry.bSelected = bSelected;
			Entry.Score = Score;
			Entry.Rejection = Rejection;
		}

		void CloseAttempts(const bool bForce)
		{
			for (FHMInteractionAttempt& Attempt : Out.Data.Attempts)
			{
				if (!Attempt.bClosed && (bForce || Attempt.bReturned))
				{
					Attempt.bClosed = true;
					Attempt.bIdleAtClose = true;
					Attempt.ReservationsAtClose = 0;
					Attempt.TouchesAfter = Attempt.TouchesBefore + (Attempt.Record.bTouched ? 1 : 0);
					Attempt.MovementBefore.bValid = Attempt.MovementAfter.bValid = true;
				}
			}
		}

		bool IsStepOver() const
		{
			for (int32 Index = 0; Index < Done.Num(); ++Index)
			{
				if (!Done[Index] && (Step->Interaction[Index].When == EState::Idle || Reached[Index] >= 0.0))
				{
					return false;
				}
			}
			const bool bOver = FreeTime >= 0.15;
			return Step->Until == EHMStepEnd::InteractionOver ? bOver : Step->Until == EHMStepEnd::InteractionState && (bOver || (IsInteracting() ? State >= Step->UntilState : State == Step->UntilState));
		}

		void FireActions()
		{
			for (int32 Index = 0; Index < Done.Num(); ++Index)
			{
				const FHMInteractionTestStep& Action = Step->Interaction[Index];
				if (Done[Index])
				{
					continue;
				}
				if (Reached[Index] < 0.0)
				{
					const bool bActive = Action.When >= EState::Retracting ? Outcome != EOutcome::None : IsInteracting();
					if (Action.When != EState::Idle && !(bActive && State >= Action.When && Pending == INDEX_NONE))
					{
						continue;
					}
					Reached[Index] = Action.When == EState::Idle ? 0.0 : StepTime;
				}
				if (StepTime - Reached[Index] >= Action.ActionDelay)
				{
					Done[Index] = true;
					FHMInteractionActionRecord& Entry = Out.Data.Actions.AddDefaulted_GetRef();
					Entry.Step = Step->Label;
					Entry.Action = Action.Action;
					Entry.Target = Action.Target;
					Entry.bExecuted = Entry.bSucceeded = true;
					Entry.Time = Time;
					Entry.State = State;
					Execute(Action);
				}
			}
		}

		void Execute(const FHMInteractionTestStep& Action)
		{
			switch (Action.Action)
			{
			case EAction::Touch:
			case EAction::Interact:
				Request(Action);
				break;
			case EAction::Cancel:
				if (IsInteracting() && Active()->Options.Interrupt != EHMInterruptPolicy::Locked)
				{
					Stop(EOutcome::Cancelled, EReason::PlayerCancelled);
				}
				break;
			case EAction::SetReachProfile:
				Style = Action.Name;
				break;
			case EAction::VanishTarget:
				if (IsInteracting())
				{
					Stop(EOutcome::Failed, EReason::TargetDisabled);
				}
				break;
			case EAction::DestroyCopy:
				if (IsInteracting())
				{
					Stop(EOutcome::Failed, EReason::TargetDestroyed);
				}
				break;
			case EAction::FleeTarget:
				GiveUpAt = Time + 0.5;
				break;
			case EAction::SetTargetSpeed:
				bFast = true;
				GiveUpAt = Time + 0.25;
				break;
			case EAction::CopyTarget:
				Copies.Add({ Action.Name, Action.Target, Action.Location });
				break;
			case EAction::PlaceObstacle:
				// A plataforma de onde se cai fica embaixo do personagem, e não no caminho.
				bBlocked = Action.Location.Z > -50.0;
				if (IsInteracting() && bBlocked)
				{
					GiveUpAt = Time + 0.17;
				}
				break;
			case EAction::SetBodyControl:
				if (IsInteracting() && Action.Value <= 0.0f)
				{
					GiveUpAt = Time + 0.7;
				}
				break;
			case EAction::RemoveObstacles:
				bBlocked = false;
				if (IsInteracting() && Location.Z > 1.0)
				{
					Stop(EOutcome::Cancelled, EReason::Falling);
				}
				break;
			default:
				break;
			}
		}

		void Request(const FHMInteractionTestStep& Action)
		{
			CloseAttempts(false);
			FHMInteractionAttempt Attempt;
			Attempt.Step = Step->Label;
			Attempt.Target = Action.Action == EAction::Interact ? GetSelection(Test.Id, Step->Label.ToString(), StepTime) : Action.Target;
			Attempt.Point = Action.Point;
			Attempt.Options = Action.Options;
			Attempt.Expected = Action.Expected;
			Attempt.Style = Style;
			Attempt.RequestTime = Time;
			Attempt.Body = Standing;
			Attempt.Body.Feet = Location;
			Attempt.Body.Forward = FRotator(0.0, Yaw, 0.0).Vector();
			Attempt.Body.Hip = ToWorld(Standing.Hip);
			Attempt.Body.Shoulders[0] = ToWorld(Standing.Shoulders[0]);
			Attempt.Body.Shoulders[1] = ToWorld(Standing.Shoulders[1]);
			const FCopy* Copy = Copies.FindByPredicate([&Attempt](const FCopy& Item) { return Item.Name == Attempt.Target; });
			Attempt.bHasGoal = FindGoal(Marker, Copy ? Copy->Source : Attempt.Target, Attempt.Point, Attempt.Goal);
			Attempt.Goal += Copy ? Copy->Offset : FVector::ZeroVector;
			Attempt.GoalHeight = Attempt.Goal.Z - Location.Z;
			Attempt.bOriented = true;
			if (Action.Options.Mode != EHMApproachMode::Manual && !Action.bFixedStance)
			{
				const bool bAutomatic = Action.Options.Mode == EHMApproachMode::Automatic;
				Attempt.Travel = bAutomatic ? 320.0 : 60.0;
				Attempt.Turn = bAutomatic ? 180.0 : 75.0;
			}

			bool bAccept = Attempt.bHasGoal;
			if (IsInteracting())
			{
				const int32 Held = Active()->Options.Priority;
				bAccept &= Attempt.Options.Priority > Held || (Attempt.Options.Priority == Held && Active()->Options.Interrupt == EHMInterruptPolicy::Anytime);
				if (bAccept)
				{
					Stop(EOutcome::Cancelled, EReason::Interrupted);
				}
			}
			Attempt.bAccepted = bAccept;
			const int32 Index = Out.Data.Attempts.Add(Attempt);
			if (bAccept && State == EState::Idle)
			{
				Begin(Index);
			}
			else if (bAccept)
			{
				Pending = Index;
			}
		}

		void Begin(const int32 Index)
		{
			Pending = INDEX_NONE;
			Current = Index;
			++Id;
			Outcome = EOutcome::InProgress;
			bTouched = false;
			GiveUpAt = -1.0;
			FHMInteractionAttempt& Attempt = *Active();
			Attempt.Record.Id = Id;
			Attempt.Record.Outcome = Outcome;
			Attempt.Record.Priority = Attempt.Options.Priority;
			Enter(EState::Evaluating);
		}

		void Enter(const EState Next)
		{
			State = Next;
			StateTime = 0.0;
			if (IsInteracting())
			{
				Active()->LastState = Next;
				Active()->Record.State = Next;
			}
		}

		void Stop(const EOutcome Result, const EReason Reason)
		{
			FHMInteractionAttempt& Attempt = *Active();
			Outcome = Result;
			Attempt.bEnded = true;
			Attempt.EndTime = Time;
			Attempt.Record.Outcome = Result;
			Attempt.Record.Reason = Reason;
			GiveUpAt = -1.0;
			Emit(Result == EOutcome::Completed ? TEXT("OnInteractionCompleted") : Result == EOutcome::Cancelled ? TEXT("OnInteractionCancelled") : TEXT("OnInteractionFailed"));
			Enter(Weight > 0.0 ? EState::Retracting : EState::Idle);
			ReturnFrom = Weight;
		}

		/** A resposta certa a um pedido parado. */
		EReason Decide(const FHMInteractionAttempt& Attempt) const
		{
			if (bBlocked || Attempt.Expected == EHMReachExpectation::Refuse)
			{
				return EReason::PathObstructed;
			}
			const bool bObvious = Attempt.Expected != EHMReachExpectation::Geometry || HumanMotion::ReachMeasures::JudgeReach(Attempt) == HumanMotion::ReachMeasures::EVerdict::Reachable;
			return bObvious && Attempt.Expected != EHMReachExpectation::Either ? EReason::None : EReason::TooFar;
		}

		double GetInput() const { return Step->Move.Size() * Step->InputScale.X; }

		void MoveBody()
		{
			const double Speed = Step->bWalk ? 200.0 : Step->bSprint ? 700.0 : 500.0;
			const FVector Asked = FVector(Step->Move.Y, Step->Move.X, 0.0) * Speed * Step->InputScale.X;
			Velocity += (Asked - Velocity).GetClampedToMaxSize(2000.0 * Delta);
			Location += Velocity * Delta;
		}

		void Advance()
		{
			StateTime += Delta;
			if (!IsInteracting())
			{
				if (State == EState::Retracting)
				{
					Weight = ReturnFrom * FMath::Max(0.0, 1.0 - StateTime / ReturnTime);
					if (Weight <= 0.0)
					{
						Enter(EState::Recovering);
					}
				}
				else if (State == EState::Recovering && StateTime >= RecoverTime)
				{
					Enter(EState::Idle);
				}
				if (State == EState::Idle && Pending != INDEX_NONE)
				{
					Begin(Pending);
				}
				return;
			}

			FHMInteractionAttempt& Attempt = *Active();
			const FName Target = Attempt.Target;
			if (State > EState::Evaluating && GetInput() > 0.3)
			{
				Stop(EOutcome::Cancelled, EReason::PlayerMoved);
				return;
			}
			if (GiveUpAt >= 0.0 && Time >= GiveUpAt)
			{
				Stop(EOutcome::Failed, bBlocked ? (State == EState::Approaching ? EReason::ApproachFailed : EReason::PathObstructed)
					: Target == TEXT("Touch_H_Vanish") ? EReason::TargetDisabled : EReason::TargetMoved);
				return;
			}
			const FVector ToGoal = (Attempt.Goal - Location) * FVector(1.0, 1.0, 0.0);
			switch (State)
			{
			case EState::Evaluating:
				if (GetInput() > 0.3)
				{
					if (StateTime > 0.4)
					{
						Stop(EOutcome::Refused, EReason::PlayerMoved);
					}
				}
				else if (Velocity.Size() < 1.0)
				{
					const EReason Refusal = Decide(Attempt);
					if (Refusal != EReason::None)
					{
						Stop(EOutcome::Refused, Refusal);
						break;
					}
					Emit(TEXT("OnInteractionStarted"));
					const double Bearing = FMath::Abs(FRotator::NormalizeAxis(ToGoal.Rotation().Yaw - Yaw));
					if (Attempt.Travel > 0.0 && (ToGoal.Size() > Stand + 5.0 || Bearing > 50.0))
					{
						Attempt.Record.NumApproaches = 1;
						Emit(TEXT("OnApproachStarted"));
						Enter(EState::Approaching);
					}
					else
					{
						StartReach();
					}
				}
				break;
			case EState::Approaching:
			{
				const double Turn = FRotator::NormalizeAxis(ToGoal.Rotation().Yaw - Yaw);
				const double Left = ToGoal.Size() - Stand;
				Yaw += FMath::Clamp(Turn, -180.0 * Delta, 180.0 * Delta);
				Location += ToGoal.GetSafeNormal() * FMath::Clamp(Left, 0.0, WalkSpeed * Delta);
				if (Left < 0.1 && FMath::Abs(Turn) < 0.1)
				{
					Enter(EState::Aligning);
				}
				break;
			}
			case EState::Aligning:
				if (StateTime >= AlignTime)
				{
					StartReach();
				}
				break;
			case EState::Preparing:
				if (StateTime >= PrepareTime)
				{
					Enter(EState::Reaching);
				}
				break;
			case EState::Reaching:
			case EState::PreContact:
				Weight = FMath::Min(1.0, Weight + Delta / ReachTime);
				if (Weight >= 1.0)
				{
					bTouched = Attempt.Record.bTouched = true;
					Attempt.Record.TimeToContact = static_cast<float>(Time - Attempt.RequestTime) * (Style == TEXT("Responsive") ? 0.7f : 1.0f);
					Enter(EState::Contact);
					Emit(TEXT("OnContact"));
				}
				else if (State == EState::Reaching && Weight >= 0.85)
				{
					Enter(EState::PreContact);
				}
				break;
			case EState::Contact:
				if (StateTime >= SettleTime)
				{
					Enter(EState::Holding);
				}
				break;
			case EState::Holding:
				if (StateTime + SettleTime >= (Attempt.Options.HoldTime >= 0.0f ? Attempt.Options.HoldTime : DefaultHold))
				{
					Stop(EOutcome::Completed, EReason::None);
				}
				break;
			default:
				break;
			}
		}

		void StartReach()
		{
			FHMInteractionAttempt& Attempt = *Active();
			const double Side = (Attempt.Goal - Location) | FRotator(0.0, Yaw, 0.0).RotateVector(FVector::RightVector);
			const EHMHandRule Rule = Attempt.Options.Hand;
			const bool bLeft = Rule == EHMHandRule::OnlyLeft || Rule == EHMHandRule::PreferLeft || (Rule == EHMHandRule::Any && Side < -1.0);
			Attempt.Record.Hand = bLeft ? EHMHand::Left : EHMHand::Right;
			Enter(EState::Preparing);
			Emit(TEXT("OnReachStarted"));
			if (Attempt.Target == TEXT("Touch_H_Vanish") || Attempt.Target == TEXT("Touch_H_Flee"))
			{
				GiveUpAt = Time + 0.6;
			}
			if (bFast)
			{
				GiveUpAt = Time + 0.25;
			}
		}

		void Record()
		{
			FHMReachSample& Sample = Out.Data.Samples.AddDefaulted_GetRef();
			Sample.Time = Time;
			Sample.DeltaTime = Delta;
			Sample.bValid = !bTeleported;
			Sample.Interaction = Id;
			Sample.State = State;
			Sample.Outcome = Outcome;
			Sample.Selected = Step ? GetSelection(Test.Id, Step->Label.ToString(), StepTime) : FName();
			Sample.ActorLocation = Location + FVector(0.0, 0.0, 88.0);
			Sample.ActorYaw = Yaw;
			Sample.Speed = Velocity.Size2D();
			Sample.bMovingTo = State == EState::Approaching;
			Sample.Pelvis = ToWorld(Standing.Hip);
			Sample.NumControls = State >= EState::Preparing ? 1 : 0;
			const FHMInteractionAttempt* Attempt = Active();
			Sample.Hand = Attempt && State >= EState::Preparing ? Attempt->Record.Hand : EHMHand::None;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const double Outward = Side == 0 ? -1.0 : 1.0;
				Sample.Feet[Side] = ToWorld(FVector(0.0, 10.0 * Outward, 8.0));
				Sample.Balls[Side] = ToWorld(FVector(13.0, 10.0 * Outward, 3.0));
				Sample.Knees[Side] = ToWorld(FVector(4.0, 10.0 * Outward, 50.0));
				const FVector Shoulder = ToWorld(Standing.Shoulders[Side]);
				const FVector Hanging = FRotator(0.0, Yaw, 0.0).RotateVector(FVector(5.0, 3.0 * Outward, -45.0));
				FVector Lean = FVector::ZeroVector;
				FVector Relative = Hanging;
				if (Attempt && Sample.Hand == (Side == 0 ? EHMHand::Left : EHMHand::Right))
				{
					// O tronco leva o ombro até onde o braço alcança dobrado; a mão vai com ele.
					const double Alpha = FMath::SmoothStep(0.0, 1.0, Weight);
					const FVector Line = Attempt->Goal - Shoulder;
					const FVector Direction = Line.GetSafeNormal();
					const double Reach = FMath::Min(Line.Size() - PalmLength, 0.85 * (UpperArm + Forearm));
					Lean = Alpha * (Line.Size() - PalmLength - Reach) * Direction;
					Relative = FMath::Lerp(Hanging, Reach * Direction, Alpha);
				}
				Sample.Shoulders[Side] = Shoulder + Lean;
				Sample.Wrists[Side] = Sample.Shoulders[Side] + Relative;
				const FVector Axis = Relative.GetSafeNormal();
				const double Along = (FMath::Square(UpperArm) - FMath::Square(Forearm) + Relative.SizeSquared()) / (2.0 * Relative.Size());
				const FVector Pole = FRotator(0.0, Yaw, 0.0).RotateVector(FVector(-0.5, 0.3 * Outward, -0.8));
				Sample.Elbows[Side] = Sample.Shoulders[Side] + Axis * Along
					+ (Pole - Axis * (Pole | Axis)).GetSafeNormal() * FMath::Sqrt(FMath::Max(0.0, FMath::Square(UpperArm) - FMath::Square(Along)));
			}
			if (Attempt && Attempt->bHasGoal)
			{
				Sample.bHasGoal = true;
				Sample.Goal = Attempt->Goal;
				Sample.bTouching = IsInteracting() && bTouched;
				Sample.LocationError = Sample.bTouching ? 0.3 : 0.0;
				Sample.ContactPoint = Attempt->Goal;
			}
			if (FHMInteractionAttempt* Ended = Active(); Ended && Ended->bEnded && !Ended->bReturned && State == EState::Idle)
			{
				Ended->bReturned = true;
				Ended->ReturnTime = Time;
			}
			FreeTime = State == EState::Idle && Pending == INDEX_NONE ? FreeTime + Delta : 0.0;

			FHMFrameSample& Frame = Out.Frames.AddDefaulted_GetRef();
			Frame.FrameNumber = Out.Frames.Num();
			Frame.Time = Time;
			Frame.DeltaTime = Frame.RealDeltaTime = Delta;
			Frame.bValid = Sample.bValid;
			Frame.bOnGround = true;
			Frame.ActorLocation = Sample.ActorLocation;
			Frame.ActorRotation = FRotator(0.0, Yaw, 0.0);
			Frame.Velocity = Out.Frames.Num() > 1 && !bTeleported ? (Frame.ActorLocation - Out.Frames[Out.Frames.Num() - 2].ActorLocation) / Delta : FVector::ZeroVector;
			Frame.HorizontalSpeed = Frame.Velocity.Size2D();
			Frame.CollisionHalfHeight = 88.0;
			bTeleported = false;
		}

		const FHMTestDefinition& Test;
		const double Delta;
		const FHMStandingBody Standing;
		FRecording Out;
		const FHMTestStep* Step = nullptr;
		FName Marker;
		FName Style = TEXT("Realistic");
		TArray<FCopy> Copies;
		TArray<double> Reached;
		TArray<bool> Done;
		double Time = 0.0;
		double StepTime = 0.0;
		double FreeTime = 0.0;
		FVector Location = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		double Yaw = 0.0;
		bool bTeleported = false;
		bool bBlocked = false;
		bool bFast = false;
		/** O alvo sumiu de vista ou o caminho fechou: desiste neste instante. */
		double GiveUpAt = -1.0;
		int32 Id = 0;
		int32 Current = INDEX_NONE;
		int32 Pending = INDEX_NONE;
		EState State = EState::Idle;
		/** Etapa em que o começo do passo pegou a interação. */
		EState StateBefore = EState::Idle;
		EOutcome Outcome = EOutcome::None;
		double StateTime = 0.0;
		double Weight = 0.0;
		double ReturnFrom = 0.0;
		bool bTouched = false;
	};

	using FDamage = TFunction<void(FHMInteractionObservation&)>;

	TArray<FHMCheckResult> Judge(const FHMTestDefinition& Test, const FDamage& Damage = FDamage(), const double Delta = 1.0 / 60.0)
	{
		FRecording Recording = FPerformer(Test, Delta).Run();
		if (Damage)
		{
			Damage(Recording.Data);
		}
		const FHMSessionSummary Summary;
		FHMTestObservation Observation{ Summary, Recording.Frames, Recording.Events, OriginalSpeeds() };
		Observation.Interaction = &Recording.Data;
		TArray<FHMCheckResult> Out;
		for (const FHMTestDefinition::FCheck& Check : Test.Checks)
		{
			Out.Add(Check(Observation));
		}
		return Out;
	}

	/** O personagem com o defeito reprova exatamente nestas verificações, identificadas pelo começo do nome. */
	void ExpectFailures(FAutomationTestBase& Test, const TCHAR* What, const int32 Number, const FDamage& Damage, const TArray<FString>& Expected)
	{
		const FHMTestDefinition* Definition = FindTest(Number);
		if (!Test.TestNotNull(FString::Printf(TEXT("%s: HM_%03d"), What, Number), Definition))
		{
			return;
		}
		TSet<FString> Missing(Expected);
		for (const FHMCheckResult& Result : Judge(*Definition, Damage))
		{
			const FString* Match = Expected.FindByPredicate([&Result](const FString& Name) { return Result.Name.StartsWith(Name); });
			const bool bFailed = !Result.bPassed && !Result.bSkipped;
			if (Match && bFailed)
			{
				Missing.Remove(*Match);
			}
			Test.TestTrue(FString::Printf(TEXT("%s, HM_%03d, %s: %s"), What, Number, *Result.Name, *Result.Observed), !bFailed || Match);
		}
		for (const FString& Name : Missing)
		{
			Test.AddError(FString::Printf(TEXT("%s, HM_%03d: %s não acusou o defeito"), What, Number, *Name));
		}
	}

	FHMInteractionAttempt& AttemptOf(FHMInteractionObservation& Data, const FName Step)
	{
		FHMInteractionAttempt* Found = Data.Attempts.FindByPredicate([Step](const FHMInteractionAttempt& Attempt) { return Attempt.Step == Step; });
		check(Found);
		return *Found;
	}

	/** Mexe nas amostras de um pedido em certas etapas. O segundo argumento conta os quadros já mexidos. */
	FDamage Disturb(const FName Step, const EState First, const EState Last, TFunction<void(FHMReachSample&, int32)> Change)
	{
		return [Step, First, Last, Change = MoveTemp(Change)](FHMInteractionObservation& Data)
		{
			const int32 Id = AttemptOf(Data, Step).Record.Id;
			int32 Count = 0;
			for (FHMReachSample& Sample : Data.Samples)
			{
				if (Sample.Interaction == Id && Sample.bValid && Sample.State >= First && Sample.State <= Last)
				{
					Change(Sample, Count++);
				}
			}
		};
	}

	/** Um pedido sem história, para os vereditos. */
	FHMInteractionAttempt MakeAttempt(const FVector& Goal, const EHMApproachMode Mode = EHMApproachMode::Manual, const EHMHandRule Hand = EHMHandRule::Any)
	{
		FHMInteractionAttempt Out;
		Out.Body = MakeBody();
		Out.bHasGoal = true;
		Out.Goal = Goal;
		Out.Options.Hand = Hand;
		Out.Travel = Mode == EHMApproachMode::Manual ? 0.0 : Mode == EHMApproachMode::Assisted ? 60.0 : 320.0;
		Out.Turn = Mode == EHMApproachMode::Manual ? 0.0 : Mode == EHMApproachMode::Assisted ? 75.0 : 180.0;
		return Out;
	}
}

// --- Definições ---

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreInteractionDefinitionsTest, "HumanMotion.Core.TestLibrary.InteractionDefinitions", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreInteractionDefinitionsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	for (int32 Number = FirstTest; Number <= LastTest; ++Number)
	{
		const FHMTestDefinition* Test = FindTest(Number);
		if (!TestNotNull(FString::Printf(TEXT("HM_%03d definido"), Number), Test))
		{
			continue;
		}
		const FString Id = Test->Id.ToString();
		TestTrue(Id + TEXT(": exige interação, para o original ser não suportado e não reprovado"), EnumHasAnyFlags(Test->Requires, EHMTestCapability::Interaction));

		TSet<FName> Labels;
		TMap<FName, FName> Copies;
		FName Marker = Test->StartMarker;
		for (const FHMTestStep& Step : Test->Steps)
		{
			const FString Where = Id + TEXT(" ") + Step.Label.ToString();
			Labels.Add(Step.Label);
			Marker = Step.Marker.IsNone() ? Marker : Step.Marker;
			int32 NumRequests = 0;
			for (const FHMInteractionTestStep& Action : Step.Interaction)
			{
				if (Action.Action == EAction::CopyTarget)
				{
					Copies.Add(Action.Name, Action.Target);
				}
				NumRequests += Action.Action == EAction::Touch || Action.Action == EAction::Interact ? 1 : 0;
				if (Action.Action == EAction::Touch)
				{
					const FName Target = Copies.Contains(Action.Target) ? Copies[Action.Target] : Action.Target;
					FVector Goal;
					TestTrue(FString::Printf(TEXT("%s: %s existe perto de %s"), *Where, *Action.Target.ToString(), *Marker.ToString()), FindGoal(Marker, Target, Action.Point, Goal));
				}
			}
			TestTrue(Where + TEXT(": um pedido por passo, para o resultado ser achado pelo nome"), NumRequests <= 1);
			TestTrue(Where + TEXT(": quem espera a interação a pede"), Step.Until == EHMStepEnd::Duration || NumRequests == 1);
		}
		TestEqual(Id + TEXT(": rótulos únicos"), Labels.Num(), Test->Steps.Num());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreInteractionIdealTest, "HumanMotion.Core.TestLibrary.InteractionIdealMotion", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreInteractionIdealTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	// A mesma interação em três taxas de quadros: nenhuma verificação pode depender delas.
	for (const double Rate : { 24.0, 60.0, 144.0 })
	{
		for (int32 Number = FirstTest; Number <= LastTest; ++Number)
		{
			const FHMTestDefinition* Test = FindTest(Number);
			if (!Test)
			{
				AddError(FString::Printf(TEXT("HM_%03d ausente"), Number));
				continue;
			}
			for (const FHMCheckResult& Result : Judge(*Test, FDamage(), 1.0 / Rate))
			{
				// As medidas de sessão inteira vêm do resumo da telemetria, que aqui não existe: essas são puladas, e só essas.
				TestTrue(FString::Printf(TEXT("HM_%03d a %.0f fps, %s: %s"), Number, Rate, *Result.Name, *Result.Observed), Result.bSkipped ? !Result.bFunctional : Result.bPassed);
			}
		}
	}
	return true;
}

// --- Veredito ---

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachVerdictTest, "HumanMotion.Core.TestLibrary.ReachVerdict", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreReachVerdictTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	using namespace HumanMotion::ReachMeasures;

	struct FCase
	{
		const TCHAR* Name;
		FHMInteractionAttempt Attempt;
		EVerdict Expected;
	};
	const EHMApproachMode Assisted = EHMApproachMode::Assisted;
	const FCase Cases[] = {
		{ TEXT("à frente, na altura do cotovelo"), MakeAttempt(FVector(45.0, 0.0, 100.0)), EVerdict::Reachable },
		{ TEXT("60 cm, inclinando"), MakeAttempt(FVector(60.0, 0.0, 100.0)), EVerdict::Reachable },
		{ TEXT("90 cm: só um corpo esticado"), MakeAttempt(FVector(90.0, 0.0, 100.0)), EVerdict::Undecided },
		{ TEXT("150 cm parado"), MakeAttempt(FVector(150.0, 0.0, 100.0)), EVerdict::Unreachable },
		{ TEXT("90 cm com um passo"), MakeAttempt(FVector(90.0, 0.0, 100.0), Assisted), EVerdict::Reachable },
		{ TEXT("250 cm com um passo"), MakeAttempt(FVector(250.0, 0.0, 100.0), Assisted), EVerdict::Unreachable },
		{ TEXT("300 cm andando"), MakeAttempt(FVector(300.0, 0.0, 100.0), EHMApproachMode::Automatic), EVerdict::Reachable },
		{ TEXT("no teto"), MakeAttempt(FVector(45.0, 0.0, 240.0)), EVerdict::Unreachable },
		{ TEXT("190 cm de altura"), MakeAttempt(FVector(43.0, 0.0, 190.0)), EVerdict::Undecided },
		{ TEXT("atrás, parado"), MakeAttempt(FVector(-50.0, 0.0, 105.0)), EVerdict::Undecided },
		{ TEXT("atrás, podendo virar"), MakeAttempt(FVector(-50.0, 0.0, 105.0), EHMApproachMode::Automatic), EVerdict::Reachable },
		{ TEXT("dentro do corpo"), MakeAttempt(FVector(10.0, 0.0, 100.0)), EVerdict::Undecided },
		{ TEXT("à direita, com a direita"), MakeAttempt(FVector(35.0, 35.0, 105.0), EHMApproachMode::Manual, EHMHandRule::OnlyRight), EVerdict::Reachable },
		{ TEXT("à direita, com a esquerda"), MakeAttempt(FVector(35.0, 35.0, 105.0), EHMApproachMode::Manual, EHMHandRule::OnlyLeft), EVerdict::Undecided } };
	for (const FCase& Case : Cases)
	{
		TestEqual(FString::Printf(TEXT("Veredito, %s"), Case.Name), FString(ToString(JudgeReach(Case.Attempt))), FString(ToString(Case.Expected)));
		// O veredito é do corpo, não do lugar: girar e levar tudo junto não o muda.
		FHMInteractionAttempt Moved = Case.Attempt;
		const FTransform Frame(FRotator(0.0, 137.0, 0.0), FVector(8000.0, -3000.0, 250.0));
		Moved.Goal = Frame.TransformPosition(Moved.Goal);
		Moved.Body.Feet = Frame.TransformPosition(Moved.Body.Feet);
		Moved.Body.Hip = Frame.TransformPosition(Moved.Body.Hip);
		Moved.Body.Forward = Frame.TransformVectorNoScale(Moved.Body.Forward);
		Moved.Body.Shoulders[0] = Frame.TransformPosition(Moved.Body.Shoulders[0]);
		Moved.Body.Shoulders[1] = Frame.TransformPosition(Moved.Body.Shoulders[1]);
		TestEqual(FString::Printf(TEXT("Veredito em outro lugar, %s"), Case.Name), FString(ToString(JudgeReach(Moved))), FString(ToString(Case.Expected)));
	}
	FHMInteractionAttempt Unknown = MakeAttempt(FVector(45.0, 0.0, 100.0));
	Unknown.Body.bValid = false;
	TestEqual(TEXT("Sem corpo medido não há veredito"), FString(ToString(JudgeReach(Unknown))), FString(ToString(EVerdict::Undecided)));
	Unknown = MakeAttempt(FVector(NAN, 0.0, 100.0));
	TestEqual(TEXT("Alvo não finito não tem veredito"), FString(ToString(JudgeReach(Unknown))), FString(ToString(EVerdict::Undecided)));

	// A classificação, com o resultado escrito à mão.
	const auto ResultOf = [](const EHMReachExpectation Expected, const EOutcome Outcome, const EReason Reason, const bool bTouched, const bool bNoticed = true)
	{
		FHMInteractionAttempt Attempt = MakeAttempt(FVector(45.0, 0.0, 100.0));
		Attempt.Expected = Expected;
		Attempt.Record.Id = Outcome == EOutcome::None ? 0 : 1;
		Attempt.Record.Outcome = Outcome;
		Attempt.Record.Reason = Reason;
		Attempt.Record.bTouched = bTouched;
		Attempt.bEnded = Attempt.bClosed = true;
		Attempt.ReservationsAtClose = 0;
		Attempt.TouchesAfter = bTouched && bNoticed ? 1 : 0;
		return FString(ToString(Classify(Attempt)));
	};
	const EHMReachExpectation Touch = EHMReachExpectation::Touch;
	const EHMReachExpectation Refuse = EHMReachExpectation::Refuse;
	const EHMReachExpectation Either = EHMReachExpectation::Either;
	TestEqual(TEXT("Tocou o que dava"), ResultOf(EHMReachExpectation::Geometry, EOutcome::Completed, EReason::None, true), FString(TEXT("correctTouch")));
	TestEqual(TEXT("Recusou o que dava"), ResultOf(Touch, EOutcome::Refused, EReason::TooFar, false), FString(TEXT("falseRefusal")));
	TestEqual(TEXT("Começou o que dava e falhou"), ResultOf(Touch, EOutcome::Failed, EReason::ApproachFailed, false), FString(TEXT("executionFailure")));
	TestEqual(TEXT("O alvo não soube do toque"), ResultOf(Touch, EOutcome::Completed, EReason::None, true, false), FString(TEXT("executionFailure")));
	TestEqual(TEXT("Recusou o impossível"), ResultOf(Refuse, EOutcome::Refused, EReason::Occluded, false), FString(TEXT("correctRefusal")));
	TestEqual(TEXT("Recusou sem dizer por quê"), ResultOf(Refuse, EOutcome::Refused, EReason::None, false), FString(TEXT("falseAcceptance")));
	TestEqual(TEXT("Começou o impossível"), ResultOf(Refuse, EOutcome::Failed, EReason::ArmObstructed, false), FString(TEXT("falseAcceptance")));
	TestEqual(TEXT("O pedido impossível nem foi registrado"), ResultOf(Refuse, EOutcome::None, EReason::None, false), FString(TEXT("executionFailure")));
	TestEqual(TEXT("No limite, tocou"), ResultOf(Either, EOutcome::Completed, EReason::None, true), FString(TEXT("limitTouch")));
	TestEqual(TEXT("No limite, recusou"), ResultOf(Either, EOutcome::Refused, EReason::TooFar, false), FString(TEXT("limitRefusal")));
	TestEqual(TEXT("No limite, começou e falhou"), ResultOf(Either, EOutcome::Failed, EReason::TimedOut, false), FString(TEXT("executionFailure")));
	TestEqual(TEXT("Interrompido não conta"), ResultOf(EHMReachExpectation::Interrupted, EOutcome::Cancelled, EReason::PlayerMoved, false), FString(TEXT("notCounted")));
	return true;
}

// --- Defeitos ---

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreInteractionContactFaultsTest, "HumanMotion.Core.TestLibrary.InteractionContactFaults", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreInteractionContactFaultsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	const auto InContact = [](TFunction<void(FHMReachSample&, int32)> Change) { return Disturb(TEXT("A_30"), EState::Contact, EState::Holding, MoveTemp(Change)); };

	ExpectFailures(*this, TEXT("Contato a 1,5 cm"), 87, InContact([](FHMReachSample& Sample, int32) { Sample.LocationError = 1.5; }), { TEXT("Precisão do contato") });
	// O primeiro quadro ainda é da chegada, e a tolerância do componente já o aceita: ele não é erro de permanência.
	ExpectFailures(*this, TEXT("Primeiro quadro do contato a 2,5 cm"), 87, InContact([](FHMReachSample& Sample, const int32 Index) { Sample.LocationError = Index == 0 ? 2.5 : 0.3; }), {});
	// Um quadro só, no meio da permanência: a média não o mostraria.
	ExpectFailures(*this, TEXT("Contato a 2,5 cm num quadro"), 87, InContact([](FHMReachSample& Sample, const int32 Index) { Sample.LocationError = Index == 10 ? 2.5 : 0.3; }),
		{ TEXT("Precisão do contato"), TEXT("Erro de contato") });
	ExpectFailures(*this, TEXT("Erro que não é número"), 87, InContact([](FHMReachSample& Sample, const int32 Index) { Sample.LocationError = Index == 10 ? NAN : 0.3; }),
		{ TEXT("Precisão do contato"), TEXT("Erro de contato"), TEXT("Valores finitos") });
	// A mão sai do alvo por 12 quadros e volta: o componente deixa de chamar de toque, e a medida não pode ser cega a isso.
	ExpectFailures(*this, TEXT("Mão que sai do alvo e volta"), 87, InContact([](FHMReachSample& Sample, const int32 Index)
	{
		if (Index >= 10 && Index < 22)
		{
			Sample.bTouching = false;
			Sample.ContactPoint = Sample.Goal + FVector(0.0, 0.0, 10.0);
		}
	}), { TEXT("Precisão do contato"), TEXT("Erro de contato") });
	ExpectFailures(*this, TEXT("Mão torta"), 87, InContact([](FHMReachSample& Sample, int32) { Sample.AngleError = 12.0; }), { TEXT("Orientação da mão no contato") });
	// O componente diz que está no lugar, e os ossos dizem que não.
	ExpectFailures(*this, TEXT("Contato que os ossos desmentem"), 87, InContact([](FHMReachSample& Sample, int32) { Sample.Goal += 3.0 * (Sample.Goal - Sample.Wrists[1]).GetSafeNormal(); }),
		{ TEXT("Punho a uma palma do alvo") });
	ExpectFailures(*this, TEXT("Braço travado"), 87, InContact([](FHMReachSample& Sample, int32)
	{
		const FVector Back = (Sample.Shoulders[1] - Sample.Wrists[1]).GetSafeNormal();
		Sample.Elbows[1] = Sample.Wrists[1] + Back * Forearm;
		Sample.Shoulders[1] = Sample.Elbows[1] + Back * UpperArm;
	}), { TEXT("Braço sem hiperextensão no contato") });

	const auto OnTheWay = [](TFunction<void(FHMReachSample&, int32)> Change) { return Disturb(TEXT("A_30"), EState::Reaching, EState::Reaching, MoveTemp(Change)); };
	ExpectFailures(*this, TEXT("Antebraço por dentro da mesa"), 87, OnTheWay([](FHMReachSample& Sample, const int32 Index) { Sample.ArmInside = Index == 5 ? 6.0 : 0.0; }), { TEXT("Braço fora dos obstáculos") });
	ExpectFailures(*this, TEXT("Punho dobrado a 85 graus"), 87, InContact([](FHMReachSample& Sample, int32) { Sample.WristBend = 85.0; }), { TEXT("Punho dentro da amplitude") });
	ExpectFailures(*this, TEXT("Cabeça virada para trás"), 87, OnTheWay([](FHMReachSample& Sample, const int32 Index) { Sample.HeadInChest = FQuat(FVector::UpVector, FMath::DegreesToRadians(FMath::Min(110.0, 8.0 * Index))); }),
		{ TEXT("Cabeça dentro da amplitude"), TEXT("Cabeça gira sem estalo") });
	// Dentro da amplitude o tempo todo, mas de um ombro ao outro num quadro.
	ExpectFailures(*this, TEXT("Cabeça que troca de lado"), 87, OnTheWay([](FHMReachSample& Sample, const int32 Index) { Sample.HeadInChest = FQuat(FVector::UpVector, FMath::DegreesToRadians(Index < 15 ? 30.0 : -30.0)); }),
		{ TEXT("Cabeça gira sem estalo") });
	ExpectFailures(*this, TEXT("Mão que troca de lado"), 87, OnTheWay([](FHMReachSample& Sample, const int32 Index) { Sample.HandsInChest[1] = FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Index < 15 ? 0.0 : 90.0)); }),
		{ TEXT("Mão gira sem estalo") });
	ExpectFailures(*this, TEXT("Pé que arrasta 1,5 cm"), 87, OnTheWay([](FHMReachSample& Sample, const int32 Index) { Sample.Balls[0].X += FMath::Min(1.5, 0.1 * Index); }),
		{ TEXT("Pés no lugar durante o alcance") });
	// A canela quase deitada sobre o pé inteiro no chão. Com o calcanhar erguido, o mesmo joelho é o de quem agacha.
	ExpectFailures(*this, TEXT("Tornozelo dobrado a 70 graus"), 87, InContact([](FHMReachSample& Sample, int32) { Sample.Knees[0] = Sample.Feet[0] + (Sample.Balls[0] - Sample.Feet[0]).GetSafeNormal2D() * 40.0 + FVector(0.0, 0.0, 14.5); }),
		{ TEXT("Tornozelo dentro da amplitude") });
	// O cotovelo passa para o outro lado da linha ombro-punho, sem mudar o comprimento de nada.
	ExpectFailures(*this, TEXT("Cotovelo invertido"), 87, OnTheWay([](FHMReachSample& Sample, const int32 Index)
	{
		if (Index >= 15)
		{
			const FVector Axis = (Sample.Wrists[1] - Sample.Shoulders[1]).GetSafeNormal();
			const FVector Offset = Sample.Elbows[1] - Sample.Shoulders[1];
			Sample.Elbows[1] = Sample.Shoulders[1] + 2.0 * Axis * (Offset | Axis) - Offset;
		}
	}), { TEXT("Cotovelo sem inversão") });
	// O braço inteiro salta, e fica; depois, vai e volta num quadro.
	const auto Shift = [](FHMReachSample& Sample)
	{
		Sample.Shoulders[1].Y += 5.0;
		Sample.Elbows[1].Y += 5.0;
		Sample.Wrists[1].Y += 5.0;
	};
	ExpectFailures(*this, TEXT("Mão que salta 5 cm e fica"), 87, OnTheWay([Shift](FHMReachSample& Sample, const int32 Index) { if (Index >= 15) { Shift(Sample); } }), { TEXT("Mão sem salto") });
	ExpectFailures(*this, TEXT("Mão que salta 5 cm e volta"), 87, OnTheWay([Shift](FHMReachSample& Sample, const int32 Index) { if (Index == 15) { Shift(Sample); } }), { TEXT("Mão sem salto") });
	ExpectFailures(*this, TEXT("Antebraço que estica 1 cm"), 87, OnTheWay([](FHMReachSample& Sample, const int32 Index)
	{
		Sample.Wrists[1] += FMath::Min(1.0, 0.1 * Index) * (Sample.Wrists[1] - Sample.Elbows[1]).GetSafeNormal();
	}), { TEXT("Ossos sem alongar") });
	ExpectFailures(*this, TEXT("Pelve que não é número, em repouso"), 87, [](FHMInteractionObservation& Data) { Data.Samples.Last().Pelvis.X = NAN; }, { TEXT("Valores finitos") });
	ExpectFailures(*this, TEXT("Aproximação aos saltos"), 95, Disturb(TEXT("D_200"), EState::Approaching, EState::Approaching,
		[](FHMReachSample& Sample, const int32 Index) { Sample.ActorLocation.X += Index >= 20 ? 10.0 : 0.0; }), { TEXT("Aproximação andando") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreInteractionVerdictFaultsTest, "HumanMotion.Core.TestLibrary.InteractionVerdictFaults", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreInteractionVerdictFaultsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	/** Troca o fim de um pedido, e os avisos dele com ele. */
	const auto EndAs = [](const FName Step, const EOutcome Outcome, const EReason Reason)
	{
		return [Step, Outcome, Reason](FHMInteractionObservation& Data)
		{
			FHMInteractionAttempt& Attempt = AttemptOf(Data, Step);
			const int32 Id = Attempt.Record.Id;
			Attempt.Record.Outcome = Outcome;
			Attempt.Record.Reason = Reason;
			Attempt.Record.bTouched = false;
			Data.Events.RemoveAll([Id, Outcome](const FHMInteractionEventRecord& Event)
			{
				return Event.Interaction == Id && (Outcome == EOutcome::Refused || Event.Name == TEXT("OnContact") || Event.Name == TEXT("OnInteractionCompleted"));
			});
			FHMInteractionEventRecord& End = Data.Events.AddDefaulted_GetRef();
			End.Time = Attempt.EndTime;
			End.Name = TEXT("OnInteractionFailed");
			End.Interaction = Id;
		};
	};
	ExpectFailures(*this, TEXT("Recusa o que alcança"), 115, EndAs(TEXT("M_45"), EOutcome::Refused, EReason::TooFar), { TEXT("Falsas recusas") });
	ExpectFailures(*this, TEXT("Começa e falha"), 115, EndAs(TEXT("M_45"), EOutcome::Failed, EReason::TimedOut), { TEXT("Falhas de execução") });
	ExpectFailures(*this, TEXT("Alcança através do painel"), 116, [](FHMInteractionObservation& Data)
	{
		FHMInteractionAttempt& Attempt = AttemptOf(Data, TEXT("ME_Panel"));
		Attempt.Record.Outcome = EOutcome::Failed;
		Attempt.Record.Reason = EReason::ArmObstructed;
		for (FHMInteractionEventRecord& Event : Data.Events)
		{
			if (Event.Interaction == Attempt.Record.Id)
			{
				Event.Name = TEXT("OnInteractionFailed");
			}
		}
		FHMInteractionEventRecord Started;
		Started.Time = Attempt.RequestTime;
		Started.Name = TEXT("OnInteractionStarted");
		Started.Interaction = Attempt.Record.Id;
		Data.Events.Insert(Started, 0);
	}, { TEXT("Falsas aceitações"), TEXT("Motivo da recusa em ME_Panel") });
	ExpectFailures(*this, TEXT("Um pedido que não saiu"), 115, [](FHMInteractionObservation& Data) { Data.Attempts.Pop(); }, { TEXT("Todos os casos executados") });
	ExpectFailures(*this, TEXT("Mão trocada"), 112, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Only_Left")).Record.Hand = EHMHand::Right; },
		{ TEXT("Mão usada"), TEXT("Punho a uma palma do alvo") });
	ExpectFailures(*this, TEXT("Manual que anda"), 96, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Manual_45")).Record.NumApproaches = 1; }, { TEXT("Sai do lugar só quando deve") });
	ExpectFailures(*this, TEXT("Recusa pelo motivo errado"), 96, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Manual_150")).Record.Reason = EReason::WrongSide; },
		{ TEXT("Motivo da recusa em Manual_150") });
	ExpectFailures(*this, TEXT("Estilo que não troca"), 113, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Responsive_45")).Style = TEXT("Realistic"); }, { TEXT("Estilo em vigor") });
	ExpectFailures(*this, TEXT("Responsive mais lento"), 113, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Responsive_45")).Record.TimeToContact = 9.0f; },
		{ TEXT("Responsive_45 mais rápido") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreInteractionReturnFaultsTest, "HumanMotion.Core.TestLibrary.InteractionReturnFaults", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreInteractionReturnFaultsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	const TArray<FString> Returned = { TEXT("Tudo devolvido") };
	const FName Seventh(TEXT("Repeat_07"));
	const auto Leave = [this, &Returned, Seventh](const TCHAR* What, TFunction<void(FHMInteractionAttempt&)> Change)
	{
		ExpectFailures(*this, What, 111, [Seventh, Change = MoveTemp(Change)](FHMInteractionObservation& Data) { Change(AttemptOf(Data, Seventh)); }, Returned);
	};
	Leave(TEXT("Reserva esquecida"), [](FHMInteractionAttempt& Attempt) { Attempt.ReservationsAtClose = 1; });
	Leave(TEXT("Controle corporal esquecido"), [](FHMInteractionAttempt& Attempt) { Attempt.ControlsAtClose = 1; });
	Leave(TEXT("Etapa presa"), [](FHMInteractionAttempt& Attempt) { Attempt.bIdleAtClose = false; });
	Leave(TEXT("Deslocamento preso"), [](FHMInteractionAttempt& Attempt) { Attempt.bMovingToAtClose = true; });
	Leave(TEXT("Velocidade máxima mudada"), [](FHMInteractionAttempt& Attempt) { Attempt.MovementAfter.MaxWalkSpeed = 100.0; });
	Leave(TEXT("Orientação do movimento mudada"), [](FHMInteractionAttempt& Attempt) { Attempt.MovementAfter.bOrientToMovement = !Attempt.MovementBefore.bOrientToMovement; });
	ExpectFailures(*this, TEXT("Corpo que não volta"), 111, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Repeat_20")).bReturned = false; }, Returned);

	const auto Events = [this, Seventh](const TCHAR* What, TFunction<void(TArray<FHMInteractionEventRecord>&, int32)> Change)
	{
		ExpectFailures(*this, What, 111, [Seventh, Change = MoveTemp(Change)](FHMInteractionObservation& Data) { Change(Data.Events, AttemptOf(Data, Seventh).Record.Id); }, { TEXT("Eventos na ordem") });
	};
	const auto IndexOf = [](const TArray<FHMInteractionEventRecord>& All, const int32 Id, const FName Name)
	{
		return All.IndexOfByPredicate([Id, Name](const FHMInteractionEventRecord& Event) { return Event.Interaction == Id && Event.Name == Name; });
	};
	for (const FName Name : { FName(TEXT("OnInteractionStarted")), FName(TEXT("OnReachStarted")), FName(TEXT("OnContact")), FName(TEXT("OnInteractionCompleted")) })
	{
		Events(*FString::Printf(TEXT("%s repetido"), *Name.ToString()), [IndexOf, Name](TArray<FHMInteractionEventRecord>& All, const int32 Id)
		{
			const int32 Index = IndexOf(All, Id, Name);
			const FHMInteractionEventRecord Copy = All[Index];
			All.Insert(Copy, Index + 1);
		});
		if (Name != TEXT("OnReachStarted"))
		{
			Events(*FString::Printf(TEXT("%s ausente"), *Name.ToString()), [IndexOf, Name](TArray<FHMInteractionEventRecord>& All, const int32 Id) { All.RemoveAt(IndexOf(All, Id, Name)); });
		}
	}
	Events(TEXT("Contato antes do alcance"), [IndexOf](TArray<FHMInteractionEventRecord>& All, const int32 Id)
	{
		Swap(All[IndexOf(All, Id, TEXT("OnContact"))].Name, All[IndexOf(All, Id, TEXT("OnReachStarted"))].Name);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreInteractionCancelFaultsTest, "HumanMotion.Core.TestLibrary.InteractionCancelFaults", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreInteractionCancelFaultsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	ExpectFailures(*this, TEXT("Cancela com atraso"), 104, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Key_Holding")).EndTime += 0.3; }, { TEXT("Interrupção imediata") });
	ExpectFailures(*this, TEXT("Demora a devolver"), 104, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Key_Reaching")).ReturnTime += 2.0; }, { TEXT("Corpo devolvido depressa") });
	ExpectFailures(*this, TEXT("Motivo errado"), 105, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Walk_Reaching")).Record.Reason = EReason::TimedOut; },
		{ TEXT("Resultado de cada interrupção") });
	ExpectFailures(*this, TEXT("Continua parado"), 105, [](FHMInteractionObservation& Data)
	{
		const FHMInteractionStepRecord* Step = Data.FindStep(TEXT("Walk_Reaching_Move"));
		check(Step);
		for (FHMReachSample& Sample : Data.Samples)
		{
			Sample.Speed = Sample.Time >= Step->Time && Sample.Time < Step->Time + 2.0 ? 0.0 : Sample.Speed;
		}
	}, { TEXT("Locomoção restaurada") });
	ExpectFailures(*this, TEXT("Atende quem tem menos prioridade"), 108, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("Low_B")).bAccepted = true; }, { TEXT("Pedido ignorado em Low_B") });
	ExpectFailures(*this, TEXT("Persegue o alvo que foge"), 107, [](FHMInteractionObservation& Data) { AttemptOf(Data, TEXT("H_Flee")).Record.Reason = EReason::TimedOut; }, { TEXT("Desiste em H_Flee") });
	ExpectFailures(*this, TEXT("Preso atrás do obstáculo"), 99, [](FHMInteractionObservation& Data)
	{
		AttemptOf(Data, TEXT("Approach")).Record.Reason = EReason::PlayerCancelled;
	}, { TEXT("Não fica preso em Approach") });
	ExpectFailures(*this, TEXT("Mão dentro da placa"), 99, [](FHMInteractionObservation& Data)
	{
		const FHMInteractionAttempt& Attempt = AttemptOf(Data, TEXT("During"));
		for (FHMReachSample& Sample : Data.Samples)
		{
			// A placa tem 4 cm: é o que o antebraço que a atravessa de frente tem dentro dela.
			Sample.ArmInside = Sample.Interaction == Attempt.Record.Id && Sample.Hand != EHMHand::None ? 4.0 : 0.0;
		}
	}, { TEXT("Braço fora dos obstáculos") });

	// A causa que cai em outra etapa não reprova o personagem, mas também não passa por conferida.
	const FHMTestDefinition* Test = FindTest(104);
	if (!TestNotNull(TEXT("HM_104"), Test))
	{
		return false;
	}
	const TArray<FHMCheckResult> Results = Judge(*Test, [](FHMInteractionObservation& Data)
	{
		for (FHMInteractionActionRecord& Action : Data.Actions)
		{
			Action.State = Action.Step == TEXT("Key_PreContact") && Action.Action == EAction::Cancel ? EState::Contact : Action.State;
		}
	});
	const FHMCheckResult* Phase = Results.FindByPredicate([](const FHMCheckResult& Result) { return Result.Name == TEXT("Etapa de cada interrupção"); });
	TestTrue(TEXT("A etapa não observada é declarada"), Phase && Phase->bSkipped && Phase->Observed.Contains(TEXT("Key_PreContact")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreInteractionPerceptionFaultsTest, "HumanMotion.Core.TestLibrary.InteractionPerceptionFaults", HumanMotion::InteractionLibraryTestsPrivate::TestFlags)
bool FHMCoreInteractionPerceptionFaultsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::InteractionLibraryTestsPrivate;
	/** Muda o alvo escolhido num trecho de um passo. */
	const auto Select = [](const FName Step, const double From, const double To, const FName Target)
	{
		return [Step, From, To, Target](FHMInteractionObservation& Data)
		{
			const FHMInteractionStepRecord* Begun = Data.FindStep(Step);
			check(Begun);
			for (FHMReachSample& Sample : Data.Samples)
			{
				const double Time = Sample.Time - Begun->Time;
				Sample.Selected = Time >= From && Time < To ? Target : Sample.Selected;
			}
		};
	};
	ExpectFailures(*this, TEXT("Escolha que oscila"), 100, Select(TEXT("Observe"), 2.0, 2.1, TEXT("Touch_F_1")), { TEXT("Escolha estável em Observe") });
	ExpectFailures(*this, TEXT("Escolhe o escondido"), 100, Select(TEXT("Observe"), 0.1, 0.3, TEXT("Touch_F_5")), { TEXT("Touch_F_5 nunca escolhido em Observe") });
	ExpectFailures(*this, TEXT("Não larga o que sumiu"), 100, Select(TEXT("Removed"), 0.0, 1.3, TEXT("Touch_F_2")), { TEXT("Escolhe outro em Removed") });
	ExpectFailures(*this, TEXT("Prioridade ignorada"), 100, [](FHMInteractionObservation& Data)
	{
		for (FHMCandidateRecord& Candidate : Data.Candidates)
		{
			Candidate.Score = Candidate.Target == TEXT("Touch_F_3") ? 0.95 : Candidate.Score;
		}
	}, { TEXT("Prioridade decide em Observe") });
	ExpectFailures(*this, TEXT("Oculto sem motivo"), 102, [](FHMInteractionObservation& Data) { Data.Candidates[0].Rejection = EReason::None; }, { TEXT("Touch_D rejeitado em Covered") });
	ExpectFailures(*this, TEXT("Segue escolhendo o destruído"), 102, Select(TEXT("Destroyed"), 0.0, 0.5, TEXT("Touch_Copy")), { TEXT("Alvo escolhido em Destroyed") });
	ExpectFailures(*this, TEXT("Não vê o alvo"), 102, Select(TEXT("Seen"), 0.0, 2.0, FName()), { TEXT("Alvo escolhido em Seen") });
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
