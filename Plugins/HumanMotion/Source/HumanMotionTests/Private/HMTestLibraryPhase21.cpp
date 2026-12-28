// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMTestLibrary.h"

#include "Input/HMInputProfile.h"
#include "Telemetry/HMStatistics.h"
#include "Telemetry/HMTelemetryTypes.h"

/*
 * Definições HM_051 a HM_086: viradas em todas as transições de marcha, microdeslocamentos, transições sem teste e o que faltava em
 * escadas e rampas.
 *
 * Os rótulos das viradas são lidos por Tools/HumanMotion/hm_pivots.py: lado (R ou L), ângulo com três dígitos, uma letra se o mesmo
 * ângulo se repete, e a fase. "R045_In" é o trecho antes da virada, "R045_Out" o último dela.
 */
namespace HumanMotion::TestLibraryPhase21Private
{
	using namespace HumanMotion::Checks;
	using namespace HumanMotion::TestLibraryPrivate;
	using HumanMotion::TestLibraryPhase2Private::EndsAtSpeed;
	using HumanMotion::TestLibraryPhase2Private::EndsHeading;
	using HumanMotion::TestLibraryPhase2Private::HoldsPosition;
	using HumanMotion::TestLibraryPhase2Private::KeepsMoving;
	using HumanMotion::TestLibraryPhase2Private::PelvisMovesSmoothly;
	using HumanMotion::TestLibraryPhase2Private::RestsAtHeight;
	using HumanMotion::TestLibraryPhase2Private::WithInput;
	using HumanMotion::TestLibraryPhase2Private::WithTurn;
	using FCheck = FHMTestDefinition::FCheck;

	/** Metas da seção 8 da especificação, por apoio, dentro das viradas. cm. São metas, não o que o personagem original alcança. */
	constexpr double MaxTurnDragMean = 3.0;
	constexpr double MaxTurnDragP95 = 6.0;
	constexpr double MaxTurnDragWorst = 10.0;

	/** Até esta altura a sola ainda parece raspar no chão; acima, é um passo curto. cm. */
	constexpr double ScrapeHeight = 2.0;

	/** Abaixo disto o personagem está parado para quem olha. cm/s. */
	constexpr double StalledSpeed = 20.0;
	constexpr double RestSpeed = 5.0;

	/** Passos seguidos, do início de First ao fim de Last. */
	struct FStepSpan
	{
		FName First;
		FName Last;
	};

	/** Uma mudança de direção. Direções em graus, relativas ao marcador. */
	struct FTurn
	{
		FName In;
		/** Primeiro passo com a direção nova. */
		FName Change;
		/** Último passo. No início dele a direção final já está toda pedida. */
		FName Out;
		/** Direção pedida ao mudar. Só difere da final quando a mudança é desfeita. */
		double Asked = 0.0;
		double Final = 0.0;
		/** Tamanho da virada, sem sinal. */
		double Size = 0.0;
	};

	/** Uma parada: o movimento de Move acaba quando Rest começa. */
	struct FStop
	{
		FName Move;
		FStepSpan Rest;
	};

	/** Um deslocamento preciso e a pausa depois dele. */
	struct FPreciseTrip
	{
		FName Move;
		FName Rest;
		FVector2D Offset = FVector2D::ZeroVector;
		double Yaw = 0.0;
	};

	// --- Leitura ---

	FSampleList SamplesIn(const FHMTestObservation& Observation, const FStepSpan& Span)
	{
		double Start = 0.0;
		double End = 0.0;
		double Unused = 0.0;
		if (!Observation.FindStep(Span.First, Start, Unused) || !Observation.FindStep(Span.Last, Unused, End))
		{
			return FSampleList();
		}
		return ValidSamples(Observation).FilterByPredicate([Start, End](const FHMFrameSample* Sample) { return Sample->Time >= Start && Sample->Time < End; });
	}

	/** Instante em que a entrada do passo foi aplicada. Só para passos que se sabe terem acontecido. */
	double StartOf(const FHMTestObservation& Observation, FName Step)
	{
		double Start = 0.0;
		double End = 0.0;
		Observation.FindStep(Step, Start, End);
		return Start;
	}

	/** Última amostra antes do passo: o estado que ele encontrou. */
	const FHMFrameSample* SampleBefore(const FHMTestObservation& Observation, FName Step)
	{
		double Start = 0.0;
		double End = 0.0;
		const FHMFrameSample* Found = nullptr;
		if (Observation.FindStep(Step, Start, End))
		{
			for (const FHMFrameSample* Sample : ValidSamples(Observation))
			{
				if (Sample->Time > Start)
				{
					break;
				}
				Found = Sample;
			}
		}
		return Found;
	}

	double HeadingError(const FHMFrameSample& Sample, double WorldYaw)
	{
		return FMath::Abs(FRotator::NormalizeAxis(Sample.Velocity.Rotation().Yaw - WorldYaw));
	}

	/** Tempo, contado de Start, até a primeira amostra a partir da qual nenhuma satisfaz Pending. */
	double TimeUntilOver(const FSampleList& Samples, double Start, TFunctionRef<bool(const FHMFrameSample&)> Pending)
	{
		double Last = Start;
		for (const FHMFrameSample* Sample : Samples)
		{
			Last = Pending(*Sample) ? Sample->Time + Sample->DeltaTime : Last;
		}
		return FMath::Max(Last - Start, 0.0);
	}

	/**
	 * Arrasto de cada apoio dentro da janela, em cm. Do apoio que já estava aberto só conta o que se arrastou depois do começo dela:
	 * o resto é da passada anterior à virada.
	 *
	 * OutScraped recebe a parte feita com a sola rente ao chão. A curva de contato continua em 1 quando a trava desiste e o pé dá um passo
	 * curto para se recompor: o total o conta como arrasto, e esta parte não.
	 */
	void AppendDrag(const FSampleList& Samples, FHMFootFrame FHMFrameSample::* Foot, TArray<double>& OutDrag, TArray<double>& OutScraped)
	{
		// Um toque de dois ou três quadros sem arrasto não é um apoio, e só baixaria a média. Com arrasto, conta.
		constexpr double MinStanceSeconds = 0.05;
		constexpr double MinBriefDrag = 0.5;

		bool bOpen = false;
		double PathAtStart = 0.0;
		double TimeAtStart = 0.0;
		double Path = 0.0;
		double Time = 0.0;
		double Raised = 0.0;
		const auto Close = [&]()
		{
			if (bOpen && (Time - TimeAtStart >= MinStanceSeconds || Path - PathAtStart >= MinBriefDrag))
			{
				OutDrag.Add(Path - PathAtStart);
				OutScraped.Add(FMath::Max(Path - PathAtStart - Raised, 0.0));
			}
			bOpen = false;
		};
		for (int32 Index = 0; Index < Samples.Num(); ++Index)
		{
			const FHMFootSlideSample& Slide = (Samples[Index]->*Foot).Slide;
			if (bOpen && (!Slide.bHasStance || Slide.StanceTime <= Time))
			{
				Close();
			}
			if (!Slide.bHasStance)
			{
				continue;
			}
			if (!bOpen)
			{
				bOpen = true;
				PathAtStart = Index == 0 ? Slide.StancePath : 0.0;
				TimeAtStart = Index == 0 ? Slide.StanceTime : 0.0;
				Path = PathAtStart;
				Raised = 0.0;
			}
			Raised += Slide.bHasSoleHeight && Slide.SoleHeight > ScrapeHeight ? Slide.StancePath - Path : 0.0;
			Path = Slide.StancePath;
			Time = Slide.StanceTime;
		}
		Close();
	}

	FString JoinFailures(const TArray<FString>& Failures)
	{
		return Failures.IsEmpty() ? FString() : FString::Printf(TEXT("; fora: %s"), *FString::Join(Failures, TEXT(", ")));
	}

	// --- Verificações das viradas ---

	/** Condição do teste: a virada só diz algo sobre a marcha From se o personagem já estava nela. */
	FCheck EntersAtPace(const TArray<FTurn>& Turns, EGait Gait)
	{
		return [Turns, Reference = ForwardSpeed(Gait)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double Tolerance = 0.1;
			const double Declared = Reference(Observation.Input);
			const FHMCheckResult Out = MakeCheck(TEXT("Velocidade ao começar cada virada"), true, FString::Printf(TEXT("%.0f ± %.0f%% cm/s"), Declared, Tolerance * 100.0));
			if (Declared <= 0.0)
			{
				return Skip(Out, TEXT("a velocidade da marcha não é declarada"));
			}
			double Slowest = TNumericLimits<double>::Max();
			double Fastest = 0.0;
			TArray<FString> Failures;
			for (const FTurn& Turn : Turns)
			{
				const FHMFrameSample* Sample = SampleBefore(Observation, Turn.Change);
				if (!Sample)
				{
					return SkipStep(Out, Turn.In);
				}
				Slowest = FMath::Min(Slowest, Sample->HorizontalSpeed);
				Fastest = FMath::Max(Fastest, Sample->HorizontalSpeed);
				if (FMath::Abs(Sample->HorizontalSpeed - Declared) > Tolerance * Declared)
				{
					Failures.Add(FString::Printf(TEXT("%s %.0f"), *Turn.In.ToString(), Sample->HorizontalSpeed));
				}
			}
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("%.0f a %.0f cm/s%s"), Slowest, Fastest, *JoinFailures(Failures)));
		};
	}

	/** A velocidade começa a mudar no sentido da virada. Acelerar na direção antiga não conta como resposta. */
	FCheck AnswersTurns(const TArray<FTurn>& Turns)
	{
		return [Turns](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MaxSeconds = 0.15;
			constexpr double MinChange = 10.0;
			const FHMCheckResult Out = MakeCheck(TEXT("Resposta a cada virada"), true,
				FString::Printf(TEXT("ao menos %.0f cm/s no sentido da virada em até %.2f s"), MinChange, MaxSeconds));
			double Worst = 0.0;
			TArray<FString> Failures;
			for (const FTurn& Turn : Turns)
			{
				const FSampleList Samples = SamplesIn(Observation, { Turn.Change, Turn.Out });
				const FHMFrameSample* Before = SampleBefore(Observation, Turn.Change);
				if (Samples.IsEmpty() || !Before)
				{
					return SkipStep(Out, Turn.Change);
				}
				const double Marker = MarkerYaw(ValidSamples(Observation));
				// Parado não há direção antiga: a resposta é sair na direção pedida.
				const FVector Old = Before->HorizontalSpeed > StalledSpeed ? Before->Velocity.GetSafeNormal2D() : FVector::ZeroVector;
				const FVector Sense = (FRotator(0.0, Marker + Turn.Asked, 0.0).Vector() - Old).GetSafeNormal2D();
				const FHMFrameSample* const* Answer = Samples.FindByPredicate([&](const FHMFrameSample* Sample)
				{
					return FVector::DotProduct(Sample->Velocity - Before->Velocity, Sense) >= MinChange;
				});
				const double Seconds = Answer ? (*Answer)->Time - StartOf(Observation, Turn.Change) : TNumericLimits<double>::Max();
				if (Seconds > MaxSeconds)
				{
					Failures.Add(Answer ? FString::Printf(TEXT("%s %.2f s"), *Turn.Change.ToString(), Seconds) : FString::Printf(TEXT("%s sem resposta"), *Turn.Change.ToString()));
				}
				Worst = Answer ? FMath::Max(Worst, Seconds) : Worst;
			}
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("a mais lenta em %.3f s%s"), Worst, *JoinFailures(Failures)));
		};
	}

	/**
	 * Tempo até a direção do movimento ficar, para não sair mais, dentro da tolerância. O limite cresce com o ângulo e é cerca do dobro do
	 * que a fase 2 mediu no perfil mais lento (0,42 s em 90 graus e 0,52 s em 135, no Realistic): acusa quem não vira, não quem tem inércia.
	 */
	FCheck ReachesHeadings(const TArray<FTurn>& Turns)
	{
		return [Turns](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double Tolerance = 15.0;
			constexpr double BaseSeconds = 0.35;
			constexpr double SecondsPerDegree = 0.0045;
			const FHMCheckResult Out = MakeCheck(TEXT("Chega à direção pedida em cada virada"), true,
				FString::Printf(TEXT("erro de até %.0f graus em até %.2f s mais %.2f s a cada 90 graus"), Tolerance, BaseSeconds, 90.0 * SecondsPerDegree));
			double Worst = 0.0;
			FName Slowest;
			TArray<FString> Failures;
			for (const FTurn& Turn : Turns)
			{
				const FSampleList Samples = Observation.SamplesInStep(Turn.Out);
				if (Samples.IsEmpty())
				{
					return SkipStep(Out, Turn.Out);
				}
				const double Target = MarkerYaw(ValidSamples(Observation)) + Turn.Final;
				const double Seconds = TimeUntilOver(Samples, StartOf(Observation, Turn.Out), [Target](const FHMFrameSample& Sample)
				{
					return Sample.HorizontalSpeed < StalledSpeed || HeadingError(Sample, Target) > Tolerance;
				});
				if (Seconds >= Worst)
				{
					Worst = Seconds;
					Slowest = Turn.Out;
				}
				if (Seconds > BaseSeconds + SecondsPerDegree * Turn.Size)
				{
					Failures.Add(FString::Printf(TEXT("%s %.2f s"), *Turn.Out.ToString(), Seconds));
				}
			}
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("a mais lenta em %.2f s (%s)%s"), Worst, *Slowest.ToString(), *JoinFailures(Failures)));
		};
	}

	/**
	 * Uma inversão passa pela velocidade zero; ficar nela é travar. Até 60 graus não há motivo para passar por ela.
	 * Com bFromRest a virada parte do repouso e só vale o tempo para sair dele.
	 */
	FCheck DoesNotStall(const TArray<FTurn>& Turns, bool bFromRest)
	{
		return [Turns, bFromRest](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MaxSeconds = 0.25;
			constexpr double GentleTurn = 60.0;
			const FHMCheckResult Out = MakeCheck(TEXT("Não trava ao virar"), true, bFromRest
				? FString::Printf(TEXT("até %.2f s abaixo de %.0f cm/s"), MaxSeconds, StalledSpeed)
				: FString::Printf(TEXT("até %.2f s abaixo de %.0f cm/s, e nunca em viradas de até %.0f graus"), MaxSeconds, StalledSpeed, GentleTurn));
			double Longest = 0.0;
			double Slowest = TNumericLimits<double>::Max();
			TArray<FString> Failures;
			for (const FTurn& Turn : Turns)
			{
				const FSampleList Samples = SamplesIn(Observation, { bFromRest ? Turn.Out : Turn.Change, Turn.Out });
				if (Samples.IsEmpty())
				{
					return SkipStep(Out, Turn.Out);
				}
				double Stalled = 0.0;
				double Least = TNumericLimits<double>::Max();
				for (const FHMFrameSample* Sample : Samples)
				{
					Stalled += Sample->HorizontalSpeed < StalledSpeed ? Sample->DeltaTime : 0.0;
					Least = FMath::Min(Least, Sample->HorizontalSpeed);
				}
				Longest = FMath::Max(Longest, Stalled);
				const bool bGentle = !bFromRest && Turn.Size <= GentleTurn;
				Slowest = bGentle ? FMath::Min(Slowest, Least) : Slowest;
				if (Stalled > MaxSeconds || (bGentle && Stalled > 0.0))
				{
					Failures.Add(FString::Printf(TEXT("%s %.2f s"), *Turn.Change.ToString(), Stalled));
				}
			}
			const FString Gentle = Slowest < TNumericLimits<double>::Max() ? FString::Printf(TEXT(", mínimo de %.0f cm/s nas viradas pequenas"), Slowest) : FString();
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("até %.2f s parado%s%s"), Longest, *Gentle, *JoinFailures(Failures)));
		};
	}

	/** Em que fase da passada (0 a 1, do toque do pé esquerdo ao seguinte) a entrada foi solta. Vazio sem dois toques antes. */
	TOptional<double> StridePhase(const FHMTestObservation& Observation, const FStop& Stop)
	{
		const FSampleList Samples = Observation.SamplesInStep(Stop.Move);
		TArray<double> Touches;
		for (int32 Index = 1; Index < Samples.Num(); ++Index)
		{
			if (Samples[Index]->FootLeft.Slide.bInContact && !Samples[Index - 1]->FootLeft.Slide.bInContact)
			{
				Touches.Add(Samples[Index]->Time);
			}
		}
		if (Touches.Num() < 2)
		{
			return TOptional<double>();
		}
		const double Cycle = Touches.Last() - Touches.Last(1);
		return FMath::Frac((Samples.Last()->Time - Touches.Last()) / Cycle);
	}

	/** Para de vez depois de cada trecho. As fases da passada em que a entrada foi solta são relatadas, não julgadas. */
	FCheck StopsEachTime(const TArray<FStop>& Stops, double MaxSeconds)
	{
		return [Stops, MaxSeconds](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr int32 NumBins = 8;
			const FHMCheckResult Out = MakeCheck(TEXT("Cada parada"), true, FString::Printf(TEXT("abaixo de %.0f cm/s em até %.1f s, sem voltar a andar"), RestSpeed, MaxSeconds));
			TArray<double> Times;
			TArray<double> Distances;
			TArray<FString> Failures;
			TSet<int32> Bins;
			int32 NumPhases = 0;
			for (const FStop& Stop : Stops)
			{
				const FSampleList Samples = SamplesIn(Observation, Stop.Rest);
				const FHMFrameSample* Before = SampleBefore(Observation, Stop.Rest.First);
				if (Samples.IsEmpty() || !Before)
				{
					return SkipStep(Out, Stop.Rest.First);
				}
				const double Seconds = TimeUntilOver(Samples, StartOf(Observation, Stop.Rest.First), [](const FHMFrameSample& Sample) { return Sample.HorizontalSpeed > RestSpeed; });
				Times.Add(Seconds);
				Distances.Add(FVector::Dist2D(Samples.Last()->ActorLocation, Before->ActorLocation));
				if (Seconds > MaxSeconds)
				{
					Failures.Add(FString::Printf(TEXT("%s %.2f s"), *Stop.Rest.First.ToString(), Seconds));
				}
				if (const TOptional<double> Phase = StridePhase(Observation, Stop))
				{
					Bins.Add(FMath::Min(FMath::FloorToInt32(*Phase * NumBins), NumBins - 1));
					++NumPhases;
				}
			}
			const FString Phases = NumPhases > 0 ? FString::Printf(TEXT(", %d oitavos da passada em %d paradas medidas"), Bins.Num(), NumPhases) : FString(TEXT(", fase da passada indisponível"));
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("%.2f a %.2f s, %.0f a %.0f cm%s%s"), FMath::Min(Times), FMath::Max(Times),
				FMath::Min(Distances), FMath::Max(Distances), *Phases, *JoinFailures(Failures)));
		};
	}

	// --- Qualidade ---

	enum class EDragMeasure : uint8
	{
		Mean,
		P95,
		Worst,
		/** Só o que foi feito com a sola rente ao chão. Complementa as três, que continuam contando tudo. */
		ScrapedP95
	};

	/** Arrasto por apoio dentro das janelas, dos dois pés juntos. */
	FCheck DragInWindows(const TArray<FStepSpan>& Windows, EDragMeasure Measure)
	{
		return [Windows, Measure](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const bool bScraped = Measure == EDragMeasure::ScrapedP95;
			const double Limit = Measure == EDragMeasure::Mean ? MaxTurnDragMean : Measure == EDragMeasure::Worst ? MaxTurnDragWorst : MaxTurnDragP95;
			const FName Metric = Measure == EDragMeasure::Mean ? TEXT("WindowDragMean") : Measure == EDragMeasure::P95 ? TEXT("WindowDragP95")
				: Measure == EDragMeasure::Worst ? TEXT("WindowDragMax") : TEXT("WindowScrapeP95");
			const TCHAR* Name = Measure == EDragMeasure::Mean ? TEXT("média") : Measure == EDragMeasure::P95 ? TEXT("p95")
				: Measure == EDragMeasure::Worst ? TEXT("pior caso") : TEXT("p95 com a sola no chão");
			FHMCheckResult Out = MakeQualityCheck(FString::Printf(TEXT("Arrasto por apoio nas mudanças, %s"), Name), Metric, FString::Printf(TEXT("até %.0f cm"), Limit));
			TArray<double> Total;
			TArray<double> Scraped;
			const TArray<double>& Drag = bScraped ? Scraped : Total;
			FName WorstWindow;
			double Worst = -1.0;
			for (const FStepSpan& Window : Windows)
			{
				const FSampleList Samples = SamplesIn(Observation, Window);
				if (Samples.IsEmpty())
				{
					return SkipStep(Out, Window.First);
				}
				const int32 First = Drag.Num();
				AppendDrag(Samples, &FHMFrameSample::FootLeft, Total, Scraped);
				AppendDrag(Samples, &FHMFrameSample::FootRight, Total, Scraped);
				for (int32 Index = First; Index < Drag.Num(); ++Index)
				{
					if (Drag[Index] > Worst)
					{
						Worst = Drag[Index];
						WorstWindow = Window.First;
					}
				}
			}
			if (Drag.IsEmpty())
			{
				return Skip(Out, TEXT("nenhum apoio medido"));
			}
			const FHMDistribution All = HumanMotion::Statistics::Summarize(Drag);
			Out.Value = Measure == EDragMeasure::Mean ? All.Mean : Measure == EDragMeasure::Worst ? All.Max : All.P95;
			return Decide(Out, Out.Value <= Limit, FString::Printf(TEXT("%.1f cm (n=%d, pior em %s)"), Out.Value, All.NumSamples, *WorstWindow.ToString()));
		};
	}

	void AddDragChecks(FHMTestDefinition& Test, const TArray<FStepSpan>& Windows)
	{
		Test.Checks.Append({ DragInWindows(Windows, EDragMeasure::Mean), DragInWindows(Windows, EDragMeasure::P95), DragInWindows(Windows, EDragMeasure::Worst),
			DragInWindows(Windows, EDragMeasure::ScrapedP95) });
	}

	// --- Verificações dos deslocamentos precisos ---

	struct FTripResult
	{
		double Error = 0.0;
		double YawError = 0.0;
		/** Do pedido até a cápsula parar onde ficou, a menos de 1 cm e 1 grau. */
		double Seconds = 0.0;
		/** Caminho andado além da reta até o ponto. */
		double Detour = 0.0;
		/** Quanto passou do ponto, na direção em que ia. */
		double Overshoot = 0.0;
	};

	/** Compara onde o personagem parou com o ponto pedido, contado de onde o passo o encontrou. Vazio se faltam amostras. */
	TOptional<FTripResult> MeasureTrip(const FHMTestObservation& Observation, const FPreciseTrip& Trip)
	{
		const FHMFrameSample* Before = SampleBefore(Observation, Trip.Move);
		const FSampleList Samples = SamplesIn(Observation, { Trip.Move, Trip.Rest });
		double Start = 0.0;
		double End = 0.0;
		if (!Before || Samples.IsEmpty() || !Observation.FindStep(Trip.Move, Start, End))
		{
			return TOptional<FTripResult>();
		}
		const double Yaw = Before->ActorRotation.Yaw;
		const FVector Offset = FRotator(0.0, Yaw, 0.0).RotateVector(FVector(Trip.Offset, 0.0));
		const FVector Direction = Offset.GetSafeNormal2D();
		const FVector Target = Before->ActorLocation + Offset;

		FTripResult Out;
		Out.Error = FVector::Dist2D(Samples.Last()->ActorLocation, Target);
		Out.YawError = FMath::Abs(FRotator::NormalizeAxis(Samples.Last()->ActorRotation.Yaw - Yaw - Trip.Yaw));
		FVector Previous = Before->ActorLocation;
		double Path = 0.0;
		for (const FHMFrameSample* Sample : Samples)
		{
			Path += FVector::Dist2D(Sample->ActorLocation, Previous);
			Previous = Sample->ActorLocation;
			Out.Overshoot = FMath::Max(Out.Overshoot, FVector::DotProduct(Sample->ActorLocation - Target, Direction));
			if (FVector::Dist2D(Sample->ActorLocation, Samples.Last()->ActorLocation) > 1.0
				|| FMath::Abs(FRotator::NormalizeAxis(Sample->ActorRotation.Yaw - Samples.Last()->ActorRotation.Yaw)) > 1.0)
			{
				Out.Seconds = Sample->Time - Start;
			}
		}
		Out.Detour = Path - FVector::Dist2D(Samples.Last()->ActorLocation, Before->ActorLocation);
		return Out;
	}

	/**
	 * Chega ao ponto com o que a postura absorve (FHMApproachSettings::PosturalDistance). Um pedido menor que isso pode ser atendido sem
	 * que a cápsula ande, como a especificação permite.
	 */
	FCheck ReachesPoints(const TArray<FPreciseTrip>& Trips)
	{
		return [Trips](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MaxError = 7.0;
			constexpr double MaxYawError = 5.0;
			const FHMCheckResult Out = MakeCheck(TEXT("Chega a cada ponto"), true, FString::Printf(TEXT("a até %.0f cm e %.0f graus, no fim da pausa"), MaxError, MaxYawError));
			double Error = 0.0;
			double YawError = 0.0;
			double Seconds = 0.0;
			TArray<FString> Failures;
			for (const FPreciseTrip& Trip : Trips)
			{
				const TOptional<FTripResult> Result = MeasureTrip(Observation, Trip);
				if (!Result)
				{
					return SkipStep(Out, Trip.Move);
				}
				Error = FMath::Max(Error, Result->Error);
				YawError = FMath::Max(YawError, Result->YawError);
				Seconds = FMath::Max(Seconds, Result->Seconds);
				if (Result->Error > MaxError || Result->YawError > MaxYawError)
				{
					Failures.Add(FString::Printf(TEXT("%s %.1f cm e %.1f graus"), *Trip.Move.ToString(), Result->Error, Result->YawError));
				}
			}
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("pior erro de %.1f cm e %.1f graus, o mais demorado em %.2f s%s"), Error, YawError, Seconds, *JoinFailures(Failures)));
		};
	}

	/** Vai ao ponto e fica: não passa dele para voltar, nem anda em volta. */
	FCheck DoesNotOscillate(const TArray<FPreciseTrip>& Trips)
	{
		return [Trips](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MaxOvershoot = 3.0;
			constexpr double MaxDetour = 8.0;
			const FHMCheckResult Out = MakeCheck(TEXT("Sem oscilar em volta do ponto"), true,
				FString::Printf(TEXT("passa até %.0f cm do ponto e anda até %.0f cm além da reta"), MaxOvershoot, MaxDetour));
			double Overshoot = 0.0;
			double Detour = 0.0;
			TArray<FString> Failures;
			for (const FPreciseTrip& Trip : Trips)
			{
				const TOptional<FTripResult> Result = MeasureTrip(Observation, Trip);
				if (!Result)
				{
					return SkipStep(Out, Trip.Move);
				}
				Overshoot = FMath::Max(Overshoot, Result->Overshoot);
				Detour = FMath::Max(Detour, Result->Detour);
				if (Result->Overshoot > MaxOvershoot || Result->Detour > MaxDetour)
				{
					Failures.Add(FString::Printf(TEXT("%s %.1f e %.1f cm"), *Trip.Move.ToString(), Result->Overshoot, Result->Detour));
				}
			}
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("%.1f cm além do ponto, %.1f cm além da reta%s"), Overshoot, Detour, *JoinFailures(Failures)));
		};
	}

	/** Precisão dos deslocamentos que exigem andar. A tolerância do pedido é de 1,5 cm; o meio centímetro a mais é o da medida. */
	FCheck PlacesPrecisely(const TArray<FPreciseTrip>& Trips)
	{
		return [Trips](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double PosturalDistance = 7.0;
			constexpr double MaxError = 2.0;
			FHMCheckResult Out = MakeQualityCheck(TEXT("Precisão da posição"), TEXT("MoveToError"), FString::Printf(TEXT("até %.0f cm nos pontos a mais de %.0f cm"), MaxError, PosturalDistance));
			FName Worst;
			for (const FPreciseTrip& Trip : Trips)
			{
				const TOptional<FTripResult> Result = MeasureTrip(Observation, Trip);
				if (Trip.Offset.Size() > PosturalDistance && Result && Result->Error >= Out.Value)
				{
					Out.Value = Result->Error;
					Worst = Trip.Move;
				}
			}
			return Worst.IsNone() ? Skip(Out, TEXT("nenhum deslocamento medido")) : Decide(Out, Out.Value <= MaxError, FString::Printf(TEXT("%.1f cm (%s)"), Out.Value, *Worst.ToString()));
		};
	}

	/** Todo toque, por mais curto, tira o personagem do lugar, e ele volta a parar antes do seguinte. */
	FCheck AnswersShortTaps(const TArray<FStop>& Taps)
	{
		return [Taps](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MinPeak = 10.0;
			const FHMCheckResult Out = MakeCheck(TEXT("Resposta a cada toque curto"), true,
				FString::Printf(TEXT("pico de ao menos %.0f cm/s e até %.0f cm/s no fim da pausa"), MinPeak, RestSpeed));
			TArray<FString> Failures;
			TArray<FString> Distances;
			for (const FStop& Tap : Taps)
			{
				const FSampleList Samples = SamplesIn(Observation, { Tap.Move, Tap.Rest.Last });
				if (Samples.IsEmpty())
				{
					return SkipStep(Out, Tap.Move);
				}
				double Peak = 0.0;
				for (const FHMFrameSample* Sample : Samples)
				{
					Peak = FMath::Max(Peak, Sample->HorizontalSpeed);
				}
				Distances.Add(FString::Printf(TEXT("%.0f"), FVector::Dist2D(Samples.Last()->ActorLocation, Samples[0]->ActorLocation)));
				if (Peak < MinPeak || Samples.Last()->HorizontalSpeed > RestSpeed)
				{
					Failures.Add(FString::Printf(TEXT("%s pico %.0f, fim %.0f cm/s"), *Tap.Move.ToString(), Peak, Samples.Last()->HorizontalSpeed));
				}
			}
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("avanços de %s cm%s"), *FString::Join(Distances, TEXT(" ")), *JoinFailures(Failures)));
		};
	}

	/**
	 * Quanto falta para a malha se alinhar à câmera no fim do passo. A cápsula acompanha a câmera na hora; quem vira no lugar é o corpo. A
	 * tolerância é a de BodyYaw.
	 */
	FCheck BodyFacesCamera(const TArray<TPair<FName, double>>& Rests)
	{
		return [Rests](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MaxError = 15.0;
			FHMCheckResult Out = MakeQualityCheck(TEXT("Corpo alinhado à câmera depois de parar"), TEXT("RestYawError"), FString::Printf(TEXT("até %.0f graus"), MaxError));
			TArray<FString> Failures;
			for (const TPair<FName, double>& Rest : Rests)
			{
				const FSampleList Samples = Observation.SamplesInStep(Rest.Key);
				if (Samples.IsEmpty() || !Samples.Last()->Has(EHMDataField::Root))
				{
					return SkipStep(Out, Rest.Key);
				}
				const double Error = FMath::Abs(FRotator::NormalizeAxis(Samples.Last()->RootYaw - MarkerYaw(ValidSamples(Observation)) - Rest.Value));
				Out.Value = FMath::Max(Out.Value, Error);
				if (Error > MaxError)
				{
					Failures.Add(FString::Printf(TEXT("%s %.0f"), *Rest.Key.ToString(), Error));
				}
			}
			return Decide(Out, Failures.IsEmpty(), FString::Printf(TEXT("pior erro de %.0f graus%s"), Out.Value, *JoinFailures(Failures)));
		};
	}

	/** Nunca mais rápido que uma fração da velocidade declarada: a alavanca pela metade não pode virar caminhada cheia. */
	FCheck StaysSlow(FName From, FName To, TFunction<float(const UHMInputProfile&)> Reference, double MaxFraction)
	{
		return [From, To, Reference = MoveTemp(Reference), MaxFraction](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const double Declared = Reference(Observation.Input);
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Devagar entre %s e %s"), *From.ToString(), *To.ToString()), true,
				FString::Printf(TEXT("mediana de até %.0f cm/s"), Declared * MaxFraction));
			const FSampleList Samples = SamplesIn(Observation, { From, To });
			if (Samples.IsEmpty() || Declared <= 0.0)
			{
				return Skip(Out, TEXT("sem amostras, ou a velocidade da marcha não é declarada"));
			}
			const double Speed = MedianOf(Samples, [](const FHMFrameSample& Sample) { return Sample.HorizontalSpeed; });
			return Decide(Out, Speed <= Declared * MaxFraction, FString::Printf(TEXT("%.0f cm/s"), Speed));
		};
	}

	// --- Construção das viradas ---

	/**
	 * Ordem das 18 viradas, a mesma em todas as transições, para que elas se comparem com a mesma história antes de cada ângulo. Alterna
	 * lado e tamanho, e foi escolhida por busca para o percurso se dobrar sobre si: cabe num quadrado de 2 vezes o comprimento de um trecho.
	 */
	constexpr int32 TurnOrder[] = { -120, 15, -180, 45, -150, 60, -135, -60, 30, 180, -90, 135, -15, 150, -45, 90, 120, -30 };

	/**
	 * Com 180 exatos os dois lados são o mesmo vetor, e o lado seria decidido pelo arredondamento. Um grau a menos define o lado; o empate
	 * exato fica com HM_062, como também com HM_011 e HM_035.
	 */
	constexpr double HalfTurn = 179.0;

	/** Monta os passos na direção corrente e registra cada virada. */
	class FTurnScript
	{
	public:
		TArray<FHMTestStep> Steps;
		TArray<FTurn> Turns;

		/** Prepara os rótulos de uma virada de Angle graus nominais. Variant distingue repetições do mesmo ângulo e lado. */
		void Begin(int32 Angle, const TCHAR* Variant = TEXT(""))
		{
			Prefix = FString::Printf(TEXT("%s%03d%s"), Angle > 0 ? TEXT("R") : TEXT("L"), FMath::Abs(Angle), Variant);
			Degrees = FMath::Abs(Angle) == 180 ? FMath::Sign(Angle) * HalfTurn : static_cast<double>(Angle);
			FirstStep = Steps.Num();
			bTurned = false;
		}

		/** Entrada na direção corrente. */
		void Go(const TCHAR* Phase, float Duration, EGait Gait) { Steps.Add(Move(*Label(Phase), Duration, FRotator::NormalizeAxis(Heading - Control), Gait)); }
		/** A alavanca vai de uma deflexão a outra sem mudar de direção. */
		void Fade(const TCHAR* Phase, float Duration, EGait Gait, double Start, double End)
		{
			Go(Phase, Duration, Gait);
			Steps.Last().InputScale = FVector2D(Start, End);
		}
		/** A direção pedida gira aos poucos. Quem gira é a câmera: a alavanca de um passo é fixa em relação a ela, e o pedido no mundo é o mesmo. */
		void Sweep(const TCHAR* Phase, double DegreesPerSecond, EGait Gait)
		{
			Go(Phase, static_cast<float>(FMath::Abs(Degrees) / DegreesPerSecond), Gait);
			Steps.Last().ControlYawRate = static_cast<float>(FMath::Sign(Degrees) * DegreesPerSecond);
			Control += Degrees;
			Turn();
		}
		void Release(const TCHAR* Phase, float Duration, EGait Gait) { Steps.Add(StopFrom(*Label(Phase), Duration, Gait)); }

		/** Fraction = -1 desfaz a virada. */
		void Turn(double Fraction = 1.0)
		{
			Heading = FRotator::NormalizeAxis(Heading + Fraction * Degrees);
			Asked = bTurned ? Asked : Heading;
			bTurned = true;
		}

		/** A primeira fase é a de antes da virada; a última, a que a conclui. */
		void End()
		{
			Turns.Add({ Steps[FirstStep].Label, Steps[FirstStep + 1].Label, Steps.Last().Label, Asked, Heading, FMath::Abs(Degrees) });
		}

		/** Direção pedida, em relação ao marcador. */
		double Heading = 0.0;

	private:
		FString Label(const TCHAR* Phase) const { return Prefix + TEXT("_") + Phase; }

		FString Prefix;
		double Degrees = 0.0;
		double Control = 0.0;
		double Asked = 0.0;
		int32 FirstStep = 0;
		bool bTurned = false;
	};

	TArray<FStepSpan> WindowsOf(const TArray<FTurn>& Turns)
	{
		TArray<FStepSpan> Out;
		for (const FTurn& Turn : Turns)
		{
			Out.Add({ Turn.Change, Turn.Out });
		}
		return Out;
	}

	/**
	 * Começo do percurso na área livre da zona de viradas, a partir de Pivot.Start. Com ele, HM_051 a HM_060 passam a 4,8 m ou mais de
	 * qualquer sólido, pela simulação do percurso nas velocidades dos três perfis, 585 e 700 cm/s de sprint incluídas.
	 */
	const FVector TurnGroundOffset(600.0, 2500.0, 0.0);

	/**
	 * As 18 viradas de uma transição. AddTurn recebe o roteiro já preparado por Begin e acrescenta as fases. RunUp é o primeiro trecho,
	 * mais longo porque parte do repouso.
	 */
	FHMTestDefinition TurnTest(const TCHAR* Id, const TCHAR* Title, const TCHAR* Description, const TCHAR* Expected, EGait StartGait, float RunUp,
		TFunctionRef<void(FTurnScript&)> AddTurn, TArray<FTurn>& OutTurns)
	{
		FHMTestDefinition Test = Define(Id, Title, TEXT("Pivot.Start"), false, Description, Expected);
		Test.StartOffset = FTransform(TurnGroundOffset);
		FTurnScript Script;
		Script.Steps.Add(StopFrom(TEXT("Idle"), 0.5f, StartGait));
		if (RunUp > 0.0f)
		{
			Script.Steps.Add(Move(TEXT("Start"), RunUp, 0.0, StartGait));
		}
		for (const int32 Angle : TurnOrder)
		{
			Script.Begin(Angle);
			AddTurn(Script);
			Script.End();
		}
		const FHMTestStep& Last = Script.Steps.Last();
		Script.Steps.Add(StopFrom(TEXT("Stop"), 1.0f, Last.bWalk ? EGait::Walk : EGait::Run));
		Test.Steps = MoveTemp(Script.Steps);
		OutTurns = MoveTemp(Script.Turns);
		return Test;
	}

	/** As mesmas viradas, com a resposta contada do passo final: até ele a entrada está solta ou voltando ao centro. */
	TArray<FTurn> AnsweredAt(const TArray<FTurn>& Turns, int32 StepsFromOut, const TArray<FHMTestStep>& Steps)
	{
		TArray<FTurn> Out = Turns;
		for (FTurn& Turn : Out)
		{
			const int32 Last = Steps.IndexOfByPredicate([&Turn](const FHMTestStep& Step) { return Step.Label == Turn.Out; });
			Turn.Change = Steps[Last - StepsFromOut].Label;
		}
		return Out;
	}

	/** Todas as verificações de uma virada em movimento. Answers: as viradas com o passo em que a resposta é esperada. */
	void FinishTurnTest(TArray<FHMTestDefinition>& Tests, FHMTestDefinition&& Test, const TArray<FTurn>& Turns, const TArray<FTurn>& Answers, bool bFromRest, EGait From, EGait To)
	{
		Test.Requires = CapabilityOf(From) | CapabilityOf(To);
		Test.Checks = { EntersAtPace(Turns, From), AnswersTurns(Answers), ReachesHeadings(Turns), DoesNotStall(Turns, bFromRest),
			EndsAtSpeed(Turns.Last().Out, ForwardSpeed(To), 0.9, 1.1), BecomesAirborne(false), StopsAtEnd() };
		AddCommonChecks(Test);
		AddDragChecks(Test, WindowsOf(Turns));
		Tests.Add(MoveTemp(Test));
	}

	/** Virada direta entre duas marchas: um trecho em From, outro em To. */
	void AddGaitTurnTest(TArray<FHMTestDefinition>& Tests, const TCHAR* Id, const TCHAR* Title, const TCHAR* Description, EGait From, float In, EGait To, float Out)
	{
		TArray<FTurn> Turns;
		FHMTestDefinition Test = TurnTest(Id, Title, Description, TEXT("Responde na hora, assume cada direção sem travar e sem arrastar os pés, e chega à marcha pedida."),
			From, 1.0f, [From, In, To, Out](FTurnScript& Script)
			{
				Script.Go(TEXT("In"), In, From);
				Script.Turn();
				Script.Go(TEXT("Out"), Out, To);
			}, Turns);
		FinishTurnTest(Tests, MoveTemp(Test), Turns, Turns, false, From, To);
	}

	/** HM_051 a HM_059. Dezoito viradas cada: 15, 30, 45, 60, 90, 120, 135, 150 e 180 graus para os dois lados. */
	void AddTransitionTurnTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			TArray<FTurn> Turns;
			FHMTestDefinition Test = TurnTest(TEXT("HM_051"), TEXT("Saída do repouso em outra direção, andando"),
				TEXT("Do repouso, sai andando em cada ângulo em relação ao corpo, e para."),
				TEXT("Sai na hora na direção pedida, girando o corpo sem arrastar os pés."), EGait::Walk, 0.0f, [](FTurnScript& Script)
				{
					Script.Release(TEXT("In"), 1.3f, EGait::Walk);
					Script.Turn();
					Script.Go(TEXT("Out"), 1.7f, EGait::Walk);
				}, Turns);
			TArray<FStop> Stops;
			for (int32 Index = 1; Index < Turns.Num(); ++Index)
			{
				Stops.Add({ Turns[Index - 1].Out, { Turns[Index].In, Turns[Index].In } });
			}
			Test.Requires = EHMTestCapability::Walk;
			Test.Checks = { StopsEachTime(Stops, 0.8), AnswersTurns(Turns), ReachesHeadings(Turns), DoesNotStall(Turns, true),
				EndsAtSpeed(Turns.Last().Out, ForwardSpeed(EGait::Walk), 0.9, 1.1), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, WindowsOf(Turns));
			Tests.Add(MoveTemp(Test));
		}
		AddGaitTurnTest(Tests, TEXT("HM_052"), TEXT("Viradas andando"), TEXT("Andando, muda para cada ângulo e segue andando."), EGait::Walk, 1.3f, EGait::Walk, 1.7f);
		AddGaitTurnTest(Tests, TEXT("HM_053"), TEXT("Viradas de andar para correr"), TEXT("Andando, muda para cada ângulo já correndo."), EGait::Walk, 1.5f, EGait::Run, 1.6f);
		AddGaitTurnTest(Tests, TEXT("HM_054"), TEXT("Viradas de correr para andar"), TEXT("Correndo, muda para cada ângulo já andando."), EGait::Run, 1.4f, EGait::Walk, 1.7f);
		AddGaitTurnTest(Tests, TEXT("HM_055"), TEXT("Viradas correndo"), TEXT("Correndo, muda para cada ângulo e segue correndo."), EGait::Run, 1.2f, EGait::Run, 1.7f);
		AddGaitTurnTest(Tests, TEXT("HM_056"), TEXT("Viradas de sprint para andar"), TEXT("Em sprint, muda para cada ângulo já andando."), EGait::Sprint, 1.5f, EGait::Walk, 1.8f);
		{
			TArray<FTurn> Turns;
			FHMTestDefinition Test = TurnTest(TEXT("HM_057"), TEXT("Parada de sprint com mudança de direção"),
				TEXT("Em sprint, pede cada ângulo por dois décimos de segundo e solta a entrada."),
				TEXT("Começa a virar, freia e para de vez, sem arrastar os pés."), EGait::Run, 0.0f, [](FTurnScript& Script)
				{
					Script.Go(TEXT("In"), 1.8f, EGait::Sprint);
					Script.Turn();
					Script.Go(TEXT("Cut"), 0.2f, EGait::Sprint);
					Script.Release(TEXT("Out"), 1.3f, EGait::Sprint);
				}, Turns);
			TArray<FStop> Stops;
			for (const FTurn& Turn : Turns)
			{
				Stops.Add({ Turn.In, { Turn.Out, Turn.Out } });
			}
			Test.Requires = EHMTestCapability::Sprint;
			Test.Checks = { EntersAtPace(Turns, EGait::Sprint), AnswersTurns(Turns), StopsEachTime(Stops, 1.2), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, WindowsOf(Turns));
			Tests.Add(MoveTemp(Test));
		}
		{
			TArray<FTurn> Turns;
			FHMTestDefinition Test = TurnTest(TEXT("HM_058"), TEXT("Parada seguida de nova direção"),
				TEXT("Correndo, solta a entrada por 0,35 s e volta a correr em cada ângulo, com a parada ainda em curso ou recém-terminada."),
				TEXT("Abandona a parada na hora e sai na direção nova, sem travar e sem arrastar os pés."), EGait::Run, 1.0f, [](FTurnScript& Script)
				{
					Script.Go(TEXT("In"), 1.2f, EGait::Run);
					Script.Release(TEXT("Stop"), 0.35f, EGait::Run);
					Script.Turn();
					Script.Go(TEXT("Out"), 1.5f, EGait::Run);
				}, Turns);
			// Entre In e Out a entrada está solta: a resposta que interessa é a de Out.
			const TArray<FTurn> Answers = AnsweredAt(Turns, 0, Test.Steps);
			FinishTurnTest(Tests, MoveTemp(Test), Turns, Answers, true, EGait::Run, EGait::Run);
		}
		{
			// Cada par é percorrido no sentido contrário ao do anterior: In começa com uma inversão, fora da janela medida.
			TArray<FTurn> Turns;
			FHMTestDefinition Test = TurnTest(TEXT("HM_059"), TEXT("Entrada desfeita logo em seguida"),
				TEXT("Correndo, pede cada ângulo por 0,4 s e volta de repente à direção anterior."),
				TEXT("Responde às duas mudanças e retoma a direção anterior, sem travar e sem arrastar os pés."), EGait::Run, 0.0f, [](FTurnScript& Script)
				{
					Script.Heading = Script.Turns.IsEmpty() ? 0.0 : FRotator::NormalizeAxis(Script.Heading + 180.0);
					Script.Go(TEXT("In"), 1.7f, EGait::Run);
					Script.Turn();
					Script.Go(TEXT("Flick"), 0.4f, EGait::Run);
					Script.Turn(-1.0);
					Script.Go(TEXT("Out"), 1.1f, EGait::Run);
				}, Turns);
			FinishTurnTest(Tests, MoveTemp(Test), Turns, Turns, false, EGait::Run, EGait::Run);
		}
	}

	/** HM_060 a HM_062: alavanca que muda aos poucos e mudanças mais rápidas do que o corpo consegue acompanhar. */
	void AddStickTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			TArray<FTurn> Turns;
			FHMTestDefinition Test = TurnTest(TEXT("HM_060"), TEXT("Viradas com a alavanca passando pelo centro"),
				TEXT("Correndo, a alavanca volta ao centro em 0,15 s e sai para cada ângulo em 0,25 s, como a de um controle."),
				TEXT("Vira sem travar no meio e sem arrastar os pés, como na mudança instantânea."), EGait::Run, 1.0f, [](FTurnScript& Script)
				{
					Script.Go(TEXT("In"), 1.2f, EGait::Run);
					Script.Fade(TEXT("Down"), 0.15f, EGait::Run, 1.0, 0.0);
					Script.Turn();
					Script.Fade(TEXT("Up"), 0.25f, EGait::Run, 0.0, 1.0);
					Script.Go(TEXT("Out"), 1.5f, EGait::Run);
				}, Turns);
			const TArray<FTurn> Answers = AnsweredAt(Turns, 1, Test.Steps);
			FinishTurnTest(Tests, MoveTemp(Test), Turns, Answers, true, EGait::Run, EGait::Run);
		}
		{
			struct FSweep
			{
				int32 Angle;
				double Rate;
				const TCHAR* Variant;
			};
			constexpr FSweep Sweeps[] = { { 90, 90.0, TEXT("a") }, { 180, 180.0, TEXT("b") }, { -90, 360.0, TEXT("c") }, { -180, 90.0, TEXT("a") },
				{ 90, 180.0, TEXT("b") }, { 180, 360.0, TEXT("c") }, { -90, 90.0, TEXT("a") }, { -180, 180.0, TEXT("b") },
				{ 90, 360.0, TEXT("c") }, { 180, 90.0, TEXT("a") }, { -90, 180.0, TEXT("b") }, { -180, 360.0, TEXT("c") } };
			FHMTestDefinition Test = Define(TEXT("HM_061"), TEXT("Direção que gira aos poucos"), TEXT("Pivot.Start"), false,
				TEXT("Correndo, a direção pedida gira 90 e 180 graus para os dois lados, a 90 (a), 180 (b) e 360 (c) graus por segundo."),
				TEXT("Acompanha o giro em curva, sem parar e sem arrastar os pés."));
			Test.StartOffset = FTransform(FVector(1100.0, -350.0, 0.0));
			FTurnScript Script;
			Script.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Start"), 1.0f) };
			for (const FSweep& Sweep : Sweeps)
			{
				Script.Begin(Sweep.Angle, Sweep.Variant);
				Script.Go(TEXT("In"), 1.0f, EGait::Run);
				Script.Sweep(TEXT("Sweep"), Sweep.Rate, EGait::Run);
				Script.Go(TEXT("Out"), 1.0f, EGait::Run);
				Script.End();
			}
			Script.Steps.Add(Wait(TEXT("Stop"), 1.0f));
			Test.Steps = MoveTemp(Script.Steps);
			// Sem AnswersTurns: uma direção que gira devagar não tem um instante de mudança.
			Test.Checks = { EntersAtPace(Script.Turns, EGait::Run), ReachesHeadings(Script.Turns), DoesNotStall(Script.Turns, false), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, WindowsOf(Script.Turns));
			Tests.Add(MoveTemp(Test));
		}
		{
			// Aqui a inversão é de 180 graus exatos, o empate entre os dois lados que o teclado produz.
			struct FTrain
			{
				const TCHAR* Name;
				double Angle;
				float Interval;
			};
			constexpr FTrain Trains[] = { { TEXT("Half500"), 180.0, 0.5f }, { TEXT("Side500"), 90.0, 0.5f }, { TEXT("Half300"), 180.0, 0.3f }, { TEXT("Side300"), 90.0, 0.3f },
				{ TEXT("Half200"), 180.0, 0.2f }, { TEXT("Side200"), 90.0, 0.2f }, { TEXT("Half100"), 180.0, 0.1f }, { TEXT("Side100"), 90.0, 0.1f } };
			constexpr int32 NumChanges = 6;
			FHMTestDefinition Test = Define(TEXT("HM_062"), TEXT("Mudanças rápidas e repetidas"), TEXT("Pivot.Start"), false,
				TEXT("Correndo, a entrada alterna seis vezes entre a direção de avanço e a oposta (Half) ou a da direita (Side), a cada 0,5, 0,3, 0,2 e 0,1 s."),
				TEXT("Continua controlável: retoma o avanço depois de cada sequência, sem travar e sem arrastar os pés."));
			Test.StartOffset = FTransform(FVector(1200.0, 2500.0, 0.0));
			TArray<FTurn> Turns;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f) };
			// Uma sequência vai e a seguinte volta: In começa com uma inversão, fora da janela medida.
			double Ahead = 0.0;
			for (const FTrain& Train : Trains)
			{
				const FString Name = Train.Name;
				Test.Steps.Add(Move(*(Name + TEXT("_In")), 1.7f, Ahead));
				for (int32 Change = 0; Change < NumChanges; ++Change)
				{
					Test.Steps.Add(Move(*FString::Printf(TEXT("%s_%d"), *Name, Change + 1), Train.Interval, Change % 2 == 0 ? Ahead + Train.Angle : Ahead));
				}
				Test.Steps.Add(Move(*(Name + TEXT("_Out")), 1.2f, Ahead));
				Turns.Add({ *(Name + TEXT("_In")), *(Name + TEXT("_1")), *(Name + TEXT("_Out")), Ahead + Train.Angle, Ahead, Train.Angle });
				Ahead = 180.0 - Ahead;
			}
			Test.Steps.Add(Wait(TEXT("Stop"), 1.0f));
			Test.Checks = { EntersAtPace(Turns, EGait::Run), AnswersTurns(Turns), ReachesHeadings(Turns), EndsAtSpeed(TEXT("Half100_Out"), ForwardSpeed(EGait::Run), 0.9, 1.1),
				EndsAtSpeed(TEXT("Side100_Out"), ForwardSpeed(EGait::Run), 0.9, 1.1), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, WindowsOf(Turns));
			Tests.Add(MoveTemp(Test));
		}
	}

	// --- Microdeslocamentos ---

	/** Distâncias da seção 9 da especificação. cm. */
	constexpr int32 ShortDistances[] = { 5, 10, 20, 30, 50, 75, 100, 150 };

	/**
	 * Duração do passo de um deslocamento: quem chega antes espera parado. Folga de 1,5 s sobre uma caminhada de 60 cm/s e o giro na
	 * velocidade que FHMPreciseMoveRequest permite. Acima de StepDistance o corpo vira para o caminho e, no fim, para a orientação pedida.
	 */
	float DeadlineOf(const FPreciseTrip& Trip)
	{
		constexpr double StepDistance = 60.0;
		constexpr double YawRate = 180.0;
		const double Distance = Trip.Offset.Size();
		const double Path = Distance > StepDistance ? FMath::RadiansToDegrees(FMath::Atan2(Trip.Offset.Y, Trip.Offset.X)) : 0.0;
		const double Turning = FMath::Abs(Path) + FMath::Abs(FRotator::NormalizeAxis(Trip.Yaw - Path));
		return static_cast<float>(1.5 + Distance / 60.0 + Turning / YawRate);
	}

	/** Uma sequência de deslocamentos precisos, cada um seguido de uma pausa em que o personagem tem de ficar onde chegou. */
	void AddPreciseTest(TArray<FHMTestDefinition>& Tests, const TCHAR* Id, const TCHAR* Title, const TCHAR* Description, TConstArrayView<FPreciseTrip> Requests)
	{
		FHMTestDefinition Test = Define(Id, Title, TEXT("Pivot.Start"), false, Description,
			TEXT("Chega a cada ponto e fica nele, sem passar, sem voltar e sem arrastar os pés. Abaixo de 7 cm a postura pode absorver a diferença."));
		Test.Requires = EHMTestCapability::LocomotionProfile;
		Test.Steps = { Wait(TEXT("Idle"), 1.0f) };
		TArray<FPreciseTrip> Trips;
		TArray<FStepSpan> Windows;
		for (const FPreciseTrip& Request : Requests)
		{
			FPreciseTrip Trip = Request;
			Trip.Move = *(Request.Move.ToString() + TEXT("_To"));
			Trip.Rest = *(Request.Move.ToString() + TEXT("_Rest"));
			FHMTestStep Step = Wait(*Trip.Move.ToString(), DeadlineOf(Trip));
			Step.bMoveTo = true;
			Step.MoveOffset = Trip.Offset;
			Step.MoveYaw = static_cast<float>(Trip.Yaw);
			Test.Steps.Add(Step);
			Test.Steps.Add(Wait(*Trip.Rest.ToString(), 0.8f));
			Trips.Add(Trip);
			Windows.Add({ Trip.Move, Trip.Rest });
		}
		Test.Checks = { ReachesPoints(Trips), DoesNotOscillate(Trips), PlacesPrecisely(Trips), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
		AddCommonChecks(Test);
		AddDragChecks(Test, Windows);
		Tests.Add(MoveTemp(Test));
	}

	/** Ida e volta por cada distância. Sign = 1 na ida. */
	TArray<FPreciseTrip> BackAndForth(const TCHAR* GoName, const TCHAR* ReturnName, const FVector2D& Axis)
	{
		TArray<FPreciseTrip> Out;
		for (const int32 Distance : ShortDistances)
		{
			Out.Add({ *FString::Printf(TEXT("%s%03d"), GoName, Distance), NAME_None, Axis * Distance, 0.0 });
			Out.Add({ *FString::Printf(TEXT("%s%03d"), ReturnName, Distance), NAME_None, Axis * -Distance, 0.0 });
		}
		return Out;
	}

	/** HM_063 a HM_066. */
	void AddShortMoveTests(TArray<FHMTestDefinition>& Tests)
	{
		AddPreciseTest(Tests, TEXT("HM_063"), TEXT("Microdeslocamentos à frente e atrás"),
			TEXT("Vai e volta 5, 10, 20, 30, 50, 75, 100 e 150 cm, sem mudar a orientação."), BackAndForth(TEXT("Ahead"), TEXT("Back"), FVector2D(1.0, 0.0)));
		AddPreciseTest(Tests, TEXT("HM_064"), TEXT("Microdeslocamentos laterais"),
			TEXT("Vai à direita e volta 5, 10, 20, 30, 50, 75, 100 e 150 cm, sem mudar a orientação."), BackAndForth(TEXT("Right"), TEXT("Left"), FVector2D(0.0, 1.0)));
		{
			const FPreciseTrip Trips[] = {
				{ TEXT("Turn015"), NAME_None, FVector2D::ZeroVector, 15.0 }, { TEXT("Turn045"), NAME_None, FVector2D::ZeroVector, -45.0 },
				{ TEXT("Turn090"), NAME_None, FVector2D::ZeroVector, 90.0 }, { TEXT("Turn179"), NAME_None, FVector2D::ZeroVector, -HalfTurn },
				{ TEXT("Near"), NAME_None, FVector2D(20.0, 15.0), 30.0 }, { TEXT("Beside"), NAME_None, FVector2D(0.0, -50.0), -90.0 },
				{ TEXT("Diagonal"), NAME_None, FVector2D(50.0, 50.0), 45.0 }, { TEXT("Behind"), NAME_None, FVector2D(-75.0, 20.0), 135.0 },
				{ TEXT("Far"), NAME_None, FVector2D(140.0, -50.0), -90.0 }, { TEXT("FarBehind"), NAME_None, FVector2D(-150.0, 0.0), HalfTurn } };
			AddPreciseTest(Tests, TEXT("HM_065"), TEXT("Microdeslocamentos com orientação final"),
				TEXT("Vira no lugar 15, 45, 90 e 179 graus, e depois anda até pontos à frente, ao lado e atrás terminando em outra orientação."), Trips);
		}
		{
			struct FTapDirection
			{
				const TCHAR* Name;
				double Heading;
			};
			constexpr int32 Milliseconds[] = { 50, 100, 150, 200, 250, 300 };
			constexpr int32 TurnedMilliseconds[] = { 100, 200 };
			constexpr FTapDirection TurnedDirections[] = { { TEXT("Right"), 90.0 }, { TEXT("Back"), 180.0 }, { TEXT("Left"), -90.0 }, { TEXT("Ahead"), 0.0 } };
			FHMTestDefinition Test = Define(TEXT("HM_066"), TEXT("Toques curtos"), TEXT("Pivot.Start"), false,
				TEXT("Toques de 0,05 a 0,3 s à frente, correndo e andando, e depois de 0,1 e 0,2 s para os quatro lados, com um segundo de pausa."),
				TEXT("Cada toque desloca o personagem um pouco, e ele para por completo antes do seguinte."));
			Test.Requires = EHMTestCapability::Walk;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f) };
			TArray<FStop> Taps;
			const auto AddTap = [&Test, &Taps](const FString& Name, int32 Duration, double Heading, EGait Gait)
			{
				const FString Rest = Name + TEXT("_Rest");
				Test.Steps.Add(Move(*Name, 0.001f * static_cast<float>(Duration), Heading, Gait));
				Test.Steps.Add(StopFrom(*Rest, 1.0f, Gait));
				Taps.Add({ *Name, { *Rest, *Rest } });
			};
			for (const EGait Gait : { EGait::Run, EGait::Walk })
			{
				const TCHAR* GaitName = Gait == EGait::Run ? TEXT("Run") : TEXT("Walk");
				for (const int32 Duration : Milliseconds)
				{
					AddTap(FString::Printf(TEXT("%s%03d"), GaitName, Duration), Duration, 0.0, Gait);
				}
				for (const int32 Duration : TurnedMilliseconds)
				{
					for (const FTapDirection& Direction : TurnedDirections)
					{
						AddTap(FString::Printf(TEXT("%s%s%03d"), GaitName, Direction.Name, Duration), Duration, Direction.Heading, Gait);
					}
				}
			}
			Test.Checks = { AnswersShortTaps(Taps), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	// --- Transições sem teste ---

	/** HM_067 a HM_071: marcha em curva, sprint cancelado, círculos, oito e zigue-zague curtos. */
	void AddPathTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			struct FArc
			{
				const TCHAR* Name;
				EGait Gait;
				float Duration;
			};
			constexpr FArc Arcs[] = { { TEXT("Walk1"), EGait::Walk, 2.5f }, { TEXT("Run1"), EGait::Run, 2.0f }, { TEXT("Sprint"), EGait::Sprint, 2.5f },
				{ TEXT("Run2"), EGait::Run, 2.0f }, { TEXT("Walk2"), EGait::Walk, 2.5f } };
			FHMTestDefinition Test = Define(TEXT("HM_067"), TEXT("Mudanças de marcha em curva"), TEXT("Pivot.Start"), false,
				TEXT("Anda, corre, faz sprint, corre e anda numa curva à direita de 45 graus por segundo, e repete à esquerda a 70."),
				TEXT("Muda de marcha sem sair da curva e sem perder o passo."));
			Test.StartOffset = FTransform(FVector(1000.0, 700.0, 0.0));
			Test.Requires = EHMTestCapability::Walk | EHMTestCapability::Sprint;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk) };
			TArray<FStepSpan> Windows;
			for (const float Rate : { 45.0f, -70.0f })
			{
				const TCHAR* Side = Rate > 0.0f ? TEXT("Right") : TEXT("Left");
				for (const FArc& Arc : Arcs)
				{
					const FName Label = *FString::Printf(TEXT("%s%s"), Side, Arc.Name);
					Test.Steps.Add(WithTurn(Move(*Label.ToString(), Arc.Duration, 0.0, Arc.Gait), Rate));
					Test.Checks.Append({ EndsAtSpeed(Label, ForwardSpeed(Arc.Gait), 0.9, 1.1), TurnsThrough(Label, Rate * Arc.Duration, 50.0) });
					Windows.Add({ Label, Label });
				}
			}
			Test.Steps.Add(StopFrom(TEXT("Stop"), 1.0f, EGait::Walk));
			Test.Checks.Append({ KeepsMoving(TEXT("RightRun1"), TEXT("Stop"), 100.0), BecomesAirborne(false), StopsAtEnd() });
			AddCommonChecks(Test);
			AddDragChecks(Test, Windows);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança até 57 m dos 89 m livres.
			FHMTestDefinition Test = Define(TEXT("HM_068"), TEXT("Cancelamento de sprint"), TEXT("Track.Start"), false,
				TEXT("Sprint solto para a corrida e para a caminhada, em velocidade plena e meio segundo depois de começar."),
				TEXT("Desce à marcha pedida sem parar, sem desviar e sem tropeço."));
			Test.Requires = EHMTestCapability::Walk | EHMTestCapability::Sprint;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Sprint1"), 2.0f, 0.0, EGait::Sprint), Move(TEXT("Run1"), 1.3f),
				Move(TEXT("Brief1"), 0.5f, 0.0, EGait::Sprint), Move(TEXT("Run2"), 1.3f), Move(TEXT("Sprint2"), 2.0f, 0.0, EGait::Sprint),
				Move(TEXT("Walk1"), 2.0f, 0.0, EGait::Walk), Move(TEXT("Brief2"), 0.5f, 0.0, EGait::Sprint), Move(TEXT("Walk2"), 2.0f, 0.0, EGait::Walk),
				StopFrom(TEXT("Stop"), 1.0f, EGait::Walk) };
			Test.Checks = { EndsAtSpeed(TEXT("Sprint1"), ForwardSpeed(EGait::Sprint), 0.9, 1.1), EndsAtSpeed(TEXT("Run1"), ForwardSpeed(EGait::Run), 0.9, 1.1),
				EndsAtSpeed(TEXT("Run2"), ForwardSpeed(EGait::Run), 0.9, 1.1), EndsAtSpeed(TEXT("Walk1"), ForwardSpeed(EGait::Walk), 0.9, 1.1),
				EndsAtSpeed(TEXT("Walk2"), ForwardSpeed(EGait::Walk), 0.9, 1.1), KeepsMoving(TEXT("Run1"), TEXT("Stop"), 100.0),
				TravelHeading(TEXT("Walk1"), 0.0), TravelHeading(TEXT("Walk2"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, { { TEXT("Run1"), TEXT("Run1") }, { TEXT("Run2"), TEXT("Run2") }, { TEXT("Walk1"), TEXT("Walk1") }, { TEXT("Walk2"), TEXT("Walk2") } });
			Tests.Add(MoveTemp(Test));
		}
		{
			// Raios de cerca de 95 cm andando e 160 cm correndo, nas velocidades do original.
			FHMTestDefinition Test = Define(TEXT("HM_069"), TEXT("Círculos pequenos"), TEXT("Circle.Start"), false,
				TEXT("Duas voltas para cada lado andando, a 120 graus por segundo, e correndo, a 180."),
				TEXT("Fecha os círculos sem parar e sem arrastar os pés."));
			Test.Requires = EHMTestCapability::Walk;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), WithTurn(Move(TEXT("WalkRight"), 6.0f, 0.0, EGait::Walk), 120.0f),
				WithTurn(Move(TEXT("WalkLeft"), 6.0f, 0.0, EGait::Walk), -120.0f), MoveTurning(TEXT("RunRight"), 4.0f, 180.0f), MoveTurning(TEXT("RunLeft"), 4.0f, -180.0f),
				Wait(TEXT("Stop"), 1.0f) };
			// A velocidade segue o pedido com atraso, e a cada troca de lado ele muda de sinal: o giro medido perde até o dobro do atraso.
			Test.Checks = { TurnsThrough(TEXT("WalkRight"), 720.0, 90.0), TurnsThrough(TEXT("WalkLeft"), -720.0, 90.0),
				TurnsThrough(TEXT("RunRight"), 720.0, 90.0), TurnsThrough(TEXT("RunLeft"), -720.0, 90.0), KeepsMoving(TEXT("WalkLeft"), TEXT("Stop"), 60.0),
				BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, { { TEXT("WalkRight"), TEXT("RunLeft") } });
			Tests.Add(MoveTemp(Test));
		}
		{
			FHMTestDefinition Test = Define(TEXT("HM_070"), TEXT("Oito pequeno"), TEXT("Circle.Start"), false,
				TEXT("Dois oitos andando, a 120 graus por segundo, e dois correndo, a 180, sem reta entre as voltas."),
				TEXT("Troca o lado da curva sem parar e sem arrastar os pés."));
			Test.Requires = EHMTestCapability::Walk;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk) };
			for (const EGait Gait : { EGait::Walk, EGait::Run })
			{
				const float Rate = Gait == EGait::Walk ? 120.0f : 180.0f;
				for (int32 Loop = 0; Loop < 4; ++Loop)
				{
					const float Side = Loop % 2 == 0 ? 1.0f : -1.0f;
					const FName Label = *FString::Printf(TEXT("%s%s%d"), Gait == EGait::Walk ? TEXT("Walk") : TEXT("Run"), Side > 0.0f ? TEXT("Right") : TEXT("Left"), Loop / 2 + 1);
					Test.Steps.Add(WithTurn(Move(*Label.ToString(), 360.0f / Rate, 0.0, Gait), Side * Rate));
					Test.Checks.Add(TurnsThrough(Label, Side * 360.0, 90.0));
				}
			}
			Test.Steps.Add(Wait(TEXT("Stop"), 1.0f));
			Test.Checks.Append({ KeepsMoving(TEXT("WalkLeft1"), TEXT("Stop"), 60.0), BecomesAirborne(false), StopsAtEnd() });
			AddCommonChecks(Test);
			AddDragChecks(Test, { { TEXT("WalkRight1"), TEXT("RunLeft2") } });
			Tests.Add(MoveTemp(Test));
		}
		{
			struct FZigzag
			{
				const TCHAR* Name;
				EGait Gait;
				double Angle;
				float Interval;
			};
			// Avança até 62 m dos 89 m livres, afastando-se até 3 m para os lados.
			constexpr FZigzag Runs[] = { { TEXT("Walk"), EGait::Walk, 45.0, 0.7f }, { TEXT("Run"), EGait::Run, 45.0, 0.6f }, { TEXT("Sprint"), EGait::Sprint, 30.0, 0.6f } };
			constexpr int32 NumChanges = 6;
			FHMTestDefinition Test = Define(TEXT("HM_071"), TEXT("Zigue-zague curto em cada marcha"), TEXT("Track.Start"), false,
				TEXT("Seis mudanças seguidas de um lado ao outro: 45 graus andando e correndo, 30 em sprint, a cada 0,6 ou 0,7 s."),
				TEXT("Assume cada direção antes da mudança seguinte, sem travar e sem arrastar os pés."));
			Test.Requires = EHMTestCapability::Walk | EHMTestCapability::Sprint;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk) };
			TArray<FStepSpan> Windows;
			for (const FZigzag& Run : Runs)
			{
				const FString Name = Run.Name;
				Test.Steps.Add(Move(*(Name + TEXT("_In")), 1.4f, 0.0, Run.Gait));
				for (int32 Change = 0; Change < NumChanges; ++Change)
				{
					const FName Label = *FString::Printf(TEXT("%s_%d"), *Name, Change + 1);
					const double Heading = Change % 2 == 0 ? Run.Angle : -Run.Angle;
					Test.Steps.Add(Move(*Label.ToString(), Run.Interval, Heading, Run.Gait));
					Test.Checks.Add(EndsHeading(Label, Heading, 20.0));
				}
				Windows.Add({ *(Name + TEXT("_1")), *FString::Printf(TEXT("%s_%d"), *Name, NumChanges) });
				Test.Checks.Add(KeepsMoving(Windows.Last().First, Windows.Last().Last, 60.0));
			}
			Test.Steps.Add(Wait(TEXT("Stop"), 1.5f));
			Test.Checks.Append({ BecomesAirborne(false), StopsAtEnd() });
			AddCommonChecks(Test);
			AddDragChecks(Test, Windows);
			Tests.Add(MoveTemp(Test));
		}
	}

	/** HM_072 a HM_075: parar virando, andar devagar olhando em volta e frear em cada fase da passada. */
	void AddRestAndCameraTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			constexpr double Angles[] = { 90.0, -90.0, HalfTurn, -HalfTurn, 45.0, -45.0 };
			constexpr float TurnSeconds = 0.5f;
			FHMTestDefinition Test = Define(TEXT("HM_072"), TEXT("Parada com mudança de orientação"), TEXT("Circle.Start"), true,
				TEXT("Correndo com o corpo voltado para a câmera, solta a entrada enquanto a câmera gira 45, 90 e 179 graus para os dois lados em meio segundo, e espera."),
				TEXT("Para, vira o corpo para a câmera e sai correndo na direção nova."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f) };
			TArray<FStop> Stops;
			TArray<FStepSpan> Windows;
			TArray<TPair<FName, double>> Rests;
			double Control = 0.0;
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Angles); ++Index)
			{
				const FString Run = FString::Printf(TEXT("Run%d"), Index + 1);
				const FString Turn = FString::Printf(TEXT("Turn%d"), Index + 1);
				const FString Rest = FString::Printf(TEXT("Rest%d"), Index + 1);
				Test.Steps.Append({ Move(*Run, 1.4f), WithTurn(Wait(*Turn, TurnSeconds), static_cast<float>(Angles[Index]) / TurnSeconds), Wait(*Rest, 1.5f) });
				Test.Checks.Add(EndsHeading(*Run, Control, 15.0));
				Control = FRotator::NormalizeAxis(Control + Angles[Index]);
				Stops.Add({ *Run, { *Turn, *Rest } });
				Windows.Add({ *Turn, *Rest });
				Rests.Add({ *Rest, Control });
			}
			Test.Checks.Append({ StopsEachTime(Stops, 1.2), BodyFacesCamera(Rests), BecomesAirborne(false), StopsAtEnd() });
			AddCommonChecks(Test);
			AddDragChecks(Test, Windows);
			Tests.Add(MoveTemp(Test));
		}
		{
			/*
			 * Primeiro a alavanca fica à frente e o caminho acompanha a câmera; depois a câmera olha em volta e a alavanca compensa, a cada
			 * quarto de segundo, para o personagem seguir reto. O pedido oscila 7,5 graus em torno da reta.
			 */
			constexpr double Deflection = 0.6;
			constexpr double LookRate = 60.0;
			constexpr float LookSlice = 0.25f;
			constexpr int32 NumLooks = 32;
			FHMTestDefinition Test = Define(TEXT("HM_073"), TEXT("Caminhada lenta com câmera livre"), TEXT("Circle.Start"), false,
				TEXT("Com a alavanca a 60%, anda seguindo a câmera que gira para os dois lados, e depois segue reto enquanto ela olha 120 graus em volta."),
				TEXT("Anda devagar e sem parar, e o giro da câmera não altera o caminho pedido."));
			Test.StartOffset = FTransform(FVector(-900.0, 0.0, 0.0));
			Test.Requires = EHMTestCapability::Walk;
			const auto Slow = [Deflection](const TCHAR* Label, float Duration, double Heading, float Rate)
			{
				return WithTurn(WithInput(Move(Label, Duration, Heading, EGait::Walk), Deflection, Deflection), Rate);
			};
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Slow(TEXT("Ahead"), 2.0f, 0.0, 0.0f), Slow(TEXT("PanRight"), 2.0f, 0.0, 45.0f),
				Slow(TEXT("PanLeft"), 4.0f, 0.0, -45.0f), Slow(TEXT("PanBack"), 2.0f, 0.0, 45.0f), Slow(TEXT("Straight"), 1.0f, 0.0, 0.0f) };
			double Control = 0.0;
			FName LastLook;
			for (int32 Index = 0; Index < NumLooks; ++Index)
			{
				// Um quarto do tempo para a direita, a metade para a esquerda e o último quarto de volta à frente.
				const double Rate = Index < NumLooks / 4 || Index >= NumLooks * 3 / 4 ? LookRate : -LookRate;
				LastLook = *FString::Printf(TEXT("Look%02d"), Index + 1);
				Test.Steps.Add(Slow(*LastLook.ToString(), LookSlice, -(Control + 0.5 * Rate * LookSlice), static_cast<float>(Rate)));
				Control += Rate * LookSlice;
			}
			Test.Steps.Add(StopFrom(TEXT("Stop"), 1.0f, EGait::Walk));
			Test.Checks = { TurnsThrough(TEXT("PanRight"), 90.0, 25.0), TurnsThrough(TEXT("PanLeft"), -180.0, 25.0), TurnsThrough(TEXT("PanBack"), 90.0, 25.0),
				EndsHeading(TEXT("Look08"), 0.0, 20.0), EndsHeading(TEXT("Look24"), 0.0, 20.0), EndsHeading(LastLook, 0.0, 20.0),
				KeepsMoving(TEXT("PanRight"), TEXT("Stop"), 30.0), StaysSlow(TEXT("PanRight"), LastLook, ForwardSpeed(EGait::Walk), 0.85), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		struct FPhaseStops
		{
			const TCHAR* Id;
			const TCHAR* Title;
			EGait Gait;
			float FirstMove;
			/** Um oitavo da passada, pela média das passadas medidas no original e no Realistic: 0,62 e 0,73 s correndo, 0,98 e 1,0 s andando. */
			float Increment;
			double MaxSeconds;
		};
		constexpr int32 NumStops = 8;
		constexpr FPhaseStops Tables[] = { { TEXT("HM_074"), TEXT("Paradas em cada fase da passada, correndo"), EGait::Run, 1.6f, 0.085f, 1.0 },
			{ TEXT("HM_075"), TEXT("Paradas em cada fase da passada, andando"), EGait::Walk, 2.2f, 0.125f, 0.8 } };
		for (const FPhaseStops& Table : Tables)
		{
			// Correndo, avança até 72 m dos 89 m livres.
			FHMTestDefinition Test = Define(Table.Id, Table.Title, TEXT("Track.Start"), false,
				TEXT("Oito arrancadas a partir do repouso, cada uma um oitavo de passada mais longa que a anterior, para soltar a entrada com os pés em outra posição."),
				TEXT("Para em qualquer fase da passada, sem passo a mais e sem arrastar os pés."));
			Test.Requires = CapabilityOf(Table.Gait);
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, Table.Gait) };
			TArray<FStop> Stops;
			TArray<FStepSpan> Windows;
			for (int32 Index = 0; Index < NumStops; ++Index)
			{
				const FString MoveName = FString::Printf(TEXT("Move%d"), Index + 1);
				const FString StopName = FString::Printf(TEXT("Stop%d"), Index + 1);
				Test.Steps.Append({ Move(*MoveName, Table.FirstMove + static_cast<float>(Index) * Table.Increment, 0.0, Table.Gait), StopFrom(*StopName, 1.4f, Table.Gait) });
				Test.Checks.Add(EndsAtSpeed(*MoveName, ForwardSpeed(Table.Gait), 0.9, 1.1));
				Stops.Add({ *MoveName, { *StopName, *StopName } });
				Windows.Add({ *StopName, *StopName });
			}
			Test.Checks.Append({ StopsEachTime(Stops, Table.MaxSeconds), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() });
			AddCommonChecks(Test);
			AddDragChecks(Test, Windows);
			Tests.Add(MoveTemp(Test));
		}
	}

	// --- Escadas e rampas ---

	/**
	 * Um passo cujo comprimento é dado em cm. Só vale com bFixedRoute e bRouteForAll, que o medem pela velocidade do original. O executor
	 * dá ao trecho um quarto a mais do tempo que ele levaria em velocidade plena: um trecho curto, com arrancada ou inversão, acaba antes.
	 */
	FHMTestStep Walkway(const TCHAR* Label, double Distance, double Heading, EGait Gait)
	{
		const double Speed = Gait == EGait::Walk ? 200.0 : Gait == EGait::Sprint ? 700.0 : 500.0;
		return Move(Label, static_cast<float>(Distance / Speed), Heading, Gait);
	}

	FHMTestDefinition DefineRoute(const TCHAR* Id, const TCHAR* Title, const TCHAR* Marker, const FVector& StartOffset, EHMTestCapability Requires, const TCHAR* Description, const TCHAR* Expected)
	{
		FHMTestDefinition Test = Define(Id, Title, Marker, false, Description, Expected);
		Test.StartOffset = FTransform(StartOffset);
		Test.Requires = Requires;
		Test.bFixedRoute = true;
		Test.bRouteForAll = true;
		return Test;
	}

	/**
	 * Velocidade vertical da pelve que ainda é subir ou descer. Andando, o limite de HM_041 e HM_042: nas escadas a fase 2 mediu até
	 * 231 cm/s. Nas outras marchas, sem medida anterior, a esse limite se soma a subida média da escada (18 cm a cada 30) na velocidade do
	 * original. Um degrau vencido num só quadro seriam 1080 cm/s.
	 */
	double MaxPelvisSpeedOf(EGait Gait)
	{
		return Gait == EGait::Walk ? 300.0 : Gait == EGait::Run ? 600.0 : 720.0;
	}

	/** Sobe, para no alto e desce de volta. Up e Down em cm; Height é a do alto. */
	void AddUpAndDownTest(TArray<FHMTestDefinition>& Tests, FHMTestDefinition&& Test, EGait Gait, double Up, double Down, double Height)
	{
		Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, Gait), Walkway(TEXT("Up"), Up, 0.0, Gait), StopFrom(TEXT("Top"), 1.5f, Gait),
			Walkway(TEXT("Down"), Down, 180.0, Gait), StopFrom(TEXT("Stop"), 1.5f, Gait) };
		Test.Checks = { RestsAtHeight(TEXT("Top"), Height - 5.0, Height + 5.0), RestsAtHeight(TEXT("Stop"), -5.0, 5.0), TravelHeading(TEXT("Up"), 0.0),
			TravelHeading(TEXT("Down"), 180.0), PelvisMovesSmoothly(TEXT("Up"), MaxPelvisSpeedOf(Gait)), PelvisMovesSmoothly(TEXT("Down"), MaxPelvisSpeedOf(Gait)),
			StopsEachTime({ { TEXT("Up"), { TEXT("Top"), TEXT("Top") } }, { TEXT("Down"), { TEXT("Stop"), TEXT("Stop") } } }, 1.2), BecomesAirborne(false), StopsAtEnd() };
		AddCommonChecks(Test);
		Tests.Add(MoveTemp(Test));
	}

	/*
	 * Medidas do laboratório, em cm a partir do primeiro degrau ou do pé da rampa, que ficam a 300 do marcador de baixo.
	 * Escadas: oito degraus até 210, patamar até 330, quatro degraus até 420, plataforma até 670; 240 de largura.
	 * Rampas: 800 de comprimento e plataforma até 1100; 1000 de largura na de 15 graus e 350 nas outras.
	 * Distância de frenagem medida: 6 a 24 andando, 51 a 92 correndo, 106 a 255 em sprint.
	 */

	/** HM_076 a HM_080: escada de 18 cm. */
	void AddStairTests(TArray<FHMTestDefinition>& Tests)
	{
		AddUpAndDownTest(Tests, DefineRoute(TEXT("HM_076"), TEXT("Escada correndo"), TEXT("Stairs18.Bottom"), FVector(-200.0, 0.0, 0.0), EHMTestCapability::None,
			TEXT("Sobe os dois lances correndo, para na plataforma, vira e desce correndo até o piso."),
			TEXT("Sobe e desce sem sair do chão, sem tropeço da pelve, e para em pé na plataforma e no piso.")), EGait::Run, 900.0, 820.0, 216.0);
		// Solta a entrada nos últimos degraus: o sprint mais demorado a frear ainda para antes do fim da plataforma.
		AddUpAndDownTest(Tests, DefineRoute(TEXT("HM_077"), TEXT("Escada em sprint"), TEXT("Stairs18.Bottom"), FVector(-1200.0, 0.0, 0.0), EHMTestCapability::Sprint,
			TEXT("Sobe os dois lances em sprint, para na plataforma, vira e desce em sprint até o piso."),
			TEXT("Sobe e desce sem sair do chão, sem tropeço da pelve, e para em pé na plataforma e no piso.")), EGait::Sprint, 1825.0, 1100.0, 216.0);
		{
			FHMTestDefinition Test = DefineRoute(TEXT("HM_078"), TEXT("Paradas no meio da escada"), TEXT("Stairs18.Top"), FVector::ZeroVector, EHMTestCapability::Walk,
				TEXT("Desce andando, para dois segundos e meio no meio do primeiro lance e termina a descida; depois sobe correndo e para no mesmo lance."),
				TEXT("Para no degrau sem escorregar nem descer mais um, e retoma o movimento no mesmo sentido."));
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Walkway(TEXT("Descend"), 450.0, 0.0, EGait::Walk), StopFrom(TEXT("HoldDown"), 2.5f, EGait::Walk),
				Walkway(TEXT("Resume"), 600.0, 0.0, EGait::Walk), StopFrom(TEXT("Floor"), 1.0f, EGait::Walk), Walkway(TEXT("Climb"), 535.0, 180.0, EGait::Run),
				Wait(TEXT("HoldUp"), 2.5f) };
			Test.Checks = { RestsAtHeight(TEXT("HoldDown"), -180.0, -100.0), HoldsPosition(TEXT("HoldDown"), 0.8, 2.0), RestsAtHeight(TEXT("Floor"), -221.0, -211.0),
				RestsAtHeight(TEXT("HoldUp"), -200.0, -70.0), HoldsPosition(TEXT("HoldUp"), 1.0, 2.0), PelvisMovesSmoothly(TEXT("Descend"), MaxPelvisSpeedOf(EGait::Walk)),
				PelvisMovesSmoothly(TEXT("Resume"), MaxPelvisSpeedOf(EGait::Walk)), PelvisMovesSmoothly(TEXT("Climb"), MaxPelvisSpeedOf(EGait::Run)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			FHMTestDefinition Test = DefineRoute(TEXT("HM_079"), TEXT("Meia-volta no meio da escada"), TEXT("Stairs18.Bottom"), FVector::ZeroVector, EHMTestCapability::Walk,
				TEXT("Andando, sobe até o meio do primeiro lance e volta sem parar; repete correndo."),
				TEXT("Vira sobre os degraus sem travar, sem sair do chão e sem tropeço da pelve, e desce na direção pedida."));
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Walkway(TEXT("WalkUp"), 405.0, 0.0, EGait::Walk), Walkway(TEXT("WalkDown"), 600.0, HalfTurn, EGait::Walk),
				StopFrom(TEXT("Floor"), 1.0f, EGait::Walk), Walkway(TEXT("RunUp"), 570.0, 0.0, EGait::Run), Walkway(TEXT("RunDown"), 400.0, -HalfTurn, EGait::Run), Wait(TEXT("Stop"), 1.5f) };
			const TArray<FTurn> Turns = { { TEXT("WalkUp"), TEXT("WalkDown"), TEXT("WalkDown"), HalfTurn, HalfTurn, HalfTurn }, { TEXT("RunUp"), TEXT("RunDown"), TEXT("RunDown"), -HalfTurn, -HalfTurn, HalfTurn } };
			Test.Checks = { AnswersTurns(Turns), ReachesHeadings(Turns), DoesNotStall(Turns, false), RestsAtHeight(TEXT("Floor"), -5.0, 5.0), RestsAtHeight(TEXT("Stop"), -5.0, 5.0),
				PelvisMovesSmoothly(TEXT("WalkDown"), MaxPelvisSpeedOf(EGait::Walk)), PelvisMovesSmoothly(TEXT("RunDown"), MaxPelvisSpeedOf(EGait::Run)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, WindowsOf(Turns));
			Tests.Add(MoveTemp(Test));
		}
		{
			// A 20 graus, cruza de 76 cm à esquerda do eixo, no primeiro degrau, a 77 cm à direita, no último; a escada tem 120 para cada lado.
			FHMTestDefinition Test = DefineRoute(TEXT("HM_080"), TEXT("Escada em diagonal"), TEXT("Stairs18.Bottom"), FVector(150.0, -131.0, 0.0), EHMTestCapability::Walk,
				TEXT("Sobe andando a 20 graus do eixo da escada, para na plataforma e desce pela mesma diagonal."),
				TEXT("Mantém a diagonal, sem ser desviado pelos degraus, e apoia os pés em alturas diferentes sem tropeço da pelve."));
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Walkway(TEXT("Up"), 625.0, 20.0, EGait::Walk), StopFrom(TEXT("Top"), 1.0f, EGait::Walk),
				Walkway(TEXT("Down"), 640.0, -160.0, EGait::Walk), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { TravelHeading(TEXT("Up"), 20.0), TravelHeading(TEXT("Down"), -160.0), RestsAtHeight(TEXT("Top"), 211.0, 221.0), RestsAtHeight(TEXT("Stop"), -5.0, 5.0),
				PelvisMovesSmoothly(TEXT("Up"), MaxPelvisSpeedOf(EGait::Walk)), PelvisMovesSmoothly(TEXT("Down"), MaxPelvisSpeedOf(EGait::Walk)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	/** HM_081 a HM_086: rampa de 15 graus e os extremos de inclinação e de degrau que o laboratório tem. */
	void AddSlopeTests(TArray<FHMTestDefinition>& Tests)
	{
		AddUpAndDownTest(Tests, DefineRoute(TEXT("HM_081"), TEXT("Rampa em sprint"), TEXT("Ramp15.Bottom"), FVector(-1200.0, 0.0, 0.0), EHMTestCapability::Sprint,
			TEXT("Sobe a rampa de 15 graus em sprint, para no alto, vira e desce em sprint até o piso."),
			TEXT("Acompanha a inclinação sem sair do chão, inclusive na entrada e na saída da rampa.")), EGait::Sprint, 2200.0, 1500.0, 214.4);
		{
			FHMTestDefinition Test = DefineRoute(TEXT("HM_082"), TEXT("Meia-volta e parada na rampa"), TEXT("Ramp15.Bottom"), FVector::ZeroVector, EHMTestCapability::None,
				TEXT("Correndo, sobe a rampa de 15 graus, volta sem parar, para no meio da descida e depois a atravessa de lado."),
				TEXT("Vira e para na inclinação sem escorregar, e atravessa sem ser levado para baixo."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Walkway(TEXT("Up"), 900.0, 0.0, EGait::Run), Walkway(TEXT("Down"), 450.0, HalfTurn, EGait::Run), Wait(TEXT("Hold"), 2.5f),
				Walkway(TEXT("Across"), 300.0, 90.0, EGait::Run), Wait(TEXT("Stop"), 1.5f) };
			const TArray<FTurn> Turns = { { TEXT("Up"), TEXT("Down"), TEXT("Down"), HalfTurn, HalfTurn, HalfTurn } };
			Test.Checks = { EntersAtPace(Turns, EGait::Run), AnswersTurns(Turns), ReachesHeadings(Turns), DoesNotStall(Turns, false), SlopeDuring(TEXT("Hold"), 15.0),
				HoldsPosition(TEXT("Hold"), 1.0, 2.0), SlopeDuring(TEXT("Across"), 15.0), TravelHeading(TEXT("Across"), 90.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			AddDragChecks(Test, WindowsOf(Turns));
			Tests.Add(MoveTemp(Test));
		}
		{
			// A 30 graus, cruza de 127 cm à esquerda do eixo, no pé da rampa, a 335 à direita, no alto; ela tem 500 para cada lado.
			FHMTestDefinition Test = DefineRoute(TEXT("HM_083"), TEXT("Rampa em diagonal"), TEXT("Ramp15.Bottom"), FVector(0.0, -300.0, 0.0), EHMTestCapability::Walk,
				TEXT("Sobe a rampa de 15 graus correndo a 30 graus do eixo, para no alto e desce andando pela mesma diagonal."),
				TEXT("Mantém a diagonal nos dois sentidos, com os pés apoiados na inclinação."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Walkway(TEXT("Up"), 1340.0, 30.0, EGait::Run), Wait(TEXT("Top"), 1.0f),
				Walkway(TEXT("Down"), 1200.0, -150.0, EGait::Walk), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { TravelHeading(TEXT("Up"), 30.0), TravelHeading(TEXT("Down"), -150.0), SlopeDuring(TEXT("Up"), 15.0), SlopeDuring(TEXT("Down"), 15.0),
				RestsAtHeight(TEXT("Top"), 209.4, 219.4), RestsAtHeight(TEXT("Stop"), -5.0, 5.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		AddUpAndDownTest(Tests, DefineRoute(TEXT("HM_084"), TEXT("Rampa de 30 graus"), TEXT("Ramp15.Bottom"), FVector(0.0, -1615.0, 0.0), EHMTestCapability::Walk,
			TEXT("Sobe e desce andando a rampa mais inclinada do laboratório."),
			TEXT("Acompanha a inclinação com os pés apoiados e sem perder o contato com o chão.")), EGait::Walk, 1230.0, 1100.0, 461.9);
		AddUpAndDownTest(Tests, DefineRoute(TEXT("HM_085"), TEXT("Escada de degraus altos"), TEXT("Stairs18.Bottom"), FVector(0.0, -640.0, 0.0), EHMTestCapability::Walk,
			TEXT("Sobe e desce andando a escada de 25 cm por degrau."),
			TEXT("Alcança cada degrau sem tropeço da pelve e sem perder o contato com o chão.")), EGait::Walk, 780.0, 720.0, 300.0);
		AddUpAndDownTest(Tests, DefineRoute(TEXT("HM_086"), TEXT("Escada de degraus baixos"), TEXT("Stairs18.Bottom"), FVector(0.0, 640.0, 0.0), EHMTestCapability::Walk,
			TEXT("Sobe e desce andando a escada de 10 cm por degrau."),
			TEXT("Passa pelos degraus quase como no plano, sem tropeço da pelve.")), EGait::Walk, 780.0, 720.0, 120.0);
	}
}

void HumanMotion::TestLibraryPrivate::AddLocomotionPhase21Tests(TArray<FHMTestDefinition>& Tests)
{
	using namespace HumanMotion::TestLibraryPhase21Private;
	AddTransitionTurnTests(Tests);
	AddStickTests(Tests);
	AddShortMoveTests(Tests);
	AddPathTests(Tests);
	AddRestAndCameraTests(Tests);
	AddStairTests(Tests);
	AddSlopeTests(Tests);
}
