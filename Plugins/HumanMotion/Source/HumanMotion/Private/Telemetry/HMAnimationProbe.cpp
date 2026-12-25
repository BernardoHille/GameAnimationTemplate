// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Telemetry/HMAnimationProbe.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimationAsset.h"
#include "Animation/TrajectoryTypes.h"
#include "BlendStack/AnimNode_BlendStack.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "PoseSearch/AnimNode_MotionMatching.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "Telemetry/HMSkeletonProfile.h"
#include "UObject/EnumProperty.h"
#include "UObject/UnrealType.h"

namespace HumanMotion::AnimationProbe
{
	/** Campos que descrevem um único nó: ao escolher outro nó, todos são substituídos juntos. */
	constexpr EHMDataField NodeFields = EHMDataField::ActiveAnimation | EHMDataField::ActiveDatabase | EHMDataField::PlayRate
		| EHMDataField::BlendInfo | EHMDataField::SearchCost;

	/** Igual à capacidade embutida de FHMAnimationState::PredictedTrajectory: mais que isso alocaria a cada frame. */
	constexpr int32 MaxTrajectoryPoints = 16;

	static bool IsEncodingKnown(const UAnimInstance& Instance, const UHMSkeletonProfile& Profile)
	{
		if (Profile.ContactCurveAnimClasses.IsEmpty())
		{
			return true;
		}
		for (const TSoftClassPtr<UAnimInstance>& AnimClass : Profile.ContactCurveAnimClasses)
		{
			// Get não carrega nada: a classe de uma instância existente já está na memória.
			const UClass* Loaded = AnimClass.Get();
			if (Loaded && Instance.IsA(Loaded))
			{
				return true;
			}
		}
		return false;
	}

	static bool ReadContact(const UAnimInstance& Instance, const UHMSkeletonProfile& Profile, FName Curve, float& OutContact)
	{
		float RawValue = 0.0f;
		if (Curve.IsNone() || !IsEncodingKnown(Instance, Profile) || !Instance.GetCurveValue(Curve, RawValue) || !FMath::IsFinite(RawValue))
		{
			return false;
		}
		OutContact = Profile.NormalizeContact(RawValue);
		return true;
	}

	static void ReadTrajectory(const UAnimInstance& Instance, FName Variable, FHMAnimationState& Out)
	{
		const FStructProperty* Property = FindFProperty<FStructProperty>(Instance.GetClass(), Variable);
		if (!Property || Property->Struct != FTransformTrajectory::StaticStruct())
		{
			return;
		}
		const FTransformTrajectory* Trajectory = Property->ContainerPtrToValuePtr<FTransformTrajectory>(&Instance);
		for (const FTransformTrajectorySample& Point : Trajectory->Samples)
		{
			if (Out.PredictedTrajectory.Num() >= MaxTrajectoryPoints)
			{
				break;
			}
			if (Point.TimeInSeconds > 0.0f && !Point.Position.ContainsNaN())
			{
				Out.PredictedTrajectory.Add(Point.Position);
			}
		}
		if (Out.PredictedTrajectory.Num() > 0)
		{
			Out.Available |= EHMDataField::PredictedTrajectory;
		}
	}
}

void FHMAnimationProbe::Reset()
{
	Stamps.Reset();
	CachedEnum.Reset();
	CachedEnumValue = 0;
	CachedEnumName = NAME_None;
}

bool FHMAnimationProbe::ReadNamedValue(const UObject& Object, FName Variable, FName& OutValue)
{
	const FProperty* Property = FindFProperty<FProperty>(Object.GetClass(), Variable);
	if (!Property)
	{
		return false;
	}
	const void* Value = Property->ContainerPtrToValuePtr<void>(&Object);

	if (const FNameProperty* NameProperty = CastField<FNameProperty>(Property))
	{
		OutValue = NameProperty->GetPropertyValue(Value);
		return !OutValue.IsNone();
	}

	// Enums de C++ chegam como FEnumProperty; os criados em Blueprint, como FByteProperty com Enum preenchido.
	const UEnum* Enum = nullptr;
	int64 Number = 0;
	if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
	{
		Enum = EnumProperty->GetEnum();
		Number = EnumProperty->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value);
	}
	else if (const FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
	{
		Enum = ByteProperty->Enum;
		Number = ByteProperty->GetPropertyValue(Value);
	}
	if (!Enum)
	{
		return false;
	}

	if (CachedEnum.Get() != Enum || CachedEnumValue != Number)
	{
		CachedEnum = Enum;
		CachedEnumValue = Number;
		// O nome interno de um enum de Blueprint é "NewEnumeratorN"; o autorado é o que a pessoa escreveu.
		CachedEnumName = FName(*Enum->GetAuthoredNameStringByValue(Number));
	}
	OutValue = CachedEnumName;
	return !OutValue.IsNone();
}

bool FHMAnimationProbe::ReadBlendStacks(const UAnimInstance& Instance, EHMTelemetryLevel Level, float& InOutBestWeight, FHMAnimationState& Out)
{
	using namespace HumanMotion::AnimationProbe;

	const IAnimClassInterface* AnimClass = IAnimClassInterface::GetFromClass(Instance.GetClass());
	if (!AnimClass)
	{
		return false;
	}

	bool bFound = false;
	for (const FStructProperty* Property : AnimClass->GetAnimNodeProperties())
	{
		if (!Property || !Property->Struct || !Property->Struct->IsChildOf(FAnimNode_BlendStack_Standalone::StaticStruct()))
		{
			continue;
		}
		const FAnimNode_BlendStack_Standalone* Node = Property->ContainerPtrToValuePtr<FAnimNode_BlendStack_Standalone>(&Instance);
		const FBlendStackAnimPlayer* Newest = Node->AnimPlayers.IsEmpty() ? nullptr : &Node->AnimPlayers[0];
		const UAnimationAsset* Asset = Newest ? Newest->GetAnimationAsset() : nullptr;

		FNodeStamp Stamp;
		if (Newest)
		{
			Stamp.Asset = Asset;
			Stamp.Time = Newest->GetAccumulatedTime();
			Stamp.BlendInTime = Newest->GetCurrentBlendInTime();
			Stamp.ActivationDelay = Newest->GetTimeToActivation();
		}

		FNodeStamp* Previous = Stamps.Find(Node);
		if (!Previous)
		{
			// Na primeira leitura não há como saber se o nó está ativo ou parado há muito tempo.
			Stamps.Add(Node, Stamp);
			continue;
		}
		const bool bUpdated = !(*Previous == Stamp);
		*Previous = Stamp;
		if (!bUpdated || !Asset)
		{
			continue;
		}

		const float NodeWeight = Node->GetCachedBlendWeight();
		if (NodeWeight <= InOutBestWeight)
		{
			continue;
		}
		InOutBestWeight = NodeWeight;
		bFound = true;

		EnumRemoveFlags(Out.Available, NodeFields);
		Out.DatabaseName = NAME_None;
		Out.SearchCost = 0.0f;
		Out.NumBlendingAnimations = 0;
		Out.MainAnimationWeight = 0.0f;

		Out.AnimationName = Asset->GetFName();
		// Em segundos também para Blend Space, cujo tempo acumulado é normalizado em 0..1.
		Out.AnimationTime = Newest->GetCurrentAssetTime();
		Out.PlayRate = Newest->GetPlayRate();
		Out.Available |= EHMDataField::ActiveAnimation | EHMDataField::PlayRate;

		if (Level != EHMTelemetryLevel::Advanced)
		{
			continue;
		}

		float Remaining = 1.0f;
		const int32 NumPlayers = Node->AnimPlayers.Num();
		for (int32 Index = 0; Index < NumPlayers; ++Index)
		{
			// O player mais antigo recebe todo o peso restante; é assim que o próprio nó distribui os pesos.
			const float BlendIn = Index == NumPlayers - 1 ? 1.0f : Node->AnimPlayers[Index].GetBlendInWeight();
			const float Weight = Remaining * BlendIn;
			Remaining *= 1.0f - BlendIn;
			if (Index == 0)
			{
				Out.MainAnimationWeight = Weight;
			}
			Out.NumBlendingAnimations += Weight > UE_KINDA_SMALL_NUMBER ? 1 : 0;
		}
		Out.Available |= EHMDataField::BlendInfo;

		if (Property->Struct->IsChildOf(FAnimNode_MotionMatching::StaticStruct()))
		{
			const FPoseSearchBlueprintResult& Search = static_cast<const FAnimNode_MotionMatching*>(Node)->GetMotionMatchingState().SearchResult;
			if (const UPoseSearchDatabase* Database = Search.SelectedDatabase.Get())
			{
				Out.DatabaseName = Database->GetFName();
				Out.Available |= EHMDataField::ActiveDatabase;
				// MAX_flt é o valor inicial do motor para "nenhuma busca feita".
				if (FMath::IsFinite(Search.SearchCost) && Search.SearchCost < MAX_flt)
				{
					Out.SearchCost = Search.SearchCost;
					Out.Available |= EHMDataField::SearchCost;
				}
			}
		}
	}
	return bFound;
}

void FHMAnimationProbe::Read(const USkeletalMeshComponent& Mesh, const AActor* Owner, const UHMSkeletonProfile& Profile, EHMTelemetryLevel Level, FHMAnimationState& Out)
{
	using namespace HumanMotion::AnimationProbe;
	check(IsInGameThread());

	Out = FHMAnimationState();
	// Com a avaliação em andamento, a memória dos nós pertence à thread de animação.
	if (Level == EHMTelemetryLevel::Off || Mesh.IsRunningParallelEvaluation())
	{
		return;
	}
	const UAnimInstance* Instance = Mesh.GetAnimInstance();

	if (!Profile.GaitVariable.IsNone())
	{
		FName Gait;
		if ((Owner && ReadNamedValue(*Owner, Profile.GaitVariable, Gait)) || (Instance && ReadNamedValue(*Instance, Profile.GaitVariable, Gait)))
		{
			Out.Gait = Gait;
			Out.Available |= EHMDataField::Gait;
		}
	}
	if (!Instance)
	{
		return;
	}

	if (ReadContact(*Instance, Profile, Profile.LeftLeg.ContactCurve, Out.ContactLeft))
	{
		Out.Available |= EHMDataField::ContactCurveLeft;
	}
	if (ReadContact(*Instance, Profile, Profile.RightLeg.ContactCurve, Out.ContactRight))
	{
		Out.Available |= EHMDataField::ContactCurveRight;
	}

	float BestWeight = -1.0f;
	bool bFoundNode = ReadBlendStacks(*Instance, Level, BestWeight, Out);
	for (const UAnimInstance* Linked : Mesh.GetLinkedAnimInstances())
	{
		if (Linked)
		{
			bFoundNode |= ReadBlendStacks(*Linked, Level, BestWeight, Out);
		}
	}

	if (const UAnimMontage* Montage = Instance->GetCurrentActiveMontage())
	{
		Out.MontageName = Montage->GetFName();
		// Um montage com peso total suspende os nós de locomoção: nesse caso ele é a animação ativa.
		if (!bFoundNode)
		{
			Out.AnimationName = Out.MontageName;
			Out.AnimationTime = Instance->Montage_GetPosition(Montage);
			Out.PlayRate = Instance->Montage_GetPlayRate(Montage);
			Out.Available |= EHMDataField::ActiveAnimation | EHMDataField::PlayRate;
		}
	}

	if (Level == EHMTelemetryLevel::Advanced && !Profile.TrajectoryVariable.IsNone())
	{
		ReadTrajectory(*Instance, Profile.TrajectoryVariable, Out);
	}
}
