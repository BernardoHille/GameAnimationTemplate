// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Telemetry/HMMotionAnalysis.h"

#include "Algo/BinarySearch.h"
#include "Misc/Optional.h"

namespace HumanMotion::MotionAnalysisPrivate
{
	/** Amostra válida reduzida ao que a linha do tempo precisa. Os tempos são estritamente crescentes. */
	struct FPoint
	{
		double Time = 0.0;
		double Speed = 0.0;
		/** Distância horizontal acumulada. Só é comparável dentro do mesmo trecho contínuo. */
		double Path = 0.0;
		int32 Segment = 0;
	};

	bool IsUsable(const FHMFrameSample& Sample)
	{
		return Sample.bValid && FMath::IsFinite(Sample.Time) && FMath::IsFinite(Sample.HorizontalSpeed)
			&& !Sample.ActorLocation.ContainsNaN() && !Sample.Velocity.ContainsNaN();
	}

	bool HasInput(const FHMFrameSample& Sample)
	{
		return Sample.Has(EHMDataField::DesiredDirection) && !Sample.DesiredDirection.IsNearlyZero();
	}

	/** Primeiro InputStart e último InputRelease. Cada um é derivado da direção desejada só se não houver evento. */
	void ResolveInputTimes(TConstArrayView<FHMFrameSample> Samples, TConstArrayView<FHMTelemetryEvent> SessionEvents,
		TOptional<double>& OutStart, TOptional<double>& OutRelease)
	{
		for (const FHMTelemetryEvent& Event : SessionEvents)
		{
			if (!FMath::IsFinite(Event.Time))
			{
				continue;
			}
			if (Event.Name == HumanMotion::Events::InputStart)
			{
				OutStart = OutStart.IsSet() ? FMath::Min(OutStart.GetValue(), Event.Time) : Event.Time;
			}
			else if (Event.Name == HumanMotion::Events::InputRelease)
			{
				OutRelease = OutRelease.IsSet() ? FMath::Max(OutRelease.GetValue(), Event.Time) : Event.Time;
			}
		}

		const bool bDeriveStart = !OutStart.IsSet();
		const bool bDeriveRelease = !OutRelease.IsSet();
		if (!bDeriveStart && !bDeriveRelease)
		{
			return;
		}

		// Sessão que já começa com entrada ativa não tem transição: o início verdadeiro é desconhecido.
		bool bHasPrevious = false;
		bool bPreviousInput = false;
		for (const FHMFrameSample& Sample : Samples)
		{
			if (!IsUsable(Sample) || !Sample.Has(EHMDataField::DesiredDirection))
			{
				continue;
			}
			const bool bInput = HasInput(Sample);
			if (bHasPrevious && bInput != bPreviousInput)
			{
				if (bInput && bDeriveStart && !OutStart.IsSet())
				{
					OutStart = Sample.Time;
				}
				else if (!bInput && bDeriveRelease)
				{
					OutRelease = Sample.Time;
				}
			}
			bPreviousInput = bInput;
			bHasPrevious = true;
		}
	}

	/** Eventos da sessão. Sem nenhum evento de entrada (gravação manual), as transições da direção desejada fazem o papel deles. */
	TArray<FHMTelemetryEvent> MakeInputTimeline(TConstArrayView<FHMFrameSample> Samples, TConstArrayView<FHMTelemetryEvent> SessionEvents)
	{
		TArray<FHMTelemetryEvent> Timeline(SessionEvents.GetData(), SessionEvents.Num());
		if (Timeline.ContainsByPredicate([](const FHMTelemetryEvent& Event)
			{
				return Event.Name == HumanMotion::Events::InputStart || Event.Name == HumanMotion::Events::InputRelease;
			}))
		{
			return Timeline;
		}
		const FHMFrameSample* Previous = nullptr;
		for (const FHMFrameSample& Sample : Samples)
		{
			if (!IsUsable(Sample) || !Sample.Has(EHMDataField::DesiredDirection))
			{
				continue;
			}
			if (Previous && HasInput(Sample) != HasInput(*Previous))
			{
				FHMTelemetryEvent& Event = Timeline.AddDefaulted_GetRef();
				Event.Time = Sample.Time;
				Event.Name = HasInput(Sample) ? HumanMotion::Events::InputStart : HumanMotion::Events::InputRelease;
			}
			Previous = &Sample;
		}
		return Timeline;
	}

	/** Instante do cruzamento entre duas amostras vizinhas do mesmo segmento. */
	double CrossingTime(const FPoint& Before, const FPoint& After, double Threshold)
	{
		if (Before.Speed == After.Speed)
		{
			return After.Time;
		}
		const double Alpha = FMath::Clamp((Threshold - Before.Speed) / (After.Speed - Before.Speed), 0.0, 1.0);
		return FMath::Lerp(Before.Time, After.Time, Alpha);
	}

	/** Primeira subida acima de Threshold a partir de From. Indisponível se a velocidade já estava acima dele. */
	TOptional<double> FindRise(TConstArrayView<FPoint> Points, double From, double Threshold)
	{
		const FPoint* Previous = nullptr;
		for (const FPoint& Point : Points)
		{
			if (Point.Time >= From && Point.Speed > Threshold)
			{
				// Se a subida aconteceu dentro de uma quebra, o instante dela é desconhecido.
				if (!Previous || Previous->Segment != Point.Segment || Previous->Speed > Threshold)
				{
					return TOptional<double>();
				}
				return FMath::Max(From, CrossingTime(*Previous, Point, Threshold));
			}
			Previous = &Point;
		}
		return TOptional<double>();
	}

	/**
	 * Queda abaixo de StopSpeedThreshold depois da qual a velocidade não volta a passar de StartSpeedThreshold: passar
	 * por zero em uma inversão não é parar. Indisponível se já estava parado em From, se nunca parou ou se a parada
	 * aconteceu dentro de uma quebra.
	 */
	TOptional<double> FindStop(TConstArrayView<FPoint> Points, double From)
	{
		TOptional<double> Stop;
		bool bCrossingSeen = false;
		const FPoint* Previous = nullptr;
		bool bEvaluated = false;
		for (const FPoint& Point : Points)
		{
			if (Point.Time >= From)
			{
				const bool bMoving = Point.Speed >= Analysis::StopSpeedThreshold;
				const bool bWasMoving = Previous && Previous->Speed >= Analysis::StopSpeedThreshold;
				if (!bEvaluated && !bMoving && !bWasMoving)
				{
					return TOptional<double>();
				}
				bEvaluated = true;

				if (!bMoving && bWasMoving && !Stop.IsSet())
				{
					Stop = FMath::Max(From, CrossingTime(*Previous, Point, Analysis::StopSpeedThreshold));
					bCrossingSeen = Previous->Segment == Point.Segment;
				}
				else if (Point.Speed > Analysis::StartSpeedThreshold)
				{
					Stop.Reset();
				}
			}
			Previous = &Point;
		}
		return bCrossingSeen ? Stop : TOptional<double>();
	}

	/** Primeira soltura depois de Start em que o personagem parou antes da entrada seguinte: ali termina o primeiro movimento. */
	TOptional<double> FindFirstHoldEnd(TConstArrayView<FPoint> Points, TConstArrayView<FHMTelemetryEvent> SessionEvents, double Start)
	{
		for (const FHMTelemetryEvent& Release : SessionEvents)
		{
			if (Release.Name != HumanMotion::Events::InputRelease || Release.Time <= Start)
			{
				continue;
			}
			double Next = TNumericLimits<double>::Max();
			for (const FHMTelemetryEvent& Event : SessionEvents)
			{
				if (Event.Name == HumanMotion::Events::InputStart && Event.Time > Release.Time)
				{
					Next = FMath::Min(Next, Event.Time);
				}
			}
			if (Points.ContainsByPredicate([&Release, Next](const FPoint& Point)
				{
					return Point.Time >= Release.Time && Point.Time <= Next && Point.Speed < Analysis::StopSpeedThreshold;
				}))
			{
				return Release.Time;
			}
		}
		return TOptional<double>();
	}

	/** Distância acumulada em um instante. Falso fora dos dados ou dentro de uma quebra. */
	bool FindPath(TConstArrayView<FPoint> Points, double Time, double& OutPath, int32& OutSegment)
	{
		const int32 Upper = Algo::LowerBoundBy(Points, Time, &FPoint::Time);
		if (!Points.IsValidIndex(Upper))
		{
			return false;
		}
		const FPoint& After = Points[Upper];
		OutSegment = After.Segment;
		OutPath = After.Path;
		if (After.Time > Time)
		{
			if (Upper == 0 || Points[Upper - 1].Segment != After.Segment)
			{
				return false;
			}
			const FPoint& Before = Points[Upper - 1];
			OutPath = FMath::Lerp(Before.Path, After.Path, (Time - Before.Time) / (After.Time - Before.Time));
		}
		return true;
	}

	TOptional<double> MedianSpeed(TConstArrayView<FPoint> Points, double From, double To)
	{
		TArray<double> Speeds;
		for (const FPoint& Point : Points)
		{
			if (Point.Time >= From && Point.Time <= To)
			{
				Speeds.Add(Point.Speed);
			}
		}
		if (Speeds.IsEmpty())
		{
			return TOptional<double>();
		}
		Speeds.Sort();
		return Statistics::PercentileSorted(Speeds, 0.5);
	}

	/** Acrescenta os módulos da aceleração e do jerk de um trecho contínuo. Trechos curtos demais não contribuem. */
	void AppendDerivatives(TConstArrayView<double> Times, TConstArrayView<FVector2D> Velocities,
		TArray<double>& OutAccelerations, TArray<double>& OutJerks)
	{
		TArray<FVector2D> First;
		TArray<FVector2D> Second;
		if (!Analysis::SavitzkyGolayDerivatives(Times, Velocities, Analysis::ResampleRate, First, Second))
		{
			return;
		}
		OutAccelerations.Reserve(OutAccelerations.Num() + First.Num());
		OutJerks.Reserve(OutJerks.Num() + Second.Num());
		for (const FVector2D& Value : First)
		{
			OutAccelerations.Add(Value.Size());
		}
		for (const FVector2D& Value : Second)
		{
			OutJerks.Add(Value.Size());
		}
	}

	void AppendSoleHeight(const FHMFootSlideSample& Slide, TArray<double>& OutPenetrations, TArray<double>& OutFloatings)
	{
		if (Slide.bInContact && Slide.bHasSoleHeight)
		{
			OutPenetrations.Add(FMath::Max(0.0, -Slide.SoleHeight));
			OutFloatings.Add(FMath::Max(0.0, Slide.SoleHeight));
		}
	}

	/** Latências, velocidade estável e frenagem. */
	void AnalyzeResponse(TConstArrayView<FPoint> Points, TConstArrayView<FHMTelemetryEvent> SessionEvents,
		const TOptional<double>& InputStart, const TOptional<double>& InputRelease, FHMMotionSummary& Out)
	{
		if (Points.IsEmpty())
		{
			return;
		}

		if (InputStart.IsSet())
		{
			const double Start = InputStart.GetValue();
			const TOptional<double> Motion = FindRise(Points, Start, Analysis::StartSpeedThreshold);
			if (Motion.IsSet())
			{
				Out.InputToMotionTime = FHMOptionalMetric(Motion.GetValue() - Start);
			}

			// Entrada mantida até o fim da sessão: o fim dos dados faz o papel da soltura.
			const bool bReleased = InputRelease.IsSet() && InputRelease.GetValue() > Start;
			double HeldUntil = bReleased ? InputRelease.GetValue() : Points.Last().Time;
			// A velocidade estável e o tempo até ela precisam descrever o mesmo movimento.
			if (const TOptional<double> FirstEnd = FindFirstHoldEnd(Points, SessionEvents, Start); FirstEnd.IsSet())
			{
				HeldUntil = FMath::Min(HeldUntil, FirstEnd.GetValue());
			}
			if (HeldUntil > Start)
			{
				const TOptional<double> Steady = MedianSpeed(Points, HeldUntil - (HeldUntil - Start) / 3.0, HeldUntil);
				if (Steady.IsSet())
				{
					Out.SteadySpeed = FHMOptionalMetric(Steady.GetValue());
					// Um personagem que não saiu do lugar não tem regime a atingir.
					if (Steady.GetValue() > Analysis::StartSpeedThreshold)
					{
						const TOptional<double> Reached = FindRise(Points, Start, Analysis::SteadySpeedFraction * Steady.GetValue());
						if (Reached.IsSet())
						{
							Out.TimeToSteadySpeed = FHMOptionalMetric(Reached.GetValue() - Start);
						}
					}
				}
			}
		}

		if (InputRelease.IsSet())
		{
			const double Release = InputRelease.GetValue();
			const TOptional<double> Stop = FindStop(Points, Release);
			if (Stop.IsSet())
			{
				Out.ReleaseToStopTime = FHMOptionalMetric(Stop.GetValue() - Release);

				double ReleasePath = 0.0;
				double StopPath = 0.0;
				int32 ReleaseSegment = INDEX_NONE;
				int32 StopSegment = INDEX_NONE;
				// Com uma quebra no meio da frenagem, parte do caminho é desconhecida.
				if (FindPath(Points, Release, ReleasePath, ReleaseSegment) && FindPath(Points, Stop.GetValue(), StopPath, StopSegment)
					&& ReleaseSegment == StopSegment)
				{
					Out.BrakingDistance = FHMOptionalMetric(StopPath - ReleasePath);
				}
			}
		}
	}
}

namespace HumanMotion::Analysis
{
	FHMMotionSummary AnalyzeMotion(TConstArrayView<FHMFrameSample> Samples, TConstArrayView<FHMTelemetryEvent> SessionEvents)
	{
		using namespace HumanMotion::MotionAnalysisPrivate;

		FHMMotionSummary Out;

		TArray<FPoint> Points;
		Points.Reserve(Samples.Num());

		TArray<double> SegmentTimes;
		TArray<FVector2D> SegmentVelocities;
		TArray<double> Accelerations;
		TArray<double> Jerks;
		TArray<double> YawRates;
		TArray<double> PelvisHeights;
		TArray<double> RootHeights;
		TArray<double> DirectionErrors;
		TArray<double> Penetrations;
		TArray<double> Floatings;
		TArray<double> RootOffsets;
		TArray<double> PelvisOffsets;
		TArray<double> FrameTimes;
		FrameTimes.Reserve(Samples.Num());

		double MinHeight = 0.0;
		double MaxHeight = 0.0;
		int32 Segment = 0;
		const FHMFrameSample* Previous = nullptr;

		const auto CloseSegment = [&]()
		{
			AppendDerivatives(SegmentTimes, SegmentVelocities, Accelerations, Jerks);
			SegmentTimes.Reset();
			SegmentVelocities.Reset();
			++Segment;
			Previous = nullptr;
		};

		for (const FHMFrameSample& Sample : Samples)
		{
			// Frames inválidos também entram: um engasgo invalida o movimento, mas é exatamente o que esta métrica mede.
			if (Sample.RealDeltaTime > 0.0)
			{
				FrameTimes.Add(Sample.RealDeltaTime * 1000.0);
			}

			if (!IsUsable(Sample) || (!Points.IsEmpty() && Sample.Time <= Points.Last().Time))
			{
				if (Previous)
				{
					CloseSegment();
				}
				continue;
			}

			FPoint Point;
			Point.Time = Sample.Time;
			Point.Speed = Sample.HorizontalSpeed;
			Point.Segment = Segment;
			if (Previous)
			{
				const double Step = FVector::Dist2D(Previous->ActorLocation, Sample.ActorLocation);
				Point.Path = Points.Last().Path + Step;
				Out.DistanceTravelled += Step;
				Out.MaxYawStep = FMath::Max(Out.MaxYawStep,
					FMath::Abs(FMath::FindDeltaAngleDegrees(Previous->ActorRotation.Yaw, Sample.ActorRotation.Yaw)));
			}

			const double Height = Sample.ActorLocation.Z;
			const double CapsuleBase = Height - Sample.CollisionHalfHeight;
			MinHeight = Points.IsEmpty() ? Height : FMath::Min(MinHeight, Height);
			MaxHeight = Points.IsEmpty() ? Height : FMath::Max(MaxHeight, Height);
			Points.Add(Point);
			SegmentTimes.Add(Sample.Time);
			SegmentVelocities.Add(FVector2D(Sample.Velocity.X, Sample.Velocity.Y));
			Previous = &Sample;

			Out.MaxHorizontalSpeed = FMath::Max(Out.MaxHorizontalSpeed, Sample.HorizontalSpeed);
			YawRates.Add(FMath::Abs(Sample.YawRate));
			if (Sample.Has(EHMDataField::Root))
			{
				RootHeights.Add(Sample.Root.Z - CapsuleBase);
				RootOffsets.Add(Sample.RootCapsuleOffset);
			}
			if (Sample.Has(EHMDataField::Pelvis))
			{
				PelvisHeights.Add(Sample.Pelvis.Z - CapsuleBase);
				PelvisOffsets.Add(Sample.PelvisCapsuleOffset);
			}
			// Parado contra uma parede não existe direção realizada para comparar com a desejada.
			if (HasInput(Sample) && Sample.HorizontalSpeed > StopSpeedThreshold)
			{
				DirectionErrors.Add(Sample.DesiredDirectionError);
			}
			AppendSoleHeight(Sample.FootLeft.Slide, Penetrations, Floatings);
			AppendSoleHeight(Sample.FootRight.Slide, Penetrations, Floatings);
		}
		CloseSegment();

		Out.VerticalRange = MaxHeight - MinHeight;
		Out.Acceleration = Statistics::Summarize(Accelerations);
		Out.Jerk = Statistics::Summarize(Jerks);
		Out.YawRate = Statistics::Summarize(YawRates);
		Out.PelvisHeight = Statistics::Summarize(PelvisHeights);
		Out.RootHeight = Statistics::Summarize(RootHeights);
		Out.DesiredDirectionError = Statistics::Summarize(DirectionErrors);
		Out.FootPenetration = Statistics::Summarize(Penetrations);
		Out.FootFloating = Statistics::Summarize(Floatings);
		Out.RootCapsuleOffset = Statistics::Summarize(RootOffsets);
		Out.PelvisCapsuleOffset = Statistics::Summarize(PelvisOffsets);
		Out.FrameTimeMs = Statistics::Summarize(FrameTimes);

		TOptional<double> InputStart;
		TOptional<double> InputRelease;
		ResolveInputTimes(Samples, SessionEvents, InputStart, InputRelease);
		AnalyzeResponse(Points, MakeInputTimeline(Samples, SessionEvents), InputStart, InputRelease, Out);
		return Out;
	}

	bool SavitzkyGolayDerivatives(TConstArrayView<double> Times, TConstArrayView<FVector2D> Values, double SampleRate,
		TArray<FVector2D>& OutFirst, TArray<FVector2D>& OutSecond)
	{
		OutFirst.Reset();
		OutSecond.Reset();

		constexpr int32 WindowSize = 7;
		if (Times.Num() < 2 || Times.Num() != Values.Num() || !FMath::IsFinite(SampleRate) || SampleRate <= 0.0)
		{
			return false;
		}
		for (int32 Index = 1; Index < Times.Num(); ++Index)
		{
			if (!(Times[Index] > Times[Index - 1]))
			{
				return false;
			}
		}

		// A folga impede que o arredondamento descarte a última amostra de uma série já alinhada a SampleRate.
		const double NumIntervals = FMath::FloorToDouble((Times.Last() - Times[0]) * SampleRate + 1.0e-6);
		if (!(NumIntervals >= WindowSize - 1) || NumIntervals >= static_cast<double>(MAX_int32))
		{
			return false;
		}
		const int32 NumUniform = static_cast<int32>(NumIntervals) + 1;

		TArray<FVector2D> Uniform;
		Uniform.Reserve(NumUniform);
		int32 Upper = 1;
		for (int32 Index = 0; Index < NumUniform; ++Index)
		{
			const double Time = FMath::Min(Times[0] + Index / SampleRate, Times.Last());
			while (Upper < Times.Num() - 1 && Times[Upper] < Time)
			{
				++Upper;
			}
			const double Alpha = FMath::Clamp((Time - Times[Upper - 1]) / (Times[Upper] - Times[Upper - 1]), 0.0, 1.0);
			Uniform.Add(FMath::Lerp(Values[Upper - 1], Values[Upper], Alpha));
		}

		// Ajuste de y = a + b*i + c*i² em i = -3..3: b = soma(i*y)/28 e 2c = soma((i²-4)*y)/42.
		static constexpr double FirstWeights[WindowSize] = { -3.0, -2.0, -1.0, 0.0, 1.0, 2.0, 3.0 };
		static constexpr double SecondWeights[WindowSize] = { 5.0, 0.0, -3.0, -4.0, -3.0, 0.0, 5.0 };
		const double FirstScale = SampleRate / 28.0;
		const double SecondScale = SampleRate * SampleRate / 42.0;

		const int32 NumOutputs = NumUniform - (WindowSize - 1);
		OutFirst.Reserve(NumOutputs);
		OutSecond.Reserve(NumOutputs);
		for (int32 Start = 0; Start < NumOutputs; ++Start)
		{
			FVector2D First = FVector2D::ZeroVector;
			FVector2D Second = FVector2D::ZeroVector;
			for (int32 Offset = 0; Offset < WindowSize; ++Offset)
			{
				First += Uniform[Start + Offset] * FirstWeights[Offset];
				Second += Uniform[Start + Offset] * SecondWeights[Offset];
			}
			OutFirst.Add(First * FirstScale);
			OutSecond.Add(Second * SecondScale);
		}
		return true;
	}
}
