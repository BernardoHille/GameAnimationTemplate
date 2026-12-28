// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Telemetry/HMTelemetryTypes.h"

/** Análise de uma sessão já gravada. Funções puras, sem mundo nem UObject. */
namespace HumanMotion::Analysis
{
	inline constexpr double StartSpeedThreshold = 10.0; // cm/s
	inline constexpr double StopSpeedThreshold = 5.0;   // cm/s
	inline constexpr double SteadySpeedFraction = 0.95;
	inline constexpr double ResampleRate = 60.0;        // Hz

	/**
	 * Métricas de movimento. Usa os eventos InputStart/InputRelease quando existem; senão, deriva-os das transições de
	 * FHMFrameSample::DesiredDirection. Latências são medidas a partir do PRIMEIRO InputStart e do ÚLTIMO InputRelease.
	 * Frames com bValid == false quebram a série: nenhuma derivada atravessa uma quebra.
	 */
	HUMANMOTION_API FHMMotionSummary AnalyzeMotion(TConstArrayView<FHMFrameSample> Samples, TConstArrayView<FHMTelemetryEvent> Events);

	/**
	 * Primeira e segunda derivadas de um sinal vetorial amostrado irregularmente: reamostra linearmente a SampleRate e
	 * aplica Savitzky-Golay quadrático de 7 pontos. As bordas (3 amostras de cada lado) são descartadas.
	 * Times precisa ser estritamente crescente. Devolve falso se houver menos de 7 amostras reamostradas.
	 */
	HUMANMOTION_API bool SavitzkyGolayDerivatives(TConstArrayView<double> Times, TConstArrayView<FVector2D> Values, double SampleRate,
		TArray<FVector2D>& OutFirst, TArray<FVector2D>& OutSecond);
}
