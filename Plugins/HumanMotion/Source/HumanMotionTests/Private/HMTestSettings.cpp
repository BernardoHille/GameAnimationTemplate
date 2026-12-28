// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMTestSettings.h"

#include "Input/HMInputProfile.h"
#include "Telemetry/HMSkeletonProfile.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMTestSettings)

TOptional<double> FHMOriginalReference::Find(FName Metric) const
{
	float Value = -1.0f;
	if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, FootSlideP95))
	{
		Value = FootSlideP95;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, StancePathMedian))
	{
		Value = StancePathMedian;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, FootPenetrationP95))
	{
		Value = FootPenetrationP95;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, WindowDragMean))
	{
		Value = WindowDragMean;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, WindowDragP95))
	{
		Value = WindowDragP95;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, WindowDragMax))
	{
		Value = WindowDragMax;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, WindowScrapeP95))
	{
		Value = WindowScrapeP95;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, RestYawError))
	{
		Value = RestYawError;
	}
	else if (Metric == GET_MEMBER_NAME_CHECKED(FHMOriginalReference, MoveToError))
	{
		Value = MoveToError;
	}
	return Value >= 0.0f ? TOptional<double>(static_cast<double>(Value)) : TOptional<double>();
}
