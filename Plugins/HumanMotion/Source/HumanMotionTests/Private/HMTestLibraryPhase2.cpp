// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMTestLibrary.h"

#include "Algo/BinarySearch.h"
#include "Input/HMInputProfile.h"
#include "Telemetry/HMStatistics.h"
#include "Telemetry/HMTelemetryTypes.h"

/*
 * Verificações e definições HM_031 a HM_050. Todas as verificações próprias daqui são funcionais: dizem se o sistema fez o
 * que promete. A qualidade continua julgada só pelos limites comuns, os mesmos do personagem original.
 */
namespace HumanMotion::TestLibraryPhase2Private
{
	using namespace HumanMotion::Checks;
	using namespace HumanMotion::TestLibraryPrivate;
	using FCheck = FHMTestDefinition::FCheck;
	using FProceduralList = TArray<const FHMProceduralSample*>;

	/** Tempo de corrida descartado antes de medir um trecho de referência: a arrancada tem outra passada. */
	constexpr double RunUpSeconds = 0.9;
	/** Depois da troca de perfil ou de marcha, tempo para o componente responder. */
	constexpr double ReactionTime = 0.5;

	// --- Leitura ---

	/** Amostras válidas do passo entre dois instantes contados do início dele. */
	FSampleList SamplesBetween(const FHMTestObservation& Observation, FName Step, double From, double To)
	{
		double Start = 0.0;
		double End = 0.0;
		if (!Observation.FindStep(Step, Start, End))
		{
			return FSampleList();
		}
		return Observation.SamplesInStep(Step).FilterByPredicate([Start, From, To](const FHMFrameSample* Sample)
		{
			return Sample->Time >= Start + From && Sample->Time < Start + To;
		});
	}

	/** Do início do passo First ao início do passo Next. */
	FSampleList SamplesAcross(const FHMTestObservation& Observation, FName First, FName Next)
	{
		double Start = 0.0;
		double End = 0.0;
		double FirstEnd = 0.0;
		double NextEnd = 0.0;
		if (!Observation.FindStep(First, Start, FirstEnd) || !Observation.FindStep(Next, End, NextEnd))
		{
			return FSampleList();
		}
		return ValidSamples(Observation).FilterByPredicate([Start, End](const FHMFrameSample* Sample)
		{
			return Sample->Time >= Start && Sample->Time < End;
		});
	}

	const FHMProceduralSample* FindProcedural(const FHMTestObservation& Observation, const FHMFrameSample& Sample)
	{
		const int32 Index = Algo::BinarySearchBy(Observation.Procedural, Sample.FrameNumber, &FHMProceduralSample::FrameNumber);
		return Index != INDEX_NONE ? &Observation.Procedural[Index] : nullptr;
	}

	FProceduralList ProceduralInStep(const FHMTestObservation& Observation, FName Step, double Skipped = 0.0)
	{
		FProceduralList Out;
		double Start = 0.0;
		double End = 0.0;
		if (Observation.FindStep(Step, Start, End))
		{
			for (const FHMProceduralSample& Sample : Observation.Procedural)
			{
				if (Sample.Time >= Start + Skipped && Sample.Time < End)
				{
					Out.Add(&Sample);
				}
			}
		}
		return Out;
	}

	FHMCheckResult SkipProcedural(const FHMCheckResult& Out)
	{
		return Skip(Out, TEXT("o personagem não informou o estado da locomoção"));
	}

	/** Posição de um ponto no referencial do corpo, em que a corrida é só o balanço de pernas e braços. */
	FVector ToBody(const FHMFrameSample& Sample, const FVector& Point)
	{
		return FRotator(0.0, Sample.ActorRotation.Yaw, 0.0).UnrotateVector(Point - Sample.ActorLocation);
	}

	using FReadPoint = FVector (*)(const FHMFrameSample&);

	FVector ReadPelvis(const FHMFrameSample& Sample) { return ToBody(Sample, Sample.Pelvis); }
	FVector ReadHandLeft(const FHMFrameSample& Sample) { return ToBody(Sample, Sample.HandLeft); }
	FVector ReadHandRight(const FHMFrameSample& Sample) { return ToBody(Sample, Sample.HandRight); }
	FVector ReadBallLeft(const FHMFrameSample& Sample) { return ToBody(Sample, Sample.FootLeft.Ball); }
	FVector ReadBallRight(const FHMFrameSample& Sample) { return ToBody(Sample, Sample.FootRight.Ball); }

	/** Em torno de onde um ponto do corpo balança, e quanto. */
	struct FSwing
	{
		/** Meio do percurso em cada eixo. A posição média depende de em que ponto do ciclo o trecho foi cortado. */
		FVector Center = FVector::ZeroVector;
		/** Desvio padrão da posição. cm. */
		double Amplitude = 0.0;
	};

	FSwing MeasureSwing(const FSampleList& Samples, FReadPoint Read)
	{
		FSwing Out;
		if (Samples.IsEmpty())
		{
			return Out;
		}
		FBox Range(ForceInit);
		FVector Mean = FVector::ZeroVector;
		for (const FHMFrameSample* Sample : Samples)
		{
			const FVector Point = Read(*Sample);
			Range += Point;
			Mean += Point;
		}
		Out.Center = Range.GetCenter();
		Mean /= Samples.Num();
		double Sum = 0.0;
		for (const FHMFrameSample* Sample : Samples)
		{
			Sum += FVector::DistSquared(Read(*Sample), Mean);
		}
		Out.Amplitude = FMath::Sqrt(Sum / Samples.Num());
		return Out;
	}

	/** Maior velocidade de um ponto no referencial do corpo, entre amostras vizinhas. cm/s. */
	double FastestMotion(const FSampleList& Samples, FReadPoint Read)
	{
		double Fastest = 0.0;
		for (int32 Index = 1; Index < Samples.Num(); ++Index)
		{
			const FHMFrameSample& Before = *Samples[Index - 1];
			const FHMFrameSample& After = *Samples[Index];
			// A lista pode juntar trechos separados: só quadros consecutivos descrevem um movimento.
			if (After.FrameNumber == Before.FrameNumber + 1 && After.DeltaTime > UE_DOUBLE_SMALL_NUMBER)
			{
				Fastest = FMath::Max(Fastest, FVector::Dist(Read(After), Read(Before)) / After.DeltaTime);
			}
		}
		return Fastest;
	}

	FHMDistribution SlideOf(const FSampleList& Samples)
	{
		TArray<double> Speeds;
		for (const FHMFrameSample* Sample : Samples)
		{
			for (const FHMFootFrame* Foot : { &Sample->FootLeft, &Sample->FootRight })
			{
				if (Foot->Slide.bValid)
				{
					Speeds.Add(Foot->Slide.SlideSpeed);
				}
			}
		}
		return HumanMotion::Statistics::Summarize(Speeds);
	}

	// --- Velocidade e direção ---

	/** Com a deflexão subindo ao longo do passo, a velocidade sobe junto, dentro da marcha. */
	FCheck SpeedFollowsStick(FName Step, TFunction<float(const UHMInputProfile&)> Reference)
	{
		return [Step, Reference = MoveTemp(Reference)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr int32 NumWindows = 5;
			constexpr double FirstWindow = 1.0;
			constexpr double MinGain = 0.25;
			constexpr double MaxSlowStart = 0.70;
			// Oscilação admitida entre janelas vizinhas: a velocidade no topo da faixa é constante, não crescente.
			constexpr double Slack = 0.98;

			const double Declared = Reference(Observation.Input);
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Velocidade acompanha a deflexão em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("começa em até %.0f cm/s, nunca recua, ainda cresce no meio do passo e ganha ao menos %.0f cm/s"), Declared * MaxSlowStart, Declared * MinGain));
			double Start = 0.0;
			double End = 0.0;
			const FSampleList Early = SamplesBetween(Observation, Step, 0.4, 0.8);
			if (Early.IsEmpty() || !Observation.FindStep(Step, Start, End))
			{
				return SkipStep(Out, Step);
			}
			if (Declared <= 0.0)
			{
				return Skip(Out, TEXT("a velocidade da marcha não é declarada"));
			}

			const auto SpeedOf = [](const FSampleList& Samples)
			{
				return MedianOf(Samples, [](const FHMFrameSample& Sample) { return Sample.HorizontalSpeed; });
			};
			const double Window = (End - Start - FirstWindow) / NumWindows;
			TArray<double> Speeds;
			bool bRises = true;
			for (int32 Index = 0; Index < NumWindows; ++Index)
			{
				const FSampleList Samples = SamplesBetween(Observation, Step, FirstWindow + Index * Window, FirstWindow + (Index + 1) * Window);
				if (Samples.IsEmpty())
				{
					return SkipStep(Out, Step);
				}
				const double Speed = SpeedOf(Samples);
				bRises &= Speeds.IsEmpty() || Speed >= Slack * Speeds.Last();
				Speeds.Add(Speed);
			}
			const double SlowStart = SpeedOf(Early);
			// O ganho conta desde o início do passo: a primeira janela já perdeu parte do que o piso da caminhada deixa ganhar.
			// Crescer até a janela do meio é o que distingue seguir a deflexão de saltar direto para o topo.
			const bool bStillGrowing = Speeds[0] < Slack * Speeds[NumWindows / 2];
			const bool bPassed = bRises && bStillGrowing && Speeds.Last() - SlowStart >= Declared * MinGain && SlowStart <= Declared * MaxSlowStart;
			return Decide(Out, bPassed, FString::Printf(TEXT("início %.0f; janelas %s cm/s"), SlowStart,
				*FString::JoinBy(Speeds, TEXT(", "), [](double Speed) { return FString::Printf(TEXT("%.0f"), Speed); })));
		};
	}

	/** A velocidade realizada é a que o componente diz pedir. Tolerance em fração da velocidade declarada. */
	FCheck MatchesDesiredSpeed(FName Step, TFunction<float(const UHMInputProfile&)> Reference, double Tolerance)
	{
		return [Step, Reference = MoveTemp(Reference), Tolerance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const double Limit = Tolerance * Reference(Observation.Input);
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Velocidade igual à pedida em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("diferença mediana de até %.0f cm/s"), Limit));
			if (Observation.Procedural.IsEmpty())
			{
				return SkipProcedural(Out);
			}
			TArray<double> Errors;
			for (const FHMFrameSample* Sample : SamplesBetween(Observation, Step, 1.0, TNumericLimits<double>::Max()))
			{
				if (const FHMProceduralSample* Procedural = FindProcedural(Observation, *Sample))
				{
					Errors.Add(FMath::Abs(Sample->HorizontalSpeed - Procedural->State.DesiredSpeed));
				}
			}
			if (Errors.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Error = HumanMotion::Statistics::Summarize(Errors).Median;
			return Decide(Out, Error <= Limit, FString::Printf(TEXT("%.1f cm/s"), Error));
		};
	}

	/** Mediana da velocidade no décimo final do passo entre duas frações da velocidade de referência. */
	FCheck EndsAtSpeed(FName Step, TFunction<float(const UHMInputProfile&)> Reference, double MinFraction, double MaxFraction)
	{
		return [Step, Reference = MoveTemp(Reference), MinFraction, MaxFraction](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const double Declared = Reference(Observation.Input);
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Velocidade ao fim de %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%.0f a %.0f cm/s"), Declared * MinFraction, Declared * MaxFraction));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 0.1);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Speed = MedianOf(Samples, [](const FHMFrameSample& Sample) { return Sample.HorizontalSpeed; });
			if (Declared <= 0.0)
			{
				return Skip(Out, FString::Printf(TEXT("%.1f cm/s; a velocidade da marcha não é declarada"), Speed));
			}
			return Decide(Out, Speed >= Declared * MinFraction && Speed <= Declared * MaxFraction, FString::Printf(TEXT("%.1f cm/s"), Speed));
		};
	}

	/** A marcha passa exatamente por esta sequência durante o passo: nem troca a mais, nem a menos. */
	FCheck PassesThroughGaits(FName Step, const TArray<EHMGait>& Sequence)
	{
		return [Step, Sequence](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const auto Describe = [](const TArray<EHMGait>& Gaits)
			{
				return FString::JoinBy(Gaits, TEXT(" > "), [](EHMGait Gait) { return StaticEnum<EHMGait>()->GetNameStringByValue(static_cast<int64>(Gait)); });
			};
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Marchas em %s"), *Step.ToString()), true, Describe(Sequence));
			if (Observation.Procedural.IsEmpty())
			{
				return SkipProcedural(Out);
			}
			TArray<EHMGait> Seen;
			for (const FHMProceduralSample* Sample : ProceduralInStep(Observation, Step, ReactionTime))
			{
				if (Seen.IsEmpty() || Seen.Last() != Sample->State.Gait)
				{
					Seen.Add(Sample->State.Gait);
				}
			}
			return Seen.IsEmpty() ? SkipStep(Out, Step) : Decide(Out, Seen == Sequence, Describe(Seen));
		};
	}

	/** Cada toque desloca o personagem, e a velocidade morre antes do toque seguinte. Pares de passos: toque e pausa. */
	FCheck AnswersEachTap(const TArray<TPair<FName, FName>>& Taps)
	{
		return [Taps](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MinDistance = 3.0;
			constexpr double MaxResidualSpeed = 10.0;
			const FHMCheckResult Out = MakeCheck(TEXT("Resposta a cada toque"), true,
				FString::Printf(TEXT("ao menos %.0f cm por toque e até %.0f cm/s ao fim de cada pausa"), MinDistance, MaxResidualSpeed));
			double Shortest = TNumericLimits<double>::Max();
			double FastestRest = 0.0;
			for (const TPair<FName, FName>& Tap : Taps)
			{
				const FSampleList Pressed = Observation.SamplesInStep(Tap.Key);
				const FSampleList Rest = Observation.SamplesInStep(Tap.Value);
				if (Pressed.IsEmpty() || Rest.IsEmpty())
				{
					return SkipStep(Out, Pressed.IsEmpty() ? Tap.Key : Tap.Value);
				}
				Shortest = FMath::Min(Shortest, FVector::Dist2D(Rest.Last()->ActorLocation, Pressed[0]->ActorLocation));
				FastestRest = FMath::Max(FastestRest, Rest.Last()->HorizontalSpeed);
			}
			if (Taps.IsEmpty())
			{
				return Skip(Out, TEXT("nenhum toque definido"));
			}
			return Decide(Out, Shortest >= MinDistance && FastestRest <= MaxResidualSpeed,
				FString::Printf(TEXT("menor avanço de %.1f cm, maior velocidade residual de %.1f cm/s"), Shortest, FastestRest));
		};
	}

	/** A frenagem interrompida nunca chega a parar o personagem. */
	FCheck KeepsMoving(FName From, FName To, double MinSpeed)
	{
		return [From, To, MinSpeed](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Sem parar entre %s e %s"), *From.ToString(), *To.ToString()), true,
				FString::Printf(TEXT("ao menos %.0f cm/s"), MinSpeed));
			const FSampleList Samples = SamplesAcross(Observation, From, To);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, From);
			}
			double Slowest = TNumericLimits<double>::Max();
			for (const FHMFrameSample* Sample : Samples)
			{
				Slowest = FMath::Min(Slowest, Sample->HorizontalSpeed);
			}
			return Decide(Out, Slowest >= MinSpeed, FString::Printf(TEXT("%.0f cm/s"), Slowest));
		};
	}

	/** Direção da velocidade no quarto final do passo. TravelHeading não serve a trechos curtos, dominados pela mudança de direção. */
	FCheck EndsHeading(FName Step, double ExpectedDegrees, double ToleranceDegrees = 20.0)
	{
		return [Step, ExpectedDegrees, ToleranceDegrees](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Direção ao fim de %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%.0f ± %.0f graus em relação ao marcador"), ExpectedDegrees, ToleranceDegrees));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 0.25).FilterByPredicate([](const FHMFrameSample* Sample)
			{
				// Parado, a direção da velocidade não tem significado.
				return Sample->HorizontalSpeed > 50.0;
			});
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Reference = MarkerYaw(ValidSamples(Observation)) + ExpectedDegrees;
			const double Error = MedianOf(Samples, [Reference](const FHMFrameSample& Sample)
			{
				return FRotator::NormalizeAxis(Sample.Velocity.Rotation().Yaw - Reference);
			});
			return Decide(Out, FMath::Abs(Error) <= ToleranceDegrees, FString::Printf(TEXT("%.1f graus"), FRotator::NormalizeAxis(ExpectedDegrees + Error)));
		};
	}

	// --- Piso ---

	/** Depois de parar, o personagem não escorrega nem sobe ou desce. */
	FCheck HoldsPosition(FName Step, double After, double MaxDrift)
	{
		return [Step, After, MaxDrift](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Imóvel em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("até %.0f cm depois de %.1f s"), MaxDrift, After));
			const FSampleList Samples = SamplesBetween(Observation, Step, After, TNumericLimits<double>::Max());
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			double Farthest = 0.0;
			for (const FHMFrameSample* Sample : Samples)
			{
				Farthest = FMath::Max(Farthest, FVector::Dist(Sample->ActorLocation, Samples[0]->ActorLocation));
			}
			return Decide(Out, Farthest <= MaxDrift, FString::Printf(TEXT("%.2f cm"), Farthest));
		};
	}

	/** Confirma que o personagem parou no meio da escada, e não antes ou depois dela. */
	FCheck RestsAtHeight(FName Step, double Min, double Max)
	{
		return [Step, Min, Max](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Altura em %s"), *Step.ToString()), true, FString::Printf(TEXT("%.0f a %.0f cm acima do início"), Min, Max));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 0.5);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Base = ValidSamples(Observation)[0]->ActorLocation.Z;
			const double Height = MedianOf(Samples, [Base](const FHMFrameSample& Sample) { return Sample.ActorLocation.Z - Base; });
			return Decide(Out, Height >= Min && Height <= Max, FString::Printf(TEXT("%.1f cm"), Height));
		};
	}

	/** Parado, os dois pés estão no piso. MaxHeight é a mesma altura com que a telemetria reconhece contato geométrico. */
	FCheck FeetRest(FName Step, double LastSeconds, double MaxHeight = 4.0)
	{
		return [Step, LastSeconds, MaxHeight](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Pés no piso em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("sola a até %.0f cm do piso, em cada pé"), MaxHeight));
			const FSampleList InStep = Observation.SamplesInStep(Step);
			const FSampleList Samples = InStep.IsEmpty() ? FSampleList() : SamplesSince(InStep, InStep.Last()->Time - LastSeconds);
			TArray<double> Left;
			TArray<double> Right;
			for (const FHMFrameSample* Sample : Samples)
			{
				if (Sample->FootLeft.Slide.bHasSoleHeight)
				{
					Left.Add(Sample->FootLeft.Slide.SoleHeight);
				}
				if (Sample->FootRight.Slide.bHasSoleHeight)
				{
					Right.Add(Sample->FootRight.Slide.SoleHeight);
				}
			}
			if (Left.IsEmpty() || Right.IsEmpty())
			{
				return Skip(Out, TEXT("altura da sola indisponível"));
			}
			const double HeightLeft = HumanMotion::Statistics::Summarize(Left).Median;
			const double HeightRight = HumanMotion::Statistics::Summarize(Right).Median;
			return Decide(Out, HeightLeft <= MaxHeight && HeightRight <= MaxHeight, FString::Printf(TEXT("esquerdo %.1f cm, direito %.1f cm"), HeightLeft, HeightRight));
		};
	}

	/** Um pé no degrau e o outro no piso de baixo: a diferença entre os pés é a do piso sob eles. */
	FCheck FeetSpanStep(FName Step, double Rise, double Tolerance)
	{
		return [Step, Rise, Tolerance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Pés em alturas diferentes em %s"), *Step.ToString()), true, FString::Printf(TEXT("%.0f ± %.0f cm"), Rise, Tolerance));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 0.5).FilterByPredicate([](const FHMFrameSample* Sample)
			{
				return Sample->Has(EHMDataField::FootTrace);
			});
			if (Samples.IsEmpty())
			{
				return Skip(Out, TEXT("piso sob cada pé indisponível"));
			}
			const double Floor = MedianOf(Samples, [](const FHMFrameSample& Sample) { return FMath::Abs(Sample.FootRight.SurfacePoint.Z - Sample.FootLeft.SurfacePoint.Z); });
			const double Feet = MedianOf(Samples, [](const FHMFrameSample& Sample) { return FMath::Abs(Sample.FootRight.Ball.Z - Sample.FootLeft.Ball.Z); });
			if (FMath::Abs(Floor - Rise) > Tolerance)
			{
				// A situação do teste não aconteceu; nada se conclui sobre os pés.
				return Skip(Out, FString::Printf(TEXT("o piso sob os pés difere %.1f cm: o personagem não ficou na borda do degrau"), Floor));
			}
			return Decide(Out, FMath::Abs(Feet - Rise) <= Tolerance, FString::Printf(TEXT("%.1f cm entre os pés, %.1f cm entre os pisos"), Feet, Floor));
		};
	}

	/** A pelve não dá salto na quina entre o plano e a rampa. */
	FCheck PelvisMovesSmoothly(FName Step, double MaxVerticalSpeed)
	{
		return [Step, MaxVerticalSpeed](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Pelve sem salto em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("até %.0f cm/s na vertical"), MaxVerticalSpeed));
			const FSampleList Samples = Observation.SamplesInStep(Step).FilterByPredicate([](const FHMFrameSample* Sample) { return Sample->Has(EHMDataField::Pelvis); });
			if (Samples.Num() < 2)
			{
				return Skip(Out, TEXT("posição da pelve indisponível"));
			}
			double Fastest = 0.0;
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				const FHMFrameSample& Before = *Samples[Index - 1];
				const FHMFrameSample& After = *Samples[Index];
				if (After.FrameNumber == Before.FrameNumber + 1 && After.DeltaTime > UE_DOUBLE_SMALL_NUMBER)
				{
					Fastest = FMath::Max(Fastest, FMath::Abs(After.Pelvis.Z - Before.Pelvis.Z) / After.DeltaTime);
				}
			}
			return Decide(Out, Fastest <= MaxVerticalSpeed, FString::Printf(TEXT("%.0f cm/s"), Fastest));
		};
	}

	// --- Repouso e respiração ---

	/** Parado, o personagem continua vivo: as mãos se movem um pouco em cada janela, em vez de congelar na mesma pose. */
	FCheck PoseStaysAlive(FName Step, double WindowSeconds, double MinRange)
	{
		return [Step, WindowSeconds, MinRange](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Pose viva em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("mãos variam ao menos %.1f cm a cada %.0f s"), MinRange, WindowSeconds));
			const FSampleList Samples = Observation.SamplesInStep(Step).FilterByPredicate([](const FHMFrameSample* Sample) { return Sample->Has(EHMDataField::Hands); });
			if (Samples.IsEmpty() || Samples.Last()->Time - Samples[0]->Time < WindowSeconds)
			{
				return Skip(Out, TEXT("menos de uma janela com as mãos medidas"));
			}
			double Smallest = TNumericLimits<double>::Max();
			int32 First = 0;
			while (First < Samples.Num() && Samples.Last()->Time - Samples[First]->Time >= WindowSeconds)
			{
				FBox Left(ForceInit);
				FBox Right(ForceInit);
				int32 Next = First;
				for (; Next < Samples.Num() && Samples[Next]->Time < Samples[First]->Time + WindowSeconds; ++Next)
				{
					Left += ReadHandLeft(*Samples[Next]);
					Right += ReadHandRight(*Samples[Next]);
				}
				Smallest = FMath::Min(Smallest, FMath::Max(Left.GetSize().Size(), Right.GetSize().Size()));
				First = Next;
			}
			return Decide(Out, Smallest >= MinRange, FString::Printf(TEXT("%.2f cm na janela mais quieta"), Smallest));
		};
	}

	/** Um único apoio longo não tem mediana útil; aqui interessa o quanto o pé se afastou de onde pousou. */
	FCheck FeetStayPlanted(double MaxDrift)
	{
		return [MaxDrift](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Pés plantados"), true, FString::Printf(TEXT("até %.0f cm de afastamento em cada apoio"), MaxDrift));
			double Farthest = 0.0;
			bool bAnyStance = false;
			for (const FHMFrameSample* Sample : ValidSamples(Observation))
			{
				for (const FHMFootFrame* Foot : { &Sample->FootLeft, &Sample->FootRight })
				{
					if (Foot->Slide.bHasStance)
					{
						bAnyStance = true;
						Farthest = FMath::Max(Farthest, Foot->Slide.StanceDrift);
					}
				}
			}
			return bAnyStance ? Decide(Out, Farthest <= MaxDrift, FString::Printf(TEXT("%.2f cm"), Farthest)) : Skip(Out, TEXT("nenhum apoio medido"));
		};
	}

	/** O esforço cresce em Effort, cai em Recovery e em nenhum momento salta. */
	FCheck EffortRisesAndRecovers(FName Exertion, FName Recovery)
	{
		return [Exertion, Recovery](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MinRise = 0.1;
			constexpr double MinRecovery = 0.2;
			/** Por segundo. Com constantes de tempo de vários segundos, qualquer valor maior é um degrau. */
			constexpr double MaxRate = 0.5;
			constexpr double Noise = 1.0e-3;

			const FHMCheckResult Out = MakeCheck(TEXT("Esforço sobe e se recupera"), true,
				FString::Printf(TEXT("sobe ao menos %.1f, perde ao menos %.0f%% na recuperação e varia até %.1f por segundo, sem recuos"), MinRise, MinRecovery * 100.0, MaxRate));
			if (Observation.Procedural.IsEmpty())
			{
				return SkipProcedural(Out);
			}
			const FProceduralList Rising = ProceduralInStep(Observation, Exertion, ReactionTime);
			const FProceduralList Falling = ProceduralInStep(Observation, Recovery, ReactionTime);
			if (Rising.IsEmpty() || Falling.IsEmpty())
			{
				return SkipStep(Out, Rising.IsEmpty() ? Exertion : Recovery);
			}

			bool bMonotonic = true;
			for (int32 Index = 1; Index < Rising.Num(); ++Index)
			{
				bMonotonic &= Rising[Index]->State.Effort >= Rising[Index - 1]->State.Effort - Noise;
			}
			for (int32 Index = 1; Index < Falling.Num(); ++Index)
			{
				bMonotonic &= Falling[Index]->State.Effort <= Falling[Index - 1]->State.Effort + Noise;
			}
			double FastestRate = 0.0;
			for (int32 Index = 1; Index < Observation.Procedural.Num(); ++Index)
			{
				const FHMProceduralSample& Before = Observation.Procedural[Index - 1];
				const FHMProceduralSample& After = Observation.Procedural[Index];
				const double Change = FMath::Max(0.0, FMath::Abs(static_cast<double>(After.State.Effort) - Before.State.Effort) - Noise);
				FastestRate = FMath::Max(FastestRate, After.Time > Before.Time ? Change / (After.Time - Before.Time) : 0.0);
			}

			const double Start = Rising[0]->State.Effort;
			const double Peak = Falling[0]->State.Effort;
			const double End = Falling.Last()->State.Effort;
			const bool bPassed = bMonotonic && Peak - Start >= MinRise && End <= Peak * (1.0 - MinRecovery) && FastestRate <= MaxRate;
			return Decide(Out, bPassed, FString::Printf(TEXT("%.2f > %.2f > %.2f; até %.2f por segundo%s"), Start, Peak, End, FastestRate,
				bMonotonic ? TEXT("") : TEXT("; com recuos")));
		};
	}

	/** O ciclo respiratório encurta com o esforço e volta a se alongar na recuperação. */
	FCheck BreathFollowsEffort(FName Exertion, FName Recovery)
	{
		return [Exertion, Recovery](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MinShortening = 0.10;
			constexpr double MinLengthening = 0.05;
			// O período pode ser reavaliado só a cada ciclo: o mais curto aparece um pouco depois do fim do esforço.
			constexpr double SearchSeconds = 5.0;

			const FHMCheckResult Out = MakeCheck(TEXT("Respiração acompanha o esforço"), true,
				FString::Printf(TEXT("ciclo encurta ao menos %.2f s e depois se alonga ao menos %.2f s"), MinShortening, MinLengthening));
			if (Observation.Procedural.IsEmpty())
			{
				return SkipProcedural(Out);
			}
			const FProceduralList Rising = ProceduralInStep(Observation, Exertion);
			const FProceduralList Falling = ProceduralInStep(Observation, Recovery);
			if (Rising.IsEmpty() || Falling.IsEmpty())
			{
				return SkipStep(Out, Rising.IsEmpty() ? Exertion : Recovery);
			}
			const double Before = Rising[0]->State.BreathPeriod;
			const double After = Falling.Last()->State.BreathPeriod;
			double Shortest = Before;
			for (const FHMProceduralSample* Sample : Rising)
			{
				Shortest = FMath::Min(Shortest, static_cast<double>(Sample->State.BreathPeriod));
			}
			for (const FHMProceduralSample* Sample : Falling)
			{
				if (Sample->Time < Falling[0]->Time + SearchSeconds)
				{
					Shortest = FMath::Min(Shortest, static_cast<double>(Sample->State.BreathPeriod));
				}
			}
			if (Before <= 0.0)
			{
				return Skip(Out, TEXT("a respiração está desligada"));
			}
			return Decide(Out, Before - Shortest >= MinShortening && After - Shortest >= MinLengthening,
				FString::Printf(TEXT("%.2f s > %.2f s > %.2f s"), Before, Shortest, After));
		};
	}

	// --- Controle corporal ---

	/** Resposta do componente à ação do passo. Expected só importa nos pedidos. */
	FCheck AnswersAction(FName Step, EHMBodyControlResult Expected = EHMBodyControlResult::Accepted)
	{
		return [Step, Expected](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMBodyActionRecord* Record = Observation.BodyActions.FindByPredicate([Step](const FHMBodyActionRecord& Entry) { return Entry.Step == Step; });
			const bool bRequest = Record && (Record->Action == EHMBodyTestAction::Request || Record->Action == EHMBodyTestAction::RequestWithoutRequester);
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Resposta à ação de %s"), *Step.ToString()), true,
				!Record || bRequest ? HumanMotion::BodyControl::ToString(Expected) : FString(TEXT("atendida")));
			if (!Record)
			{
				return Skip(Out, TEXT("a ação não aconteceu"));
			}
			if (!bRequest)
			{
				return Decide(Out, Record->bSucceeded, Record->bSucceeded ? TEXT("atendida") : TEXT("recusada"));
			}
			// Aceito ou em espera, o pedido tem de devolver um identificador; recusado, não pode devolver nenhum.
			const bool bExpectsHandle = Expected == EHMBodyControlResult::Accepted || Expected == EHMBodyControlResult::Queued;
			return Decide(Out, Record->Result == Expected && Record->bSucceeded == bExpectsHandle,
				FString::Printf(TEXT("%s, %s"), *HumanMotion::BodyControl::ToString(Record->Result), Record->bSucceeded ? TEXT("com identificador") : TEXT("sem identificador")));
		};
	}

	/** Peso de um pedido na última amostra do passo. */
	FCheck WeightAtEndOf(FName Step, FName Label, double Min, double Max)
	{
		return [Step, Label, Min, Max](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Peso de %s ao fim de %s"), *Label.ToString(), *Step.ToString()), true,
				FString::Printf(TEXT("%.2f a %.2f"), Min, Max));
			double Start = 0.0;
			double End = 0.0;
			const FHMBodyControlSample* Last = nullptr;
			if (Observation.FindStep(Step, Start, End))
			{
				for (const FHMBodyControlSample& Sample : Observation.BodyControls)
				{
					if (Sample.Time >= Start && Sample.Time < End)
					{
						Last = &Sample;
					}
				}
			}
			if (!Last)
			{
				return SkipStep(Out, Step);
			}
			const double Weight = Last->WeightOf(Label);
			return Decide(Out, Weight >= Min && Weight <= Max, FString::Printf(TEXT("%.3f"), Weight));
		};
	}

	/** Vence o pedido Winner: peso total para ele e nenhum para os outros. */
	void AddWinnerChecks(FHMTestDefinition& Test, FName Step, FName Winner, TConstArrayView<FName> Others)
	{
		if (!Winner.IsNone())
		{
			Test.Checks.Add(WeightAtEndOf(Step, Winner, 0.99, 1.0));
		}
		for (const FName Other : Others)
		{
			Test.Checks.Add(WeightAtEndOf(Step, Other, 0.0, 0.01));
		}
	}

	/** Nenhum peso muda mais depressa do que a transição mais curta do teste permite. */
	FCheck WeightsAreContinuous(double ShortestBlend)
	{
		return [ShortestBlend](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			// Inclinação máxima da curva suave que vai de 0 a 1 no tempo da transição.
			const double MaxRate = 1.5 / ShortestBlend;
			constexpr double Slack = 1.1;
			constexpr double Noise = 0.005;
			const FHMCheckResult Out = MakeCheck(TEXT("Pesos sem salto"), true, FString::Printf(TEXT("até %.1f por segundo"), MaxRate));
			if (Observation.BodyControls.Num() < 2)
			{
				return Skip(Out, TEXT("nenhum pedido registrado"));
			}
			TSet<FName> Labels;
			for (const FHMBodyControlSample& Sample : Observation.BodyControls)
			{
				for (const FHMBodyControlStatus& Control : Sample.Controls)
				{
					Labels.Add(Control.Label);
				}
			}
			bool bContinuous = true;
			double Fastest = 0.0;
			for (int32 Index = 1; Index < Observation.BodyControls.Num(); ++Index)
			{
				const FHMBodyControlSample& Before = Observation.BodyControls[Index - 1];
				const FHMBodyControlSample& After = Observation.BodyControls[Index];
				const double Delta = After.Time - Before.Time;
				if (Delta <= UE_DOUBLE_SMALL_NUMBER)
				{
					continue;
				}
				for (const FName Label : Labels)
				{
					const double Change = FMath::Abs(After.WeightOf(Label) - Before.WeightOf(Label));
					bContinuous &= Change <= Slack * MaxRate * Delta + Noise;
					Fastest = FMath::Max(Fastest, Change / Delta);
				}
			}
			return Decide(Out, bContinuous, FString::Printf(TEXT("%.1f por segundo"), Fastest));
		};
	}

	/** A mão chega ao alvo pedido, no referencial do ator com origem nos pés. */
	FCheck HandReaches(FName Step, const FVector& Target, double MaxError)
	{
		return [Step, Target, MaxError](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Mão direita no alvo em %s"), *Step.ToString()), true, FString::Printf(TEXT("a até %.0f cm"), MaxError));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 1.0 / 3.0).FilterByPredicate([](const FHMFrameSample* Sample) { return Sample->Has(EHMDataField::Hands); });
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Error = MedianOf(Samples, [&Target](const FHMFrameSample& Sample)
			{
				return FVector::Dist(ReadHandRight(Sample) + FVector(0.0, 0.0, Sample.CollisionHalfHeight), Target);
			});
			return Decide(Out, Error <= MaxError, FString::Printf(TEXT("%.1f cm"), Error));
		};
	}

	/** O braço que ninguém pediu continua balançando como na corrida livre. */
	FCheck LeftArmKeepsSwinging(FName Free, FName Controlled)
	{
		return [Free, Controlled](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MaxOffset = 6.0;
			constexpr double MinSwing = 0.6;
			constexpr double MaxSwing = 1.5;
			const FHMCheckResult Out = MakeCheck(TEXT("Braço esquerdo livre"), true,
				FString::Printf(TEXT("centro do balanço a até %.0f cm do da corrida livre e amplitude de %.1f a %.1f vezes a dela"), MaxOffset, MinSwing, MaxSwing));
			const FSampleList Before = SamplesBetween(Observation, Free, RunUpSeconds, TNumericLimits<double>::Max());
			const FSampleList During = SamplesBetween(Observation, Controlled, RunUpSeconds, TNumericLimits<double>::Max());
			if (Before.IsEmpty() || During.IsEmpty())
			{
				return SkipStep(Out, Before.IsEmpty() ? Free : Controlled);
			}
			const FSwing Reference = MeasureSwing(Before, &ReadHandLeft);
			const FSwing Measured = MeasureSwing(During, &ReadHandLeft);
			if (Reference.Amplitude <= UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				return Skip(Out, TEXT("o braço não balança na corrida livre"));
			}
			const double Offset = FVector::Dist(Reference.Center, Measured.Center);
			const double Ratio = Measured.Amplitude / Reference.Amplitude;
			return Decide(Out, Offset <= MaxOffset && Ratio >= MinSwing && Ratio <= MaxSwing, FString::Printf(TEXT("%.1f cm, %.2f vezes"), Offset, Ratio));
		};
	}

	/** De First a Next, com o braço controlado, as pernas dão a mesma passada e deslizam o mesmo que na corrida livre. */
	FCheck LegsKeepRunning(FName Free, FName First, FName Next)
	{
		return [Free, First, Next](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double MinSwing = 0.7;
			constexpr double MaxSwing = 1.4;
			// O p95 de um trecho curto oscila de uma repetição para outra.
			constexpr double SlideFactor = 1.25;
			constexpr double SlideMargin = 5.0;
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Pernas seguem correndo de %s a %s"), *First.ToString(), *Next.ToString()), true,
				FString::Printf(TEXT("passada de %.1f a %.1f vezes a da corrida livre; deslizamento p95 até %.2f vezes o dela + %.0f cm/s"), MinSwing, MaxSwing, SlideFactor, SlideMargin));
			const FSampleList Before = SamplesBetween(Observation, Free, RunUpSeconds, TNumericLimits<double>::Max());
			const FSampleList During = SamplesAcross(Observation, First, Next);
			if (Before.IsEmpty() || During.IsEmpty())
			{
				return SkipStep(Out, Before.IsEmpty() ? Free : First);
			}
			double Smallest = TNumericLimits<double>::Max();
			double Largest = 0.0;
			for (const FReadPoint Read : { &ReadBallLeft, &ReadBallRight })
			{
				const double Reference = MeasureSwing(Before, Read).Amplitude;
				if (Reference <= UE_DOUBLE_KINDA_SMALL_NUMBER)
				{
					return Skip(Out, TEXT("os pés não se movem na corrida livre"));
				}
				const double Ratio = MeasureSwing(During, Read).Amplitude / Reference;
				Smallest = FMath::Min(Smallest, Ratio);
				Largest = FMath::Max(Largest, Ratio);
			}
			const FHMDistribution SlideBefore = SlideOf(Before);
			const FHMDistribution SlideDuring = SlideOf(During);
			if (!SlideBefore.IsValid() || !SlideDuring.IsValid())
			{
				return Skip(Out, TEXT("deslizamento indisponível"));
			}
			return Decide(Out, Smallest >= MinSwing && Largest <= MaxSwing && SlideDuring.P95 <= SlideFactor * SlideBefore.P95 + SlideMargin,
				FString::Printf(TEXT("passada de %.2f a %.2f vezes; deslizamento de %.1f para %.1f cm/s"), Smallest, Largest, SlideBefore.P95, SlideDuring.P95));
		};
	}

	/** Entradas, trocas e cancelamentos levam a mão de um lugar a outro, sem teleportá-la. */
	FCheck HandNeverJumps(FName First, FName Next, double MaxSpeed)
	{
		return [First, Next, MaxSpeed](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Mão direita sem salto"), true, FString::Printf(TEXT("até %.0f cm/s em relação ao corpo"), MaxSpeed));
			const FSampleList Samples = SamplesAcross(Observation, First, Next).FilterByPredicate([](const FHMFrameSample* Sample) { return Sample->Has(EHMDataField::Hands); });
			if (Samples.Num() < 2)
			{
				return SkipStep(Out, First);
			}
			const double Fastest = FastestMotion(Samples, &ReadHandRight);
			return Decide(Out, Fastest <= MaxSpeed, FString::Printf(TEXT("%.0f cm/s"), Fastest));
		};
	}

	// --- Troca de perfil ---

	FCheck UsesProfile(FName Step, FName Profile)
	{
		return [Step, Profile](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double SwitchSeconds = 0.1;
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Perfil em %s"), *Step.ToString()), true, Profile.ToString());
			if (Observation.Procedural.IsEmpty())
			{
				return SkipProcedural(Out);
			}
			const FProceduralList Samples = ProceduralInStep(Observation, Step, SwitchSeconds);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const FHMProceduralSample* const* Wrong = Samples.FindByPredicate([Profile](const FHMProceduralSample* Sample) { return Sample->State.Profile != Profile; });
			return Decide(Out, !Wrong, Wrong ? (*Wrong)->State.Profile.ToString() : Profile.ToString());
		};
	}

	/** Como SteadySpeed, mas contra a velocidade que o perfil do próprio passo declara. */
	FCheck SteadyAtPace(FName Step)
	{
		return [Step](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double Tolerance = 0.10;
			const FHMStepPace* Pace = Observation.Paces.FindByPredicate([Step](const FHMStepPace& Entry) { return Entry.Label == Step; });
			const double Target = Pace ? Pace->DeclaredSpeed : 0.0;
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Velocidade do perfil em %s"), *Step.ToString()), true,
				Target > 0.0 ? FString::Printf(TEXT("%.0f a %.0f cm/s"), Target * (1.0 - Tolerance), Target * (1.0 + Tolerance)) : FString(TEXT("sem referência")));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 1.0 / 3.0);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Speed = MedianOf(Samples, [](const FHMFrameSample& Sample) { return Sample.HorizontalSpeed; });
			if (Target <= 0.0)
			{
				return Skip(Out, FString::Printf(TEXT("%.1f cm/s; o perfil não declara a velocidade"), Speed));
			}
			return Decide(Out, FMath::Abs(Speed - Target) <= Target * Tolerance, FString::Printf(TEXT("%.1f cm/s"), Speed));
		};
	}

	/** Nenhum quadro muda a velocidade mais do que uma aceleração plausível. A mais forte do original é a frenagem, de 2000 cm/s². */
	FCheck SpeedIsContinuous(FName First, FName Next, double MaxAcceleration)
	{
		return [First, Next, MaxAcceleration](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Velocidade sem salto"), true, FString::Printf(TEXT("até %.0f cm/s² entre quadros"), MaxAcceleration));
			const FSampleList Samples = SamplesAcross(Observation, First, Next);
			if (Samples.Num() < 2)
			{
				return SkipStep(Out, First);
			}
			double Strongest = 0.0;
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				const FHMFrameSample& Before = *Samples[Index - 1];
				const FHMFrameSample& After = *Samples[Index];
				if (After.FrameNumber == Before.FrameNumber + 1 && After.DeltaTime > UE_DOUBLE_SMALL_NUMBER)
				{
					Strongest = FMath::Max(Strongest, FMath::Abs(After.HorizontalSpeed - Before.HorizontalSpeed) / After.DeltaTime);
				}
			}
			return Decide(Out, Strongest <= MaxAcceleration, FString::Printf(TEXT("%.0f cm/s²"), Strongest));
		};
	}

	/** Logo após cada troca, pelve e pés não se movem mais depressa do que a própria corrida já os move. */
	FCheck PoseIsContinuous(const TArray<FName>& Runs)
	{
		return [Runs](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			constexpr double WatchSeconds = 0.5;
			constexpr double Factor = 1.25;
			constexpr double Margin = 30.0;
			const FHMCheckResult Out = MakeCheck(TEXT("Pose sem salto nas trocas"), true,
				FString::Printf(TEXT("pelve e pés até %.2f vezes a velocidade da corrida estável + %.0f cm/s"), Factor, Margin));

			FSampleList Steady;
			FSampleList Switching;
			for (int32 Index = 0; Index < Runs.Num(); ++Index)
			{
				const FSampleList InStep = Observation.SamplesInStep(Runs[Index]);
				Steady.Append(TailFraction(InStep, 0.5));
				if (Index > 0)
				{
					// Inclui o último quadro antes da troca: é entre ele e o seguinte que um salto apareceria.
					const FSampleList Previous = Observation.SamplesInStep(Runs[Index - 1]);
					if (!Previous.IsEmpty())
					{
						Switching.Add(Previous.Last());
					}
					Switching.Append(SamplesBetween(Observation, Runs[Index], 0.0, WatchSeconds));
				}
			}
			if (Steady.Num() < 2 || Switching.Num() < 2)
			{
				return Skip(Out, TEXT("sem amostras válidas ao redor das trocas"));
			}

			struct FPoint
			{
				const TCHAR* Name;
				FReadPoint Read;
			};
			bool bPassed = true;
			TArray<FString> Parts;
			for (const FPoint& Point : { FPoint{ TEXT("pelve"), &ReadPelvis }, FPoint{ TEXT("pé esquerdo"), &ReadBallLeft }, FPoint{ TEXT("pé direito"), &ReadBallRight } })
			{
				const double Limit = Factor * FastestMotion(Steady, Point.Read) + Margin;
				const double Fastest = FastestMotion(Switching, Point.Read);
				bPassed &= Fastest <= Limit;
				Parts.Add(FString::Printf(TEXT("%s %.0f de %.0f"), Point.Name, Fastest, Limit));
			}
			return Decide(Out, bPassed, FString::Printf(TEXT("%s cm/s"), *FString::Join(Parts, TEXT(", "))));
		};
	}

	// --- Construção das definições ---

	FHMTestStep WithInput(FHMTestStep Out, double From, double To)
	{
		Out.InputScale = FVector2D(From, To);
		return Out;
	}

	FHMTestStep WithTurn(FHMTestStep Out, float ControlYawRate)
	{
		Out.ControlYawRate = ControlYawRate;
		return Out;
	}

	FHMTestStep WithProfile(FHMTestStep Out, FName Profile)
	{
		Out.Profile = Profile;
		return Out;
	}

	FHMTestStep WithBody(FHMTestStep Out, EHMBodyTestAction Action, const FHMBodyControlRequest& Body = FHMBodyControlRequest())
	{
		Out.BodyAction = Action;
		Out.Body = Body;
		return Out;
	}

	/** Mão direita erguida à frente do corpo, como quem segura um objeto. Alvo no referencial do ator, com origem nos pés. */
	FHMBodyControlRequest RaiseRightArm(const TCHAR* Label, int32 Priority, const FVector& Hand)
	{
		FHMBodyControlRequest Out;
		Out.Region = EHMBodyRegion::RightArm;
		Out.Mode = EHMBodyControlMode::Override;
		Out.Priority = Priority;
		Out.Label = Label;
		Out.Target.bUseEffector = true;
		Out.Target.EffectorLocation = Hand;
		Out.Target.ElbowDirection = FVector(0.0, 0.45, -0.9);
		return Out;
	}

	void AddInputTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			// Avança até 11 m dos 60 m livres.
			FHMTestDefinition Test = Define(TEXT("HM_031"), TEXT("Caminhada com intensidade analógica"), TEXT("Track.Start"), false,
				TEXT("Entrada SINTÉTICA: não há controle físico; a deflexão da alavanca é injetada e cresce de 20% a 100% durante seis segundos, com o modo andar ligado."),
				TEXT("A velocidade cresce com a deflexão até a da caminhada, sem trocar de marcha."));
			Test.Requires = EHMTestCapability::Walk | EHMTestCapability::Analog;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), WithInput(Move(TEXT("Ramp"), 6.0f, 0.0, EGait::Walk), 0.2, 1.0), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { SpeedFollowsStick(TEXT("Ramp"), ForwardSpeed(EGait::Walk)), MatchesDesiredSpeed(TEXT("Ramp"), ForwardSpeed(EGait::Walk), 0.10),
				PassesThroughGaits(TEXT("Ramp"), { EHMGait::Walk }), EndsAtSpeed(TEXT("Ramp"), ForwardSpeed(EGait::Walk), 0.90, 1.10),
				TravelHeading(TEXT("Ramp"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança até 32 m dos 60 m livres.
			FHMTestDefinition Test = Define(TEXT("HM_032"), TEXT("Transição gradual de caminhada para corrida"), TEXT("Track.Start"), false,
				TEXT("Entrada SINTÉTICA: a deflexão da alavanca é injetada e cresce de 30% a 100% em cinco segundos e volta a 30% em outros cinco. Nenhum botão de marcha é usado."),
				TEXT("O personagem passa da caminhada à corrida uma única vez na subida e volta uma única vez na descida."));
			Test.Requires = EHMTestCapability::Analog;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), WithInput(Move(TEXT("Up"), 5.0f), 0.3, 1.0), WithInput(Move(TEXT("Down"), 5.0f), 1.0, 0.3), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { PassesThroughGaits(TEXT("Up"), { EHMGait::Walk, EHMGait::Run }), PassesThroughGaits(TEXT("Down"), { EHMGait::Run, EHMGait::Walk }),
				EndsAtSpeed(TEXT("Up"), ForwardSpeed(EGait::Run), 0.85, 1.10), EndsAtSpeed(TEXT("Down"), ForwardSpeed(EGait::Walk), 0.20, 1.10),
				TravelHeading(TEXT("Up"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			FHMTestDefinition Test = Define(TEXT("HM_033"), TEXT("Entradas curtas sucessivas"), TEXT("Track.Start"), false,
				TEXT("Seis toques de 0,15 s para a frente, com 0,25 s de pausa entre eles."),
				TEXT("Cada toque produz um pequeno avanço, e a velocidade morre antes do toque seguinte."));
			TArray<TPair<FName, FName>> Taps;
			Test.Steps.Add(Wait(TEXT("Idle"), 0.5f));
			for (int32 Index = 1; Index <= 6; ++Index)
			{
				const FString Tap = FString::Printf(TEXT("Tap%d"), Index);
				const FString Rest = FString::Printf(TEXT("Rest%d"), Index);
				Test.Steps.Add(Move(*Tap, 0.15f));
				Test.Steps.Add(Wait(*Rest, 0.25f));
				Taps.Emplace(FName(*Tap), FName(*Rest));
			}
			Test.Steps.Add(Wait(TEXT("Stop"), 1.5f));
			Test.Checks = { AnswersEachTap(Taps), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
			// Avanços menores que um passo: não há passada para medir.
			AddCommonChecks(Test, false);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança cerca de 19 m e 4 m para a direita.
			FHMTestDefinition Test = Define(TEXT("HM_034"), TEXT("Cancelamento de frenagem"), TEXT("Track.Start"), false,
				TEXT("Correndo, solta a entrada por 0,10 s e retoma na mesma direção; depois por 0,15 s e retoma a 45 graus."),
				TEXT("A frenagem é interrompida sem parar o personagem, que recupera a velocidade."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Run"), 1.6f), Wait(TEXT("Release1"), 0.10f), Move(TEXT("Resume1"), 1.2f), Wait(TEXT("Release2"), 0.15f),
				Move(TEXT("Resume2"), 1.2f, 45.0), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Run"), ForwardSpeed(EGait::Run)), KeepsMoving(TEXT("Release1"), TEXT("Stop"), 50.0), SteadySpeed(TEXT("Resume1"), ForwardSpeed(EGait::Run)),
				SteadySpeed(TEXT("Resume2"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("Resume2"), 45.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddTurningTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			// Vai a 16 m e volta; nunca recua além do marcador.
			FHMTestDefinition Test = Define(TEXT("HM_035"), TEXT("Sprint seguido de reversão"), TEXT("Track.Start"), false,
				TEXT("Sprint de 2,5 s e, sem pausa, corrida na direção oposta."),
				TEXT("O personagem freia, vira o corpo e corre de volta na velocidade de corrida."));
			Test.Requires = EHMTestCapability::Sprint;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Sprint"), 2.5f, 0.0, EGait::Sprint), Move(TEXT("Reverse"), 2.5f, 180.0), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Sprint"), ForwardSpeed(EGait::Sprint)), TravelHeading(TEXT("Reverse"), 180.0), BodyYaw(TEXT("Reverse"), 180.0),
				SteadySpeed(TEXT("Reverse"), ForwardSpeed(EGait::Run)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Na corrida do original, 500 cm/s, os raios são de 8,0, 5,0 e 3,2 m. Fica dentro da zona 2.
			FHMTestDefinition Test = Define(TEXT("HM_036"), TEXT("Curvas contínuas de raios diferentes"), TEXT("Circle.Start"), false,
				TEXT("Corrida contínua à direita em três raios, do mais aberto ao mais fechado, sem reta entre eles."),
				TEXT("Mantém a velocidade de corrida e acompanha a curvatura de cada trecho."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), MoveTurning(TEXT("Wide"), 3.0f, 35.8f), MoveTurning(TEXT("Medium"), 3.0f, 57.3f), MoveTurning(TEXT("Tight"), 4.0f, 89.5f), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { TurnsThrough(TEXT("Wide"), 107.4, 20.0), TurnsThrough(TEXT("Medium"), 171.9, 20.0), TurnsThrough(TEXT("Tight"), 358.0, 20.0),
				SteadySpeed(TEXT("Wide"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("Medium"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("Tight"), ForwardSpeed(EGait::Run)),
				BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			FHMTestDefinition Test = Define(TEXT("HM_037"), TEXT("Movimento em oito"), TEXT("Circle.Start"), false,
				TEXT("Quatro círculos correndo, alternando direita e esquerda sem reta entre eles."),
				TEXT("Completa cada círculo e troca o lado da curva mantendo a velocidade."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), MoveTurning(TEXT("Right1"), 4.0f, 90.0f), MoveTurning(TEXT("Left1"), 4.0f, -90.0f),
				MoveTurning(TEXT("Right2"), 4.0f, 90.0f), MoveTurning(TEXT("Left2"), 4.0f, -90.0f), Wait(TEXT("Stop"), 1.5f) };
			// A velocidade segue o controle com atraso, e esse atraso muda de lado a cada troca: por isso a tolerância maior.
			Test.Checks = { TurnsThrough(TEXT("Right1"), 360.0, 50.0), TurnsThrough(TEXT("Left1"), -360.0, 50.0), TurnsThrough(TEXT("Right2"), 360.0, 50.0), TurnsThrough(TEXT("Left2"), -360.0, 50.0),
				SteadySpeed(TEXT("Right1"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("Left1"), ForwardSpeed(EGait::Run)),
				SteadySpeed(TEXT("Right2"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("Left2"), ForwardSpeed(EGait::Run)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança cerca de 24 m e afasta-se até 4 m para a direita.
			FHMTestDefinition Test = Define(TEXT("HM_038"), TEXT("Mudanças de direção em sequência"), TEXT("Track.Start"), false,
				TEXT("Correndo, cinco mudanças seguidas entre 60 graus à direita e 60 graus à esquerda, uma a cada 0,9 s, e a volta à direção inicial."),
				TEXT("Assume cada nova direção antes da mudança seguinte e recupera a velocidade no trecho final."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Ahead"), 1.4f), Move(TEXT("Zig1"), 0.9f, 60.0), Move(TEXT("Zag1"), 0.9f, -60.0), Move(TEXT("Zig2"), 0.9f, 60.0),
				Move(TEXT("Zag2"), 0.9f, -60.0), Move(TEXT("Zig3"), 0.9f, 60.0), Move(TEXT("Out"), 1.2f), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Ahead"), ForwardSpeed(EGait::Run)), EndsHeading(TEXT("Zig1"), 60.0), EndsHeading(TEXT("Zag1"), -60.0), EndsHeading(TEXT("Zig2"), 60.0),
				EndsHeading(TEXT("Zag2"), -60.0), EndsHeading(TEXT("Zig3"), 60.0), EndsHeading(TEXT("Out"), 0.0), SteadySpeed(TEXT("Out"), ForwardSpeed(EGait::Run)),
				BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddGroundTests(TArray<FHMTestDefinition>& Tests)
	{
		// Na caminhada, no plano e nas rampas, a pelve do original não passa de 240 cm/s na vertical.
		constexpr double MaxPelvisSpeed = 300.0;
		/** Tempo que qualquer perfil leva para parar a partir da caminhada. */
		constexpr double StopSeconds = 0.8;
		{
			// Para a cerca de 5 m do marcador, 2 m depois do começo da rampa.
			FHMTestDefinition Test = Define(TEXT("HM_039"), TEXT("Parada em superfície inclinada"), TEXT("Ramp15.Bottom"), false,
				TEXT("Anda até a rampa de 15 graus, para sobre ela e permanece três segundos."),
				TEXT("Para sem escorregar, com os pés apoiados na inclinação."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.bRouteForAll = true;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Move(TEXT("WalkUp"), 2.6f, 0.0, EGait::Walk), StopFrom(TEXT("Stop"), 3.0f, EGait::Walk) };
			Test.Checks = { SlopeDuring(TEXT("Stop"), 15.0), HoldsPosition(TEXT("Stop"), StopSeconds, 2.0), FeetRest(TEXT("Stop"), 2.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Para a cerca de 4,5 m do marcador; o lance tem oito degraus, de 3,0 a 5,4 m.
			FHMTestDefinition Test = Define(TEXT("HM_040"), TEXT("Permanência em escada"), TEXT("Stairs18.Bottom"), false,
				TEXT("Sobe andando até o meio do primeiro lance, para e permanece quatro segundos."),
				TEXT("Fica imóvel no degrau, com os dois pés apoiados."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.bRouteForAll = true;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Move(TEXT("Climb"), 2.25f, 0.0, EGait::Walk), StopFrom(TEXT("Stand"), 4.0f, EGait::Walk) };
			Test.Checks = { RestsAtHeight(TEXT("Stand"), 30.0, 140.0), HoldsPosition(TEXT("Stand"), StopSeconds, 2.0), FeetRest(TEXT("Stand"), 2.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Termina a cerca de 8 m do marcador, 5 m rampa acima.
			FHMTestDefinition Test = Define(TEXT("HM_041"), TEXT("Transição de piso plano para rampa"), TEXT("Ramp15.Bottom"), false,
				TEXT("Anda três metros no plano e segue rampa acima, sem mudar a entrada."),
				TEXT("Entra na rampa no mesmo passo, sem tropeço da pelve nem perda de velocidade."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.bRouteForAll = true;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Move(TEXT("Walk"), 4.0f, 0.0, EGait::Walk), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { SlopeDuring(TEXT("Walk"), 15.0), HeightChange(125.0, 25.0), PelvisMovesSmoothly(TEXT("Walk"), MaxPelvisSpeed),
				SteadySpeed(TEXT("Walk"), ForwardSpeed(EGait::Walk)), TravelHeading(TEXT("Walk"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Termina a cerca de 11 m do marcador: a rampa acaba a 9,5 m.
			FHMTestDefinition Test = Define(TEXT("HM_042"), TEXT("Transição de rampa para piso plano"), TEXT("Ramp15.Top"), false,
				TEXT("Desce a rampa andando e segue no plano, sem mudar a entrada."),
				TEXT("Sai da rampa no mesmo passo, sem salto da pelve nem perda de contato com o chão."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.bRouteForAll = true;
			Test.Steps = { StopFrom(TEXT("Idle"), 0.5f, EGait::Walk), Move(TEXT("Walk"), 5.5f, 0.0, EGait::Walk), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { SlopeDuring(TEXT("Walk"), 15.0), HeightChange(-210.0, 12.0), PelvisMovesSmoothly(TEXT("Walk"), MaxPelvisSpeed),
				SteadySpeed(TEXT("Walk"), ForwardSpeed(EGait::Walk)), TravelHeading(TEXT("Walk"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			/*
			 * O marcador fica a 3 m do primeiro degrau. O personagem nasce ao lado dele, com a borda 5 cm à direita do centro
			 * da cápsula e já na altura do degrau: vindo de baixo, a cápsula ficaria presa no espelho.
			 */
			FHMTestDefinition Test = Define(TEXT("HM_043"), TEXT("Contato de um só pé em degrau"), TEXT("Stairs18.Bottom"), false,
				TEXT("Parado de lado para o primeiro degrau, com o pé direito sobre ele e o esquerdo no piso de baixo."),
				TEXT("Cada pé apoia na altura do piso que tem embaixo, e o corpo não sai do lugar."));
			Test.InitialConditions = TEXT("Parado na borda do primeiro degrau de Stairs18, de lado para ele, sem entrada.");
			Test.StartOffset = FTransform(FRotator(0.0, -90.0, 0.0), FVector(295.0, 0.0, 18.0));
			Test.Steps = { Wait(TEXT("Stand"), 4.0f) };
			Test.Checks = { FeetSpanStep(TEXT("Stand"), 18.0, 5.0), FeetRest(TEXT("Stand"), 2.0), StaysStill(), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test, false);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddRestTests(TArray<FHMTestDefinition>& Tests)
	{
		{
			FHMTestDefinition Test = Define(TEXT("HM_044"), TEXT("Parado por tempo prolongado"), TEXT("Track.Start"), false,
				TEXT("Trinta segundos sem nenhuma entrada."),
				TEXT("O personagem não sai do lugar, os pés ficam onde estão e a pose nunca congela."));
			Test.Steps = { Wait(TEXT("Idle"), 30.0f) };
			Test.Checks = { StaysStill(), FeetStayPlanted(3.0), PoseStaysAlive(TEXT("Idle"), 5.0, 0.3), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test, false);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança até 28 m dos 60 m livres.
			FHMTestDefinition Test = Define(TEXT("HM_045"), TEXT("Recuperação respiratória após sprint"), TEXT("Track.Start"), false,
				TEXT("Sprint de quatro segundos, parada e vinte segundos de recuperação."),
				TEXT("O esforço sobe no sprint e cai aos poucos na recuperação, e a respiração acompanha."));
			Test.Requires = EHMTestCapability::Sprint | EHMTestCapability::LocomotionProfile;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Sprint"), 4.0f, 0.0, EGait::Sprint), Wait(TEXT("Recover"), 20.0f) };
			Test.Checks = { SteadySpeed(TEXT("Sprint"), ForwardSpeed(EGait::Sprint)), EffortRisesAndRecovers(TEXT("Sprint"), TEXT("Recover")),
				BreathFollowsEffort(TEXT("Sprint"), TEXT("Recover")), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddProfileSwitchTest(TArray<FHMTestDefinition>& Tests)
	{
		// Avança até 32 m dos 60 m livres.
		FHMTestDefinition Test = Define(TEXT("HM_049"), TEXT("Troca de perfis em movimento"), TEXT("Track.Start"), false,
			TEXT("Correndo em linha reta, o perfil de locomoção passa de Original a Realistic e a Responsive, sem soltar a entrada."),
			TEXT("Cada perfil assume a sua velocidade, sem salto de velocidade nem de pose nas trocas."));
		Test.Requires = EHMTestCapability::LocomotionProfile;
		Test.Steps = { WithProfile(Wait(TEXT("Idle"), 0.5f), TEXT("Original")), WithProfile(Move(TEXT("RunOriginal"), 2.0f), TEXT("Original")),
			WithProfile(Move(TEXT("RunRealistic"), 2.0f), TEXT("Realistic")), WithProfile(Move(TEXT("RunResponsive"), 2.0f), TEXT("Responsive")), Wait(TEXT("Stop"), 1.5f) };
		Test.Checks = { UsesProfile(TEXT("RunOriginal"), TEXT("Original")), UsesProfile(TEXT("RunRealistic"), TEXT("Realistic")), UsesProfile(TEXT("RunResponsive"), TEXT("Responsive")),
			SteadyAtPace(TEXT("RunOriginal")), SteadyAtPace(TEXT("RunRealistic")), SteadyAtPace(TEXT("RunResponsive")),
			SpeedIsContinuous(TEXT("RunOriginal"), TEXT("Stop"), 3000.0), PoseIsContinuous({ TEXT("RunOriginal"), TEXT("RunRealistic"), TEXT("RunResponsive") }),
			TravelHeading(TEXT("RunResponsive"), 0.0), BecomesAirborne(false), StopsAtEnd() };
		AddCommonChecks(Test);
		Tests.Add(MoveTemp(Test));
	}

	void AddLongSequenceTest(TArray<FHMTestDefinition>& Tests)
	{
		// Fica dentro da zona 2: até 16 m à frente e 17 m à direita do marcador.
		FHMTestDefinition Test = Define(TEXT("HM_050"), TEXT("Sequência longa combinada"), TEXT("Pivot.Start"), false,
			TEXT("Anda, corre, vira, acelera em sprint, reverte, para, corre em curva para os dois lados, volta a andar e para."),
			TEXT("Cada comando é atendido no tempo, sem perder o rumo nem a velocidade da marcha, e o personagem termina parado e de pé."));
		Test.Requires = EHMTestCapability::Walk | EHMTestCapability::Sprint;
		Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Walk"), 1.8f, 0.0, EGait::Walk), Move(TEXT("Run"), 1.5f), Move(TEXT("TurnRight"), 1.2f, 90.0),
			Move(TEXT("Sprint"), 1.2f, 90.0, EGait::Sprint), Move(TEXT("Reverse"), 1.5f, -90.0), Wait(TEXT("Pause"), 0.8f),
			WithTurn(Move(TEXT("CurveRight"), 4.0f, 180.0), 90.0f), WithTurn(Move(TEXT("CurveLeft"), 2.0f, 180.0), -90.0f),
			Move(TEXT("WalkOut"), 1.7f, 180.0, EGait::Walk), StopFrom(TEXT("Stand"), 2.0f, EGait::Walk) };
		// Depois das curvas o controle está virado para trás: andar "para trás" nele é andar na direção do marcador.
		Test.Checks = { SteadySpeed(TEXT("Walk"), ForwardSpeed(EGait::Walk)), SteadySpeed(TEXT("Run"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("TurnRight"), 90.0),
			SteadySpeed(TEXT("Sprint"), ForwardSpeed(EGait::Sprint)), EndsHeading(TEXT("Reverse"), -90.0), TurnsThrough(TEXT("CurveRight"), 360.0, 45.0),
			TurnsThrough(TEXT("CurveLeft"), -180.0, 45.0), SteadySpeed(TEXT("CurveRight"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("WalkOut"), ForwardSpeed(EGait::Walk)),
			TravelHeading(TEXT("WalkOut"), 0.0), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
		AddCommonChecks(Test);
		Tests.Add(MoveTemp(Test));
	}
}

void HumanMotion::TestLibraryPrivate::AddLocomotionPhase2Tests(TArray<FHMTestDefinition>& Tests)
{
	using namespace HumanMotion::TestLibraryPhase2Private;

	AddInputTests(Tests);
	AddTurningTests(Tests);
	AddGroundTests(Tests);
	AddRestTests(Tests);
	AddProfileSwitchTest(Tests);
	AddLongSequenceTest(Tests);
}

void HumanMotion::TestLibraryPrivate::AddBodyControlTests(TArray<FHMTestDefinition>& Tests)
{
	using namespace HumanMotion::Checks;
	using namespace HumanMotion::TestLibraryPhase2Private;

	const FVector Front(38.0, 18.0, 122.0);
	const FVector Raised(30.0, 30.0, 150.0);
	/** Transições dos pedidos (FHMBodyControlRequest) e a do cancelamento, que o componente fixa. s. */
	constexpr double RequestBlend = 0.25;
	constexpr double CancelBlend = 0.12;
	/** O dobro da mão na corrida livre, medida em até 581 cm/s. */
	constexpr double MaxHandSpeed = 1200.0;

	const FHMBodyControlRequest First = RaiseRightArm(TEXT("A"), 1, Front);
	const FHMBodyControlRequest Second = RaiseRightArm(TEXT("B"), 5, Raised);
	const FHMBodyControlRequest Third = RaiseRightArm(TEXT("C"), 1, Raised);
	{
		// Avança até 33 m dos 60 m livres.
		FHMTestDefinition Test = Define(TEXT("HM_046"), TEXT("Controle parcial do braço direito"), TEXT("Track.Start"), false,
			TEXT("Correndo, um sistema pede o braço direito, ergue a mão por três segundos e o devolve."),
			TEXT("Só o braço direito muda: a mão vai ao alvo e volta, enquanto o esquerdo balança e as pernas seguem correndo."));
		Test.Requires = EHMTestCapability::BodyControl;
		Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("RunFree"), 2.0f), WithBody(Move(TEXT("RunControlled"), 3.0f), EHMBodyTestAction::Request, First),
			WithBody(Move(TEXT("RunReleased"), 1.5f), EHMBodyTestAction::Release, First), Wait(TEXT("Stop"), 1.5f) };
		Test.Checks = { AnswersAction(TEXT("RunControlled")), AnswersAction(TEXT("RunReleased")), WeightAtEndOf(TEXT("RunFree"), TEXT("A"), 0.0, 0.0),
			WeightAtEndOf(TEXT("RunControlled"), TEXT("A"), 0.99, 1.0), WeightAtEndOf(TEXT("RunReleased"), TEXT("A"), 0.0, 0.0), WeightsAreContinuous(RequestBlend),
			HandReaches(TEXT("RunControlled"), Front, 10.0), HandNeverJumps(TEXT("RunControlled"), TEXT("Stop"), MaxHandSpeed), LeftArmKeepsSwinging(TEXT("RunFree"), TEXT("RunControlled")),
			LegsKeepRunning(TEXT("RunFree"), TEXT("RunControlled"), TEXT("RunReleased")), SteadySpeed(TEXT("RunControlled"), ForwardSpeed(EGait::Run)),
			SteadySpeed(TEXT("RunReleased"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("RunControlled"), 0.0), BecomesAirborne(false), StopsAtEnd() };
		AddCommonChecks(Test);
		Tests.Add(MoveTemp(Test));
	}
	{
		/*
		 * A segura o braço; B, mais importante, o toma e depois o devolve. C empata com A e espera. D não diz quem pede e é
		 * recusado. O solicitante de A é destruído e C, que esperava, assume. Avança até 48 m dos 60 m livres.
		 */
		FHMTestDefinition Test = Define(TEXT("HM_047"), TEXT("Conflito entre solicitações corporais"), TEXT("Track.Start"), false,
			TEXT("Correndo, vários sistemas disputam o braço direito: prioridade maior, empate, pedido sem solicitante e solicitante destruído."),
			TEXT("Vence sempre o de maior prioridade; no empate, o mais antigo. O pedido inválido é recusado e o órfão devolve o braço sozinho."));
		Test.Requires = EHMTestCapability::BodyControl;
		Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("RunFree"), 2.0f), WithBody(Move(TEXT("HoldA"), 1.0f), EHMBodyTestAction::Request, First),
			WithBody(Move(TEXT("OverrideB"), 1.0f), EHMBodyTestAction::Request, Second), WithBody(Move(TEXT("ReleaseB"), 1.2f), EHMBodyTestAction::Release, Second),
			WithBody(Move(TEXT("TieC"), 0.8f), EHMBodyTestAction::Request, Third), WithBody(Move(TEXT("InvalidD"), 0.4f), EHMBodyTestAction::RequestWithoutRequester, RaiseRightArm(TEXT("D"), 9, Raised)),
			WithBody(Move(TEXT("OrphanA"), 1.0f), EHMBodyTestAction::DestroyRequester, First), WithBody(Move(TEXT("End"), 0.8f), EHMBodyTestAction::CancelAll), Wait(TEXT("Stop"), 1.5f) };
		Test.Checks = { AnswersAction(TEXT("HoldA")), AnswersAction(TEXT("OverrideB")), AnswersAction(TEXT("ReleaseB")), AnswersAction(TEXT("TieC"), EHMBodyControlResult::Queued),
			AnswersAction(TEXT("InvalidD"), EHMBodyControlResult::InvalidRequester), AnswersAction(TEXT("OrphanA")) };
		AddWinnerChecks(Test, TEXT("HoldA"), TEXT("A"), {});
		AddWinnerChecks(Test, TEXT("OverrideB"), TEXT("B"), { FName(TEXT("A")) });
		AddWinnerChecks(Test, TEXT("ReleaseB"), TEXT("A"), { FName(TEXT("B")) });
		AddWinnerChecks(Test, TEXT("TieC"), TEXT("A"), { FName(TEXT("C")) });
		AddWinnerChecks(Test, TEXT("InvalidD"), TEXT("A"), { FName(TEXT("C")), FName(TEXT("D")) });
		AddWinnerChecks(Test, TEXT("OrphanA"), TEXT("C"), { FName(TEXT("A")) });
		AddWinnerChecks(Test, TEXT("End"), NAME_None, { FName(TEXT("A")), FName(TEXT("B")), FName(TEXT("C")) });
		Test.Checks.Append({ WeightsAreContinuous(CancelBlend), HandNeverJumps(TEXT("HoldA"), TEXT("Stop"), MaxHandSpeed), LegsKeepRunning(TEXT("RunFree"), TEXT("HoldA"), TEXT("Stop")),
			SteadySpeed(TEXT("OverrideB"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("OrphanA"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("End"), ForwardSpeed(EGait::Run)),
			TravelHeading(TEXT("OrphanA"), 0.0), BecomesAirborne(false), StopsAtEnd() });
		AddCommonChecks(Test);
		Tests.Add(MoveTemp(Test));
	}
	{
		// A entra devagar e é cancelado a meio caminho; depois C espera por B até a prioridade dele mudar. Avança até 40 m.
		FHMBodyControlRequest Slow = First;
		Slow.BlendInTime = 0.6f;
		FHMBodyControlRequest Holder = Second;
		Holder.Priority = 1;
		FHMBodyControlRequest Promoted = RaiseRightArm(TEXT("C"), 1, Front);
		FHMBodyControlRequest Raise = Promoted;
		Raise.Priority = 5;
		FHMTestDefinition Test = Define(TEXT("HM_048"), TEXT("Cancelamento de controle corporal"), TEXT("Track.Start"), false,
			TEXT("Correndo, um pedido é cancelado no meio da entrada. Depois, um pedido em espera recebe prioridade maior e toma o braço."),
			TEXT("O braço volta à locomoção sem salto, a troca de prioridade vale na hora e as pernas não percebem nada."));
		Test.Requires = EHMTestCapability::BodyControl;
		Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("RunFree"), 2.0f), WithBody(Move(TEXT("BlendIn"), 0.3f), EHMBodyTestAction::Request, Slow),
			WithBody(Move(TEXT("Cancel"), 1.0f), EHMBodyTestAction::CancelAll), WithBody(Move(TEXT("HoldB"), 1.0f), EHMBodyTestAction::Request, Holder),
			WithBody(Move(TEXT("QueueC"), 0.8f), EHMBodyTestAction::Request, Promoted), WithBody(Move(TEXT("PromoteC"), 1.0f), EHMBodyTestAction::SetPriority, Raise),
			WithBody(Move(TEXT("End"), 0.8f), EHMBodyTestAction::CancelAll), Wait(TEXT("Stop"), 1.5f) };
		Test.Checks = { AnswersAction(TEXT("BlendIn")), WeightAtEndOf(TEXT("BlendIn"), TEXT("A"), 0.2, 0.9), AnswersAction(TEXT("HoldB")),
			AnswersAction(TEXT("QueueC"), EHMBodyControlResult::Queued), AnswersAction(TEXT("PromoteC")) };
		AddWinnerChecks(Test, TEXT("Cancel"), NAME_None, { FName(TEXT("A")) });
		AddWinnerChecks(Test, TEXT("HoldB"), TEXT("B"), {});
		AddWinnerChecks(Test, TEXT("QueueC"), TEXT("B"), { FName(TEXT("C")) });
		AddWinnerChecks(Test, TEXT("PromoteC"), TEXT("C"), { FName(TEXT("B")) });
		AddWinnerChecks(Test, TEXT("End"), NAME_None, { FName(TEXT("B")), FName(TEXT("C")) });
		Test.Checks.Append({ WeightsAreContinuous(CancelBlend), HandNeverJumps(TEXT("BlendIn"), TEXT("Stop"), MaxHandSpeed), LegsKeepRunning(TEXT("RunFree"), TEXT("BlendIn"), TEXT("Stop")),
			SteadySpeed(TEXT("Cancel"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("PromoteC"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("Cancel"), 0.0),
			BecomesAirborne(false), StopsAtEnd() });
		AddCommonChecks(Test);
		Tests.Add(MoveTemp(Test));
	}
}
