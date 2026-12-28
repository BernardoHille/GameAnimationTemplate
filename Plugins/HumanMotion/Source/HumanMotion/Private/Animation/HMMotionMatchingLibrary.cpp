// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Animation/HMMotionMatchingLibrary.h"
#include "PoseSearch/AnimNode_MotionMatching.h"
#include "PoseSearch/PoseSearchDatabase.h"

namespace
{
const FName StopsTag(TEXT("Stops"));
const FName PivotsTag(TEXT("Pivots"));
const FName TurnInPlaceTag(TEXT("TurnInPlace"));
}

void UHMMotionMatchingLibrary::SelectDatabases(const UHMMotionSet* MotionSet, const FHMMotionQuery& Query, TArray<UPoseSearchDatabase*>& Databases, bool& bFound)
{
	Databases.Reset();
	if (MotionSet)
	{
		MotionSet->Select(Query, Databases);
	}
	bFound = !Databases.IsEmpty();
}

TArray<FName> UHMMotionMatchingLibrary::CompleteTags(const UPoseSearchDatabase* Database, const UHMMotionSet* MotionSet)
{
	TArray<FName> Tags;
	if (Database)
	{
		Tags = Database->Tags;
		switch (MotionSet ? MotionSet->FindSituation(Database) : EHMMotionSituation::Unknown)
		{
		case EHMMotionSituation::Stop:
			Tags.AddUnique(StopsTag);
			break;
		case EHMMotionSituation::Pivot:
			Tags.AddUnique(PivotsTag);
			break;
		case EHMMotionSituation::TurnInPlace:
			Tags.AddUnique(TurnInPlaceTag);
			break;
		default:
			break;
		}
	}
	return Tags;
}

EPoseSearchInterruptMode UHMMotionMatchingLibrary::GetInterruptMode(bool bRestart, EPoseSearchInterruptMode Default)
{
	return bRestart && Default == EPoseSearchInterruptMode::DoNotInterrupt ? EPoseSearchInterruptMode::InterruptOnDatabaseChange : Default;
}

EHMMotionSituation UHMMotionMatchingLibrary::ClassifyDatabase(const UPoseSearchDatabase* Database, const UHMMotionSet* MotionSet)
{
	if (!Database)
	{
		return EHMMotionSituation::Unknown;
	}
	if (MotionSet)
	{
		const EHMMotionSituation Situation = MotionSet->FindSituation(Database);
		if (Situation != EHMMotionSituation::Unknown)
		{
			return Situation;
		}
	}
	if (Database->Tags.Contains(StopsTag))
	{
		return EHMMotionSituation::Stop;
	}
	if (Database->Tags.Contains(PivotsTag))
	{
		return EHMMotionSituation::Pivot;
	}
	return Database->Tags.Contains(TurnInPlaceTag) ? EHMMotionSituation::TurnInPlace : EHMMotionSituation::Unknown;
}

void UHMMotionMatchingLibrary::ApplyBlendTuning(const FMotionMatchingAnimNodeReference& Node, const UHMMotionSet* MotionSet, const FHMMotionMatchingTuning& Tuning)
{
	FAnimNode_MotionMatching* MotionMatching = Node.GetAnimNodePtr<FAnimNode_MotionMatching>();
	if (!MotionMatching)
	{
		return;
	}
	const FPoseSearchBlueprintResult& Result = MotionMatching->GetMotionMatchingState().SearchResult;
	if (Result.bIsContinuingPoseSearch)
	{
		return;
	}
	float BlendTime = 0.0f;
	switch (ClassifyDatabase(Result.SelectedDatabase.Get(), MotionSet))
	{
	case EHMMotionSituation::Stop:
		BlendTime = Tuning.StopBlendTime;
		break;
	case EHMMotionSituation::Pivot:
		BlendTime = Tuning.PivotBlendTime;
		break;
	case EHMMotionSituation::Start:
		BlendTime = Tuning.StartBlendTime;
		break;
	case EHMMotionSituation::Loop:
		BlendTime = Tuning.LoopBlendTime;
		break;
	default:
		break;
	}
	if (BlendTime <= 0.0f)
	{
		return;
	}
	// A engine não exporta o construtor deste tipo. Os membros são simples e a leitura abaixo preenche todos.
	TTypeCompatibleBytes<FMotionMatchingBlueprintBlendSettings> Storage;
	FMemory::Memzero(Storage);
	FMotionMatchingBlueprintBlendSettings& Settings = *Storage.GetTypedPtr();
	bool bValid = false;
	UMotionMatchingAnimNodeLibrary::GetMotionMatchingBlendSettings(Node, Settings, bValid);
	if (bValid)
	{
		Settings.BlendTime = BlendTime;
		UMotionMatchingAnimNodeLibrary::OverrideMotionMatchingBlendSettings(Node, Settings);
	}
}

FTransformTrajectory UHMMotionMatchingLibrary::BendTrajectory(const FTransformTrajectory& Trajectory, float TurnRate, float MaxAngle)
{
	if (!FMath::IsFinite(TurnRate) || FMath::Abs(TurnRate) < 1.0f)
	{
		return Trajectory;
	}
	FTransformTrajectory Out = Trajectory;
	const FTransformTrajectorySample* Previous = nullptr;
	FVector Position = FVector::ZeroVector;
	float Now = 0.0f;
	for (int32 Index = 0; Index < Trajectory.Samples.Num(); ++Index)
	{
		const FTransformTrajectorySample& Source = Trajectory.Samples[Index];
		// A engine grava a posição do quadro anterior no instante 0 e a atual na primeira amostra positiva. O Animation Blueprint guarda
		// o resultado e, no quadro seguinte, a amostra atual vira histórico: girá-la somaria um erro a todo o passado.
		if (!Previous || Previous->TimeInSeconds <= 0.0f)
		{
			Previous = &Source;
			Position = Source.Position;
			Now = Source.TimeInSeconds;
			continue;
		}
		// Cada trecho gira pelo ângulo do seu instante médio: a soma dos trechos é o arco.
		const float SegmentAngle = FMath::Clamp(TurnRate * (0.5f * (Previous->TimeInSeconds + Source.TimeInSeconds) - Now), -MaxAngle, MaxAngle);
		const float FacingAngle = FMath::Clamp(TurnRate * (Source.TimeInSeconds - Now), -MaxAngle, MaxAngle);
		Position += FQuat(FVector::UpVector, FMath::DegreesToRadians(SegmentAngle)).RotateVector(Source.Position - Previous->Position);
		Out.Samples[Index].Position = Position;
		Out.Samples[Index].Facing = (FQuat(FVector::UpVector, FMath::DegreesToRadians(FacingAngle)) * Source.Facing).GetNormalized();
		Previous = &Source;
	}
	return Out;
}

FTransformTrajectory UHMMotionMatchingLibrary::StopTrajectory(const FTransformTrajectory& Trajectory, float StopDistance, float StopTime)
{
	if (!FMath::IsFinite(StopDistance) || !FMath::IsFinite(StopTime) || StopTime <= UE_KINDA_SMALL_NUMBER || StopDistance < 0.0f)
	{
		return Trajectory;
	}
	FTransformTrajectory Out = Trajectory;
	// Como em BendTrajectory, a posição atual é a da primeira amostra positiva.
	const FTransformTrajectorySample* Current = nullptr;
	for (int32 Index = 0; Index < Trajectory.Samples.Num(); ++Index)
	{
		const FTransformTrajectorySample& Source = Trajectory.Samples[Index];
		if (!Current || Current->TimeInSeconds <= 0.0f)
		{
			Current = &Source;
			continue;
		}
		const float Left = 1.0f - FMath::Min((Source.TimeInSeconds - Current->TimeInSeconds) / StopTime, 1.0f);
		const double Planned = StopDistance * (1.0 - FMath::Square(static_cast<double>(Left)));
		const double Predicted = FVector::Dist2D(Source.Position, Current->Position);
		if (Predicted > Planned)
		{
			Out.Samples[Index].Position = FMath::Lerp(Current->Position, Source.Position, Planned / Predicted);
		}
	}
	return Out;
}

FTransformTrajectory UHMMotionMatchingLibrary::TurnTrajectory(const FTransformTrajectory& Trajectory, float Angle, float Time)
{
	if (!FMath::IsFinite(Angle) || !FMath::IsFinite(Time) || FMath::Abs(Angle) < 1.0f)
	{
		return Trajectory;
	}
	FTransformTrajectory Out = Trajectory;
	// Como em BendTrajectory, a posição atual é a da primeira amostra positiva.
	const FTransformTrajectorySample* Current = nullptr;
	for (int32 Index = 0; Index < Trajectory.Samples.Num(); ++Index)
	{
		const FTransformTrajectorySample& Source = Trajectory.Samples[Index];
		if (!Current || Current->TimeInSeconds <= 0.0f)
		{
			Current = &Source;
			continue;
		}
		const float Share = Time > UE_KINDA_SMALL_NUMBER ? FMath::Min((Source.TimeInSeconds - Current->TimeInSeconds) / Time, 1.0f) : 1.0f;
		Out.Samples[Index].Facing = (FQuat(FVector::UpVector, FMath::DegreesToRadians(Angle * Share)) * Source.Facing).GetNormalized();
	}
	return Out;
}
