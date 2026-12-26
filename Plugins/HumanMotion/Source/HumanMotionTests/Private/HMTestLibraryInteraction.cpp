// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMInteractionChecks.h"
#include "HMTestLibrary.h"

/*
 * Definições HM_087 a HM_119: percepção, alcance e interação.
 *
 * Cada caso é um passo que posiciona o personagem e outro que pede o toque, com o nome do caso. Tools/HumanMotion/hm_reach.py agrupa os
 * resultados por esse nome. O passo do toque termina com a interação; a duração escrita é só o limite de quem não termina.
 *
 * O que se espera de cada pedido não vem do solver. Ou é declarado aqui, porque o cenário foi construído para isso, ou sai da geometria do
 * corpo medido (HumanMotion::ReachMeasures::JudgeReach). O laboratório está em Tools/Unreal/build_lab.py.
 */
namespace HumanMotion::InteractionLibraryPrivate
{
	using namespace HumanMotion::Checks;
	using namespace HumanMotion::InteractionChecks;
	using namespace HumanMotion::TestLibraryPrivate;
	using FCheck = FHMTestDefinition::FCheck;
	using EAction = EHMInteractionTestAction;
	using EState = EHMInteractionState;
	using EReason = EHMReachReason;
	using EOutcome = EHMInteractionOutcome;

	/** Depois de um teleporte o corpo leva perto de 2 s para assentar. */
	constexpr float PlaceTime = 2.0f;
	/** Um ciclo sem aproximação dura de 2,5 a 3,2 s; com 34 cm de aproximação, 4,1 s. */
	constexpr float TouchLimit = 7.0f;
	constexpr float ApproachLimit = 12.0f;
	/** Três tentativas de deslocamento, de 6 s cada uma, e o alcance. */
	constexpr float BlockedApproachLimit = 24.0f;
	/** A percepção atualiza várias vezes por segundo e guarda a visão por 0,35 s: isto é tempo de sobra. */
	constexpr double SelectionTime = 1.0;
	/** Uma causa que chega por função vale no mesmo quadro; por tecla, no seguinte; pelo corpo, na conferência seguinte. s. */
	constexpr double DirectDelay = 0.05;
	constexpr double InputDelay = 0.1;
	constexpr double ObstacleDelay = 0.35;
	/** O componente espera 0,25 s de alvo rápido antes de desistir dele, e a fuga leva até 0,3 s para ganhar velocidade. s. */
	constexpr double FleeDelay = 0.7;
	/** Permanência longa, para que a causa chegue antes do fim dela. */
	constexpr float LongHold = 3.0f;
	constexpr double MovingSpeed = 100.0;
	/** Do sprint à parada, com folga. s. */
	constexpr float RestTime = 1.2f;
	/** Sem o controle corporal a mão se solta, e o componente espera 0,6 s de contato perdido antes de desistir. s. */
	constexpr double LostDelay = 1.0;

	const TCHAR* const TableMarker = TEXT("Reach.Table");
	const TCHAR* const HeightsMarker = TEXT("Reach.Heights");
	const TCHAR* const RingMarker = TEXT("Reach.Lateral");
	const TCHAR* const HoldMarker = TEXT("Reach.Cancel.Hold");
	const TCHAR* const NaturalMarker = TEXT("Reach.Natural");

	/** Um alvo sem colisão com uma partida por distância: não há móvel que limite a aproximação nem que o pulo tome por obstáculo. */
	const TCHAR* const PostTarget = TEXT("Touch_D");

	FString AtDistance(const int32 Distance)
	{
		return FString::Printf(TEXT("Reach.Distance.%d"), Distance);
	}

	const TArray<EReason>& ObstacleReasons()
	{
		static const TArray<EReason> Reasons = { EReason::PathObstructed, EReason::ArmObstructed, EReason::BodyObstructed, EReason::Occluded };
		return Reasons;
	}

	// --- Ações ---

	FHMInteractionTestStep Do(const EAction Action, const FName Target = FName())
	{
		FHMInteractionTestStep Out;
		Out.Action = Action;
		Out.Target = Target;
		return Out;
	}

	FHMInteractionTestStep When(FHMInteractionTestStep Out, const EState State, const float Delay = 0.0f)
	{
		Out.When = State;
		Out.ActionDelay = Delay;
		return Out;
	}

	FHMInteractionTestStep Ask(const FName Target, const EHMApproachMode Mode, const EHMReachExpectation Expected = EHMReachExpectation::Geometry)
	{
		FHMInteractionTestStep Out = Do(EAction::Touch, Target);
		Out.Options.Mode = Mode;
		Out.Expected = Expected;
		return Out;
	}

	FHMInteractionTestStep Holding(FHMInteractionTestStep Out, const float Seconds)
	{
		Out.Options.HoldTime = Seconds;
		return Out;
	}

	FHMInteractionTestStep WithHand(FHMInteractionTestStep Out, const EHMHandRule Hand)
	{
		Out.Options.Hand = Hand;
		return Out;
	}

	FHMInteractionTestStep WithPriority(FHMInteractionTestStep Out, const int32 Priority)
	{
		Out.Options.Priority = Priority;
		return Out;
	}

	FHMInteractionTestStep AtPoint(FHMInteractionTestStep Out, const FName Point)
	{
		Out.Point = Point;
		return Out;
	}

	FHMInteractionTestStep Fixed(FHMInteractionTestStep Out)
	{
		Out.bFixedStance = true;
		return Out;
	}

	FHMInteractionTestStep SetValue(const EAction Action, const FName Target, const float Value)
	{
		FHMInteractionTestStep Out = Do(Action, Target);
		Out.Value = Value;
		return Out;
	}

	FHMInteractionTestStep SetStyle(const FName Name)
	{
		FHMInteractionTestStep Out = Do(EAction::SetReachProfile);
		Out.Name = Name;
		return Out;
	}

	FHMInteractionTestStep SetPlayerMode(const EHMApproachMode Mode)
	{
		FHMInteractionTestStep Out = Do(EAction::SetMode);
		Out.Options.Mode = Mode;
		return Out;
	}

	FHMInteractionTestStep Copy(const FName Source, const FName Name, const FVector& Offset = FVector::ZeroVector)
	{
		FHMInteractionTestStep Out = Do(EAction::CopyTarget, Source);
		Out.Name = Name;
		Out.Location = Offset;
		return Out;
	}

	FHMInteractionTestStep Block(const FName Target, const FVector& Location, const FVector& Size)
	{
		FHMInteractionTestStep Out = Do(EAction::PlaceObstacle, Target);
		Out.Location = Location;
		Out.Size = Size;
		return Out;
	}

	// --- Passos ---

	FHMTestStep Place(const FString& Label, const FString& Marker, const FTransform& Offset = FTransform::Identity, const float Duration = PlaceTime)
	{
		FHMTestStep Out = Wait(*Label, Duration);
		Out.Marker = FName(*Marker);
		Out.MarkerOffset = Offset;
		return Out;
	}

	FTransform Turned(const double Yaw)
	{
		return FTransform(FRotator(0.0, Yaw, 0.0));
	}

	FHMTestStep Acting(FHMTestStep Out, const TArray<FHMInteractionTestStep>& Actions)
	{
		Out.Interaction = Actions;
		return Out;
	}

	/** Pede e espera a interação terminar. */
	FHMTestStep UntilOver(const FString& Label, const TArray<FHMInteractionTestStep>& Actions, const float Limit = TouchLimit)
	{
		FHMTestStep Out = Acting(Wait(*Label, Limit), Actions);
		Out.Until = EHMStepEnd::InteractionOver;
		return Out;
	}

	/** Pede e espera a etapa: o passo seguinte começa dentro dela, no mesmo quadro. */
	FHMTestStep UntilState(const FString& Label, const TArray<FHMInteractionTestStep>& Actions, const EState State, const float Limit = TouchLimit)
	{
		FHMTestStep Out = Acting(Wait(*Label, Limit), Actions);
		Out.Until = EHMStepEnd::InteractionState;
		Out.UntilState = State;
		return Out;
	}

	/** Posiciona e pede. O nome do caso é o do passo que pede. */
	void AddCase(FHMTestDefinition& Test, const FString& Name, const FString& Marker, const TArray<FHMInteractionTestStep>& Actions, const float Limit = TouchLimit,
		const FTransform& Offset = FTransform::Identity)
	{
		Test.Steps.Add(Place(Name + TEXT("_Place"), Marker, Offset));
		Test.Steps.Add(UntilOver(Name, Actions, Limit));
	}

	FHMTestDefinition DefineReach(const TCHAR* Id, const TCHAR* Title, const FString& Marker, const TCHAR* Description, const TCHAR* Expected,
		const EHMTestCapability Also = EHMTestCapability::None)
	{
		FHMTestDefinition Test = Define(Id, Title, *Marker, false, Description, Expected);
		Test.Requires = EHMTestCapability::Interaction | Also;
		return Test;
	}

	int32 CountRequests(const FHMTestDefinition& Test)
	{
		int32 Count = 0;
		for (const FHMTestStep& Step : Test.Steps)
		{
			for (const FHMInteractionTestStep& Action : Step.Interaction)
			{
				Count += Action.Action == EAction::Touch || Action.Action == EAction::Interact ? 1 : 0;
			}
		}
		return Count;
	}

	/** Junta o que vale para todos e guarda a definição. */
	void AddTest(TArray<FHMTestDefinition>& Tests, FHMTestDefinition& Test)
	{
		if (const int32 NumRequests = CountRequests(Test))
		{
			Test.Checks.Insert(AllRequested(NumRequests), 0);
		}
		AddCommonChecks(Test, false);
		Tests.Add(MoveTemp(Test));
	}

	// --- A e B: contato e alturas ---

	void AddContactTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_087"), TEXT("Toque na mesa de referência"), TableMarker,
				TEXT("Um toque em cada profundidade da mesa: 15, 30, 45, 60 e 80 cm a partir da borda."),
				TEXT("Toca até 45 cm. A 60 e 80 cm, no limite do corpo com a mesa na frente, toca ou recusa com motivo."));
			for (const int32 Depth : { 15, 30, 45, 60, 80 })
			{
				const FString Name = FString::Printf(TEXT("A_%d"), Depth);
				AddCase(Test, Name, TableMarker, { Ask(FName(TEXT("Touch_") + Name), EHMApproachMode::Assisted, Depth <= 45 ? EHMReachExpectation::Touch : EHMReachExpectation::Either) });
			}
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		const auto AddHeights = [&Tests](const TCHAR* Id, const TCHAR* Title, const TCHAR* Description, std::initializer_list<int32> Heights)
		{
			FHMTestDefinition Test = DefineReach(Id, Title, HeightsMarker, Description,
				TEXT("Toca o que a geometria do corpo garante e, nos extremos, toca ou recusa com motivo."));
			for (const int32 Height : Heights)
			{
				const FString Name = FString::Printf(TEXT("B_%d"), Height);
				// A coluna de concreto limita a aproximação: o veredito geométrico não conta com ela.
				AddCase(Test, Name, HeightsMarker, { Fixed(Ask(FName(TEXT("Touch_") + Name), EHMApproachMode::Assisted)) });
			}
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		};
		AddHeights(TEXT("HM_088"), TEXT("Alturas baixas"), TEXT("Alvos verticais a 45 cm, de 20 a 90 cm do piso."), { 20, 40, 60, 75, 90 });
		AddHeights(TEXT("HM_089"), TEXT("Alturas altas"), TEXT("Alvos verticais a 45 cm, de 110 a 190 cm do piso."), { 110, 130, 150, 170, 190 });
	}

	// --- C: em volta do corpo ---

	void AddLateralTests(TArray<FHMTestDefinition>& Tests)
	{
		const auto AddRing = [&Tests](const TCHAR* Id, const TCHAR* Title, std::initializer_list<const TCHAR*> Names, const TCHAR* Side, const EHMHand Hand)
		{
			FHMTestDefinition Test = DefineReach(Id, Title, RingMarker, TEXT("Alvos a 50 cm, em volta do corpo, com o personagem sempre voltado para a frente."),
				TEXT("Vira-se quando precisa e toca todos; a 45 graus, com a mão do lado do alvo."));
			for (const TCHAR* Angle : Names)
			{
				const FString Name = FString::Printf(TEXT("C_%s"), Angle);
				AddCase(Test, Name, RingMarker, { Ask(FName(TEXT("Touch_") + Name), EHMApproachMode::Automatic, EHMReachExpectation::Touch) }, ApproachLimit);
			}
			// Só a 45 graus: mais que isso o corpo se vira, e a mão natural passa a depender de quanto ele virou.
			Test.Checks.Add(UsesHand({ { Side, Hand } }));
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		};
		AddRing(TEXT("HM_090"), TEXT("Alvos à frente e à direita"), { TEXT("0"), TEXT("R45"), TEXT("R90"), TEXT("R135") }, TEXT("C_R45"), EHMHand::Right);
		AddRing(TEXT("HM_091"), TEXT("Alvos à esquerda e atrás"), { TEXT("L45"), TEXT("L90"), TEXT("L135"), TEXT("180") }, TEXT("C_L45"), EHMHand::Left);

		// Os ângulos que a roda não tem: o alvo é o mesmo, e quem começa virado é o personagem.
		const auto AddTurnedStart = [&Tests](const TCHAR* Id, const TCHAR* Title, const TCHAR* Prefix, const double Sign, const EHMHand Hand)
		{
			FHMTestDefinition Test = DefineReach(Id, Title, RingMarker, TEXT("O mesmo alvo a 50 cm, visto a 15, 30, 60, 120 e 150 graus da frente do corpo."),
				TEXT("Alcança de lado ou se vira, e toca todos; a 30 graus, com a mão do lado do alvo."));
			for (const int32 Angle : { 15, 30, 60, 120, 150 })
			{
				const FString Name = FString::Printf(TEXT("%s%d"), Prefix, Angle);
				const EHMApproachMode Mode = Angle <= 60 ? EHMApproachMode::Assisted : EHMApproachMode::Automatic;
				AddCase(Test, Name, RingMarker, { Ask(TEXT("Touch_C_0"), Mode, EHMReachExpectation::Touch) }, ApproachLimit, Turned(-Sign * Angle));
			}
			Test.Checks.Add(UsesHand({ { FName(FString(Prefix) + TEXT("30")), Hand } }));
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		};
		AddTurnedStart(TEXT("HM_092"), TEXT("Partida virada, alvo à direita"), TEXT("Right"), 1.0, EHMHand::Right);
		AddTurnedStart(TEXT("HM_093"), TEXT("Partida virada, alvo à esquerda"), TEXT("Left"), -1.0, EHMHand::Left);
	}

	// --- D: distâncias e modos ---

	void AddDistanceTests(TArray<FHMTestDefinition>& Tests)
	{
		const auto AddDistances = [&Tests](const TCHAR* Id, const TCHAR* Title, const TCHAR* Expected, const EHMApproachMode Mode, std::initializer_list<int32> Distances)
		{
			FHMTestDefinition Test = DefineReach(Id, Title, AtDistance(*Distances.begin()), TEXT("O mesmo alvo, a 98 cm do piso, de distâncias crescentes."), Expected);
			for (const int32 Distance : Distances)
			{
				AddCase(Test, FString::Printf(TEXT("D_%d"), Distance), AtDistance(Distance), { Ask(PostTarget, Mode) }, ApproachLimit);
			}
			Test.Checks.Add(ApproachesWalking());
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		};
		AddDistances(TEXT("HM_094"), TEXT("Distâncias curtas, com assistência"), TEXT("Toca de todas, com um passo quando precisa."), EHMApproachMode::Assisted, { 30, 45, 60, 75, 90 });
		AddDistances(TEXT("HM_095"), TEXT("Distâncias longas, com aproximação"), TEXT("Anda até o alvo e toca, de todas."), EHMApproachMode::Automatic, { 120, 150, 200, 250, 300 });

		FHMTestDefinition Test = DefineReach(TEXT("HM_096"), TEXT("Modos de aproximação"), AtDistance(45),
			TEXT("O mesmo alvo em modo manual, assistido e automático, dentro e fora do que cada um permite."),
			TEXT("Manual nunca sai do lugar; assistido dá no máximo um passo; automático vai até o alvo. Fora disso, recusa por distância."));
		AddCase(Test, TEXT("Manual_45"), AtDistance(45), { Ask(PostTarget, EHMApproachMode::Manual) });
		AddCase(Test, TEXT("Manual_150"), AtDistance(150), { Ask(PostTarget, EHMApproachMode::Manual) });
		AddCase(Test, TEXT("Assisted_90"), AtDistance(90), { Ask(PostTarget, EHMApproachMode::Assisted) });
		AddCase(Test, TEXT("Assisted_250"), AtDistance(250), { Ask(PostTarget, EHMApproachMode::Assisted) });
		AddCase(Test, TEXT("Automatic_250"), AtDistance(250), { Ask(PostTarget, EHMApproachMode::Automatic) }, ApproachLimit);
		Test.Checks = { Approaches({ { TEXT("Manual_45"), false }, { TEXT("Manual_150"), false }, { TEXT("Assisted_90"), true }, { TEXT("Assisted_250"), false }, { TEXT("Automatic_250"), true } }),
			RefusesBecause(TEXT("Manual_150"), { EReason::TooFar }), RefusesBecause(TEXT("Assisted_250"), { EReason::TooFar }), ApproachesWalking() };
		AddTouchChecks(Test);
		AddTest(Tests, Test);
	}

	// --- E: obstáculos ---

	void AddObstacleReachTests(TArray<FHMTestDefinition>& Tests)
	{
		const auto Lane = [](const TCHAR* Name) { return FString::Printf(TEXT("Reach.Obstacle.%s"), Name); };
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_097"), TEXT("Painel, prateleira e nicho"), Lane(TEXT("Panel")),
				TEXT("Um alvo atrás de um painel inteiro, um sob uma prateleira baixa e um no fundo de um nicho."),
				TEXT("Recusa o do painel, que não tem solução, e toca os outros sem atravessar nada."));
			AddCase(Test, TEXT("E_Panel"), Lane(TEXT("Panel")), { Ask(TEXT("Touch_E_Panel"), EHMApproachMode::Assisted, EHMReachExpectation::Refuse) });
			AddCase(Test, TEXT("E_Shelf"), Lane(TEXT("Shelf")), { Ask(TEXT("Touch_E_Shelf"), EHMApproachMode::Assisted, EHMReachExpectation::Touch) });
			AddCase(Test, TEXT("E_Niche"), Lane(TEXT("Niche")), { Ask(TEXT("Touch_E_Niche"), EHMApproachMode::Assisted, EHMReachExpectation::Touch) });
			// O painel tapa a mão e também ocupa o lugar de onde se alcançaria o alvo.
			TArray<EReason> PanelReasons = ObstacleReasons();
			PanelReasons.Add(EReason::NoStance);
			Test.Checks.Add(RefusesBecause(TEXT("E_Panel"), PanelReasons));
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_098"), TEXT("Barra, parede e coluna"), Lane(TEXT("Bar")),
				TEXT("Uma barra no caminho do braço direito, uma parede ao lado do cotovelo e uma coluna no caminho do corpo."),
				TEXT("Toca os três: desvia, troca de mão ou contorna."));
			AddCase(Test, TEXT("E_Bar"), Lane(TEXT("Bar")), { Ask(TEXT("Touch_E_Bar"), EHMApproachMode::Assisted, EHMReachExpectation::Touch) });
			AddCase(Test, TEXT("E_Wall"), Lane(TEXT("Wall")), { Ask(TEXT("Touch_E_Wall"), EHMApproachMode::Assisted, EHMReachExpectation::Touch) });
			AddCase(Test, TEXT("E_Column"), Lane(TEXT("Column")), { Ask(TEXT("Touch_E_Column"), EHMApproachMode::Automatic, EHMReachExpectation::Touch) }, ApproachLimit);
			Test.Checks.Add(ApproachesWalking());
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_099"), TEXT("Obstáculo que surge"), AtDistance(60),
				TEXT("Uma placa surge diante do alvo antes do pedido, com a mão a caminho e com o corpo a caminho; depois some."),
				TEXT("Recusa ou desiste sem atravessar a placa, não fica preso, e volta a tocar quando ela some."));
			// A placa fica 12 cm antes do alvo, entre ele e a mão.
			const FHMInteractionTestStep Plate = Block(PostTarget, FVector(12.0, 0.0, 10.0), FVector(4.0, 60.0, 50.0));
			FHMInteractionTestStep Late = Ask(PostTarget, EHMApproachMode::Manual, EHMReachExpectation::Refuse);
			Late.ActionDelay = 0.3f;
			AddCase(Test, TEXT("Before"), AtDistance(60), { Plate, Late });
			AddCase(Test, TEXT("During"), AtDistance(60), { Do(EAction::RemoveObstacles), Ask(PostTarget, EHMApproachMode::Manual, EHMReachExpectation::Interrupted), When(Plate, EState::Reaching) });
			AddCase(Test, TEXT("Approach"), AtDistance(250), { Do(EAction::RemoveObstacles), Ask(PostTarget, EHMApproachMode::Automatic, EHMReachExpectation::Interrupted),
				When(Block(PostTarget, FVector(120.0, 0.0, 0.0), FVector(10.0, 200.0, 200.0)), EState::Approaching) }, BlockedApproachLimit);
			AddCase(Test, TEXT("After"), AtDistance(60), { Do(EAction::RemoveObstacles), Ask(PostTarget, EHMApproachMode::Manual, EHMReachExpectation::Touch) });
			const TArray<FInterruption> Cases = { { TEXT("During"), TEXT("During"), EAction::PlaceObstacle, EState::Reaching, EOutcome::Failed, ObstacleReasons(), ObstacleDelay } };
			Test.Checks = { NoFalseRefusals(), NoFalseAcceptances(), NoExecutionFailures(), RefusesBecause(TEXT("Before"), ObstacleReasons()), EndsCleanly(TEXT("Approach")),
				Touches({ TEXT("After") }), ApproachesWalking(), AvoidsObstacles() };
			AddInterruptionChecks(Test, Cases);
			AddTest(Tests, Test);
		}
	}

	// --- F e percepção ---

	void AddPerceptionTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_100"), TEXT("Seleção entre vários"), TEXT("Reach.Selection"),
				TEXT("Cinco objetos na mesma mesa, um deles escondido por um anteparo. O escolhido some, depois outro, e o que resta é tocado."),
				TEXT("A escolha não oscila, nunca cai no escondido, respeita a prioridade e passa ao seguinte quando o escolhido some."));
			FHMInteractionTestStep Selected = Do(EAction::Interact);
			Selected.Expected = EHMReachExpectation::Touch;
			Test.Steps = { Wait(TEXT("Observe"), 3.0f), Acting(Wait(TEXT("Removed"), 1.5f), { Do(EAction::VanishTarget) }),
				Acting(Wait(TEXT("OnlyRight"), 1.5f), { Do(EAction::VanishTarget, TEXT("Touch_F_1")), Do(EAction::VanishTarget, TEXT("Touch_F_2")), Do(EAction::ResetTarget, TEXT("Touch_F_3")) }),
				UntilOver(TEXT("F_Selected"), { Selected }),
				Acting(Wait(TEXT("Back"), 1.5f), { Do(EAction::ResetTarget, TEXT("Touch_F_1")), Do(EAction::ResetTarget, TEXT("Touch_F_2")) }) };
			Test.Checks = { SelectionHolds(TEXT("Observe"), SelectionTime, 0), NeverSelects(TEXT("Observe"), TEXT("Touch_F_5")), PriorityWins(TEXT("Observe"), TEXT("Touch_F_2"), TEXT("Touch_F_3")),
				CandidateRejected(TEXT("Observe"), TEXT("Touch_F_5"), EReason::Occluded), SelectsAnother(TEXT("Removed"), SelectionTime),
				Selects(TEXT("OnlyRight"), TEXT("Touch_F_3"), SelectionTime), RequestsTarget(TEXT("F_Selected"), TEXT("Touch_F_3")), NeverSelects(TEXT("Back"), TEXT("Touch_F_5")) };
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_101"), TEXT("Seleção pela câmera"), RingMarker,
				TEXT("Parado no meio da roda, o jogador olha 45 graus para a direita e depois para a esquerda."), TEXT("O alvo escolhido é aquele para onde a câmera aponta, e a troca não oscila."));
			const auto Look = [](const TCHAR* Label, const float YawRate)
			{
				FHMTestStep Out = Wait(Label, 1.0f);
				Out.ControlYawRate = YawRate;
				return Out;
			};
			Test.Steps = { Wait(TEXT("Front"), 1.5f), Look(TEXT("TurnRight"), 45.0f), Wait(TEXT("Right"), 1.5f), Look(TEXT("TurnLeft"), -90.0f), Wait(TEXT("Left"), 1.5f) };
			// Na virada passa-se de um alvo a outro uma vez, e na segunda também pelo da frente.
			Test.Checks = { Selects(TEXT("Front"), TEXT("Touch_C_0"), SelectionTime), Selects(TEXT("Right"), TEXT("Touch_C_R45"), 0.5), Selects(TEXT("Left"), TEXT("Touch_C_L45"), 0.5),
				SelectionHolds(TEXT("TurnRight"), 0.0, 1), SelectionHolds(TEXT("TurnLeft"), 0.0, 2) };
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_102"), TEXT("Detecção, oclusão e perda do alvo"), AtDistance(150),
				TEXT("Um alvo é coberto e descoberto, some, dá lugar a outro que é destruído enquanto está escolhido, e a percepção é desligada e religada. Depois, longe demais e de costas."),
				TEXT("Escolhe o que está visível e ao alcance do modo, e solta na hora o que deixa de estar."));
			Test.Steps = { Acting(Wait(TEXT("Seen"), 1.5f), { SetPlayerMode(EHMApproachMode::Automatic) }),
				Acting(Wait(TEXT("Covered"), 1.5f), { Block(PostTarget, FVector(60.0, 0.0, 0.0), FVector(6.0, 160.0, 240.0)) }),
				Acting(Wait(TEXT("Uncovered"), 1.5f), { Do(EAction::RemoveObstacles) }),
				Acting(Wait(TEXT("Replaced"), 1.5f), { Do(EAction::VanishTarget, PostTarget), Copy(PostTarget, TEXT("Touch_Copy")) }),
				Acting(Wait(TEXT("Destroyed"), 1.5f), { Do(EAction::DestroyCopy, TEXT("Touch_Copy")) }),
				Acting(Wait(TEXT("Returned"), 1.5f), { Do(EAction::ResetTarget, PostTarget) }),
				Acting(Wait(TEXT("Disabled"), 1.0f), { SetValue(EAction::SetPerception, FName(), 0.0f) }),
				Acting(Wait(TEXT("Enabled"), 1.5f), { SetValue(EAction::SetPerception, FName(), 1.0f) }),
				Place(TEXT("Far"), AtDistance(300)), Place(TEXT("TooFar"), AtDistance(300), FTransform(FVector(-100.0, 0.0, 0.0))),
				Place(TEXT("Behind"), AtDistance(90), Turned(180.0)) };
			Test.Checks = { Selects(TEXT("Seen"), PostTarget, SelectionTime), Selects(TEXT("Covered"), FName(), SelectionTime), CandidateRejected(TEXT("Covered"), PostTarget, EReason::Occluded),
				Selects(TEXT("Uncovered"), PostTarget, SelectionTime), Selects(TEXT("Replaced"), TEXT("Touch_Copy"), SelectionTime), Selects(TEXT("Destroyed"), FName(), InputDelay),
				Selects(TEXT("Returned"), PostTarget, SelectionTime), Selects(TEXT("Disabled"), FName(), InputDelay), Selects(TEXT("Enabled"), PostTarget, SelectionTime),
				Selects(TEXT("Far"), PostTarget, SelectionTime), Selects(TEXT("TooFar"), FName(), SelectionTime), Selects(TEXT("Behind"), FName(), SelectionTime) };
			AddTest(Tests, Test);
		}
	}

	// --- G: alvos que se movem ---

	void AddMovingTests(TArray<FHMTestDefinition>& Tests)
	{
		FHMTestDefinition Test = DefineReach(TEXT("HM_103"), TEXT("Alvo em movimento"), TEXT("Reach.Moving.5"),
			TEXT("Vai e vem de 40 cm a 5, 15, 30 e 60 cm/s, e um círculo a 15 cm/s. Depois o círculo passa a 150 cm/s, antes do pedido e durante o contato."),
			TEXT("Toca e acompanha todos, e desiste do que ficou rápido demais, sem arrastar a mão."));
		for (const int32 Speed : { 5, 15, 30, 60 })
		{
			const FString Name = FString::Printf(TEXT("G_%d"), Speed);
			AddCase(Test, Name, FString::Printf(TEXT("Reach.Moving.%d"), Speed), { Ask(FName(TEXT("Touch_") + Name), EHMApproachMode::Assisted, EHMReachExpectation::Touch) });
		}
		const FName Circle(TEXT("Touch_G_Circle"));
		const FString CircleMarker(TEXT("Reach.Moving.Circle"));
		AddCase(Test, TEXT("G_Circle"), CircleMarker, { Ask(Circle, EHMApproachMode::Assisted, EHMReachExpectation::Touch) });
		AddCase(Test, TEXT("G_Escapes"), CircleMarker, { Holding(Ask(Circle, EHMApproachMode::Assisted, EHMReachExpectation::Interrupted), LongHold),
			When(SetValue(EAction::SetTargetSpeed, Circle, 150.0f), EState::Holding) });
		AddCase(Test, TEXT("G_TooFast"), CircleMarker, { Ask(Circle, EHMApproachMode::Assisted, EHMReachExpectation::Interrupted) });
		Test.Checks = { DoesNotComplete(TEXT("G_Escapes"), { EReason::TargetMoved }), DoesNotComplete(TEXT("G_TooFast"), { EReason::TargetMoved, EReason::ApproachFailed, EReason::TimedOut }) };
		AddTouchChecks(Test, true);
		AddTest(Tests, Test);
	}

	// --- Cancelamento ---

	void AddCancellationTests(TArray<FHMTestDefinition>& Tests)
	{
		const FName Hold(TEXT("Touch_H_Hold"));
		// Etapas do braço, com o alvo ao alcance de onde o personagem está.
		const EState ArmStates[] = { EState::Preparing, EState::Reaching, EState::PreContact, EState::Contact, EState::Holding };
		const auto NameOfState = [](const EState State) { return StaticEnum<EState>()->GetNameStringByValue(static_cast<int64>(State)); };
		const EHMReachExpectation Cut = EHMReachExpectation::Interrupted;
		const FHMInteractionTestStep LongTouch = Holding(Ask(Hold, EHMApproachMode::Manual, Cut), LongHold);
		const FHMInteractionTestStep ShortTouch = Holding(Ask(Hold, EHMApproachMode::Manual, Cut), 0.2f);
		const FHMInteractionTestStep FarTouch = Holding(Ask(PostTarget, EHMApproachMode::Automatic, Cut), LongHold);
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_104"), TEXT("Cancelar em cada etapa"), AtDistance(250),
				TEXT("O jogador cancela uma vez em cada etapa, da avaliação à recuperação."),
				TEXT("Até a permanência, cancela no mesmo quadro e devolve o corpo com suavidade. Depois do toque, nada muda."));
			TArray<FInterruption> Cases;
			const auto Add = [&Test, &Cases, &NameOfState](const EState State, const FString& Marker, const FHMInteractionTestStep& Touch, const float Delay)
			{
				const FString Name = TEXT("Key_") + NameOfState(State);
				AddCase(Test, Name, Marker, { Touch, When(Do(EAction::Cancel), State, Delay) });
				const bool bAfter = State >= EState::Retracting;
				Cases.Add({ FName(Name), FName(Name), EAction::Cancel, State, bAfter ? EOutcome::Completed : EOutcome::Cancelled, bAfter ? TArray<EReason>() : TArray<EReason>{ EReason::PlayerCancelled }, DirectDelay });
			};
			// Andando, o pedido fica em avaliação até o jogador soltar a direção.
			FHMTestStep Walking = Move(TEXT("Key_Evaluating"), 1.0f, 0.0, EGait::Walk);
			Walking.Interaction = { FarTouch, When(Do(EAction::Cancel), EState::Evaluating, 0.1f) };
			Walking.Until = EHMStepEnd::InteractionOver;
			Test.Steps = { Place(TEXT("Key_Evaluating_Place"), AtDistance(250)), Move(TEXT("Key_Evaluating_Walk"), 0.5f, 0.0, EGait::Walk), Walking };
			Cases.Add({ TEXT("Key_Evaluating"), TEXT("Key_Evaluating"), EAction::Cancel, EState::Evaluating, EOutcome::Cancelled, { EReason::PlayerCancelled }, DirectDelay });
			Add(EState::Approaching, AtDistance(150), FarTouch, 0.3f);
			Add(EState::Aligning, AtDistance(150), FarTouch, 0.0f);
			for (const EState State : ArmStates)
			{
				Add(State, HoldMarker, LongTouch, 0.0f);
			}
			Add(EState::Retracting, HoldMarker, ShortTouch, 0.05f);
			Add(EState::Recovering, HoldMarker, ShortTouch, 0.0f);
			AddInterruptionChecks(Test, Cases);
			Test.Requires |= EHMTestCapability::Walk;
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_105"), TEXT("Sair andando em cada etapa"), AtDistance(150),
				TEXT("O jogador anda para trás em cada etapa, da aproximação à recuperação."),
				TEXT("O movimento vale na hora: a interação acaba, o braço volta com o corpo já andando e a locomoção não perde velocidade."));
			TArray<FInterruption> Cases;
			TArray<FName> Moves;
			const auto Add = [&Test, &Cases, &Moves, &NameOfState](const EState State, const FString& Marker, const FHMInteractionTestStep& Touch)
			{
				const FString Name = TEXT("Walk_") + NameOfState(State);
				const FString Leave = Name + TEXT("_Move");
				Test.Steps.Add(Place(Name + TEXT("_Place"), Marker));
				Test.Steps.Add(UntilState(Name, { Touch }, State));
				Test.Steps.Add(Move(*Leave, 1.5f, 180.0));
				// Parado outra vez, os ajustes do movimento podem ser comparados com os de antes.
				Test.Steps.Add(Wait(*(Name + TEXT("_Rest")), RestTime));
				const bool bAfter = State >= EState::Retracting;
				Cases.Add({ FName(Name), FName(Leave), EAction::None, State, bAfter ? EOutcome::Completed : EOutcome::Cancelled, bAfter ? TArray<EReason>() : TArray<EReason>{ EReason::PlayerMoved }, InputDelay });
				Moves.Add(FName(Leave));
			};
			Add(EState::Approaching, AtDistance(150), FarTouch);
			Add(EState::Aligning, AtDistance(150), FarTouch);
			for (const EState State : ArmStates)
			{
				Add(State, HoldMarker, LongTouch);
			}
			Add(EState::Retracting, HoldMarker, ShortTouch);
			Add(EState::Recovering, HoldMarker, ShortTouch);
			// O último passo duraria até o fim da gravação, já com o personagem parado.
			Test.Steps.Add(Wait(TEXT("End"), 0.1f));
			Test.Checks.Add(MovesAgain(Moves, MovingSpeed));
			AddInterruptionChecks(Test, Cases);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_106"), TEXT("Pulo, sprint e queda"), AtDistance(45),
				TEXT("Pula com a mão a caminho e em contato, sai em sprint da aproximação e do contato, e perde o piso com a mão a caminho."),
				TEXT("Tudo vale na hora, e o braço não fica preso ao alvo."), EHMTestCapability::Jump | EHMTestCapability::Sprint);
			TArray<FInterruption> Cases;
			const FHMInteractionTestStep NearTouch = Holding(Ask(PostTarget, EHMApproachMode::Manual, Cut), LongHold);
			const auto Add = [&Test, &Cases](const TCHAR* Name, const FString& Marker, const FHMInteractionTestStep& Touch, const EState State, FHMTestStep Cause, const EReason Reason)
			{
				Test.Steps.Append({ Place(FString(Name) + TEXT("_Place"), Marker), UntilState(Name, { Touch }, State), Cause, Wait(*(FString(Name) + TEXT("_Rest")), RestTime) });
				Cases.Add({ Name, Cause.Label, EAction::None, State, EOutcome::Cancelled, { Reason }, InputDelay });
			};
			Add(TEXT("Jump_Reaching"), AtDistance(45), NearTouch, EState::Reaching, WithJump(Wait(TEXT("Jump_Reaching_Now"), 1.5f)), EReason::Falling);
			Add(TEXT("Jump_Holding"), AtDistance(45), NearTouch, EState::Holding, WithJump(Wait(TEXT("Jump_Holding_Now"), 1.5f)), EReason::Falling);
			Add(TEXT("Sprint_Approaching"), AtDistance(250), FarTouch, EState::Approaching, Move(TEXT("Sprint_Approaching_Now"), 1.5f, 180.0, EGait::Sprint), EReason::PlayerMoved);
			Add(TEXT("Sprint_Holding"), AtDistance(45), NearTouch, EState::Holding, Move(TEXT("Sprint_Holding_Now"), 1.5f, 180.0, EGait::Sprint), EReason::PlayerMoved);

			// Uma plataforma de 60 cm sob a partida, e uma cópia do alvo 60 cm mais alta. De longe, para não nascer dentro do personagem.
			const FName Raised(TEXT("Touch_Raised"));
			Test.Steps.Append({ Acting(Place(TEXT("Fall_Build"), AtDistance(200), FTransform::Identity, 0.5f),
					{ Copy(PostTarget, Raised, FVector(0.0, 0.0, 60.0)), Block(PostTarget, FVector(45.0, 0.0, -70.0), FVector(80.0, 80.0, 60.0)) }),
				Place(TEXT("Fall_Place"), AtDistance(45), FTransform(FVector(0.0, 0.0, 60.0))),
				UntilOver(TEXT("Fall_Reaching"), { Holding(Ask(Raised, EHMApproachMode::Manual, Cut), LongHold), When(Do(EAction::RemoveObstacles), EState::Reaching) }) });
			Cases.Add({ TEXT("Fall_Reaching"), TEXT("Fall_Reaching"), EAction::RemoveObstacles, EState::Reaching, EOutcome::Cancelled, { EReason::Falling }, InputDelay });
			Test.Checks.Add(MovesAgain({ TEXT("Sprint_Approaching_Now"), TEXT("Sprint_Holding_Now") }, MovingSpeed));
			AddInterruptionChecks(Test, Cases);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_107"), TEXT("Alvo que some, foge ou é destruído"), TEXT("Reach.Cancel.Vanish"),
				TEXT("O alvo some ou foge sozinho com a mão a caminho; outro some durante a aproximação e durante o contato, foge em contato, e cópias são destruídas."),
				TEXT("Desiste com o motivo certo, sem que a mão persiga o que não existe, e sem reserva esquecida."));
			TArray<FInterruption> Cases;
			AddCase(Test, TEXT("H_Vanish"), TEXT("Reach.Cancel.Vanish"), { Holding(Ask(TEXT("Touch_H_Vanish"), EHMApproachMode::Manual, Cut), LongHold) });
			AddCase(Test, TEXT("H_Flee"), TEXT("Reach.Cancel.Flee"), { Holding(Ask(TEXT("Touch_H_Flee"), EHMApproachMode::Manual, Cut), LongHold) });
			const auto Add = [&Test, &Cases](const TCHAR* Name, const int32 Distance, const FHMInteractionTestStep& Touch, const EAction Action, const EState State, const EReason Reason, const double Delay)
			{
				AddCase(Test, Name, AtDistance(Distance), { Do(EAction::ResetTarget, PostTarget), Touch, When(Do(Action, Touch.Target), State) });
				Cases.Add({ Name, Name, Action, State, EOutcome::Failed, { Reason }, Delay });
			};
			const FHMInteractionTestStep NearTouch = Holding(Ask(PostTarget, EHMApproachMode::Manual, Cut), LongHold);
			Add(TEXT("Vanish_Approaching"), 150, FarTouch, EAction::VanishTarget, EState::Approaching, EReason::TargetDisabled, InputDelay);
			Add(TEXT("Vanish_Holding"), 45, NearTouch, EAction::VanishTarget, EState::Holding, EReason::TargetDisabled, InputDelay);
			Add(TEXT("Flee_Holding"), 45, NearTouch, EAction::FleeTarget, EState::Holding, EReason::TargetMoved, FleeDelay);
			for (const EState State : { EState::Reaching, EState::Holding })
			{
				const FString Name = TEXT("Destroy_") + NameOfState(State);
				const FName Doomed(*(TEXT("Touch_") + Name));
				FHMTestStep Build = Place(Name + TEXT("_Place"), AtDistance(45));
				// O passo anterior deixou o alvo longe: a cópia nasce ao lado de onde ele estiver.
				Build.Interaction = { Do(EAction::ResetTarget, PostTarget), Copy(PostTarget, Doomed, FVector(0.0, 15.0, 0.0)) };
				Test.Steps.Append({ Build, UntilOver(Name, { Holding(Ask(Doomed, EHMApproachMode::Manual, Cut), LongHold), When(Do(EAction::DestroyCopy, Doomed), State) }) });
				Cases.Add({ FName(Name), FName(Name), EAction::DestroyCopy, State, EOutcome::Failed, { EReason::TargetDestroyed }, InputDelay });
			}
			Test.Checks = { DoesNotComplete(TEXT("H_Vanish"), { EReason::TargetDisabled }), DoesNotComplete(TEXT("H_Flee"), { EReason::TargetMoved }) };
			AddInterruptionChecks(Test, Cases);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_108"), TEXT("Troca de alvo e prioridade"), RingMarker,
				TEXT("Um segundo pedido durante o primeiro, com prioridade igual, menor e maior; um pedido travado que o jogador tenta cancelar; e outro sistema que toma o braço."),
				TEXT("Igual ou maior substitui, menor é ignorado, o travado termina, e quem perde o braço o solta na hora."), EHMTestCapability::BodyControl);
			TArray<FInterruption> Cases;
			const FName Front(TEXT("Touch_C_0"));
			const FName Side(TEXT("Touch_C_R45"));
			const FHMInteractionTestStep First = Holding(Ask(Front, EHMApproachMode::Manual, Cut), LongHold);
			const FHMInteractionTestStep Second = Ask(Side, EHMApproachMode::Manual, EHMReachExpectation::Touch);
			Test.Steps = { Place(TEXT("Switch_Place"), RingMarker), UntilState(TEXT("Switch_A"), { First }, EState::Holding), UntilOver(TEXT("Switch_B"), { Second }),
				Place(TEXT("High_Place"), RingMarker), UntilState(TEXT("High_A"), { First }, EState::Reaching), UntilOver(TEXT("High_B"), { WithPriority(Second, 10) }) };
			Cases.Add({ TEXT("Switch_A"), TEXT("Switch_B"), EAction::Touch, EState::Holding, EOutcome::Cancelled, { EReason::Interrupted }, DirectDelay });
			Cases.Add({ TEXT("High_A"), TEXT("High_B"), EAction::Touch, EState::Reaching, EOutcome::Cancelled, { EReason::Interrupted }, DirectDelay });

			FHMInteractionTestStep Ignored = WithPriority(Second, 1);
			Ignored.Expected = EHMReachExpectation::Ignored;
			Test.Steps.Append({ Place(TEXT("Low_Place"), RingMarker), UntilState(TEXT("Low_A"), { Holding(WithPriority(Ask(Front, EHMApproachMode::Manual, EHMReachExpectation::Touch), 5), 1.5f) }, EState::Holding),
				UntilOver(TEXT("Low_B"), { Ignored }) });

			FHMInteractionTestStep Locked = Holding(Ask(Front, EHMApproachMode::Manual, EHMReachExpectation::Touch), 1.0f);
			Locked.Options.Interrupt = EHMInterruptPolicy::Locked;
			AddCase(Test, TEXT("Locked"), RingMarker, { Locked, When(Do(EAction::Cancel), EState::Holding) });

			FHMTestStep Take = Wait(TEXT("Taken_Now"), 1.5f);
			Take.BodyAction = EHMBodyTestAction::Request;
			Take.Body.Label = TEXT("Taker");
			Take.Body.Region = EHMBodyRegion::RightArm;
			Take.Body.Mode = EHMBodyControlMode::Override;
			Take.Body.Priority = 50;
			Take.Body.Target.bUseEffector = true;
			Take.Body.Target.EffectorLocation = FVector(35.0, 25.0, 150.0);
			FHMTestStep Give = Wait(TEXT("Taken_Back"), 1.0f);
			Give.BodyAction = EHMBodyTestAction::Release;
			Give.Body.Label = TEXT("Taker");
			Test.Steps.Append({ Place(TEXT("Taken_Place"), RingMarker), UntilState(TEXT("Taken"), { WithHand(First, EHMHandRule::OnlyRight) }, EState::Holding), Take, Give });
			Cases.Add({ TEXT("Taken"), TEXT("Taken_Now"), EAction::None, EState::Holding, EOutcome::Cancelled, { EReason::Interrupted }, InputDelay });
			Test.Checks = { NoFalseRefusals(), NoFalseAcceptances(), NoExecutionFailures(), Touches({ TEXT("Switch_B"), TEXT("High_B"), TEXT("Low_A"), TEXT("Locked") }), IsIgnored(TEXT("Low_B")) };
			AddInterruptionChecks(Test, Cases);
			AddTest(Tests, Test);
		}
	}

	void AddRobustnessTests(TArray<FHMTestDefinition>& Tests)
	{
		FHMTestDefinition Test = DefineReach(TEXT("HM_119"), TEXT("Mudanças no meio da interação"), AtDistance(60),
			TEXT("Uma placa surge no lugar do antebraço com a mão no alvo; o personagem renasce em outro lugar; o controle corporal é desligado; e o estilo e a percepção mudam com a mão a caminho."),
			TEXT("Solta o alvo quando não há como mantê-lo, segue até o fim quando a mudança não o impede, devolve tudo e continua tocando depois."), EHMTestCapability::BodyControl);
		const FHMInteractionTestStep Long = Holding(Ask(PostTarget, EHMApproachMode::Manual, EHMReachExpectation::Interrupted), LongHold);
		const FHMInteractionTestStep Short = Ask(PostTarget, EHMApproachMode::Manual, EHMReachExpectation::Touch);
		TArray<FInterruption> Cases;
		// 20 cm antes do alvo passa o antebraço, e não a mão.
		AddCase(Test, TEXT("Block_Holding"), AtDistance(60), { Long, When(Block(PostTarget, FVector(20.0, 0.0, 10.0), FVector(4.0, 60.0, 50.0)), EState::Holding) });
		Cases.Add({ TEXT("Block_Holding"), TEXT("Block_Holding"), EAction::PlaceObstacle, EState::Holding, EOutcome::Failed, ObstacleReasons(), ObstacleDelay });

		Test.Steps.Append({ Acting(Place(TEXT("Respawn_Place"), AtDistance(60)), { Do(EAction::RemoveObstacles) }), UntilState(TEXT("Respawn"), { Long }, EState::Holding),
			Place(TEXT("Respawn_Now"), AtDistance(200), FTransform::Identity, 1.5f) });
		Cases.Add({ TEXT("Respawn"), TEXT("Respawn_Now"), EAction::None, EState::Holding, EOutcome::Cancelled, { EReason::Interrupted }, DirectDelay });

		AddCase(Test, TEXT("Control_Holding"), AtDistance(60), { Long, When(SetValue(EAction::SetBodyControl, FName(), 0.0f), EState::Holding) });
		Cases.Add({ TEXT("Control_Holding"), TEXT("Control_Holding"), EAction::SetBodyControl, EState::Holding, EOutcome::Failed, { EReason::TargetMoved }, LostDelay });

		Test.Steps.Add(Acting(Place(TEXT("Style_Place"), AtDistance(60)), { SetValue(EAction::SetBodyControl, FName(), 1.0f), SetStyle(TEXT("Realistic")) }));
		Test.Steps.Add(UntilOver(TEXT("Style_Reaching"), { Short, When(SetStyle(TEXT("Responsive")), EState::Reaching) }));
		Test.Steps.Add(Acting(Place(TEXT("Perception_Place"), AtDistance(60)), { SetStyle(TEXT("Realistic")) }));
		Test.Steps.Add(UntilOver(TEXT("Perception_Reaching"), { Short, When(SetValue(EAction::SetPerception, FName(), 0.0f), EState::Reaching) }));
		Test.Steps.Add(Acting(Place(TEXT("After_Place"), AtDistance(60)), { SetValue(EAction::SetPerception, FName(), 1.0f) }));
		Test.Steps.Add(UntilOver(TEXT("After"), { Short }));
		Test.Checks = { NoFalseRefusals(), NoFalseAcceptances(), NoExecutionFailures(), Touches({ TEXT("Style_Reaching"), TEXT("Perception_Reaching"), TEXT("After") }) };
		AddInterruptionChecks(Test, Cases);
		AddTest(Tests, Test);
	}

	// --- I: aproximação ---

	void AddApproachTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			const FString Marker(TEXT("Reach.Approach"));
			FHMTestDefinition Test = DefineReach(TEXT("HM_109"), TEXT("Aproximação"), Marker,
				TEXT("Alvos a 100 cm à esquerda, 200 cm à direita, 300 cm num painel, e a 260 cm entre duas muretas com 76 cm de vão."), TEXT("Anda até um lugar bom, para, e toca."));
			TArray<TPair<FName, bool>> Moves;
			for (const TCHAR* Name : { TEXT("I_100"), TEXT("I_200"), TEXT("I_300"), TEXT("I_Narrow") })
			{
				const bool bNarrow = FCString::Strcmp(Name, TEXT("I_Narrow")) == 0;
				AddCase(Test, Name, bNarrow ? Marker + TEXT(".Narrow") : Marker, { Ask(FName(FString(TEXT("Touch_")) + Name), EHMApproachMode::Automatic, EHMReachExpectation::Touch) }, ApproachLimit);
				Moves.Add({ Name, true });
			}
			Test.Checks = { Approaches(Moves), ApproachesWalking() };
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			// Em volta do alvo da estação D. Ele fica 30 cm à frente do marcador.
			FHMTestDefinition Test = DefineReach(TEXT("HM_110"), TEXT("Várias partidas para o mesmo alvo"), AtDistance(30),
				TEXT("O mesmo alvo, a 150 cm, de quatro lados: em duas partidas de frente para ele, numa de lado e numa de costas."), TEXT("Chega e toca de todas."));
			struct FStart
			{
				const TCHAR* Name;
				FVector Location;
				double Yaw;
			};
			TArray<TPair<FName, bool>> Moves;
			for (const FStart& Start : { FStart{ TEXT("From_Left"), FVector(30.0, -150.0, 0.0), 90.0 }, FStart{ TEXT("From_Behind"), FVector(180.0, 0.0, 0.0), 180.0 },
				FStart{ TEXT("From_Side"), FVector(30.0, 150.0, 0.0), 0.0 }, FStart{ TEXT("From_Back"), FVector(-120.0, 0.0, 0.0), 180.0 } })
			{
				AddCase(Test, Start.Name, AtDistance(30), { Ask(PostTarget, EHMApproachMode::Automatic, EHMReachExpectation::Touch) }, ApproachLimit, FTransform(FRotator(0.0, Start.Yaw, 0.0), Start.Location));
				Moves.Add({ Start.Name, true });
			}
			Test.Checks = { Approaches(Moves), ApproachesWalking() };
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
	}

	// --- Repetição, mãos, estilos e pedido em movimento ---

	void AddUsageTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_111"), TEXT("Vinte toques seguidos"), HoldMarker, TEXT("O mesmo alvo vinte vezes, sem sair do lugar nem esperar entre um pedido e outro."),
				TEXT("Os vinte tocam com a mesma precisão, e nada se acumula: nem reserva, nem controle corporal, nem etapa."));
			Test.Steps = { Wait(TEXT("Settle"), 1.0f) };
			for (int32 Index = 1; Index <= 20; ++Index)
			{
				Test.Steps.Add(UntilOver(FString::Printf(TEXT("Repeat_%02d"), Index), { Holding(Ask(TEXT("Touch_H_Hold"), EHMApproachMode::Manual, EHMReachExpectation::Touch), 0.15f) }, 5.0f));
			}
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_112"), TEXT("Mão pedida"), AtDistance(45),
				TEXT("O mesmo alvo à frente com a mão esquerda e a direita, como exigência e como preferência; depois, um alvo à direita com a esquerda."),
				TEXT("Usa a mão pedida. No alvo do outro lado, alcança com ela ou recusa; nunca troca."));
			const auto Add = [&Test](const TCHAR* Name, const EHMHandRule Hand)
			{
				AddCase(Test, Name, AtDistance(45), { WithHand(Ask(PostTarget, EHMApproachMode::Manual, EHMReachExpectation::Touch), Hand) });
			};
			Add(TEXT("Only_Left"), EHMHandRule::OnlyLeft);
			Add(TEXT("Only_Right"), EHMHandRule::OnlyRight);
			Add(TEXT("Prefer_Left"), EHMHandRule::PreferLeft);
			Add(TEXT("Prefer_Right"), EHMHandRule::PreferRight);
			AddCase(Test, TEXT("Crossed_Left"), RingMarker, { WithHand(Ask(TEXT("Touch_C_R45"), EHMApproachMode::Manual, EHMReachExpectation::Either), EHMHandRule::OnlyLeft) });
			Test.Checks.Add(UsesHand({ { TEXT("Only_Left"), EHMHand::Left }, { TEXT("Only_Right"), EHMHand::Right }, { TEXT("Prefer_Left"), EHMHand::Left }, { TEXT("Prefer_Right"), EHMHand::Right },
				{ TEXT("Crossed_Left"), EHMHand::Left } }));
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_113"), TEXT("Estilos de alcance"), AtDistance(45), TEXT("O mesmo toque, perto e com um passo, em cada estilo."),
				TEXT("Os dois tocam com a mesma precisão, e o Responsive chega antes."));
			TArray<TPair<FName, FName>> Styles;
			for (const TCHAR* Style : { TEXT("Realistic"), TEXT("Responsive") })
			{
				for (const int32 Distance : { 45, 90 })
				{
					const FString Name = FString::Printf(TEXT("%s_%d"), Style, Distance);
					AddCase(Test, Name, AtDistance(Distance), { SetStyle(Style), Ask(PostTarget, EHMApproachMode::Assisted, EHMReachExpectation::Touch) });
					Styles.Add({ FName(Name), Style });
				}
			}
			Test.Checks = { UsesStyle(Styles), TouchesSooner(TEXT("Responsive_45"), TEXT("Realistic_45")) };
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_114"), TEXT("Pedir em movimento"), AtDistance(250),
				TEXT("Pede o toque no quadro em que solta a direção, andando, correndo e se afastando; depois pede sem soltar."),
				TEXT("Freia, se aproxima e toca. Sem soltar a direção, o pedido é recusado: quem manda é o jogador."), EHMTestCapability::Walk);
			const auto Add = [&Test](const TCHAR* Name, const int32 Distance, const float Duration, const double Heading, const EGait Gait)
			{
				Test.Steps.Append({ Place(FString(Name) + TEXT("_Place"), AtDistance(Distance)), Move(*(FString(Name) + TEXT("_Move")), Duration, Heading, Gait),
					UntilOver(Name, { Ask(PostTarget, EHMApproachMode::Automatic, EHMReachExpectation::Touch) }, ApproachLimit) });
			};
			Add(TEXT("While_Walking"), 250, 0.6f, 0.0, EGait::Walk);
			Add(TEXT("While_Running"), 300, 0.4f, 0.0, EGait::Run);
			Add(TEXT("While_Leaving"), 90, 0.4f, 180.0, EGait::Walk);
			FHMTestStep Insists = Move(TEXT("Insists"), 1.2f, 180.0, EGait::Walk);
			Insists.Interaction = { Ask(PostTarget, EHMApproachMode::Automatic, EHMReachExpectation::Interrupted) };
			Test.Steps.Append({ Place(TEXT("Insists_Place"), AtDistance(90)), Move(TEXT("Insists_Move"), 0.4f, 180.0, EGait::Walk), Insists });
			Test.Checks = { RefusesBecause(TEXT("Insists"), { EReason::PlayerMoved }), ApproachesWalking() };
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
	}

	// --- Matriz de vereditos: modo manual, sem aproximação que ajude ---

	void AddMatrixTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_115"), TEXT("Matriz de distâncias, sem sair do lugar"), AtDistance(30),
				TEXT("Dez distâncias em modo manual. O esperado de cada uma sai da geometria do corpo medido."), TEXT("Toca o que é óbvio, recusa o impossível, e no limite faz um dos dois."));
			for (const int32 Distance : { 30, 45, 60, 75, 90, 120, 150, 200, 250, 300 })
			{
				AddCase(Test, FString::Printf(TEXT("M_%d"), Distance), AtDistance(Distance), { Ask(PostTarget, EHMApproachMode::Manual) });
			}
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
		{
			FHMTestDefinition Test = DefineReach(TEXT("HM_116"), TEXT("Matriz de direções, sem sair do lugar"), RingMarker,
				TEXT("As oito direções em modo manual, a mesa e o painel."), TEXT("Toca o que está à frente, recusa o que está atrás do painel, e nos lados e atrás toca ou recusa com motivo."));
			for (const TCHAR* Angle : { TEXT("0"), TEXT("R45"), TEXT("R90"), TEXT("R135"), TEXT("180"), TEXT("L135"), TEXT("L90"), TEXT("L45") })
			{
				AddCase(Test, FString::Printf(TEXT("MC_%s"), Angle), RingMarker, { Ask(FName(FString::Printf(TEXT("Touch_C_%s"), Angle)), EHMApproachMode::Manual) });
			}
			AddCase(Test, TEXT("MA_30"), TableMarker, { Ask(TEXT("Touch_A_30"), EHMApproachMode::Manual, EHMReachExpectation::Touch) });
			// Mais perto que a partida da estação: dali o alvo já estaria longe demais, e a recusa não diria nada do painel.
			AddCase(Test, TEXT("ME_Panel"), TEXT("Reach.Obstacle.Panel"), { Ask(TEXT("Touch_E_Panel"), EHMApproachMode::Manual, EHMReachExpectation::Refuse) }, TouchLimit,
				FTransform(FVector(35.0, 0.0, 0.0)));
			Test.Checks.Add(RefusesBecause(TEXT("ME_Panel"), ObstacleReasons()));
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		}
	}

	// --- J: objetos comuns ---

	void AddNaturalTests(TArray<FHMTestDefinition>& Tests)
	{
		struct FObject
		{
			const TCHAR* Name;
			const TCHAR* Target;
			const TCHAR* Point;
		};
		const auto Add = [&Tests](const TCHAR* Id, const TCHAR* Title, const TCHAR* Description, std::initializer_list<FObject> Objects)
		{
			FHMTestDefinition Test = DefineReach(Id, Title, NaturalMarker, Description, TEXT("Anda até cada um e o toca."));
			for (const FObject& Object : Objects)
			{
				AddCase(Test, Object.Name, NaturalMarker, { AtPoint(Ask(Object.Target, EHMApproachMode::Automatic, EHMReachExpectation::Touch), Object.Point) }, ApproachLimit);
			}
			Test.Checks.Add(ApproachesWalking());
			AddTouchChecks(Test);
			AddTest(Tests, Test);
		};
		Add(TEXT("HM_117"), TEXT("Objetos da bancada"), TEXT("O puxador do armário, a lata e a caixa, pelo alto e pela frente."),
			{ { TEXT("J_Cabinet"), TEXT("Touch_J_Cabinet"), TEXT("Touch") }, { TEXT("J_Can"), TEXT("Touch_J_Can"), TEXT("Touch") },
				{ TEXT("J_Box_Top"), TEXT("Touch_J_Box"), TEXT("Top") }, { TEXT("J_Box_Front"), TEXT("Touch_J_Box"), TEXT("Front") } });
		Add(TEXT("HM_118"), TEXT("Objetos do cômodo"), TEXT("O interruptor, a prateleira, o corrimão e o copo da mesa."),
			{ { TEXT("J_Switch"), TEXT("Touch_J_Switch"), TEXT("Touch") }, { TEXT("J_Shelf"), TEXT("Touch_J_Shelf"), TEXT("Touch") },
				{ TEXT("J_Rail"), TEXT("Touch_J_Rail"), TEXT("Touch") }, { TEXT("J_Cup"), TEXT("Touch_J_Cup"), TEXT("Touch") } });
	}
}

void HumanMotion::TestLibraryPrivate::AddInteractionTests(TArray<FHMTestDefinition>& Tests)
{
	using namespace HumanMotion::InteractionLibraryPrivate;

	AddContactTests(Tests);
	AddLateralTests(Tests);
	AddDistanceTests(Tests);
	AddObstacleReachTests(Tests);
	AddPerceptionTests(Tests);
	AddMovingTests(Tests);
	AddCancellationTests(Tests);
	AddApproachTests(Tests);
	AddUsageTests(Tests);
	AddMatrixTests(Tests);
	AddNaturalTests(Tests);
	AddRobustnessTests(Tests);
}
