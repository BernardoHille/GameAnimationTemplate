// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Locomotion/HMCharacterLocomotionProfile.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMCharacterLocomotionProfile)

#define LOCTEXT_NAMESPACE "HMCharacterLocomotionProfile"

const FHMGaitSettings& UHMCharacterLocomotionProfile::GetGait(EHMGait Gait) const
{
	switch (Gait)
	{
	case EHMGait::Walk:
		return Walk;
	case EHMGait::Sprint:
		return Sprint;
	case EHMGait::Run:
	default:
		return Run;
	}
}

#if WITH_EDITOR
EDataValidationResult UHMCharacterLocomotionProfile::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult ParentResult = Super::IsDataValid(Context);
	const uint32 PreviousErrors = Context.GetNumErrors();

	if (ProfileName.IsNone())
	{
		Context.AddError(LOCTEXT("NoName", "ProfileName está vazio: o perfil não poderia ser escolhido pelo nome nem identificado nos relatórios."));
	}

	// Um passthrough ignora os outros campos: valores ruins neles não têm efeito.
	if (!bPassthrough)
	{
		const auto CheckGait = [&Context](const FHMGaitSettings& Gait, const FText& Name)
		{
			if (Gait.Speed <= 0.0f)
			{
				Context.AddError(FText::Format(LOCTEXT("GaitSpeed", "{0}: Speed precisa ser maior que zero."), Name));
			}
			if (Gait.MinSpeed > Gait.Speed)
			{
				Context.AddError(FText::Format(LOCTEXT("GaitMinSpeed", "{0}: MinSpeed ({1}) é maior que Speed ({2})."), Name, Gait.MinSpeed, Gait.Speed));
			}
			if (Gait.Acceleration <= 0.0f || Gait.AccelerationAtSpeed <= 0.0f)
			{
				Context.AddError(FText::Format(LOCTEXT("GaitAcceleration", "{0}: as acelerações precisam ser maiores que zero."), Name));
			}
			if (Gait.BrakingDeceleration <= 0.0f || Gait.SlowdownDeceleration <= 0.0f)
			{
				Context.AddError(FText::Format(LOCTEXT("GaitBraking", "{0}: as frenagens precisam ser maiores que zero."), Name));
			}
		};
		CheckGait(Walk, LOCTEXT("Walk", "Walk"));
		CheckGait(Run, LOCTEXT("Run", "Run"));
		CheckGait(Sprint, LOCTEXT("Sprint", "Sprint"));

		if (Analog.RunExit > Analog.RunEnter)
		{
			Context.AddError(FText::Format(LOCTEXT("RunLimits", "Analog: RunExit ({0}) é maior que RunEnter ({1}); a marcha alternaria sem parar."),
				Analog.RunExit, Analog.RunEnter));
		}
		if (Analog.DeadZone >= Analog.Saturation)
		{
			Context.AddError(LOCTEXT("DeadZone", "Analog: DeadZone precisa ser menor que Saturation."));
		}
		if (Braking.MinMatchScale > Braking.MaxMatchScale)
		{
			Context.AddError(FText::Format(LOCTEXT("MatchLimits", "Braking: MinMatchScale ({0}) é maior que MaxMatchScale ({1})."),
				Braking.MinMatchScale, Braking.MaxMatchScale));
		}
		if (Idle.BreakMinDelay > Idle.BreakMaxDelay)
		{
			Context.AddError(LOCTEXT("BreakDelays", "Idle: BreakMinDelay é maior que BreakMaxDelay."));
		}
		if (Idle.Breaks.Contains(nullptr))
		{
			Context.AddError(LOCTEXT("EmptyBreak", "Idle: há uma posição vazia em Breaks."));
		}
	}

	if (Context.GetNumErrors() > PreviousErrors || ParentResult == EDataValidationResult::Invalid)
	{
		return EDataValidationResult::Invalid;
	}
	return EDataValidationResult::Valid;
}
#endif

#undef LOCTEXT_NAMESPACE
