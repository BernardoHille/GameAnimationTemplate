// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMTestTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMTestTypes)

const FHMBodyControlStatus* FHMBodyControlSample::Find(const FName Label) const
{
	return Controls.FindByPredicate([Label](const FHMBodyControlStatus& Control) { return Control.Label == Label; });
}

double FHMBodyControlSample::WeightOf(const FName Label) const
{
	const FHMBodyControlStatus* Control = Find(Label);
	return Control ? static_cast<double>(Control->AppliedWeight) : 0.0;
}

bool FHMTestObservation::FindStep(const FName Label, double& OutStart, double& OutEnd) const
{
	static const FName StepEvent(TEXT("Step"));

	const FString LabelText = Label.ToString();
	OutStart = 0.0;
	OutEnd = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FHMTelemetryEvent& Event : Events)
	{
		if (Event.Name != StepEvent)
		{
			continue;
		}
		if (bFound)
		{
			OutEnd = Event.Time;
			break;
		}
		if (Event.Detail == LabelText)
		{
			OutStart = Event.Time;
			bFound = true;
		}
	}
	return bFound;
}

TArray<const FHMFrameSample*> FHMTestObservation::SamplesInStep(const FName Label) const
{
	TArray<const FHMFrameSample*> Out;
	double Start = 0.0;
	double End = 0.0;
	if (!FindStep(Label, Start, End))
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
