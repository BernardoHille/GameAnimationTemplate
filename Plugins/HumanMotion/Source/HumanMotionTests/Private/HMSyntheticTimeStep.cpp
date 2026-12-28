// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMSyntheticTimeStep.h"

#include "Engine/Engine.h"
#include "Misc/App.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMSyntheticTimeStep)

bool UHMSyntheticTimeStep::Install(const TConstArrayView<float> FrameTimes)
{
	if (!GEngine || FrameTimes.IsEmpty())
	{
		return false;
	}
	for (const float Seconds : FrameTimes)
	{
		if (!IsValidFrameTime(Seconds))
		{
			return false;
		}
	}
	UEngineCustomTimeStep* const Current = GEngine->GetCustomTimeStep();
	UHMSyntheticTimeStep* TimeStep = Cast<UHMSyntheticTimeStep>(Current);
	if (Current && !TimeStep)
	{
		return false;
	}
	if (!TimeStep)
	{
		TimeStep = NewObject<UHMSyntheticTimeStep>(GetTransientPackage());
	}
	if (TimeStep->Handover == EHandover::Leaving)
	{
		// A saída já tinha começado: o passo fixo é deste objeto e não pode sobrar ligado.
		FApp::SetUseFixedTimeStep(false);
	}
	TimeStep->Pattern = FrameTimes;
	TimeStep->Next = 0;
	TimeStep->Handover = EHandover::None;
	return Current == TimeStep || GEngine->SetCustomTimeStep(TimeStep);
}

void UHMSyntheticTimeStep::Uninstall()
{
	UHMSyntheticTimeStep* const TimeStep = GEngine ? Cast<UHMSyntheticTimeStep>(GEngine->GetCustomTimeStep()) : nullptr;
	if (TimeStep && TimeStep->Handover == EHandover::None)
	{
		TimeStep->Handover = EHandover::Requested;
	}
}

bool UHMSyntheticTimeStep::IsInstalled()
{
	const UHMSyntheticTimeStep* const TimeStep = GEngine ? Cast<UHMSyntheticTimeStep>(GEngine->GetCustomTimeStep()) : nullptr;
	return TimeStep && TimeStep->Handover == EHandover::None;
}

bool UHMSyntheticTimeStep::Initialize(UEngine* InEngine)
{
	return true;
}

void UHMSyntheticTimeStep::Shutdown(UEngine* InEngine)
{
	if (Handover == EHandover::Leaving)
	{
		FApp::SetUseFixedTimeStep(false);
	}
}

bool UHMSyntheticTimeStep::UpdateTimeStep(UEngine* InEngine)
{
	const double Seconds = Pattern[Next];
	Next = (Next + 1) % Pattern.Num();
	switch (Handover)
	{
	case EHandover::Requested:
		// O motor guarda por dentro a hora do último quadro que ele mesmo contou, e o primeiro depois deste relógio teria a duração do
		// teste inteiro. Um quadro de passo fixo acerta essa hora.
		Handover = EHandover::Leaving;
		FApp::SetFixedDeltaTime(Seconds);
		FApp::SetUseFixedTimeStep(true);
		return true;
	case EHandover::Leaving:
		// SetCustomTimeStep chama Shutdown, que desliga o passo fixo. Este objeto continua vivo até a próxima coleta.
		InEngine->SetCustomTimeStep(nullptr);
		return true;
	default:
		break;
	}
	UpdateApplicationLastTime();
	FApp::SetDeltaTime(Seconds);
	FApp::SetCurrentTime(FApp::GetCurrentTime() + Seconds);
	FApp::SetIdleTime(0.0);
	return false;
}

ECustomTimeStepSynchronizationState UHMSyntheticTimeStep::GetSynchronizationState() const
{
	return ECustomTimeStepSynchronizationState::Synchronized;
}
