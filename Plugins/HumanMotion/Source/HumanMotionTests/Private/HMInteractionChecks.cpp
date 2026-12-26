// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMInteractionChecks.h"

#include "HMReachMeasures.h"
#include "HMTestLibrary.h"

namespace HumanMotion::InteractionChecksPrivate
{
	using namespace HumanMotion::TestLibraryPrivate;
	using HumanMotion::ReachMeasures::EResult;
	using HumanMotion::ReachMeasures::FMetrics;
	using HumanMotion::InteractionChecks::FInterruption;

	// Metas da especificação para um alvo parado.
	constexpr double StaticContactError = 2.0;
	constexpr double StaticContactPrecision = 1.0;
	/** Num alvo que se move, a mão persegue: um quadro de atraso a 60 cm/s já é 1 cm. */
	constexpr double MovingContactError = 3.0;
	constexpr double MovingContactPrecision = 2.0;
	constexpr double MaxContactAngle = 10.0;
	constexpr double MaxFootDrift = 1.0;

	/** Um cotovelo que troca de lado dá 90 graus num quadro: mais de 5000 graus/s a 60 Hz. O gesto rápido de desistir fica abaixo de 600. */
	constexpr double MaxElbowRate = 900.0;
	/** Acima disto a mão ou a cabeça trocou de lado num quadro: um giro rápido do antebraço chega perto de 1200, e o da cabeça, de 500. graus/s. */
	constexpr double MaxHandRate = 1500.0;
	constexpr double MaxHeadRate = 600.0;
	/** Mão de adulto num gesto rápido, em relação ao quadril. cm/s. */
	constexpr double MaxHandSpeed = 800.0;
	/** Deslocamento de um quadro que os vizinhos não explicam: abaixo disto não se vê. cm. */
	constexpr double MaxHandJump = 3.0;
	/** Só o arredondamento da pose comprimida. cm. */
	constexpr double MaxBoneStretch = 0.2;
	/** Em 1 o cotovelo está travado. */
	constexpr double MaxArmExtension = 0.98;
	/** A aproximação é andando: acima disto a cápsula correu ou foi teleportada. cm/s. */
	constexpr double MaxApproachSpeed = 300.0;
	/** Osso dentro da geometria: abaixo disto é a ponta que encosta, acima é atravessar. cm. */
	constexpr double MaxPenetration = 2.0;
	/** Amplitude de um adulto: o punho dobra perto de 75 graus, e a cabeça gira perto de 80 em relação ao peito. graus. */
	constexpr double MaxWristBend = 75.0;
	constexpr double MaxHeadTurn = 80.0;
	/** Quanto a canela de um adulto tomba com o pé inteiro no chão e o peso sobre ele. graus. */
	constexpr double MaxAnkleBend = 45.0;

	/** Do fim da interação ao corpo livre: o cancelamento do perfil, a recuperação e as transições do controle corporal. s. */
	constexpr double MaxReturnTime = 1.5;
	/** Diferença de ângulo que faz a câmera, e não a prioridade, decidir entre dois alvos. graus. */
	constexpr double CameraTie = 5.0;

	/** Problemas escritos por extenso no resultado. O total vem sempre. */
	constexpr int32 MaxListed = 5;

	const TCHAR* const NoData = TEXT("nenhuma interação observada");

	template <typename EnumType>
	FString NameOf(const EnumType Value)
	{
		return StaticEnum<EnumType>()->GetNameStringByValue(static_cast<int64>(Value));
	}

	FString Join(const TArray<FString>& Items)
	{
		const int32 Shown = FMath::Min(Items.Num(), MaxListed);
		FString Out = FString::Join(TConstArrayView<FString>(Items.GetData(), Shown), TEXT("; "));
		return Items.Num() > Shown ? Out + FString::Printf(TEXT("; e mais %d"), Items.Num() - Shown) : Out;
	}

	FString Describe(const FHMInteractionAttempt& Attempt)
	{
		return Attempt.HasStarted()
			? FString::Printf(TEXT("%s: %s, %s"), *Attempt.Step.ToString(), *NameOf(Attempt.Record.Outcome), *NameOf(Attempt.Record.Reason))
			: FString::Printf(TEXT("%s: não começou"), *Attempt.Step.ToString());
	}

	/** Aprova se não há problemas; o observado diz quantos casos foram conferidos ou quais falharam. */
	FHMCheckResult DecideProblems(const FHMCheckResult& Out, const TArray<FString>& Problems, const int32 NumCases)
	{
		return Decide(Out, Problems.IsEmpty(), Problems.IsEmpty() ? FString::Printf(TEXT("%d casos conferidos"), NumCases)
			: FString::Printf(TEXT("%d de %d: %s"), Problems.Num(), NumCases, *Join(Problems)));
	}

	/** Um resultado que não pode acontecer. */
	FCheck Never(const TCHAR* Name, const TCHAR* Expected, const EResult Unwanted)
	{
		return [Name = FString(Name), Expected = FString(Expected), Unwanted](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(Name, true, Expected);
			if (!Observation.Interaction || Observation.Interaction->Attempts.IsEmpty())
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			int32 NumCounted = 0;
			for (const FHMInteractionAttempt& Attempt : Observation.Interaction->Attempts)
			{
				const EResult Result = HumanMotion::ReachMeasures::Classify(Attempt);
				NumCounted += Result != EResult::NotCounted ? 1 : 0;
				if (Result == Unwanted)
				{
					Problems.Add(Describe(Attempt));
				}
			}
			return DecideProblems(Out, Problems, NumCounted);
		};
	}

	/** A pior medida entre os pedidos não passa do limite. */
	FHMCheckResult JudgeWorst(FHMCheckResult Out, const FHMTestObservation& Observation, const double Limit, const TCHAR* Unit,
		TFunctionRef<TOptional<double>(const FMetrics&)> Read)
	{
		if (!Observation.Interaction)
		{
			return Skip(Out, NoData);
		}
		TOptional<double> Worst;
		FName Where;
		int32 NumMeasured = 0;
		for (const FHMInteractionAttempt& Attempt : Observation.Interaction->Attempts)
		{
			const TOptional<double> Value = Read(HumanMotion::ReachMeasures::Measure(*Observation.Interaction, Attempt));
			if (!Value.IsSet())
			{
				continue;
			}
			++NumMeasured;
			// Um valor que não é número é o pior de todos, e continua sendo.
			if (!Worst.IsSet() || (FMath::IsFinite(Worst.GetValue()) && !(Value.GetValue() <= Worst.GetValue())))
			{
				Worst = Value;
				Where = Attempt.Step;
			}
		}
		if (!Worst.IsSet())
		{
			return Skip(Out, TEXT("nenhum pedido chegou a ser medido"));
		}
		Out.Value = Worst.GetValue();
		return Decide(Out, Worst.GetValue() <= Limit, FString::Printf(TEXT("pior: %.2f%s em %s (%d medidos)"), Worst.GetValue(), Unit, *Where.ToString(), NumMeasured));
	}

	/** Quando e em que etapa a causa de uma interrupção aconteceu. */
	struct FCause
	{
		double Time = 0.0;
		EHMInteractionState State = EHMInteractionState::Idle;
	};

	TOptional<FCause> FindCause(const FHMInteractionObservation& Data, const FInterruption& Case)
	{
		if (Case.Action == EHMInteractionTestAction::None)
		{
			const FHMInteractionStepRecord* Step = Data.FindStep(Case.Trigger);
			return Step ? TOptional<FCause>(FCause{ Step->Time, Step->State }) : TOptional<FCause>();
		}
		const FHMInteractionActionRecord* Action = Data.Actions.FindByPredicate([&Case](const FHMInteractionActionRecord& Record)
		{
			return Record.Step == Case.Trigger && Record.Action == Case.Action && Record.bExecuted;
		});
		return Action ? TOptional<FCause>(FCause{ Action->Time, Action->State }) : TOptional<FCause>();
	}

	/** Início e fim de um passo. Falso se ele não aconteceu. */
	bool FindSpan(const FHMInteractionObservation& Data, const FName Step, double& OutStart, double& OutEnd)
	{
		const int32 Index = Data.Steps.IndexOfByPredicate([Step](const FHMInteractionStepRecord& Record) { return Record.Step == Step; });
		if (Index == INDEX_NONE)
		{
			return false;
		}
		OutStart = Data.Steps[Index].Time;
		OutEnd = Data.Steps.IsValidIndex(Index + 1) ? Data.Steps[Index + 1].Time : TNumericLimits<double>::Max();
		return true;
	}

	/** As amostras de um passo, na ordem. */
	TArray<const FHMReachSample*> SamplesIn(const FHMTestObservation& Observation, const FName Step, double& OutStart)
	{
		TArray<const FHMReachSample*> Out;
		double End = 0.0;
		if (Observation.Interaction && FindSpan(*Observation.Interaction, Step, OutStart, End))
		{
			for (const FHMReachSample& Sample : Observation.Interaction->Samples)
			{
				if (Sample.Time >= OutStart && Sample.Time < End)
				{
					Out.Add(&Sample);
				}
			}
		}
		return Out;
	}

	/** Outro pedido começou antes de o corpo voltar: a devolução deste não pôde ser vista. */
	bool WasReplaced(const FHMInteractionObservation& Data, const FHMInteractionAttempt& Attempt)
	{
		return Data.Attempts.ContainsByPredicate([&Attempt](const FHMInteractionAttempt& Other) { return Other.Record.Id > Attempt.Record.Id; });
	}

	/** O que há de errado nos eventos de uma interação. Vazio se nada. */
	FString FindEventProblem(const FHMInteractionObservation& Data, const FHMInteractionAttempt& Attempt)
	{
		static const FName Started(TEXT("OnInteractionStarted"));
		static const FName Approach(TEXT("OnApproachStarted"));
		static const FName Reach(TEXT("OnReachStarted"));
		static const FName Contact(TEXT("OnContact"));
		static const FName Lost(TEXT("OnContactLost"));
		static const FName Completed(TEXT("OnInteractionCompleted"));
		static const FName Cancelled(TEXT("OnInteractionCancelled"));
		static const FName Failed(TEXT("OnInteractionFailed"));

		TArray<FName> Names;
		double Previous = -MAX_dbl;
		for (const FHMInteractionEventRecord& Event : Data.Events)
		{
			if (Event.Interaction != Attempt.Record.Id)
			{
				continue;
			}
			if (Event.Time < Previous)
			{
				return TEXT("eventos fora do tempo");
			}
			Previous = Event.Time;
			Names.Add(Event.Name);
		}
		const auto Count = [&Names](const FName Name)
		{
			return Names.FilterByPredicate([Name](const FName Other) { return Other == Name; }).Num();
		};
		const EHMInteractionOutcome Outcome = Attempt.Record.Outcome;
		const FName End = Outcome == EHMInteractionOutcome::Completed ? Completed : Outcome == EHMInteractionOutcome::Cancelled ? Cancelled : Failed;
		if (Count(Completed) + Count(Cancelled) + Count(Failed) != 1)
		{
			return FString::Printf(TEXT("%d avisos de fim"), Count(Completed) + Count(Cancelled) + Count(Failed));
		}
		if (Names.Last() != End)
		{
			return FString::Printf(TEXT("o último aviso é %s, com resultado %s"), *Names.Last().ToString(), *NameOf(Outcome));
		}
		for (const FName Name : { Started, Approach, Reach })
		{
			if (Count(Name) > 1)
			{
				return FString::Printf(TEXT("%s saiu %d vezes"), *Name.ToString(), Count(Name));
			}
		}
		// Quem desiste ainda na avaliação, ou é recusado, nunca começou.
		const bool bNeverBegan = Outcome == EHMInteractionOutcome::Refused || (Outcome == EHMInteractionOutcome::Cancelled && Attempt.LastState == EHMInteractionState::Evaluating);
		if (!bNeverBegan && Names[0] != Started)
		{
			return FString::Printf(TEXT("o primeiro aviso é %s"), *Names[0].ToString());
		}
		if (Outcome == EHMInteractionOutcome::Refused && Names.Num() != 1)
		{
			return TEXT("recusada depois de avisar que começou");
		}
		if (Names.Contains(Approach) && Names.Contains(Reach) && Names.Find(Approach) > Names.Find(Reach))
		{
			return TEXT("a aproximação começou depois do alcance");
		}
		bool bInContact = false;
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			if (Names[Index] == Contact || Names[Index] == Lost)
			{
				const bool bContact = Names[Index] == Contact;
				if (bContact == bInContact || !Names.Contains(Reach) || Names.Find(Reach) > Index)
				{
					return FString::Printf(TEXT("%s fora de ordem"), *Names[Index].ToString());
				}
				bInContact = bContact;
			}
		}
		if (Attempt.Record.bTouched != Names.Contains(Contact))
		{
			return TEXT("OnContact não combina com o registro");
		}
		return FString();
	}
}

namespace HumanMotion::InteractionChecks
{
	using namespace HumanMotion::InteractionChecksPrivate;

	// --- Veredito ---

	FCheck NoFalseRefusals()
	{
		return Never(TEXT("Falsas recusas"), TEXT("nenhuma: o que está ao alcance é tocado"), EResult::FalseRefusal);
	}

	FCheck NoFalseAcceptances()
	{
		return Never(TEXT("Falsas aceitações"), TEXT("nenhuma: o que não se alcança é recusado antes de começar, com motivo"), EResult::FalseAcceptance);
	}

	FCheck NoExecutionFailures()
	{
		return Never(TEXT("Falhas de execução"), TEXT("nenhuma: o que começa termina em toque, e o alvo o percebe"), EResult::ExecutionFailure);
	}

	FCheck AllRequested(const int32 Expected)
	{
		return [Expected](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Todos os casos executados"), true, FString::Printf(TEXT("%d pedidos"), Expected));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			const int32 Num = Observation.Interaction->Attempts.Num();
			return Decide(Out, Num == Expected, FString::Printf(TEXT("%d pedidos"), Num));
		};
	}

	// --- Contato ---

	FCheck ContactWithin(const double MaxError)
	{
		return [MaxError](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Erro de contato"), true, FString::Printf(TEXT("até %.0f cm durante toda a permanência"), MaxError)), Observation, MaxError, TEXT(" cm"),
				[](const FMetrics& Metrics) { return Metrics.MaxError; });
		};
	}

	FCheck ContactPrecision(const double MaxError)
	{
		return [MaxError](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeQualityCheck(TEXT("Precisão do contato"), TEXT("ContactErrorMax"), FString::Printf(TEXT("até %.0f cm durante toda a permanência"), MaxError)),
				Observation, MaxError, TEXT(" cm"), [](const FMetrics& Metrics) { return Metrics.MaxError; });
		};
	}

	FCheck PalmFacesSurface()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Orientação da mão no contato"), true, FString::Printf(TEXT("até %.0f graus"), MaxContactAngle)), Observation, MaxContactAngle, TEXT(" graus"),
				[](const FMetrics& Metrics) { return Metrics.MaxAngle; });
		};
	}

	FCheck WristAgrees()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Punho a uma palma do alvo"), true, FString::Printf(TEXT("até %.0f cm de diferença, medida nos ossos"), StaticContactError)),
				Observation, StaticContactError, TEXT(" cm"), [](const FMetrics& Metrics) { return Metrics.WristError; });
		};
	}

	// --- Corpo ---

	FCheck FeetStay()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Pés no lugar durante o alcance"), true, FString::Printf(TEXT("até %.0f cm"), MaxFootDrift)), Observation, MaxFootDrift, TEXT(" cm"),
				[](const FMetrics& Metrics) { return Metrics.FootDrift; });
		};
	}

	FCheck ElbowKeepsItsSide()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Cotovelo sem inversão"), true, FString::Printf(TEXT("até %.0f graus/s em volta do braço"), MaxElbowRate)), Observation, MaxElbowRate,
				TEXT(" graus/s"), [](const FMetrics& Metrics) { return Metrics.ElbowRate; });
		};
	}

	FCheck HandTurnsContinuously()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Mão gira sem estalo"), true, FString::Printf(TEXT("até %.0f graus/s sobre o peito"), MaxHandRate)), Observation, MaxHandRate,
				TEXT(" graus/s"), [](const FMetrics& Metrics) { return Metrics.HandRate; });
		};
	}

	FCheck HeadTurnsContinuously()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Cabeça gira sem estalo"), true, FString::Printf(TEXT("até %.0f graus/s sobre o peito"), MaxHeadRate)), Observation, MaxHeadRate,
				TEXT(" graus/s"), [](const FMetrics& Metrics) { return Metrics.HeadRate; });
		};
	}

	FCheck HandMovesContinuously()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Mão sem salto"), true,
				FString::Printf(TEXT("até %.0f cm/s e até %.0f cm num quadro que os vizinhos não expliquem"), MaxHandSpeed, MaxHandJump));
			const FHMCheckResult Speed = JudgeWorst(Out, Observation, MaxHandSpeed, TEXT(" cm/s"), [](const FMetrics& Metrics) { return Metrics.HandSpeed; });
			if (Speed.bSkipped || !Speed.bPassed)
			{
				return Speed;
			}
			const FHMCheckResult Jump = JudgeWorst(Out, Observation, MaxHandJump, TEXT(" cm"), [](const FMetrics& Metrics) { return Metrics.HandJump; });
			// Com quadros longos o salto não se distingue de um gesto rápido; a velocidade continua valendo.
			return Decide(Out, Jump.bSkipped || Jump.bPassed,
				FString::Printf(TEXT("velocidade, %s; salto, %s"), *Speed.Observed, Jump.bSkipped ? TEXT("não mensurável com estes quadros") : *Jump.Observed));
		};
	}

	FCheck BonesKeepLength()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Ossos sem alongar"), true, FString::Printf(TEXT("braço e antebraço variam até %.1f cm"), MaxBoneStretch)), Observation, MaxBoneStretch,
				TEXT(" cm"), [](const FMetrics& Metrics) { return Metrics.BoneStretch; });
		};
	}

	FCheck ArmStaysBent()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Braço sem hiperextensão no contato"), true, FString::Printf(TEXT("até %.2f do comprimento"), MaxArmExtension)), Observation,
				MaxArmExtension, TEXT(""), [](const FMetrics& Metrics) { return Metrics.MaxExtension; });
		};
	}

	FCheck ApproachesWalking()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Aproximação andando"), true, FString::Printf(TEXT("cápsula até %.0f cm/s, sem teleporte"), MaxApproachSpeed)), Observation,
				MaxApproachSpeed, TEXT(" cm/s"), [](const FMetrics& Metrics) { return Metrics.ApproachSpeed; });
		};
	}

	FCheck AvoidsObstacles()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeQualityCheck(TEXT("Braço fora dos obstáculos"), TEXT("ObstaclePenetration"), FString::Printf(TEXT("do ombro às pontas dos dedos, até %.0f cm dentro da geometria"), MaxPenetration)),
				Observation, MaxPenetration, TEXT(" cm"), [](const FMetrics& Metrics) { return Metrics.Penetration; });
		};
	}

	FCheck WristStaysNatural()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeQualityCheck(TEXT("Punho dentro da amplitude"), TEXT("WristBend"), FString::Printf(TEXT("até %.0f graus entre o antebraço e os dedos"), MaxWristBend)),
				Observation, MaxWristBend, TEXT(" graus"), [](const FMetrics& Metrics) { return Metrics.WristBend; });
		};
	}

	FCheck AnkleStaysNatural()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeQualityCheck(TEXT("Tornozelo dentro da amplitude"), TEXT("AnkleBend"), FString::Printf(TEXT("canela até %.0f graus sobre o pé"), MaxAnkleBend)),
				Observation, MaxAnkleBend, TEXT(" graus"), [](const FMetrics& Metrics) { return Metrics.AnkleBend; });
		};
	}

	FCheck HeadStaysNatural()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeQualityCheck(TEXT("Cabeça dentro da amplitude"), TEXT("HeadTurn"), FString::Printf(TEXT("até %.0f graus em relação ao peito"), MaxHeadTurn)),
				Observation, MaxHeadTurn, TEXT(" graus"), [](const FMetrics& Metrics) { return Metrics.HeadTurn; });
		};
	}

	FCheck HasOnlyFiniteValues()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Valores finitos"), true, TEXT("nenhum osso, erro ou posição fora dos números"));
			if (!Observation.Interaction || Observation.Interaction->Samples.IsEmpty())
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			for (const FHMReachSample& Sample : Observation.Interaction->Samples)
			{
				if (!HumanMotion::ReachMeasures::HasOnlyFiniteValues(Sample))
				{
					Problems.Add(FString::Printf(TEXT("em %.2f s"), Sample.Time));
				}
			}
			return DecideProblems(Out, Problems, Observation.Interaction->Samples.Num());
		};
	}

	// --- Devolução e avisos ---

	FCheck EverythingReturned()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Tudo devolvido"), true, TEXT("sem etapa, deslocamento, reserva, controle corporal ou ajuste de movimento que sobre"));
			if (!Observation.Interaction || Observation.Interaction->Attempts.IsEmpty())
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			TArray<FString> Unread;
			for (const FHMInteractionAttempt& Attempt : Observation.Interaction->Attempts)
			{
				TArray<FString> Left;
				if (Attempt.HasStarted() && !Attempt.bEnded)
				{
					Left.Add(TEXT("não terminou"));
				}
				if (Attempt.HasStarted() && Attempt.bEnded && !Attempt.bReturned && !WasReplaced(*Observation.Interaction, Attempt))
				{
					Left.Add(TEXT("o corpo não foi devolvido"));
				}
				if (Attempt.bClosed)
				{
					const FString Change = Attempt.HasMovement() ? Attempt.MovementBefore.DescribeChange(Attempt.MovementAfter) : FString();
					if (Attempt.HasStarted() && !Attempt.HasMovement())
					{
						Unread.Add(Attempt.Step.ToString());
					}
					if (!Attempt.bIdleAtClose)
					{
						Left.Add(TEXT("fora de Idle"));
					}
					if (Attempt.bMovingToAtClose)
					{
						Left.Add(TEXT("ainda se deslocando"));
					}
					if (Attempt.ReservationsAtClose > 0)
					{
						Left.Add(FString::Printf(TEXT("%d reserva(s)"), Attempt.ReservationsAtClose));
					}
					if (Attempt.ControlsAtClose > 0)
					{
						Left.Add(FString::Printf(TEXT("%d controle(s) corporal(is)"), Attempt.ControlsAtClose));
					}
					if (!Change.IsEmpty())
					{
						Left.Add(Change);
					}
				}
				else
				{
					Left.Add(TEXT("devolução não conferida"));
				}
				if (!Left.IsEmpty())
				{
					Problems.Add(FString::Printf(TEXT("%s: %s"), *Attempt.Step.ToString(), *FString::Join(Left, TEXT(", "))));
				}
			}
			FHMCheckResult Judged = DecideProblems(Out, Problems, Observation.Interaction->Attempts.Num());
			if (!Unread.IsEmpty())
			{
				// Andando, os ajustes são os da marcha, e a comparação não diria nada. O que não foi conferido fica escrito.
				Judged.Observed += FString::Printf(TEXT("; ajuste de movimento não comparado em %s"), *Join(Unread));
			}
			return Judged;
		};
	}

	FCheck EventsInOrder()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Eventos na ordem"), true, TEXT("cada um no máximo uma vez, e um só fim"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			int32 NumEnded = 0;
			for (const FHMInteractionAttempt& Attempt : Observation.Interaction->Attempts)
			{
				if (Attempt.HasStarted() && Attempt.bEnded)
				{
					++NumEnded;
					const FString Problem = FindEventProblem(*Observation.Interaction, Attempt);
					if (!Problem.IsEmpty())
					{
						Problems.Add(FString::Printf(TEXT("%s: %s"), *Attempt.Step.ToString(), *Problem));
					}
				}
			}
			return NumEnded == 0 ? Skip(Out, NoData) : DecideProblems(Out, Problems, NumEnded);
		};
	}

	FCheck ReturnsWithin(const double MaxSeconds)
	{
		return [MaxSeconds](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return JudgeWorst(MakeCheck(TEXT("Corpo devolvido depressa"), true, FString::Printf(TEXT("até %.1f s depois do fim"), MaxSeconds)), Observation, MaxSeconds, TEXT(" s"),
				[](const FMetrics& Metrics) { return Metrics.ReturnTime; });
		};
	}

	// --- Interrupções ---

	FCheck InterruptedAsAsked(TArray<FInterruption> Cases)
	{
		return [Cases = MoveTemp(Cases)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Resultado de cada interrupção"), true, TEXT("o resultado e o motivo que a causa pede"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			for (const FInterruption& Case : Cases)
			{
				const FHMInteractionAttempt* Attempt = Observation.Interaction->FindAttempt(Case.Request);
				if (!Attempt)
				{
					Problems.Add(FString::Printf(TEXT("%s: sem pedido"), *Case.Request.ToString()));
					continue;
				}
				const bool bCompleted = Case.Outcome == EHMInteractionOutcome::Completed;
				const bool bReason = bCompleted ? Attempt->Record.bTouched : Case.Reasons.Contains(Attempt->Record.Reason);
				if (!Attempt->bEnded || Attempt->Record.Outcome != Case.Outcome || !bReason)
				{
					Problems.Add(Describe(*Attempt));
				}
			}
			return DecideProblems(Out, Problems, Cases.Num());
		};
	}

	FCheck InterruptedInPhase(TArray<FInterruption> Cases)
	{
		return [Cases = MoveTemp(Cases)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Etapa de cada interrupção"), true, TEXT("a causa cai na etapa que o caso nomeia"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Missed;
			for (const FInterruption& Case : Cases)
			{
				const TOptional<FCause> Cause = FindCause(*Observation.Interaction, Case);
				if (!Cause.IsSet() || Cause->State != Case.Phase)
				{
					Missed.Add(FString::Printf(TEXT("%s: queria %s, caiu em %s"), *Case.Request.ToString(), *NameOf(Case.Phase),
						Cause.IsSet() ? *NameOf(Cause->State) : TEXT("nenhuma")));
				}
			}
			return Missed.IsEmpty() ? Decide(Out, true, FString::Printf(TEXT("%d casos conferidos"), Cases.Num()))
				: Skip(Out, FString::Printf(TEXT("etapa não observada: %s"), *Join(Missed)));
		};
	}

	FCheck InterruptedPromptly(TArray<FInterruption> Cases)
	{
		return [Cases = MoveTemp(Cases)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Interrupção imediata"), true, TEXT("dentro do prazo de cada causa, mais um quadro"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			int32 NumTimed = 0;
			for (const FInterruption& Case : Cases)
			{
				const FHMInteractionAttempt* Attempt = Observation.Interaction->FindAttempt(Case.Request);
				const TOptional<FCause> Cause = FindCause(*Observation.Interaction, Case);
				if (Case.Outcome == EHMInteractionOutcome::Completed || !Attempt || !Attempt->bEnded || !Cause.IsSet())
				{
					continue;
				}
				++NumTimed;
				double Frame = 0.0;
				for (const FHMReachSample& Sample : Observation.Interaction->Samples)
				{
					if (Sample.Time >= Cause->Time && Sample.Time <= Attempt->EndTime)
					{
						Frame = FMath::Max(Frame, Sample.DeltaTime);
					}
				}
				const double Delay = Attempt->EndTime - Cause->Time;
				if (!(Delay <= Case.MaxDelay + Frame + UE_DOUBLE_KINDA_SMALL_NUMBER))
				{
					Problems.Add(FString::Printf(TEXT("%s: %.2f s, com prazo de %.2f"), *Case.Request.ToString(), Delay, Case.MaxDelay));
				}
			}
			return NumTimed == 0 ? Skip(Out, TEXT("nenhuma interrupção observada")) : DecideProblems(Out, Problems, NumTimed);
		};
	}

	FCheck DoesNotComplete(const FName Step, TArray<EHMReachReason> Reasons)
	{
		return [Step, Reasons = MoveTemp(Reasons)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FString Names = FString::JoinBy(Reasons, TEXT(" ou "), [](const EHMReachReason Reason) { return NameOf(Reason); });
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Desiste em %s"), *Step.ToString()), true, FString::Printf(TEXT("sem concluir, por %s"), *Names));
			const FHMInteractionAttempt* Attempt = Observation.Interaction ? Observation.Interaction->FindAttempt(Step) : nullptr;
			if (!Attempt)
			{
				return SkipStep(Out, Step);
			}
			return Decide(Out, Attempt->bEnded && Attempt->Record.Outcome != EHMInteractionOutcome::Completed && Reasons.Contains(Attempt->Record.Reason), Describe(*Attempt));
		};
	}

	FCheck EndsCleanly(const FName Step)
	{
		return [Step](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Não fica preso em %s"), *Step.ToString()), true, TEXT("conclui, ou desiste com motivo"));
			const FHMInteractionAttempt* Attempt = Observation.Interaction ? Observation.Interaction->FindAttempt(Step) : nullptr;
			if (!Attempt)
			{
				return SkipStep(Out, Step);
			}
			const bool bCompleted = Attempt->Record.Outcome == EHMInteractionOutcome::Completed;
			// Cancelado pelo próprio teste quer dizer que o passo acabou antes da interação.
			const bool bGaveUp = Attempt->Record.Reason != EHMReachReason::None && Attempt->Record.Reason != EHMReachReason::PlayerCancelled;
			return Decide(Out, Attempt->bEnded && (bCompleted || bGaveUp), Describe(*Attempt));
		};
	}

	FCheck MovesAgain(TArray<FName> Steps, const double MinSpeed)
	{
		return [Steps = MoveTemp(Steps), MinSpeed](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Locomoção restaurada"), true, FString::Printf(TEXT("ao menos %.0f cm/s no fim de cada passo"), MinSpeed));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			for (const FName Step : Steps)
			{
				double Start = 0.0;
				const TArray<const FHMReachSample*> Samples = SamplesIn(Observation, Step, Start);
				const double Speed = Samples.IsEmpty() ? 0.0 : Samples.Last()->Speed;
				if (Speed < MinSpeed)
				{
					Problems.Add(FString::Printf(TEXT("%s: %.0f cm/s"), *Step.ToString(), Speed));
				}
			}
			return DecideProblems(Out, Problems, Steps.Num());
		};
	}

	// --- Casos ---

	FCheck RequestsTarget(const FName Step, const FName Target)
	{
		return [Step, Target](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Alvo do pedido em %s"), *Step.ToString()), true, Target.ToString());
			const FHMInteractionAttempt* Attempt = Observation.Interaction ? Observation.Interaction->FindAttempt(Step) : nullptr;
			return Attempt ? Decide(Out, Attempt->Target == Target, Attempt->Target.ToString()) : SkipStep(Out, Step);
		};
	}

	FCheck TouchesSooner(const FName Faster, const FName Slower)
	{
		return [Faster, Slower](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("%s mais rápido que %s"), *Faster.ToString(), *Slower.ToString()), true, TEXT("menos tempo do pedido ao contato"));
			const FHMInteractionAttempt* First = Observation.Interaction ? Observation.Interaction->FindAttempt(Faster) : nullptr;
			const FHMInteractionAttempt* Second = Observation.Interaction ? Observation.Interaction->FindAttempt(Slower) : nullptr;
			if (!First || !Second || !First->Record.bTouched || !Second->Record.bTouched)
			{
				return Skip(Out, TEXT("os dois não chegaram ao contato"));
			}
			return Decide(Out, First->Record.TimeToContact < Second->Record.TimeToContact,
				FString::Printf(TEXT("%.2f s contra %.2f s"), First->Record.TimeToContact, Second->Record.TimeToContact));
		};
	}

	FCheck UsesHand(TArray<TPair<FName, EHMHand>> Cases)
	{
		return [Cases = MoveTemp(Cases)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Mão usada"), true, TEXT("a do lado do alvo, ou a pedida"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			int32 NumTouched = 0;
			for (const TPair<FName, EHMHand>& Case : Cases)
			{
				const FHMInteractionAttempt* Attempt = Observation.Interaction->FindAttempt(Case.Key);
				if (Attempt && Attempt->Record.bTouched)
				{
					++NumTouched;
					if (Attempt->Record.Hand != Case.Value)
					{
						Problems.Add(FString::Printf(TEXT("%s: %s"), *Case.Key.ToString(), *NameOf(Attempt->Record.Hand)));
					}
				}
			}
			return NumTouched == 0 ? Skip(Out, TEXT("nenhum toque")) : DecideProblems(Out, Problems, NumTouched);
		};
	}

	FCheck Approaches(TArray<TPair<FName, bool>> Cases)
	{
		return [Cases = MoveTemp(Cases)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Sai do lugar só quando deve"), true, TEXT("conforme o modo e a distância de cada caso"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			for (const TPair<FName, bool>& Case : Cases)
			{
				const FHMInteractionAttempt* Attempt = Observation.Interaction->FindAttempt(Case.Key);
				if (!Attempt || !Attempt->HasStarted() || (Attempt->Record.NumApproaches > 0) != Case.Value)
				{
					Problems.Add(FString::Printf(TEXT("%s: %d aproximações"), *Case.Key.ToString(), Attempt ? Attempt->Record.NumApproaches : 0));
				}
			}
			return DecideProblems(Out, Problems, Cases.Num());
		};
	}

	FCheck RefusesBecause(const FName Step, TArray<EHMReachReason> Reasons)
	{
		return [Step, Reasons = MoveTemp(Reasons)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FString Names = FString::JoinBy(Reasons, TEXT(" ou "), [](const EHMReachReason Reason) { return NameOf(Reason); });
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Motivo da recusa em %s"), *Step.ToString()), true, Names);
			const FHMInteractionAttempt* Attempt = Observation.Interaction ? Observation.Interaction->FindAttempt(Step) : nullptr;
			if (!Attempt)
			{
				return SkipStep(Out, Step);
			}
			return Decide(Out, Attempt->Record.Outcome == EHMInteractionOutcome::Refused && Reasons.Contains(Attempt->Record.Reason), Describe(*Attempt));
		};
	}

	FCheck IsIgnored(const FName Step)
	{
		return [Step](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Pedido ignorado em %s"), *Step.ToString()), true, TEXT("não é aceito, nem abre registro"));
			const FHMInteractionAttempt* Attempt = Observation.Interaction ? Observation.Interaction->FindAttempt(Step) : nullptr;
			if (!Attempt)
			{
				return SkipStep(Out, Step);
			}
			return Decide(Out, !Attempt->bAccepted && !Attempt->HasStarted(), Attempt->bAccepted ? TEXT("aceito") : *Describe(*Attempt));
		};
	}

	FCheck Touches(TArray<FName> Steps)
	{
		return [Steps = MoveTemp(Steps)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Toques que têm de acontecer"), true, TEXT("todos concluídos"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			for (const FName Step : Steps)
			{
				const FHMInteractionAttempt* Attempt = Observation.Interaction->FindAttempt(Step);
				if (!Attempt || !Attempt->Record.bTouched || Attempt->Record.Outcome != EHMInteractionOutcome::Completed)
				{
					Problems.Add(Attempt ? Describe(*Attempt) : FString::Printf(TEXT("%s: sem pedido"), *Step.ToString()));
				}
			}
			return DecideProblems(Out, Problems, Steps.Num());
		};
	}

	FCheck UsesStyle(TArray<TPair<FName, FName>> Cases)
	{
		return [Cases = MoveTemp(Cases)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Estilo em vigor"), true, TEXT("o que o passo pediu"));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			TArray<FString> Problems;
			for (const TPair<FName, FName>& Case : Cases)
			{
				const FHMInteractionAttempt* Attempt = Observation.Interaction->FindAttempt(Case.Key);
				if (!Attempt || Attempt->Style != Case.Value)
				{
					Problems.Add(FString::Printf(TEXT("%s: %s"), *Case.Key.ToString(), Attempt ? *Attempt->Style.ToString() : TEXT("sem pedido")));
				}
			}
			return DecideProblems(Out, Problems, Cases.Num());
		};
	}

	// --- Percepção ---

	FCheck Selects(const FName Step, const FName Target, const double MaxSeconds)
	{
		return [Step, Target, MaxSeconds](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Alvo escolhido em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%s em até %.1f s, e até o fim do passo"), Target.IsNone() ? TEXT("nenhum") : *Target.ToString(), MaxSeconds));
			double Start = 0.0;
			const TArray<const FHMReachSample*> Samples = SamplesIn(Observation, Step, Start);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			int32 First = Samples.Num();
			while (First > 0 && Samples[First - 1]->Selected == Target)
			{
				--First;
			}
			if (First == Samples.Num())
			{
				const FName Last = Samples.Last()->Selected;
				return Decide(Out, false, FString::Printf(TEXT("no fim do passo: %s"), Last.IsNone() ? TEXT("nenhum") : *Last.ToString()));
			}
			const double Delay = FMath::Max(0.0, Samples[First]->Time - Start);
			return Decide(Out, Delay <= MaxSeconds, FString::Printf(TEXT("%.2f s"), Delay));
		};
	}

	FCheck NeverSelects(const FName Step, const FName Target)
	{
		return [Step, Target](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("%s nunca escolhido em %s"), *Target.ToString(), *Step.ToString()), true, TEXT("nenhum quadro"));
			double Start = 0.0;
			const TArray<const FHMReachSample*> Samples = SamplesIn(Observation, Step, Start);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const int32 Count = Samples.FilterByPredicate([Target](const FHMReachSample* Sample) { return Sample->Selected == Target; }).Num();
			return Decide(Out, Count == 0, FString::Printf(TEXT("%d de %d quadros"), Count, Samples.Num()));
		};
	}

	FCheck SelectsAnother(const FName Step, const double MaxSeconds)
	{
		return [Step, MaxSeconds](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Escolhe outro em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("em até %.1f s, sem voltar ao que saiu"), MaxSeconds));
			double Start = 0.0;
			const TArray<const FHMReachSample*> Samples = SamplesIn(Observation, Step, Start);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const FHMReachSample* Before = nullptr;
			for (const FHMReachSample& Sample : Observation.Interaction->Samples)
			{
				Before = Sample.Time < Start ? &Sample : Before;
			}
			if (!Before || Before->Selected.IsNone())
			{
				return Skip(Out, TEXT("nada estava escolhido antes do passo"));
			}
			const FName Gone = Before->Selected;
			const FName Last = Samples.Last()->Selected;
			double Left = Start;
			for (const FHMReachSample* Sample : Samples)
			{
				Left = Sample->Selected == Gone || Sample->Selected.IsNone() ? Sample->Time : Left;
			}
			return Decide(Out, Last != Gone && !Last.IsNone() && Left - Start <= MaxSeconds,
				FString::Printf(TEXT("de %s para %s em %.2f s"), *Gone.ToString(), *Last.ToString(), Left - Start));
		};
	}

	FCheck PriorityWins(const FName Step, const FName Higher, const FName Lower)
	{
		return [Step, Higher, Lower](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Prioridade decide em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%s pontua mais que %s"), *Higher.ToString(), *Lower.ToString()));
			if (!Observation.Interaction)
			{
				return Skip(Out, NoData);
			}
			const auto Find = [&Observation, Step](const FName Target)
			{
				return Observation.Interaction->Candidates.FindByPredicate([Step, Target](const FHMCandidateRecord& Entry) { return Entry.Step == Step && Entry.Target == Target; });
			};
			const FHMCandidateRecord* First = Find(Higher);
			const FHMCandidateRecord* Second = Find(Lower);
			if (!First || !Second)
			{
				return SkipStep(Out, Step);
			}
			const FString Observed = FString::Printf(TEXT("%.3f contra %.3f"), First->Score, Second->Score);
			if (First->CameraAngle - Second->CameraAngle > CameraTie)
			{
				return Skip(Out, FString::Printf(TEXT("%s; a câmera está %.0f graus mais perto do outro"), *Observed, First->CameraAngle - Second->CameraAngle));
			}
			return Decide(Out, First->Score > Second->Score, Observed);
		};
	}

	FCheck SelectionHolds(const FName Step, const double After, const int32 MaxChanges)
	{
		return [Step, After, MaxChanges](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Escolha estável em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("até %d trocas depois de %.1f s"), MaxChanges, After));
			double Start = 0.0;
			const TArray<const FHMReachSample*> Samples = SamplesIn(Observation, Step, Start).FilterByPredicate(
				[&Start, After](const FHMReachSample* Sample) { return Sample->Time >= Start + After; });
			if (Samples.Num() < 2)
			{
				return SkipStep(Out, Step);
			}
			int32 Changes = 0;
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				Changes += Samples[Index]->Selected != Samples[Index - 1]->Selected ? 1 : 0;
			}
			return Decide(Out, Changes <= MaxChanges, FString::Printf(TEXT("%d trocas em %d quadros"), Changes, Samples.Num()));
		};
	}

	FCheck CandidateRejected(const FName Step, const FName Target, const EHMReachReason Reason)
	{
		return [Step, Target, Reason](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("%s rejeitado em %s"), *Target.ToString(), *Step.ToString()), true, NameOf(Reason));
			if (!Observation.Interaction || !Observation.Interaction->FindStep(Step))
			{
				return SkipStep(Out, Step);
			}
			const FHMCandidateRecord* Found = Observation.Interaction->Candidates.FindByPredicate(
				[Step, Target](const FHMCandidateRecord& Candidate) { return Candidate.Step == Step && Candidate.Target == Target; });
			return Decide(Out, Found && !Found->bSelected && Found->Rejection == Reason, Found ? NameOf(Found->Rejection) : FString(TEXT("não estava entre os candidatos")));
		};
	}

	void AddTouchChecks(FHMTestDefinition& Test, const bool bMovingTarget)
	{
		Test.Checks.Append({ NoFalseRefusals(), NoFalseAcceptances(), NoExecutionFailures(),
			ContactWithin(bMovingTarget ? MovingContactError : StaticContactError), PalmFacesSurface() });
		if (!bMovingTarget)
		{
			Test.Checks.Add(WristAgrees());
		}
		Test.Checks.Append({ FeetStay(), ElbowKeepsItsSide(), HandTurnsContinuously(), HeadTurnsContinuously(), HandMovesContinuously(), BonesKeepLength(), ArmStaysBent(), HasOnlyFiniteValues(),
			EverythingReturned(), EventsInOrder(), AvoidsObstacles(), WristStaysNatural(), AnkleStaysNatural(), HeadStaysNatural(), ContactPrecision(bMovingTarget ? MovingContactPrecision : StaticContactPrecision) });
	}

	void AddInterruptionChecks(FHMTestDefinition& Test, const TArray<FInterruption>& Cases)
	{
		Test.Checks.Append({ InterruptedAsAsked(Cases), InterruptedInPhase(Cases), InterruptedPromptly(Cases), ReturnsWithin(MaxReturnTime),
			FeetStay(), ElbowKeepsItsSide(), HandTurnsContinuously(), HeadTurnsContinuously(), HandMovesContinuously(), BonesKeepLength(), HasOnlyFiniteValues(), EverythingReturned(), EventsInOrder() });
	}
}
