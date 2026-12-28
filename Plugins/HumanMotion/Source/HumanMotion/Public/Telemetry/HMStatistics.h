// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMStatistics.generated.h"

/** Resumo de uma distribuição. Se NumSamples == 0, nenhum campo é significativo (dado indisponível). */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMDistribution
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	int32 NumSamples = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	double Mean = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	double StdDev = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	double Min = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	double Median = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	double P95 = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	double P99 = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Statistics")
	double Max = 0.0;

	bool IsValid() const { return NumSamples > 0; }
};

namespace HumanMotion::Statistics
{
	/** Percentil por interpolação linear (tipo 7, o mesmo do NumPy). Fraction em [0,1]. Values precisa estar ordenado. */
	HUMANMOTION_API double PercentileSorted(TConstArrayView<double> SortedValues, double Fraction);

	/** Percentil por índice inteiro floor(n * f), idêntico ao usado na auditoria. Só para comparação histórica. */
	HUMANMOTION_API double AuditPercentileSorted(TConstArrayView<double> SortedValues, double Fraction);

	/** Ignora valores não finitos. */
	HUMANMOTION_API FHMDistribution Summarize(TConstArrayView<double> Values);

	/** Igual a Summarize, mas com os percentis calculados pelo método da auditoria. */
	HUMANMOTION_API FHMDistribution SummarizeAudit(TConstArrayView<double> Values);
}
