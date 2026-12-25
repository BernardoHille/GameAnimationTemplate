// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMTestTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMTestTypes)

TArray<const FHMFrameSample*> FHMTestObservation::SamplesInStep(FName Label) const
{
	static const FName StepEvent(TEXT("Step"));

	const FString LabelText = Label.ToString();
	double Start = 0.0;
	double End = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FHMTelemetryEvent& Event : Events)
	{
		if (Event.Name != StepEvent)
		{
			continue;
		}
		if (bFound)
		{
			End = Event.Time;
			break;
		}
		if (Event.Detail == LabelText)
		{
			Start = Event.Time;
			bFound = true;
		}
	}

	TArray<const FHMFrameSample*> Out;
	if (!bFound)
	{
		return Out;
	}
	for (const FHMFrameSample& Sample : Samples)
	{
		if (Sample.bValid && Sample.Time >= Start && Sample.Time < End)
		{
			Out.Add(&Sample);
		}
	}
	return Out;
}

double FHMTestDefinition::GetDuration() const
{
	double Total = 0.0;
	for (const FHMTestStep& Step : Steps)
	{
		Total += Step.Duration;
	}
	return Total;
}
