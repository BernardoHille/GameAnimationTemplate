// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Telemetry/HMStatistics.h"

namespace HumanMotion::Statistics
{
	double PercentileSorted(TConstArrayView<double> SortedValues, double Fraction)
	{
		const int32 Num = SortedValues.Num();
		if (Num == 0)
		{
			return 0.0;
		}
		const double Position = FMath::Clamp(Fraction, 0.0, 1.0) * (Num - 1);
		const int32 Lower = FMath::FloorToInt32(Position);
		const int32 Upper = FMath::Min(Lower + 1, Num - 1);
		return FMath::Lerp(SortedValues[Lower], SortedValues[Upper], Position - Lower);
	}

	double AuditPercentileSorted(TConstArrayView<double> SortedValues, double Fraction)
	{
		const int32 Num = SortedValues.Num();
		if (Num == 0)
		{
			return 0.0;
		}
		return SortedValues[FMath::Clamp(FMath::FloorToInt32(Num * Fraction), 0, Num - 1)];
	}

	namespace Private
	{
		template <typename PercentileFn>
		FHMDistribution Build(TConstArrayView<double> Values, PercentileFn&& Percentile)
		{
			TArray<double> Sorted;
			Sorted.Reserve(Values.Num());
			for (const double Value : Values)
			{
				if (FMath::IsFinite(Value))
				{
					Sorted.Add(Value);
				}
			}

			FHMDistribution Out;
			Out.NumSamples = Sorted.Num();
			if (Out.NumSamples == 0)
			{
				return Out;
			}
			Sorted.Sort();

			double Sum = 0.0;
			for (const double Value : Sorted)
			{
				Sum += Value;
			}
			Out.Mean = Sum / Out.NumSamples;

			double SquaredError = 0.0;
			for (const double Value : Sorted)
			{
				SquaredError += FMath::Square(Value - Out.Mean);
			}
			Out.StdDev = Out.NumSamples > 1 ? FMath::Sqrt(SquaredError / (Out.NumSamples - 1)) : 0.0;

			Out.Min = Sorted[0];
			Out.Max = Sorted.Last();
			Out.Median = Percentile(Sorted, 0.50);
			Out.P95 = Percentile(Sorted, 0.95);
			Out.P99 = Percentile(Sorted, 0.99);
			return Out;
		}
	}

	FHMDistribution Summarize(TConstArrayView<double> Values)
	{
		return Private::Build(Values, [](TConstArrayView<double> Sorted, double Fraction) { return PercentileSorted(Sorted, Fraction); });
	}

	FHMDistribution SummarizeAudit(TConstArrayView<double> Values)
	{
		return Private::Build(Values, [](TConstArrayView<double> Sorted, double Fraction) { return AuditPercentileSorted(Sorted, Fraction); });
	}
}
