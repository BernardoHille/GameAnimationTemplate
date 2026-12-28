// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Telemetry/HMFootSlideAnalyzer.h"

#include "Algo/MinElement.h"

FHMFootSlideAnalyzer::FHMFootSlideAnalyzer(const FHMFootSlideSettings& InSettings)
	: Settings(InSettings)
{
	Reset();
}

void FHMFootSlideAnalyzer::Reset()
{
	bHasPrevious = false;
	bPreviousContact = false;
	WarmupRemaining = Settings.WarmupSamples;
	bStanceActive = false;
	Stance = FHMFootStance();
	StanceDriftVector = FVector::ZeroVector;
	LastTime = 0.0;
	SlideSpeeds.Reset();
	AuditSpeeds.Reset();
	Stances.Reset();
	TimeAboveModerate = 0.0;
	TimeAboveSevere = 0.0;
	ValidTime = 0.0;
	Discontinuities = 0;
	bInDiscontinuity = false;
	LastSource = EHMContactSource::Unavailable;
}

EHMFootSlideState FHMFootSlideAnalyzer::Classify(double SlideSpeed) const
{
	if (SlideSpeed >= Settings.SevereSpeed)
	{
		return EHMFootSlideState::Severe;
	}
	return SlideSpeed >= Settings.ModerateSpeed ? EHMFootSlideState::Moderate : EHMFootSlideState::Stable;
}

bool FHMFootSlideAnalyzer::ResolveContact(const FHMFootInput& Input, bool bGrounded, EHMContactSource& OutSource) const
{
	if (Input.bHasContactCurve)
	{
		OutSource = EHMContactSource::AnimCurve;
		const float Threshold = bPreviousContact ? Settings.ContactExitThreshold : Settings.ContactEnterThreshold;
		return bGrounded && Input.NormalizedContact >= Threshold;
	}
	if (Input.SoleHeights.Num() > 0)
	{
		OutSource = EHMContactSource::Geometric;
		return bGrounded && *Algo::MinElement(Input.SoleHeights) <= Settings.ContactHeight;
	}
	OutSource = EHMContactSource::Unavailable;
	return false;
}

void FHMFootSlideAnalyzer::EndStance(EHMStanceEndReason Reason)
{
	if (!bStanceActive)
	{
		return;
	}
	bStanceActive = false;
	Stance.EndReason = Reason;
	Stance.NetDrift = StanceDriftVector.Size();
	// Um apoio de um único frame não tem deslocamento mensurável.
	if (bAccumulate && Stance.NumSamples > 0)
	{
		Stances.Add(Stance);
	}
}

void FHMFootSlideAnalyzer::Finish()
{
	EndStance(EHMStanceEndReason::SessionEnded);
}

FHMFootSlideSample FHMFootSlideAnalyzer::Update(const FHMFootInput& Input, const FHMFootFrameContext& Context)
{
	FHMFootSlideSample Out;
	Out.bHasSoleHeight = Input.SoleHeights.Num() > 0;
	Out.SoleHeight = Out.bHasSoleHeight ? *Algo::MinElement(Input.SoleHeights) : 0.0;

	const bool bDeltaValid = Context.DeltaTime > UE_DOUBLE_SMALL_NUMBER && Context.DeltaTime <= Settings.MaxValidDeltaTime;
	bool bContinuous = bHasPrevious && bDeltaValid && !Context.bDiscontinuity
		&& Input.SolePoints.Num() > 0 && Input.SolePoints.Num() == Previous.SolePoints.Num();

	const FVector Normal = Input.SurfaceNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector BaseDelta = Input.BaseVelocity * Context.DeltaTime;

	// Uma sola acima da velocidade plausível indica teleporte ou reinicialização não sinalizada.
	if (bContinuous)
	{
		const double BallSpeed = ((Input.BallBone - Previous.BallBone) - BaseDelta).Size() / Context.DeltaTime;
		bContinuous = BallSpeed <= Settings.MaxPlausibleFootSpeed;
	}

	if (!bContinuous && bHasPrevious)
	{
		EndStance(EHMStanceEndReason::Discontinuity);
		bPreviousContact = false;
		WarmupRemaining = Settings.WarmupSamples;
		// Vários quadros seguidos sem continuidade são uma única interrupção.
		Discontinuities += bInDiscontinuity ? 0 : 1;
		bInDiscontinuity = true;
	}
	else
	{
		bInDiscontinuity = false;
	}

	EHMContactSource Source = EHMContactSource::Unavailable;
	const bool bContact = ResolveContact(Input, Context.bGrounded, Source);
	// Um frame isolado sem pose não apaga a origem usada no restante da sessão.
	LastSource = Source != EHMContactSource::Unavailable ? Source : LastSource;
	Out.ContactSource = Source;
	Out.bInContact = bContact;

	const bool bStateChanged = bHasPrevious && Context.MovementStateKey != PreviousContext.MovementStateKey;
	if (bStanceActive && (!bContact || bStateChanged))
	{
		EndStance(!Context.bGrounded ? EHMStanceEndReason::LeftGround
			: bStateChanged ? EHMStanceEndReason::MovementStateChanged
			: EHMStanceEndReason::ContactReleased);
	}

	const bool bWarm = WarmupRemaining <= 0;
	if (WarmupRemaining > 0)
	{
		--WarmupRemaining;
	}

	if (bContact && !bStanceActive && bWarm)
	{
		bStanceActive = true;
		Stance = FHMFootStance();
		// A primeira amostra cobre o intervalo desde o frame anterior quando o contato já existia nele.
		const bool bCoversPreviousInterval = bContinuous && bPreviousContact && !bStateChanged;
		Stance.StartTime = Context.Time - (bCoversPreviousInterval ? Context.DeltaTime : 0.0);
		StanceDriftVector = FVector::ZeroVector;
	}

	if (bContinuous && bWarm)
	{
		// Métrica histórica: limiar único nos dois frames, sem histerese, componente horizontal do ball, mesmo modo.
		const FVector BallDelta = Input.BallBone - Previous.BallBone;
		Out.AuditHorizontalSpeed = BallDelta.Size2D() / Context.DeltaTime;
		Out.bAuditValid = !bStateChanged && Input.bHasContactCurve && Previous.bHasContactCurve
			&& Input.NormalizedContact > Settings.ContactEnterThreshold
			&& Previous.NormalizedContact > Settings.ContactEnterThreshold;
		if (Out.bAuditValid && bAccumulate)
		{
			AuditSpeeds.Add(Out.AuditHorizontalSpeed);
		}

		if (bContact && bPreviousContact && !bStateChanged)
		{
			// Procura o ponto da sola com menor movimento tangencial. Pontos claramente erguidos nos dois frames não
			// podem ser pivô; se todos estiverem erguidos (pé flutuando), considera todos.
			double BestSquared = TNumericLimits<double>::Max();
			FVector BestTangent = FVector::ZeroVector;
			const auto Evaluate = [&](bool bOnlyTouching)
			{
				for (int32 Index = 0; Index < Input.SolePoints.Num(); ++Index)
				{
					if (bOnlyTouching && Input.SoleHeights.IsValidIndex(Index) && Previous.SoleHeights.IsValidIndex(Index)
						&& Input.SoleHeights[Index] > Settings.ContactHeight && Previous.SoleHeights[Index] > Settings.ContactHeight)
					{
						continue;
					}
					const FVector Delta = Input.SolePoints[Index] - Previous.SolePoints[Index] - BaseDelta;
					const FVector Tangent = Delta - Normal * FVector::DotProduct(Delta, Normal);
					if (Tangent.SizeSquared() < BestSquared)
					{
						BestSquared = Tangent.SizeSquared();
						BestTangent = Tangent;
					}
				}
				return BestSquared < TNumericLimits<double>::Max();
			};
			if (!Evaluate(true))
			{
				Evaluate(false);
			}

			const double Distance = FMath::Sqrt(BestSquared);
			Out.bValid = true;
			Out.SlideSpeed = Distance / Context.DeltaTime;

			if (bStanceActive)
			{
				StanceDriftVector += BestTangent;
				Stance.Path += Distance;
				Stance.Duration += Context.DeltaTime;
				Stance.MaxDrift = FMath::Max(Stance.MaxDrift, StanceDriftVector.Size());
				Stance.MaxSpeed = FMath::Max(Stance.MaxSpeed, Out.SlideSpeed);
				++Stance.NumSamples;
			}
			if (bAccumulate)
			{
				SlideSpeeds.Add(Out.SlideSpeed);
				ValidTime += Context.DeltaTime;
				TimeAboveModerate += Out.SlideSpeed >= Settings.ModerateSpeed ? Context.DeltaTime : 0.0;
				TimeAboveSevere += Out.SlideSpeed >= Settings.SevereSpeed ? Context.DeltaTime : 0.0;
			}
		}
	}

	if (bStanceActive)
	{
		Out.bHasStance = true;
		Out.StancePath = Stance.Path;
		Out.StanceDrift = StanceDriftVector.Size();
		Out.StanceTime = Stance.Duration;
	}
	Out.State = Out.bValid ? Classify(Out.SlideSpeed) : EHMFootSlideState::Unavailable;

	Previous = Input;
	PreviousContext = Context;
	bPreviousContact = bContact;
	bHasPrevious = true;
	LastTime = Context.Time;
	return Out;
}

FHMFootSlideSummary FHMFootSlideAnalyzer::Summarize() const
{
	FHMFootSlideSummary Out;
	Out.SlideSpeed = HumanMotion::Statistics::Summarize(SlideSpeeds);
	Out.AuditHorizontalSpeed = HumanMotion::Statistics::SummarizeAudit(AuditSpeeds);

	TArray<double> Paths;
	TArray<double> Durations;
	Paths.Reserve(Stances.Num());
	Durations.Reserve(Stances.Num());
	for (const FHMFootStance& Item : Stances)
	{
		Paths.Add(Item.Path);
		Durations.Add(Item.Duration);
	}
	Out.StancePath = HumanMotion::Statistics::Summarize(Paths);
	Out.StanceDuration = HumanMotion::Statistics::Summarize(Durations);

	Out.ValidContactTime = ValidTime;
	Out.PercentTimeAboveModerate = ValidTime > 0.0 ? 100.0 * TimeAboveModerate / ValidTime : 0.0;
	Out.PercentTimeAboveSevere = ValidTime > 0.0 ? 100.0 * TimeAboveSevere / ValidTime : 0.0;
	Out.NumStances = Stances.Num();
	Out.NumDiscontinuities = Discontinuities;
	Out.ContactSource = LastSource;
	return Out;
}
