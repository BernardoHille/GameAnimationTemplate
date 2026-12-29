// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "BodyControl/HMBodyControlArbiter.h"

#include "Algo/Sort.h"

namespace HumanMotion::BodyControlArbiterPrivate
{
	/** Folga da comparação de prazos: a soma dos quadros pode ficar um arredondamento aquém dele. s. */
	constexpr double AgeTolerance = 1.0e-6;

	/** O arredondamento também não pode decidir a fase. Nas pontas a curva é plana: este resto vale 3e-8 do peso. */
	constexpr double AlphaTolerance = 1.0e-4;

	bool IsValidTime(float Seconds)
	{
		return FMath::IsFinite(Seconds) && Seconds >= 0.0f;
	}

	bool IsValidWeight(float Weight)
	{
		return FMath::IsFinite(Weight) && Weight >= 0.0f && Weight <= 1.0f;
	}

	/** Distância até Root. Ordena a aplicação do tronco para as extremidades. */
	int32 GetDepth(EHMBodyRegion Region)
	{
		int32 Depth = 0;
		for (; Region != EHMBodyRegion::Root; Region = HumanMotion::BodyControl::GetParent(Region))
		{
			++Depth;
		}
		return Depth;
	}

	FString Describe(const FHMBodyControlRequest& Request)
	{
		return FString::Printf(TEXT("%s (%s, prioridade %d)"), *Request.Label.ToString(), *HumanMotion::BodyControl::ToString(Request.Region), Request.Priority);
	}

	FString Describe(FHMBodyControlHandle Handle, const FHMBodyControlRequest& Request)
	{
		return FString::Printf(TEXT("#%lld %s"), Handle.Id, *Describe(Request));
	}
}

EHMBodyControlResult FHMBodyControlArbiter::Request(const FHMBodyControlRequest& InRequest, FHMBodyControlHandle& OutHandle)
{
	using namespace HumanMotion::BodyControlArbiterPrivate;

	OutHandle = FHMBodyControlHandle();
	// O Exclusive de um objeto que já não existe não pode recusar ninguém.
	EndOrphans();

	const FEntry* Exclusive = Entries.FindByPredicate([&InRequest](const FEntry& Entry)
	{
		return !Entry.bEnding && Entry.Request.Mode == EHMBodyControlMode::Exclusive && Entry.Request.Priority >= InRequest.Priority
			&& HumanMotion::BodyControl::Overlaps(Entry.Request.Region, InRequest.Region);
	});

	EHMBodyControlResult Refusal = EHMBodyControlResult::Accepted;
	if (!InRequest.Requester.IsValid())
	{
		Refusal = EHMBodyControlResult::InvalidRequester;
	}
	else if (InRequest.Region >= EHMBodyRegion::Count)
	{
		Refusal = EHMBodyControlResult::InvalidRegion;
	}
	else if (!AreParametersValid(InRequest))
	{
		Refusal = EHMBodyControlResult::InvalidParameters;
	}
	else if (Exclusive)
	{
		Refusal = EHMBodyControlResult::BlockedByExclusive;
	}
	else if (Entries.Num() >= MaxRequests)
	{
		Refusal = EHMBodyControlResult::TooManyRequests;
	}
	if (Refusal != EHMBodyControlResult::Accepted)
	{
		const FString Holder = Refusal == EHMBodyControlResult::BlockedByExclusive
			? FString::Printf(TEXT(" por %s"), *Describe(Exclusive->Handle, Exclusive->Request)) : FString();
		Log(FString::Printf(TEXT("%s: recusado, %s%s"), *Describe(InRequest), *HumanMotion::BodyControl::ToString(Refusal), *Holder));
		return Refusal;
	}

	FEntry& Entry = Entries.AddDefaulted_GetRef();
	Entry.Handle.Id = NextId++;
	Entry.Request = InRequest;
	Entry.ActiveBlendOutTime = InRequest.BlendOutTime;
	OutHandle = Entry.Handle;
	Log(FString::Printf(TEXT("%s: aceito"), *Describe(Entry.Handle, Entry.Request)));
	Resolve();

	const FEntry* Added = Find(OutHandle);
	if (const FEntry* Blocker = Added ? FindBlocker(*Added) : nullptr)
	{
		Log(FString::Printf(TEXT("%s: espera %s"), *Describe(Added->Handle, Added->Request), *Describe(Blocker->Handle, Blocker->Request)));
		return EHMBodyControlResult::Queued;
	}
	return EHMBodyControlResult::Accepted;
}

bool FHMBodyControlArbiter::Release(FHMBodyControlHandle Handle, float BlendOutTime)
{
	FEntry* Entry = Find(Handle);
	if (!Entry || Entry->bEnding)
	{
		return false;
	}
	const bool bOverride = HumanMotion::BodyControlArbiterPrivate::IsValidTime(BlendOutTime);
	End(*Entry, bOverride ? BlendOutTime : Entry->Request.BlendOutTime, TEXT("liberado"));
	Resolve();
	return true;
}

bool FHMBodyControlArbiter::Cancel(FHMBodyControlHandle Handle)
{
	FEntry* Entry = Find(Handle);
	if (!Entry || !CancelEntry(*Entry))
	{
		return false;
	}
	Resolve();
	return true;
}

int32 FHMBodyControlArbiter::ReleaseAll(const UObject* Requester)
{
	int32 NumReleased = 0;
	if (Requester)
	{
		for (FEntry& Entry : Entries)
		{
			// O solicitante pode chamar isto já marcado para destruição.
			if (!Entry.bEnding && Entry.Request.Requester.Get(true) == Requester)
			{
				End(Entry, Entry.Request.BlendOutTime, TEXT("liberado"));
				++NumReleased;
			}
		}
	}
	if (NumReleased > 0)
	{
		Resolve();
	}
	return NumReleased;
}

void FHMBodyControlArbiter::CancelAll()
{
	for (FEntry& Entry : Entries)
	{
		CancelEntry(Entry);
	}
	Resolve();
}

bool FHMBodyControlArbiter::SetPriority(FHMBodyControlHandle Handle, int32 Priority)
{
	FEntry* Entry = Find(Handle);
	if (!Entry || Entry->bEnding)
	{
		return false;
	}
	Entry->Request.Priority = Priority;
	Resolve();
	return true;
}

bool FHMBodyControlArbiter::SetTarget(FHMBodyControlHandle Handle, const FHMBodyControlTarget& Target)
{
	FEntry* Entry = Find(Handle);
	if (!Entry || !IsTargetValid(Target))
	{
		return false;
	}
	Entry->Request.Target = Target;
	return true;
}

bool FHMBodyControlArbiter::SetWeight(FHMBodyControlHandle Handle, float Weight)
{
	FEntry* Entry = Find(Handle);
	if (!Entry || Entry->bEnding || !HumanMotion::BodyControlArbiterPrivate::IsValidWeight(Weight))
	{
		return false;
	}
	// Quem repete o mesmo valor todo quadro não pode reiniciar a transição: ela nunca terminaria.
	if (Weight == Entry->Request.Weight)
	{
		return true;
	}

	const float Current = GetRequestedWeight(*Entry);
	// Fora de cena não há o que suavizar: a entrada já parte de zero.
	const float Duration = Entry->Alpha > 0.0f ? (Weight > Current ? Entry->Request.BlendInTime : Entry->Request.BlendOutTime) : 0.0f;
	double Tangent = 0.0;
	if (Entry->WeightTime < Entry->WeightDuration)
	{
		const float Progress = static_cast<float>(Entry->WeightTime / Entry->WeightDuration);
		const double Slope = FMath::CubicInterpDerivative(Entry->WeightFrom, Entry->WeightTangent, Entry->Request.Weight, 0.0f, Progress);
		Tangent = Slope * (static_cast<double>(Duration) / Entry->WeightDuration);
	}
	// O embalo só é mantido na direção nova, e até três vezes o percurso, o limite para a cúbica não passar do alvo. Sem isso, quem
	// subia depressa e recebe a ordem de descer devagar continuaria subindo, até o peso total.
	const double Reach = 3.0 * (Weight - Current);
	Entry->WeightFrom = Current;
	Entry->WeightTangent = static_cast<float>(FMath::Clamp(Tangent, FMath::Min(Reach, 0.0), FMath::Max(Reach, 0.0)));
	Entry->WeightTime = 0.0;
	Entry->WeightDuration = Duration;
	Entry->Request.Weight = Weight;
	return true;
}

void FHMBodyControlArbiter::Tick(float DeltaSeconds)
{
	EndOrphans();

	double Remaining = FMath::IsFinite(DeltaSeconds) ? FMath::Max(static_cast<double>(DeltaSeconds), 0.0) : 0.0;
	do
	{
		// O quadro é dividido nos prazos que vencem dentro dele: quem sai e quem assume começam no instante exato, em qualquer taxa.
		double Step = Remaining;
		for (const FEntry& Entry : Entries)
		{
			if (!Entry.bEnding && Entry.Request.Duration > 0.0f)
			{
				Step = FMath::Clamp(Entry.Request.Duration - Entry.Age, 0.0, Step);
			}
		}
		Remaining -= Step;

		bool bExpired = false;
		for (FEntry& Entry : Entries)
		{
			Advance(Entry, Step);
			Entry.Age += Step;
			if (!Entry.bEnding && Entry.Request.Duration > 0.0f
				&& Entry.Age >= Entry.Request.Duration - HumanMotion::BodyControlArbiterPrivate::AgeTolerance)
			{
				End(Entry, Entry.Request.BlendOutTime, TEXT("prazo vencido"));
				bExpired = true;
			}
		}
		if (bExpired)
		{
			Resolve();
		}
	}
	while (Remaining > 0.0);
	RemoveFinished();
}

bool FHMBodyControlArbiter::IsAlive(FHMBodyControlHandle Handle) const
{
	return Find(Handle) != nullptr;
}

bool FHMBodyControlArbiter::GetStatus(FHMBodyControlHandle Handle, FHMBodyControlStatus& OutStatus) const
{
	OutStatus = FHMBodyControlStatus();
	OutStatus.Handle = Handle;
	const FEntry* Entry = Find(Handle);
	if (!Entry)
	{
		OutStatus.Phase = EHMBodyControlPhase::Finished;
		return false;
	}
	OutStatus.Label = Entry->Request.Label;
	OutStatus.Region = Entry->Request.Region;
	OutStatus.Mode = Entry->Request.Mode;
	OutStatus.Phase = Entry->Phase;
	OutStatus.Priority = Entry->Request.Priority;
	OutStatus.AppliedWeight = GetAppliedWeight(*Entry);
	OutStatus.Age = static_cast<float>(Entry->Age);
	return true;
}

void FHMBodyControlArbiter::GetAllStatus(TArray<FHMBodyControlStatus>& OutStatus) const
{
	OutStatus.Reset(Entries.Num());
	for (const FEntry& Entry : Entries)
	{
		GetStatus(Entry.Handle, OutStatus.AddDefaulted_GetRef());
	}
}

FHMBodyControlHandle FHMBodyControlArbiter::GetOwner(EHMBodyRegion Region) const
{
	// Há no máximo um: dois vencedores que contivessem a região se sobreporiam entre si.
	const FEntry* Owner = Entries.FindByPredicate([Region](const FEntry& Entry)
	{
		return Entry.bWinning && Entry.Request.Mode != EHMBodyControlMode::Additive && HumanMotion::BodyControl::Contains(Entry.Request.Region, Region);
	});
	return Owner ? Owner->Handle : FHMBodyControlHandle();
}

bool FHMBodyControlArbiter::IsFree(EHMBodyRegion Region, EHMBodyControlMode Mode, int32 Priority, FHMBodyControlHandle Except) const
{
	const bool bAdditive = Mode == EHMBodyControlMode::Additive;
	// Quem hoje espera pode estar esperando justamente o pedido ignorado, e ficaria com a região.
	const bool bQueueMoves = Except.IsValid();
	return !Entries.ContainsByPredicate([Region, bAdditive, bQueueMoves, Priority, Except](const FEntry& Other)
	{
		// As mesmas regras de Request, FindBlocker e Resolve: no empate vale o mais antigo, e um aditivo só cede a um Exclusive.
		const bool bExclusive = Other.Request.Mode == EHMBodyControlMode::Exclusive;
		const bool bStronger = Other.Request.Priority >= Priority;
		const bool bDisputes = bAdditive ? bExclusive && (bStronger || Other.bWinning) : bStronger && (bExclusive || ((Other.bWinning || bQueueMoves) && Other.Request.Mode != EHMBodyControlMode::Additive));
		return Other.Handle != Except && !Other.bEnding && bDisputes && HumanMotion::BodyControl::Overlaps(Other.Request.Region, Region);
	});
}

float FHMBodyControlArbiter::GetRegionWeight(EHMBodyRegion Region) const
{
	// Cada controle cobre a sua fração do que os anteriores deixaram, como na mistura das poses.
	float Locomotion = 1.0f;
	for (const FEntry& Entry : Entries)
	{
		if (Entry.Request.Mode != EHMBodyControlMode::Additive && HumanMotion::BodyControl::Contains(Entry.Request.Region, Region))
		{
			Locomotion *= 1.0f - GetAppliedWeight(Entry);
		}
	}
	return 1.0f - Locomotion;
}

void FHMBodyControlArbiter::BuildSnapshot(const FTransform& ActorFeetTransform, const FTransform& MeshTransform, FHMBodyControlSnapshot& Out) const
{
	Out.Reset();

	TArray<const FEntry*, TInlineAllocator<8>> Visible;
	for (const FEntry& Entry : Entries)
	{
		if (GetAppliedWeight(Entry) > 0.0f)
		{
			Visible.Add(&Entry);
		}
	}
	// Na mesma região a ordem é a de chegada, e não a de prioridade: ela não muda no meio de uma transição, e a pose não salta.
	Algo::Sort(Visible, [](const FEntry* A, const FEntry* B)
	{
		const EHMBodyRegion RegionA = A->Request.Region;
		const EHMBodyRegion RegionB = B->Request.Region;
		if (RegionA != RegionB)
		{
			const int32 DepthA = HumanMotion::BodyControlArbiterPrivate::GetDepth(RegionA);
			const int32 DepthB = HumanMotion::BodyControlArbiterPrivate::GetDepth(RegionB);
			return DepthA != DepthB ? DepthA < DepthB : RegionA < RegionB;
		}
		const bool bAdditiveA = A->Request.Mode == EHMBodyControlMode::Additive;
		const bool bAdditiveB = B->Request.Mode == EHMBodyControlMode::Additive;
		return bAdditiveA != bAdditiveB ? bAdditiveB : A->Handle.Id < B->Handle.Id;
	});

	const FQuat WorldToMesh = MeshTransform.GetRotation().Inverse();
	const FQuat ActorToMesh = WorldToMesh * ActorFeetTransform.GetRotation();
	for (const FEntry* Entry : Visible)
	{
		const FHMBodyControlTarget& Target = Entry->Request.Target;
		FHMResolvedBodyControl& Control = Out.AddDefaulted_GetRef();
		Control.Region = Entry->Request.Region;
		Control.Mode = Entry->Request.Mode;
		Control.Weight = GetAppliedWeight(*Entry);

		Control.bUseEffector = Target.bUseEffector;
		const FVector WorldLocation = Target.bWorldSpace ? Target.EffectorLocation : ActorFeetTransform.TransformPosition(Target.EffectorLocation);
		Control.EffectorLocation = MeshTransform.InverseTransformPosition(WorldLocation);
		Control.bUseEffectorRotation = Target.bUseEffectorRotation;
		Control.EffectorRotation = ((Target.bWorldSpace ? WorldToMesh : ActorToMesh) * Target.EffectorRotation.Quaternion()).GetNormalized();
		Control.ElbowDirection = ActorToMesh.RotateVector(Target.ElbowDirection).GetSafeNormal();
		Control.EffectorAlpha = Target.EffectorAlpha;
		Control.EffectorRotationAlpha = Target.EffectorRotationAlpha;
		Control.WristRange = Target.WristRange;
		Control.FingerAxis = Target.FingerAxis;
		const FVector WorldOffset = Target.bWorldSpace ? Target.EffectorOffset : ActorFeetTransform.TransformVector(Target.EffectorOffset);
		Control.EffectorOffset = MeshTransform.InverseTransformVector(WorldOffset);
		Control.bUseShoulderOffset = Target.bUseShoulderOffset;
		Control.ShoulderOffset = MeshTransform.InverseTransformVector(ActorFeetTransform.TransformVector(Target.ShoulderOffset));
		Control.TrunkTurn = Target.TrunkTurn;
		Control.PelvisOffset = MeshTransform.InverseTransformVector(ActorFeetTransform.TransformVector(Target.PelvisOffset));
		Control.bUsePelvisLocation = Target.bUsePelvisLocation;
		Control.PelvisLocation = MeshTransform.InverseTransformPosition(Target.bWorldSpace ? Target.PelvisLocation : ActorFeetTransform.TransformPosition(Target.PelvisLocation));
		Control.BodyFacing = MeshTransform.InverseTransformVectorNoScale(Target.bWorldSpace ? Target.BodyFacing : ActorFeetTransform.TransformVectorNoScale(Target.BodyFacing));
		Control.bPlantFeet = Target.bPlantFeet;
		Control.FingerCurl = Target.FingerCurl;
		Control.bUseGaze = Target.bUseGaze;
		Control.GazeLocation = MeshTransform.InverseTransformPosition(Target.bWorldSpace ? Target.GazeLocation : ActorFeetTransform.TransformPosition(Target.GazeLocation));
		Control.GazeLimits = Target.GazeLimits;

		for (const FHMBoneRotation& BoneRotation : Target.BoneRotations)
		{
			// O mesmo giro, em torno dos eixos do ator vistos da malha.
			const FQuat Rotation = ActorToMesh * BoneRotation.Rotation.Quaternion() * ActorToMesh.Inverse();
			Control.BoneRotations.Emplace(BoneRotation.Bone, Rotation.GetNormalized());
		}
	}
}

TArray<FString> FHMBodyControlArbiter::TakeLog()
{
	TArray<FString> Lines = MoveTemp(LogLines);
	LogLines.Reset();
	return Lines;
}

FHMBodyControlArbiter::FEntry* FHMBodyControlArbiter::Find(FHMBodyControlHandle Handle)
{
	return Entries.FindByPredicate([Handle](const FEntry& Entry) { return Entry.Handle == Handle; });
}

const FHMBodyControlArbiter::FEntry* FHMBodyControlArbiter::Find(FHMBodyControlHandle Handle) const
{
	return Entries.FindByPredicate([Handle](const FEntry& Entry) { return Entry.Handle == Handle; });
}

const FHMBodyControlArbiter::FEntry* FHMBodyControlArbiter::FindBlocker(const FEntry& Entry) const
{
	const bool bAdditive = Entry.Request.Mode == EHMBodyControlMode::Additive;
	return Entries.FindByPredicate([&Entry, bAdditive](const FEntry& Other)
	{
		const EHMBodyControlMode Mode = Other.Request.Mode;
		const bool bDisputes = bAdditive ? Mode == EHMBodyControlMode::Exclusive : Mode != EHMBodyControlMode::Additive;
		return &Other != &Entry && Other.bWinning && bDisputes && HumanMotion::BodyControl::Overlaps(Other.Request.Region, Entry.Request.Region);
	});
}

void FHMBodyControlArbiter::Resolve()
{
	using namespace HumanMotion::BodyControlArbiterPrivate;

	struct FCandidate
	{
		FEntry* Entry = nullptr;
		bool bWasWinning = false;
	};
	TArray<FCandidate, TInlineAllocator<MaxRequests>> Candidates;
	for (FEntry& Entry : Entries)
	{
		if (!Entry.bEnding)
		{
			Candidates.Add({ &Entry, Entry.bWinning });
		}
		Entry.bWinning = false;
	}
	// Os aditivos por último: só um Exclusive que já venceu os silencia.
	Algo::Sort(Candidates, [](const FCandidate& A, const FCandidate& B)
	{
		const FHMBodyControlRequest& RequestA = A.Entry->Request;
		const FHMBodyControlRequest& RequestB = B.Entry->Request;
		const bool bAdditiveA = RequestA.Mode == EHMBodyControlMode::Additive;
		const bool bAdditiveB = RequestB.Mode == EHMBodyControlMode::Additive;
		if (bAdditiveA != bAdditiveB)
		{
			return bAdditiveB;
		}
		return RequestA.Priority != RequestB.Priority ? RequestA.Priority > RequestB.Priority : A.Entry->Handle.Id < B.Entry->Handle.Id;
	});

	// Do mais forte ao mais fraco, cada um só enfrenta quem já venceu: um perdedor não segura a vez de ninguém.
	for (const FCandidate& Candidate : Candidates)
	{
		FEntry& Entry = *Candidate.Entry;
		const FEntry* Blocker = FindBlocker(Entry);
		Entry.bWinning = !Blocker;
		if (Entry.bWinning && !Candidate.bWasWinning)
		{
			Log(FString::Printf(TEXT("%s: assumiu a região"), *Describe(Entry.Handle, Entry.Request)));
		}
		else if (Blocker && Candidate.bWasWinning)
		{
			Log(FString::Printf(TEXT("%s: cedeu a região a %s"), *Describe(Entry.Handle, Entry.Request), *Describe(Blocker->Handle, Blocker->Request)));
		}
	}

	// Um passo nulo atualiza as fases e conclui as transições de duração zero.
	for (FEntry& Entry : Entries)
	{
		Advance(Entry, 0.0);
	}
	RemoveFinished();
}

void FHMBodyControlArbiter::RemoveFinished()
{
	Entries.RemoveAll([](const FEntry& Entry) { return Entry.Phase == EHMBodyControlPhase::Finished; });
}

void FHMBodyControlArbiter::End(FEntry& Entry, float BlendOutTime, const TCHAR* Reason)
{
	Entry.bEnding = true;
	Entry.ActiveBlendOutTime = BlendOutTime;
	Log(FString::Printf(TEXT("%s: encerrado, %s"), *HumanMotion::BodyControlArbiterPrivate::Describe(Entry.Handle, Entry.Request), Reason));
}

bool FHMBodyControlArbiter::CancelEntry(FEntry& Entry)
{
	// Quem já está saindo só é apressado.
	if (Entry.bEnding && Entry.ActiveBlendOutTime <= CancelBlendTime)
	{
		return false;
	}
	End(Entry, CancelBlendTime, TEXT("cancelado"));
	return true;
}

void FHMBodyControlArbiter::EndOrphans()
{
	bool bEnded = false;
	for (FEntry& Entry : Entries)
	{
		if (!Entry.bEnding && !Entry.Request.Requester.IsValid())
		{
			End(Entry, Entry.Request.BlendOutTime, TEXT("solicitante destruído"));
			bEnded = true;
		}
	}
	if (bEnded)
	{
		Resolve();
	}
}

void FHMBodyControlArbiter::Log(const FString& Line)
{
	LogLines.Add(Line);
}

void FHMBodyControlArbiter::Advance(FEntry& Entry, double DeltaSeconds)
{
	using namespace HumanMotion::BodyControlArbiterPrivate;

	const float BlendTime = Entry.bWinning ? Entry.Request.BlendInTime : Entry.ActiveBlendOutTime;
	const double Change = BlendTime > 0.0f ? DeltaSeconds / BlendTime : 1.0;
	// Só a chegada é arredondada: arredondar também a partida prenderia no lugar uma transição lenta em quadros curtos.
	if (Entry.bWinning)
	{
		const double Alpha = Entry.Alpha + Change;
		Entry.Alpha = Alpha > 1.0 - AlphaTolerance ? 1.0f : static_cast<float>(Alpha);
	}
	else
	{
		const double Alpha = Entry.Alpha - Change;
		Entry.Alpha = Alpha < AlphaTolerance ? 0.0f : static_cast<float>(Alpha);
	}
	Entry.WeightTime = FMath::Min<double>(Entry.WeightTime + DeltaSeconds, Entry.WeightDuration);

	if (Entry.bWinning)
	{
		Entry.Phase = Entry.Alpha < 1.0f ? EHMBodyControlPhase::BlendingIn : EHMBodyControlPhase::Active;
	}
	else if (Entry.Alpha > 0.0f)
	{
		Entry.Phase = EHMBodyControlPhase::BlendingOut;
	}
	else
	{
		Entry.Phase = Entry.bEnding ? EHMBodyControlPhase::Finished : EHMBodyControlPhase::Waiting;
	}
}

bool FHMBodyControlArbiter::IsTargetValid(const FHMBodyControlTarget& Target)
{
	for (const FVector& Value : { Target.EffectorLocation, Target.ElbowDirection, Target.EffectorOffset, Target.ShoulderOffset, Target.TrunkTurn, Target.PelvisOffset, Target.PelvisLocation, Target.BodyFacing, Target.GazeLocation, Target.GazeLimits })
	{
		if (Value.ContainsNaN())
		{
			return false;
		}
	}
	const auto IsFraction = [](float Value) { return Value >= 0.0f && Value <= 1.0f; };
	if (Target.EffectorRotation.ContainsNaN() || !IsFraction(Target.EffectorAlpha) || !IsFraction(Target.EffectorRotationAlpha)
		|| !FMath::IsFinite(Target.WristRange) || !IsFraction(Target.FingerCurl) || Target.FingerAxis.ContainsNaN())
	{
		return false;
	}
	return !Target.BoneRotations.ContainsByPredicate([](const FHMBoneRotation& BoneRotation) { return BoneRotation.Rotation.ContainsNaN(); });
}

bool FHMBodyControlArbiter::AreParametersValid(const FHMBodyControlRequest& InRequest)
{
	using namespace HumanMotion::BodyControlArbiterPrivate;
	return IsValidWeight(InRequest.Weight) && IsValidTime(InRequest.BlendInTime) && IsValidTime(InRequest.BlendOutTime)
		&& IsValidTime(InRequest.Duration) && IsTargetValid(InRequest.Target);
}

float FHMBodyControlArbiter::GetRequestedWeight(const FEntry& Entry)
{
	if (Entry.WeightTime >= Entry.WeightDuration)
	{
		return Entry.Request.Weight;
	}
	// Com velocidade inicial zero, esta cúbica é o mesmo smoothstep da entrada e da saída.
	const float Progress = static_cast<float>(Entry.WeightTime / Entry.WeightDuration);
	const float Weight = FMath::CubicInterp(Entry.WeightFrom, Entry.WeightTangent, Entry.Request.Weight, 0.0f, Progress);
	return FMath::Clamp(Weight, 0.0f, 1.0f);
}

float FHMBodyControlArbiter::GetAppliedWeight(const FEntry& Entry)
{
	return FMath::SmoothStep(0.0f, 1.0f, Entry.Alpha) * GetRequestedWeight(Entry);
}
