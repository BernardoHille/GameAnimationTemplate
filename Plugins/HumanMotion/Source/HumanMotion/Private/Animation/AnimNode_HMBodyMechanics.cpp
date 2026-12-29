// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Animation/AnimNode_HMBodyMechanics.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/HMBodyMechanicsSolver.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimNode_HMBodyMechanics)

namespace HumanMotion::BodyMechanicsNodePrivate
{
	/** Um engasgo não pode virar um passo de mola gigante com a entrada de um quadro só. */
	constexpr double MaxDeltaTime = 0.1;
	constexpr double ComponentSearchInterval = 1.0;
	/** Tempo em que os ajustes de um perfil dão lugar aos do seguinte. */
	constexpr double SettingsBlendTime = 0.15;

	/** Abaixo disto o osso não é escrito: cm e graus. */
	constexpr double LocationTolerance = 0.001;
	constexpr double AngleTolerance = 0.001;

	constexpr double PostureFrequency = 10.0;
	constexpr double AirborneFrequency = 12.0;
	/**
	 * A passada andando dura cerca de 1 s. Nesse ritmo a mola crítica atrasa 2·atan(6,3 / ω): com 7 rad/s seriam 0,23 s, e o peso
	 * chegaria a um pé quando ele já estivesse saindo do chão. Com 14 são 0,13 s, ainda dentro do apoio.
	 */
	constexpr double WeightShiftFrequency = 14.0;

	/** Quanto a cabeça desfaz do que o tronco faz, para o olhar não ir junto. */
	constexpr double PostureGazeShare = 0.7;
	constexpr double LeanGazeShare = 0.6;
	/** Divisão de um giro entre pescoço e cabeça. */
	constexpr double NeckShare = 0.4;
	constexpr double HeadReferenceFrequency = 6.0;
	constexpr double MaxHeadCorrection = 5.0;

	/** Velocidades em que a contrarrotação está inteira e em que a transferência de peso começa a sumir e some. cm/s. */
	constexpr double CounterRotationSpeed = 120.0;
	constexpr double WeightShiftFadeStart = 180.0;
	constexpr double WeightShiftFadeEnd = 350.0;

	/** Volume do pulmão em que o tórax está como a animação o deixou. */
	constexpr double RestingBreath = 0.4;
	constexpr double LumbarShare = 0.5;
	constexpr double ArmCompensation = 0.5;

	/** Inclinação da pelve por cm de balanço em repouso, e seu limite. graus. */
	constexpr double SwayRollPerCm = 0.5;
	constexpr double MaxSwayRoll = 1.0;

	/** Extensão da perna a partir da qual a pelve cede, em relação ao comprimento. */
	constexpr double DropReach = 0.965;
	constexpr double HoldReach = 0.99;
	constexpr double MaxHoldDrop = 8.0;

	/** Extensão do braço. Até o começo da curva a mão chega exatamente ao alvo; o limite guarda o cotovelo da singularidade. */
	constexpr double ArmReach = 0.985;
	constexpr double ArmSoftStart = 0.97;
	/** Quanto um braço livre desfaz da inclinação do tronco, para continuar pendurado, e quanto a cabeça desfaz dela sem ter para onde olhar. */
	constexpr double HangingArmShare = 0.75;
	constexpr double TrunkGazeShare = 0.5;
	/** Quanto o olhar se apruma em vez de acompanhar a inclinação lateral do tórax. */
	constexpr double GazeUprightShare = 0.7;
	constexpr double MaxClavicleHelp = 12.0;
	/** Mais depressa que isto não é o pé andando: é um teleporte. cm/s. */
	constexpr double MaxFootSpeed = 1500.0;
	/** Mais depressa que um pé em balanço numa caminhada, que passa de 400 cm/s: o recuo diante de uma parede não fica para trás dele. */
	constexpr double MaxWallRate = 700.0;
	/** Volta de um pé preso à pose recebida: parado, devagar; com o corpo já saindo, dentro do primeiro passo. cm/s e s. */
	constexpr double PlantWalkSpeed = 10.0;
	constexpr double PlantReleaseTime = 0.45;
	constexpr double PlantStepTime = 0.15;
	/** Até onde a canela tomba com o pé inteiro no chão, em quem agacha. graus. */
	constexpr double AnkleRange = 38.0;
	constexpr double ClavicleHelpStart = 0.85;
	constexpr double ClavicleHelpFull = 1.15;

	void Step(HumanMotion::Locomotion::FCriticalSpring& Spring, double Target, double Frequency, double DeltaTime)
	{
		if (DeltaTime > 0.0)
		{
			Spring.Update(Target, Frequency, DeltaTime);
		}
	}

	/**
	 * Enquanto o pé sobe vale a frequência de subida, mesmo que ele já tenha passado do alvo: trocar para a de descida, mais lenta,
	 * com a mola ainda em movimento o lançaria acima da quina.
	 */
	void StepFoot(HumanMotion::Locomotion::FCriticalSpring& Spring, double Target, const FHMFootContactSettings& Settings, double DeltaTime)
	{
		const bool bRising = Target > Spring.Value || Spring.Velocity > 0.0;
		Step(Spring, Target, bRising ? Settings.RaiseFrequency : Settings.LowerFrequency, DeltaTime);
	}

	void MakeFinite(float& Value, float Min, float Max)
	{
		Value = FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : 0.0f;
	}

	void MakeFinite(FVector& Value)
	{
		if (Value.ContainsNaN())
		{
			Value = FVector::ZeroVector;
		}
	}

	void MakeFinite(FHMFootGround& Ground)
	{
		Ground.bValid = Ground.bValid && FMath::IsFinite(Ground.HeelHeight) && FMath::IsFinite(Ground.BallHeight)
			&& FMath::IsFinite(Ground.ToeHeight) && FMath::IsFinite(Ground.AheadHeight)
			&& FMath::IsFinite(Ground.EdgeHeight) && FMath::IsFinite(Ground.ToeOverlap) && FMath::IsFinite(Ground.HeelOverlap);
		Ground.WallOverlap = FMath::IsFinite(Ground.WallOverlap) ? Ground.WallOverlap : 0.0f;
	}

	bool IsUsable(const FHMResolvedBodyControl& Control)
	{
		if (!FMath::IsFinite(Control.Weight) || Control.Weight <= 0.0f || Control.EffectorRotation.ContainsNaN()
			|| !FMath::IsFinite(Control.EffectorAlpha) || !FMath::IsFinite(Control.EffectorRotationAlpha)
			|| !FMath::IsFinite(Control.WristRange) || !FMath::IsFinite(Control.FingerCurl) || Control.FingerAxis.ContainsNaN())
		{
			return false;
		}
		for (const FVector* Value : { &Control.EffectorLocation, &Control.ElbowDirection, &Control.EffectorOffset, &Control.ShoulderOffset, &Control.TrunkTurn, &Control.PelvisOffset, &Control.PelvisLocation, &Control.BodyFacing,
			&Control.GazeLocation, &Control.GazeLimits })
		{
			if (Value->ContainsNaN())
			{
				return false;
			}
		}
		return !Control.BoneRotations.ContainsByPredicate([](const TPair<FName, FQuat>& Rotation) { return Rotation.Value.ContainsNaN(); });
	}

	/** Leva os números de Current até Target. Chaves trocam na hora; listas e nomes ficam de fora, porque a pose não os usa. */
	template <typename SettingsType>
	void BlendSettings(SettingsType& Current, const SettingsType& Target, float Alpha)
	{
		for (TFieldIterator<FFloatProperty> It(SettingsType::StaticStruct()); It; ++It)
		{
			float* const Value = It->ContainerPtrToValuePtr<float>(&Current);
			*Value = FMath::Lerp(*Value, *It->ContainerPtrToValuePtr<float>(&Target), Alpha);
		}
		for (TFieldIterator<FBoolProperty> It(SettingsType::StaticStruct()); It; ++It)
		{
			It->SetPropertyValue_InContainer(&Current, It->GetPropertyValue_InContainer(&Target));
		}
	}

	float ReadContact(const FComponentSpacePoseContext& Output, FName Curve, bool bInvertedPercent)
	{
		bool bHasCurve = false;
		const float Raw = Output.Curve.Get(Curve, bHasCurve, 0.0f);
		if (!bHasCurve || !FMath::IsFinite(Raw))
		{
			return 0.0f;
		}
		return FMath::Clamp(bInvertedPercent ? 1.0f - Raw / 100.0f : Raw, 0.0f, 1.0f);
	}
}

struct FAnimNode_HMBodyMechanics::FEvaluation
{
	struct FLeg
	{
		const FLimbSlots* Slots = nullptr;
		const FSoleOffsets* Sole = nullptr;
		const FHMFootGround* Ground = nullptr;
		HumanMotion::Locomotion::FCriticalSpring* Lift = nullptr;
		HumanMotion::Locomotion::FCriticalSpring* Tilt = nullptr;
		HumanMotion::Locomotion::FCriticalSpring* Slide = nullptr;
		double* Wall = nullptr;
		FFootHeight* Height = nullptr;
		FFootTrack* Track = nullptr;
		/** Como a animação e a trava dos pés a deixaram. É para onde o pé volta depois que a pelve se mexe. */
		HumanMotion::BodyMechanics::FLimbPose Entry;
		/** Onde o pé deve ficar, antes de se acomodar ao piso: o da pose recebida, ou onde um controle o prendeu. */
		FTransform Foot;
		/** A ponta do pé na pose recebida. */
		FTransform Toes;
		/** Quanto um controle prende o pé: 0 = nada. */
		double Planted = 0.0;
		HumanMotion::BodyMechanics::FSolePoints SolePoints;
		double Length = 0.0;
		double Contact = 0.0;
	};

	HumanMotion::BodyMechanics::FPoseChain Chain;
	HumanMotion::BodyMechanics::FBodyFrame Axes;
	TArray<FCompactPoseBoneIndex, TInlineAllocator<32>> Bones;
	/** Posição na cadeia de cada giro dos controles, na ordem em que eles aparecem em Input.Controls. */
	TArray<int32, TInlineAllocator<16>> ControlBones;
	/** Posição na cadeia das falanges de cada mão, quatro dedos de três. Vazio = ninguém fecha a mão. */
	TArray<int32, TInlineAllocator<12>> Fingers[2];
	FLeg Legs[2];
	/** No referencial do corpo: X = frente, Y = direita, Z = cima. */
	FVector PelvisOffset = FVector::ZeroVector;
	double DeltaTime = 0.0;
	FTransform ComponentToWorld;
};

FAnimNode_HMBodyMechanics::FAnimNode_HMBodyMechanics()
{
	const auto Bone = [](const TCHAR* Name) { return FBoneReference(FName(Name)); };

	Pelvis = Bone(TEXT("pelvis"));
	Spine = { Bone(TEXT("spine_01")), Bone(TEXT("spine_02")), Bone(TEXT("spine_03")), Bone(TEXT("spine_04")), Bone(TEXT("spine_05")) };
	Neck = { Bone(TEXT("neck_01")), Bone(TEXT("neck_02")) };
	Head = Bone(TEXT("head"));

	LeftArm.Extra = Bone(TEXT("clavicle_l"));
	LeftArm.Upper = Bone(TEXT("upperarm_l"));
	LeftArm.Lower = Bone(TEXT("lowerarm_l"));
	LeftArm.End = Bone(TEXT("hand_l"));
	RightArm.Extra = Bone(TEXT("clavicle_r"));
	RightArm.Upper = Bone(TEXT("upperarm_r"));
	RightArm.Lower = Bone(TEXT("lowerarm_r"));
	RightArm.End = Bone(TEXT("hand_r"));

	LeftLeg.Upper = Bone(TEXT("thigh_l"));
	LeftLeg.Lower = Bone(TEXT("calf_l"));
	LeftLeg.End = Bone(TEXT("foot_l"));
	LeftLeg.Extra = Bone(TEXT("ball_l"));
	LeftLeg.ContactCurve = TEXT("contact_l");
	RightLeg.Upper = Bone(TEXT("thigh_r"));
	RightLeg.Lower = Bone(TEXT("calf_r"));
	RightLeg.End = Bone(TEXT("foot_r"));
	RightLeg.Extra = Bone(TEXT("ball_r"));
	RightLeg.ContactCurve = TEXT("contact_r");
}

// --- Ciclo de vida ---

void FAnimNode_HMBodyMechanics::GatherDebugData(FNodeDebugData& DebugData)
{
	FString DebugLine = DebugData.GetNodeName(this);
	DebugLine += TEXT("(");
	AddDebugNodeData(DebugLine);
	DebugLine += FString::Printf(TEXT(" Peso: %.2f Inclinação: %.1f / %.1f Postura: %.1f Pés: %.1f / %.1f Controles: %d Custo: %.3f ms)"),
		Input.Weight, LastOutput.LeanLateral, LastOutput.LeanForward, LastOutput.PostureCorrection, LastOutput.LeftFootLift, LastOutput.RightFootLift,
		LastOutput.ActiveControls, LastOutput.CostMs);
	DebugData.AddDebugItem(DebugLine);
	ComponentPose.GatherDebugData(DebugData);
}

void FAnimNode_HMBodyMechanics::PreUpdate(const UAnimInstance* InAnimInstance)
{
	UHMLocomotionComponent* Source = Component.Get();
	if (!Source && InAnimInstance && FPlatformTime::Seconds() >= NextSearchSeconds)
	{
		NextSearchSeconds = FPlatformTime::Seconds() + HumanMotion::BodyMechanicsNodePrivate::ComponentSearchInterval;
		const USkeletalMeshComponent* Mesh = InAnimInstance->GetSkelMeshComponent();
		const AActor* Owner = Mesh ? Mesh->GetOwner() : nullptr;
		Source = Owner ? Owner->FindComponentByClass<UHMLocomotionComponent>() : nullptr;
		Component = Source;
	}
	if (!Source)
	{
		Input = FHMBodyMechanicsInput();
		return;
	}

	Source->AttachBodyMechanicsNode(InAnimInstance, this);
	Input = Source->GetBodyMechanicsInput();
	SanitizeInput();
	const UHMCharacterLocomotionProfile* Profile = Source->GetProfile();
	// O passthrough tem os campos zerados. Copiá-los tiraria de uma vez os efeitos que Input.Weight está apagando aos poucos.
	if (Profile && !Profile->bPassthrough)
	{
		CopySettings(*Profile, InAnimInstance ? InAnimInstance->GetDeltaSeconds() : 0.0f);
	}
	if (Input.bTeleported)
	{
		ResetState();
	}
}

void FAnimNode_HMBodyMechanics::SanitizeInput()
{
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	for (float* Value : { &Input.Weight, &Input.LeanWeight, &Input.PostureWeight, &Input.SecondaryWeight, &Input.BreathingWeight, &Input.IdleWeight,
		&Input.FootWeight, &Input.PelvisWeight, &Input.Breath, &Input.Effort })
	{
		MakeFinite(*Value, 0.0f, 1.0f);
	}
	MakeFinite(Input.Speed, 0.0f, 1.0e5f);
	MakeFinite(Input.IdleTime, 0.0f, 1.0e7f);
	MakeFinite(Input.DesiredFacingDelta, -180.0f, 180.0f);
	MakeFinite(Input.Forward);
	MakeFinite(Input.LocalAcceleration);
	MakeFinite(Input.LeftFoot);
	MakeFinite(Input.RightFoot);
	Input.Controls.RemoveAll([](const FHMResolvedBodyControl& Control) { return !IsUsable(Control); });
}

void FAnimNode_HMBodyMechanics::CopySettings(const UHMCharacterLocomotionProfile& Profile, float DeltaTime)
{
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	// Amplitudes como a do quadril agem direto na pose, sem mola: trocar de perfil andando daria um tranco.
	const float BlendAlpha = bHasSettings ? static_cast<float>(1.0 - FMath::Exp(-FMath::Max(0.0f, DeltaTime) / SettingsBlendTime)) : 1.0f;
	BlendSettings(Lean, Profile.Lean, BlendAlpha);
	BlendSettings(Posture, Profile.Posture, BlendAlpha);
	BlendSettings(Feet, Profile.Feet, BlendAlpha);
	BlendSettings(PelvisSettings, Profile.Pelvis, BlendAlpha);
	BlendSettings(Secondary, Profile.Secondary, BlendAlpha);
	BlendSettings(Breathing, Profile.Breathing, BlendAlpha);
	BlendSettings(IdleMotion, Profile.Idle, BlendAlpha);
	bHasSettings = true;
}

void FAnimNode_HMBodyMechanics::ResetDynamics(ETeleportType InTeleportType)
{
	// A engine também manda TeleportPhysics ao agachar, ao levantar e ao sair de uma penetração, e a pose saltaria. Um salto maior que o
	// limite do componente chega por Input.bTeleported; num menor, as molas seguem de onde estavam.
	if (InTeleportType == ETeleportType::ResetPhysics)
	{
		ResetState();
	}
}

void FAnimNode_HMBodyMechanics::ResetState()
{
	Dynamics = FDynamics();
	PendingDeltaTime = 0.0f;
}

void FAnimNode_HMBodyMechanics::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_SkeletalControlBase::Initialize_AnyThread(Context);
	ResetState();
	UpdateCounter.Reset();
}

void FAnimNode_HMBodyMechanics::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	using HumanMotion::BodyMechanics::FPoseChain;

	Rig = FRig();
	bRigValid = false;
	// Com outros ossos, ou com o nó cortado pelo LOD, a pose guardada deixa de valer.
	LastPose.bValid = false;
	if (!RequiredBones.IsValid())
	{
		return;
	}

	const auto AddBone = [this, &RequiredBones](FBoneReference& Reference)
	{
		if (Reference.BoneName.IsNone() || !Reference.Initialize(RequiredBones))
		{
			return static_cast<int32>(INDEX_NONE);
		}
		const FCompactPoseBoneIndex Index = Reference.GetCompactPoseIndex(RequiredBones);
		if (!Index.IsValid())
		{
			return static_cast<int32>(INDEX_NONE);
		}
		const int32 Existing = Rig.Bones.IndexOfByKey(Index);
		if (Existing != INDEX_NONE)
		{
			return Existing;
		}
		return Rig.Bones.Num() < FPoseChain::MaxBones ? Rig.Bones.Add(Index) : static_cast<int32>(INDEX_NONE);
	};
	const auto AddLimb = [&AddBone](FHMLimbBones& Limb)
	{
		FLimbSlots Slots;
		Slots.Extra = AddBone(Limb.Extra);
		Slots.Upper = AddBone(Limb.Upper);
		Slots.Lower = AddBone(Limb.Lower);
		Slots.End = AddBone(Limb.End);
		return Slots;
	};
	const auto AddColumn = [&AddBone](TArray<FBoneReference>& References, TArray<int32>& OutSlots)
	{
		for (FBoneReference& Reference : References)
		{
			const int32 Slot = AddBone(Reference);
			if (Slot != INDEX_NONE)
			{
				OutSlots.AddUnique(Slot);
			}
		}
	};

	// As pernas primeiro: se a coluna configurada for longa demais, não são elas que ficam de fora.
	Rig.Pelvis = AddBone(Pelvis);
	Rig.LeftLeg = AddLimb(LeftLeg);
	Rig.RightLeg = AddLimb(RightLeg);
	AddColumn(Spine, Rig.Spine);
	AddColumn(Neck, Rig.Neck);
	Rig.Head = AddBone(Head);
	Rig.LeftArm = AddLimb(LeftArm);
	Rig.RightArm = AddLimb(RightArm);
	bRigValid = Rig.Pelvis != INDEX_NONE && !Rig.Spine.IsEmpty() && Rig.LeftLeg.HasChain() && Rig.RightLeg.HasChain();
	if (!bRigValid)
	{
		// Sem isto o nó só ficaria parado. O aviso aparece no próprio nó, no editor; os ossos opcionais faltam em silêncio.
		for (FBoneReference* Required : { &Pelvis, &LeftLeg.Upper, &LeftLeg.Lower, &LeftLeg.End, &RightLeg.Upper, &RightLeg.Lower, &RightLeg.End })
		{
			InitializeAndValidateBoneRef(*Required, RequiredBones);
		}
	}

	Rig.Ancestors.SetNumZeroed(Rig.Bones.Num());
	for (int32 Bone = 0; Bone < Rig.Bones.Num(); ++Bone)
	{
		for (int32 Other = 0; Other < Rig.Bones.Num(); ++Other)
		{
			if (Other != Bone && RequiredBones.BoneIsChildOf(Rig.Bones[Bone], Rig.Bones[Other]))
			{
				Rig.Ancestors[Bone] |= uint64(1) << Other;
			}
		}
	}

	// Mesma medida da telemetria (UHMCharacterTelemetryComponent::BuildRig): os dois precisam falar da mesma sola.
	const FReferenceSkeleton& Skeleton = RequiredBones.GetReferenceSkeleton();
	const auto MeasureSole = [this, &RequiredBones, &Skeleton](const FHMLimbBones& Leg, const FLimbSlots& Slots)
	{
		FSoleOffsets Sole;
		if (Slots.End == INDEX_NONE || Slots.Extra == INDEX_NONE)
		{
			return Sole;
		}
		const FTransform Foot = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Leg.End.GetMeshPoseIndex(RequiredBones).GetInt());
		const FTransform Ball = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Leg.Extra.GetMeshPoseIndex(RequiredBones).GetInt());
		const FVector Forward = (Ball.GetLocation() - Foot.GetLocation()).GetSafeNormal2D();
		if (Forward.IsZero())
		{
			return Sole;
		}
		const auto OnFloor = [](const FVector& Point) { return FVector(Point.X, Point.Y, 0.0); };
		Sole.HeelInFoot = Foot.InverseTransformPosition(OnFloor(Foot.GetLocation() - Forward * HeelBackOffset));
		Sole.BallInBall = Ball.InverseTransformPosition(OnFloor(Ball.GetLocation()));
		Sole.ToeInBall = Ball.InverseTransformPosition(OnFloor(Ball.GetLocation() + Forward * ToeForwardOffset));
		Sole.SoleInFoot = Foot.InverseTransformPosition(OnFloor(Ball.GetLocation()));
		Sole.FootInSole = FRotationMatrix::MakeFromXZ(Forward, FVector::UpVector).ToQuat().Inverse() * Foot.GetRotation();
		Sole.bValid = true;
		return Sole;
	};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (const TCHAR* Finger : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") })
		{
			for (int32 Joint = 1; Joint <= 3; ++Joint)
			{
				const int32 PoseIndex = RequiredBones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s_%02d_%s"), Finger, Joint, Side == 0 ? TEXT("l") : TEXT("r"))));
				const FCompactPoseBoneIndex Index = PoseIndex != INDEX_NONE ? RequiredBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
				if (Index.IsValid())
				{
					Rig.Fingers[Side].Add(Index);
				}
			}
		}
		if (Rig.Fingers[Side].Num() != 12)
		{
			// Um LOD sem parte dos dedos: melhor a mão como veio do que meia mão fechada.
			Rig.Fingers[Side].Reset();
		}
	}
	Rig.LeftSole = MeasureSole(LeftLeg, Rig.LeftLeg);
	Rig.RightSole = MeasureSole(RightLeg, Rig.RightLeg);

	// Na pose de referência o rosto e o peito olham para onde os pés apontam. Guardado no referencial de cada osso, vale em qualquer pose.
	const auto GetReference = [&RequiredBones, &Skeleton](const FBoneReference& Bone)
	{
		return FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Bone.GetMeshPoseIndex(RequiredBones).GetInt());
	};
	if (Rig.LeftLeg.Extra != INDEX_NONE && Rig.LeftLeg.End != INDEX_NONE && Rig.RightLeg.Extra != INDEX_NONE && Rig.RightLeg.End != INDEX_NONE)
	{
		const FVector Forward = (GetReference(LeftLeg.Extra).GetLocation() - GetReference(LeftLeg.End).GetLocation()
			+ GetReference(RightLeg.Extra).GetLocation() - GetReference(RightLeg.End).GetLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::YAxisVector);
		const FQuat Face = FRotationMatrix::MakeFromXZ(Forward, FVector::UpVector).ToQuat();
		const FBoneReference* Chest = Spine.FindByPredicate([this](const FBoneReference& Bone) { return !Rig.Spine.IsEmpty() && Bone.CachedCompactPoseIndex == Rig.Bones[Rig.Spine.Last()]; });
		if (Rig.Head != INDEX_NONE)
		{
			Rig.FaceInHead = GetReference(Head).GetRotation().Inverse() * Face;
		}
		if (Chest)
		{
			Rig.FaceInChest = GetReference(*Chest).GetRotation().Inverse() * Face;
		}
	}
}

bool FAnimNode_HMBodyMechanics::IsValidToEvaluate(const USkeleton* /*Skeleton*/, const FBoneContainer& /*RequiredBones*/)
{
	return bRigValid;
}

void FAnimNode_HMBodyMechanics::UpdateInternal(const FAnimationUpdateContext& Context)
{
	FAnimNode_SkeletalControlBase::UpdateInternal(Context);

	const FGraphTraversalCounter& ProxyCounter = Context.AnimInstanceProxy->GetUpdateCounter();
	if (!UpdateCounter.WasSynchronizedCounter(ProxyCounter))
	{
		ResetState();
	}
	UpdateCounter.SynchronizeWith(ProxyCounter);

	// A avaliação pode ser pulada: o tempo que passou não pode se perder.
	const float DeltaTime = Context.GetDeltaTime();
	PendingDeltaTime += FMath::IsFinite(DeltaTime) ? FMath::Max(0.0f, DeltaTime) : 0.0f;
}

void FAnimNode_HMBodyMechanics::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	TRACE_CPUPROFILER_EVENT_SCOPE(HumanMotion::BodyMechanics);
	const uint64 StartCycles = FPlatformTime::Cycles64();

	const double DeltaTime = FMath::Min(static_cast<double>(PendingDeltaTime), MaxDeltaTime);
	PendingDeltaTime = 0.0f;
	LastOutput = FHMBodyMechanicsOutput();
	LastOutput.LeftContact = ReadContact(Output, LeftLeg.ContactCurve, bContactIsInvertedPercent);
	LastOutput.RightContact = ReadContact(Output, RightLeg.ContactCurve, bContactIsInvertedPercent);

	if (!SolvePose(Output, DeltaTime, OutBoneTransforms))
	{
		OutBoneTransforms.Reset();
		ResetState();
	}
	LastOutput.CostMs = static_cast<float>(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - StartCycles));
}

// --- Pose ---

bool FAnimNode_HMBodyMechanics::SolvePose(FComponentSpacePoseContext& Output, double DeltaTime, TArray<FBoneTransform>& OutBoneTransforms)
{
	using namespace HumanMotion::BodyMechanics;

	const float EffectWeights = Input.LeanWeight + Input.PostureWeight + Input.SecondaryWeight + Input.BreathingWeight + Input.IdleWeight
		+ Input.FootWeight + Input.PelvisWeight;
	LastPose.bValid = false;
	if (Input.Weight * EffectWeights <= 0.0f && Input.Controls.IsEmpty() && !Input.bSamplePose && !Dynamics.LeftPlant.IsActive() && !Dynamics.RightPlant.IsActive())
	{
		return false;
	}
	// Antes de qualquer leitura: GetComponentSpaceTransform derruba o processo ao encontrar um valor não finito.
	if (Output.ContainsNaN())
	{
		return false;
	}

	const FBoneContainer& RequiredBones = Output.AnimInstanceProxy->GetRequiredBones();
	FEvaluation Evaluation;
	Evaluation.DeltaTime = DeltaTime;
	Evaluation.ComponentToWorld = Output.AnimInstanceProxy->GetComponentTransform();
	Evaluation.Axes = FBodyFrame::Make(Input.Forward);
	Evaluation.Bones.Append(Rig.Bones);
	for (int32 Bone = 0; Bone < Rig.Bones.Num(); ++Bone)
	{
		Evaluation.Chain.Add(Output.Pose.GetComponentSpaceTransform(Rig.Bones[Bone]), Rig.Ancestors[Bone]);
	}

	// Um controle pode pedir qualquer osso do esqueleto. Entra na cadeia agora, para acompanhar tudo o que mexer acima dele.
	for (const FHMResolvedBodyControl& Control : Input.Controls)
	{
		const bool bLeftHand = Control.Region == EHMBodyRegion::LeftArm || Control.Region == EHMBodyRegion::LeftHand;
		const int32 HandSide = bLeftHand ? 0 : 1;
		if (Control.FingerCurl > 0.0f && Control.bUseEffector && Evaluation.Fingers[HandSide].IsEmpty()
			&& Evaluation.Chain.Num() + Rig.Fingers[HandSide].Num() <= FPoseChain::MaxBones)
		{
			for (const FCompactPoseBoneIndex Index : Rig.Fingers[HandSide])
			{
				uint64 AncestorMask = 0;
				for (int32 Other = 0; Other < Evaluation.Chain.Num(); ++Other)
				{
					AncestorMask |= RequiredBones.BoneIsChildOf(Index, Evaluation.Bones[Other]) ? uint64(1) << Other : uint64(0);
				}
				Evaluation.Fingers[HandSide].Add(Evaluation.Chain.Add(Output.Pose.GetComponentSpaceTransform(Index), AncestorMask));
				Evaluation.Bones.Add(Index);
			}
		}
		for (const TPair<FName, FQuat>& Rotation : Control.BoneRotations)
		{
			const int32 MeshIndex = RequiredBones.GetPoseBoneIndexForBoneName(Rotation.Key);
			const FCompactPoseBoneIndex Index = MeshIndex != INDEX_NONE ? RequiredBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
			int32 Slot = Index.IsValid() ? Evaluation.Bones.IndexOfByKey(Index) : static_cast<int32>(INDEX_NONE);
			if (Slot == INDEX_NONE && Index.IsValid() && Evaluation.Chain.Num() < FPoseChain::MaxBones)
			{
				uint64 AncestorMask = 0;
				const int32 NewSlot = Evaluation.Chain.Num();
				for (int32 Other = 0; Other < NewSlot; ++Other)
				{
					if (RequiredBones.BoneIsChildOf(Index, Evaluation.Bones[Other]))
					{
						AncestorMask |= uint64(1) << Other;
					}
					else if (RequiredBones.BoneIsChildOf(Evaluation.Bones[Other], Index))
					{
						Evaluation.Chain.AddAncestor(Other, NewSlot);
					}
				}
				Slot = Evaluation.Chain.Add(Output.Pose.GetComponentSpaceTransform(Index), AncestorMask);
				Evaluation.Bones.Add(Index);
			}
			Evaluation.ControlBones.Add(Slot);
		}
	}

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bLeft = Side == 0;
		FEvaluation::FLeg& Leg = Evaluation.Legs[Side];
		Leg.Slots = bLeft ? &Rig.LeftLeg : &Rig.RightLeg;
		Leg.Sole = bLeft ? &Rig.LeftSole : &Rig.RightSole;
		Leg.Ground = bLeft ? &Input.LeftFoot : &Input.RightFoot;
		Leg.Lift = bLeft ? &Dynamics.LeftLift : &Dynamics.RightLift;
		Leg.Tilt = bLeft ? &Dynamics.LeftTilt : &Dynamics.RightTilt;
		Leg.Slide = bLeft ? &Dynamics.LeftSlide : &Dynamics.RightSlide;
		Leg.Wall = bLeft ? &Dynamics.LeftWall : &Dynamics.RightWall;
		Leg.Height = bLeft ? &Dynamics.LeftHeight : &Dynamics.RightHeight;
		Leg.Track = bLeft ? &Dynamics.LeftTrack : &Dynamics.RightTrack;
		Leg.Contact = bLeft ? LastOutput.LeftContact : LastOutput.RightContact;
		Leg.Entry.Upper = Evaluation.Chain[Leg.Slots->Upper];
		Leg.Entry.Lower = Evaluation.Chain[Leg.Slots->Lower];
		Leg.Entry.End = Evaluation.Chain[Leg.Slots->End];
		Leg.Foot = Leg.Entry.End;
		Leg.Length = Leg.Entry.GetLength();
		if (Leg.Sole->bValid)
		{
			const FTransform& Ball = Evaluation.Chain[Leg.Slots->Extra];
			Leg.Toes = Ball;
			Leg.SolePoints.Heel = Leg.Entry.End.TransformPosition(Leg.Sole->HeelInFoot);
			Leg.SolePoints.Ball = Ball.TransformPosition(Leg.Sole->BallInBall);
			Leg.SolePoints.Toe = Ball.TransformPosition(Leg.Sole->ToeInBall);
		}
	}

	PlantFeet(Evaluation);
	UpdateDynamics(Evaluation);
	ApplyTrunk(Evaluation);
	StabilizeHead(Evaluation);
	if (Input.bSamplePose)
	{
		SamplePose(Evaluation);
	}
	ApplyBodyControls(Evaluation);
	ApplyControls(Evaluation, true);
	ApplyLegs(Evaluation);
	ApplyControls(Evaluation, false);

	LastOutput.PelvisOffset = Evaluation.PelvisOffset;
	LastOutput.ActiveControls = Input.Controls.Num();

	for (int32 Bone = 0; Bone < Evaluation.Chain.Num(); ++Bone)
	{
		if (Evaluation.Chain.IsTouched(Bone))
		{
			if (Evaluation.Chain[Bone].ContainsNaN())
			{
				LastOutput = FHMBodyMechanicsOutput();
				return false;
			}
			OutBoneTransforms.Emplace(Evaluation.Bones[Bone], Evaluation.Chain[Bone]);
		}
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
	return true;
}

void FAnimNode_HMBodyMechanics::UpdateDynamics(const FEvaluation& Evaluation)
{
	using namespace HumanMotion::BodyMechanics;
	using namespace HumanMotion::BodyMechanicsNodePrivate;
	using HumanMotion::Locomotion::GetLeanAngle;

	const double DeltaTime = Evaluation.DeltaTime;
	Step(Dynamics.Airborne, Input.bGrounded ? 0.0 : 1.0, AirborneFrequency, DeltaTime);

	// Tronco dobrado: da pelve à base do pescoço, na pose que chegou.
	const int32 TopSlot = !Rig.Neck.IsEmpty() ? Rig.Neck[0] : (Rig.Head != INDEX_NONE ? Rig.Head : Rig.Spine.Last());
	const double TrunkPitch = GetForwardPitch(Evaluation.Chain[TopSlot].GetLocation() - Evaluation.Chain[Rig.Pelvis].GetLocation(), Evaluation.Axes);
	const double FastAlpha = FMath::Clamp(static_cast<double>(Input.Speed) / FMath::Max(1.0, static_cast<double>(Posture.FastSpeed)), 0.0, 1.0);
	const double Comfort = FMath::Lerp(static_cast<double>(Posture.ComfortPitchSlow), static_cast<double>(Posture.ComfortPitchFast), FastAlpha);
	const double Correction = FMath::Clamp((TrunkPitch - Comfort) * Posture.ExcessRemoval, 0.0, static_cast<double>(Posture.MaxCorrection));
	Step(Dynamics.Posture, Correction, PostureFrequency, DeltaTime);

	// Quem acelera para um lado se inclina para ele: numa curva, isso é para dentro. No ar não há apoio que gere a aceleração.
	const double LateralTarget = Input.bGrounded
		? GetLeanAngle(static_cast<float>(Input.LocalAcceleration.Y), Lean.LateralScale, Lean.MaxLateral, Lean.MaxLateral) : 0.0;
	const double ForwardTarget = Input.bGrounded
		? GetLeanAngle(static_cast<float>(Input.LocalAcceleration.X), Lean.LongitudinalScale, Lean.MaxBackward, Lean.MaxForward) : 0.0;
	Step(Dynamics.LeanLateral, LateralTarget, Lean.Frequency, DeltaTime);
	Step(Dynamics.LeanForward, ForwardTarget, Lean.Frequency, DeltaTime);
	Step(Dynamics.ShoulderLateral, LateralTarget, Secondary.ShoulderFrequency, DeltaTime);

	// Positivo = para a direita, então o apoio no pé esquerdo puxa para o negativo.
	const double WalkAlpha = 1.0 - FMath::SmoothStep(WeightShiftFadeStart, WeightShiftFadeEnd, static_cast<double>(Input.Speed));
	const double Support = Input.bGrounded ? Evaluation.Legs[1].Contact - Evaluation.Legs[0].Contact : 0.0;
	Step(Dynamics.WeightShift, Support * WalkAlpha * PelvisSettings.WeightShift, WeightShiftFrequency, DeltaTime);

	// Perto de 180 graus o lado é indefinido e o sinal troca a cada quadro: a cabeça espera o corpo escolher.
	const double Facing = Input.DesiredFacingDelta;
	const double Lead = FMath::Clamp(Facing * Secondary.HeadLead, -static_cast<double>(Secondary.MaxHeadLead), static_cast<double>(Secondary.MaxHeadLead));
	Step(Dynamics.HeadLead, Lead * (1.0 - FMath::SmoothStep(140.0, 175.0, FMath::Abs(Facing))), Secondary.LeadFrequency, DeltaTime);

	Dynamics.IdleCycles += FMath::Clamp(static_cast<double>(Input.IdleTime - Dynamics.LastIdleTime), 0.0, MaxDeltaTime)
		/ FMath::Max(1.0, static_cast<double>(IdleMotion.SwayPeriod));
	Dynamics.LastIdleTime = Input.IdleTime;
}

void FAnimNode_HMBodyMechanics::ApplyTrunk(FEvaluation& Evaluation)
{
	using namespace HumanMotion::BodyMechanics;
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	FPoseChain& Chain = Evaluation.Chain;
	const FBodyFrame& Axes = Evaluation.Axes;
	const double GlobalWeight = Input.Weight;
	const double Grounded = 1.0 - FMath::Clamp(Dynamics.Airborne.Value, 0.0, 1.0);

	// Os efeitos se somam por osso, na convenção de FBodyFrame::MakeTurn, e cada osso gira uma vez só.
	TArray<FVector, TInlineAllocator<FPoseChain::MaxBones>> Turns;
	Turns.SetNumZeroed(Chain.Num());
	const auto Spread = [&Turns](TConstArrayView<int32> Slots, const FVector& Total)
	{
		for (const int32 Slot : Slots)
		{
			Turns[Slot] += Total / Slots.Num();
		}
	};
	const auto TurnGaze = [this, &Turns, &Spread](const FVector& Total)
	{
		const double InNeck = Rig.Neck.IsEmpty() ? 0.0 : (Rig.Head == INDEX_NONE ? 1.0 : NeckShare);
		Spread(Rig.Neck, Total * InNeck);
		if (Rig.Head != INDEX_NONE)
		{
			Turns[Rig.Head] += Total * (1.0 - InNeck);
		}
	};
	const auto TurnBone = [&Turns](int32 Slot, const FVector& Turn)
	{
		if (Slot != INDEX_NONE)
		{
			Turns[Slot] += Turn;
		}
	};
	const TConstArrayView<int32> Column = Rig.Spine;
	const TConstArrayView<int32> Thorax = Column.Right(2);
	const TConstArrayView<int32> Lumbar = Column.Left(2);

	// 1. Postura. Mais nas vértebras do meio: concentrar o giro numa ponta quebraria a silhueta na cintura ou na nuca.
	const double Uprighting = Dynamics.Posture.Value * GlobalWeight * Input.PostureWeight;
	double ShareSum = 0.0;
	for (int32 Index = 0; Index < Column.Num(); ++Index)
	{
		ShareSum += FMath::Sin(UE_DOUBLE_PI * (Index + 1) / (Column.Num() + 1));
	}
	for (int32 Index = 0; Index < Column.Num(); ++Index)
	{
		Turns[Column[Index]].Y -= Uprighting * FMath::Sin(UE_DOUBLE_PI * (Index + 1) / (Column.Num() + 1)) / ShareSum;
	}
	TurnGaze(FVector(0.0, Uprighting * PostureGazeShare, 0.0));

	// 2. Inclinação: pelve, coluna e, atrasados, os ombros.
	const double LeanWeight = GlobalWeight * Input.LeanWeight;
	const FVector Leaning(Dynamics.LeanLateral.Value * LeanWeight, Dynamics.LeanForward.Value * LeanWeight, 0.0);
	const FVector ShoulderDelay((Dynamics.ShoulderLateral.Value - Dynamics.LeanLateral.Value) * LeanWeight * Input.SecondaryWeight * Secondary.ShoulderLag, 0.0, 0.0);
	TurnBone(Rig.Pelvis, Leaning * Lean.PelvisShare);
	Spread(Column, Leaning * (1.0 - Lean.PelvisShare));
	Spread(Thorax, ShoulderDelay);
	TurnGaze((Leaning + ShoulderDelay) * -LeanGazeShare);
	double Sideways = Leaning.X * Lean.PelvisShiftPerDegree;

	// 3. Contrarrotação. Girar +θ em torno de Up vira o corpo para a direita e leva o quadril direito (+Right) a -θ·Forward, para TRÁS,
	// e o esquerdo para a frente. A fase é positiva com o pé esquerdo à frente, quando é o quadril esquerdo que deve avançar: a pelve
	// gira +HipYaw·fase. Com o pé direito à frente a fase é negativa e avança o direito. O tórax termina em -ThoraxYaw·fase, então a
	// coluna, montada sobre a pelve, precisa desfazer também o giro dela; a cabeça desfaz o do tórax.
	const double SecondaryWeight = GlobalWeight * Input.SecondaryWeight;
	const double Stride = GetStridePhase(Evaluation.Legs[0].Entry.End.GetLocation(), Evaluation.Legs[1].Entry.End.GetLocation(),
		0.5 * (Evaluation.Legs[0].Length + Evaluation.Legs[1].Length), Axes)
		* FMath::SmoothStep(0.0, CounterRotationSpeed, static_cast<double>(Input.Speed)) * Grounded * SecondaryWeight;
	TurnBone(Rig.Pelvis, FVector(0.0, 0.0, Secondary.HipYaw * Stride));
	Spread(Column, FVector(0.0, 0.0, -(Secondary.HipYaw + Secondary.ThoraxYaw) * Stride));
	TurnGaze(FVector(0.0, 0.0, Secondary.ThoraxYaw * Stride));

	// 4. Transferência de peso.
	Sideways += Dynamics.WeightShift.Value * GlobalWeight * Input.PelvisWeight;

	// 5. Repouso. Com o peso indo para um lado, o quadril desse lado sobe; o tronco fica a prumo.
	const double IdleWeight = GlobalWeight * Input.IdleWeight;
	const double Sway = GetWander(Dynamics.IdleCycles, 1.0) * IdleWeight;
	const double SwayRoll = Sway * FMath::Min(MaxSwayRoll, IdleMotion.SwayAmplitude * SwayRollPerCm);
	Sideways += Sway * IdleMotion.SwayAmplitude;
	TurnBone(Rig.Pelvis, FVector(-SwayRoll, 0.0, 0.0));
	Spread(Column, FVector(SwayRoll, 0.0, 0.0));
	const double DriftWeight = IdleMotion.HeadDrift * IdleWeight;
	TurnGaze(FVector(0.0, 0.4 * GetWander(Dynamics.IdleCycles / 0.83, 1.0), GetWander(Dynamics.IdleCycles / 1.41, 1.0)) * DriftWeight);

	// 6. Respiração. O tórax abre para trás, a lombar devolve metade, e pescoço e cabeça o resto.
	const double BreathAmplitude = FMath::Lerp(static_cast<double>(Breathing.RestAngle), static_cast<double>(Breathing.EffortAngle), static_cast<double>(Input.Effort))
		* Breathing.Intensity * GlobalWeight * Input.BreathingWeight;
	const double Opening = BreathAmplitude * (Input.Breath - RestingBreath);
	const double Raise = Opening * Breathing.ClavicleShare;
	const FVector ThoraxTurn(0.0, -Opening * (1.0 - LumbarShare), 0.0);
	Spread(Thorax, FVector(0.0, -Opening, 0.0));
	Spread(Lumbar, FVector(0.0, Opening * LumbarShare, 0.0));
	TurnGaze(-ThoraxTurn);
	// Erguer o ombro é inclinar a clavícula para o lado oposto. O braço pendura do ombro: desfaz parte do giro que herdaria.
	const FVector LeftRaise(Raise, 0.0, 0.0);
	TurnBone(Rig.LeftArm.Extra, LeftRaise);
	TurnBone(Rig.RightArm.Extra, -LeftRaise);
	TurnBone(Rig.LeftArm.Upper, ((Rig.LeftArm.Extra != INDEX_NONE ? LeftRaise : FVector::ZeroVector) + ThoraxTurn) * -ArmCompensation);
	TurnBone(Rig.RightArm.Upper, ((Rig.RightArm.Extra != INDEX_NONE ? -LeftRaise : FVector::ZeroVector) + ThoraxTurn) * -ArmCompensation);

	// 7. A cabeça procura o novo rumo antes do corpo. O tórax faz uma parte, e pescoço e cabeça completam o ângulo.
	const double HeadYaw = Dynamics.HeadLead.Value * SecondaryWeight;
	Spread(Column, FVector(0.0, 0.0, HeadYaw * Secondary.ChestLeadShare));
	TurnGaze(FVector(0.0, 0.0, HeadYaw * (1.0 - Secondary.ChestLeadShare)));

	if (FMath::Abs(Sideways) > LocationTolerance)
	{
		Chain.Move(Rig.Pelvis, Axes.Right * Sideways);
		Evaluation.PelvisOffset.Y += Sideways;
	}
	for (int32 Slot = 0; Slot < Turns.Num(); ++Slot)
	{
		if (!Turns[Slot].IsNearlyZero(AngleTolerance))
		{
			Chain.Turn(Slot, Axes.MakeTurn(Turns[Slot]));
		}
	}

	LastOutput.LeanLateral = static_cast<float>(Leaning.X);
	LastOutput.LeanForward = static_cast<float>(Leaning.Y);
	LastOutput.PostureCorrection = static_cast<float>(Uprighting);
	LastOutput.BreathingAngle = static_cast<float>(BreathAmplitude);
}

void FAnimNode_HMBodyMechanics::StabilizeHead(FEvaluation& Evaluation)
{
	using namespace HumanMotion::BodyMechanics;
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	if (Rig.Head == INDEX_NONE)
	{
		return;
	}
	const FQuat Current = Evaluation.Chain[Rig.Head].GetRotation();
	if (!Dynamics.bHasHeadReference)
	{
		Dynamics.HeadReference = Current;
		Dynamics.bHasHeadReference = true;
		return;
	}
	Dynamics.HeadReference = FQuat::Slerp(Dynamics.HeadReference, Current, 1.0 - FMath::Exp(-HeadReferenceFrequency * Evaluation.DeltaTime));

	// Só o que oscila rápido e só arfagem e rolagem: o giro em torno da vertical é o olhar mudando de rumo, e fica.
	const FQuat Difference = (Current * Dynamics.HeadReference.Inverse()).GetShortestArcWith(FQuat::Identity).GetNormalized();
	FQuat Swing;
	FQuat Twist;
	Difference.ToSwingTwist(Evaluation.Axes.Up, Swing, Twist);
	const FVector Oscillation = SoftClamp(FMath::RadiansToDegrees(Swing.GetShortestArcWith(FQuat::Identity).ToRotationVector()), MaxHeadCorrection);
	const FVector Correction = Oscillation * -(Secondary.HeadStabilization * Input.SecondaryWeight * Input.Weight);
	if (Correction.IsNearlyZero(AngleTolerance))
	{
		return;
	}

	const double InNeck = Rig.Neck.IsEmpty() ? 0.0 : NeckShare;
	for (const int32 Slot : Rig.Neck)
	{
		Evaluation.Chain.Turn(Slot, FQuat::MakeFromRotationVector(FMath::DegreesToRadians(Correction * (InNeck / Rig.Neck.Num()))));
	}
	Evaluation.Chain.Turn(Rig.Head, FQuat::MakeFromRotationVector(FMath::DegreesToRadians(Correction * (1.0 - InNeck))));
}

void FAnimNode_HMBodyMechanics::PlantFeet(FEvaluation& Evaluation)
{
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	const bool bWanted = Input.bGrounded && !Input.bTeleported && Input.Speed <= PlantWalkSpeed && Input.Controls.ContainsByPredicate([](const FHMResolvedBodyControl& Control)
	{
		return Control.bPlantFeet && (Control.Region == EHMBodyRegion::Root || Control.Region == EHMBodyRegion::Pelvis);
	});
	const FTransform& ToWorld = Evaluation.ComponentToWorld;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FEvaluation::FLeg& Leg = Evaluation.Legs[Side];
		HumanMotion::BodyMechanics::FFootPlant& Plant = Side == 0 ? Dynamics.LeftPlant : Dynamics.RightPlant;
		if (!bWanted && !Plant.IsActive())
		{
			continue;
		}
		const FTransform Received(ToWorld.GetRotation() * Leg.Entry.End.GetRotation(), ToWorld.TransformPosition(Leg.Entry.End.GetLocation()));
		const bool bLeaving = Input.Speed > PlantWalkSpeed || !Input.bGrounded;
		const FTransform Planted = Plant.Update(Received, bWanted, bLeaving ? PlantStepTime : PlantReleaseTime, Evaluation.DeltaTime);
		if (!Plant.IsActive())
		{
			continue;
		}
		Leg.Planted = Plant.GetWeight();
		Leg.Foot.SetRotation((ToWorld.GetRotation().Inverse() * Planted.GetRotation()).GetNormalized());
		Leg.Foot.SetLocation(ToWorld.InverseTransformPosition(Planted.GetLocation()));
		// A sola vai junto: é ela que se compara com o piso.
		const FQuat Turn = Leg.Foot.GetRotation() * Leg.Entry.End.GetRotation().Inverse();
		for (FVector* Point : { &Leg.SolePoints.Heel, &Leg.SolePoints.Ball, &Leg.SolePoints.Toe })
		{
			*Point = Leg.Foot.GetLocation() + Turn.RotateVector(*Point - Leg.Entry.End.GetLocation());
		}
	}
}

void FAnimNode_HMBodyMechanics::ApplyLegs(FEvaluation& Evaluation)
{
	using namespace HumanMotion::BodyMechanics;
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	struct FFootGoal
	{
		FVector Location = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		double Lift = 0.0;
		double Slide = 0.0;
		double Tilt = 0.0;
		bool bMoved = false;
	};

	FPoseChain& Chain = Evaluation.Chain;
	const FVector& Up = Evaluation.Axes.Up;
	const double FootWeight = Input.Weight * Input.FootWeight;
	FFootGoal Goals[2];
	double DropTarget = 0.0;
	/** Quem conduz um pé também põe a pelve onde quer. */
	bool bDrivenLegs = false;

	for (int32 Side = 0; Side < 2; ++Side)
	{
		FEvaluation::FLeg& Leg = Evaluation.Legs[Side];
		FFootAdjustment Adjustment;
		if (Leg.Sole->bValid && Input.bGrounded)
		{
			Adjustment = GetFootAdjustment(Leg.SolePoints, *Leg.Ground, Leg.Contact, Input.Speed, Feet, Leg.Slide->Value);

			const FVector Ball = Evaluation.ComponentToWorld.TransformPosition(Leg.SolePoints.Ball);
			if (Leg.Track->bValid && Evaluation.DeltaTime > 0.0 && Adjustment.Lift >= 0.0)
			{
				const double Speed = FVector::Dist2D(Ball, Leg.Track->Ball) / Evaluation.DeltaTime;
				if (Speed < MaxFootSpeed)
				{
					Adjustment.Lift = FMath::Max(Adjustment.Lift, GetStepOutLift(Speed, Leg.Contact, Feet));
				}
			}
			*Leg.Track = { true, Ball };
		}
		else
		{
			Leg.Track->bValid = false;
		}
		// Quando a própria animação, ou a trava dos pés que vem antes, ergue um pé apoiado, a elevação cede na mesma medida. Deixada para a
		// mola, ela se somaria à correção que acabou de chegar, e o pé subiria no ar.
		const double Height = Leg.Sole->bValid ? Evaluation.ComponentToWorld.TransformPosition(Leg.SolePoints.Ball).Z : 0.0;
		if (Leg.Height->bValid && Leg.Sole->bValid)
		{
			const double Rise = (Height - Leg.Height->Value) / FMath::Max(Evaluation.ComponentToWorld.GetScale3D().Z, UE_KINDA_SMALL_NUMBER);
			Leg.Lift->Value -= GetYieldedLift(Leg.Lift->Value, Adjustment.Lift, Rise, Leg.Contact);
		}
		Leg.Height->bValid = Leg.Sole->bValid;
		Leg.Height->Value = Height;
		StepFoot(*Leg.Lift, Adjustment.Lift, Feet, Evaluation.DeltaTime);
		StepFoot(*Leg.Tilt, Adjustment.Tilt, Feet, Evaluation.DeltaTime);
		Step(*Leg.Slide, Adjustment.Slide, Feet.RaiseFrequency, Evaluation.DeltaTime);
		// O recuo já cresce aos poucos, com o próprio passo. O limite só amortece uma parede que aparece ou some de um quadro para o outro.
		*Leg.Wall = FMath::FInterpConstantTo(*Leg.Wall, Adjustment.Wall, Evaluation.DeltaTime, MaxWallRate);

		FFootGoal& Goal = Goals[Side];
		Goal.Location = Leg.Foot.GetLocation();
		Goal.Rotation = Leg.Foot.GetRotation();
		Goal.bMoved = Leg.Planted > 0.0;
		const double Tilt = Leg.Tilt->Value * FootWeight;
		if (Leg.Sole->bValid && Tilt > AngleTolerance)
		{
			// Em torno do calcanhar. Girar +θ em torno da direita do pé levaria a ponta para baixo.
			const FVector FootRight = Up ^ (Leg.SolePoints.Toe - Leg.SolePoints.Heel).GetSafeNormal2D(UE_SMALL_NUMBER, Evaluation.Axes.Forward);
			const FQuat ToeUp(FootRight, -FMath::DegreesToRadians(Tilt));
			Goal.Location = Leg.SolePoints.Heel + ToeUp.RotateVector(Goal.Location - Leg.SolePoints.Heel);
			Goal.Rotation = (ToeUp * Goal.Rotation).GetNormalized();
			Goal.Tilt = Tilt;
			Goal.bMoved = true;
		}
		const double Slide = FFootAdjustment::GetTotalSlide(Leg.Slide->Value, *Leg.Wall) * FootWeight;
		if (Leg.Sole->bValid && FMath::Abs(Slide) > LocationTolerance)
		{
			Goal.Slide = Slide;
			Goal.Location += (Leg.SolePoints.Toe - Leg.SolePoints.Heel).GetSafeNormal2D(UE_SMALL_NUMBER, Evaluation.Axes.Forward) * Slide;
			Goal.bMoved = true;
		}
		const double Lift = Leg.Lift->Value * FootWeight;
		if (FMath::Abs(Lift) > LocationTolerance)
		{
			Goal.Lift = Lift;
			Goal.Location += Up * Lift;
			Goal.bMoved = true;
		}

		const FHMResolvedBodyControl* LegControl = Leg.Sole->bValid ? FindLegControl(Side == 0) : nullptr;
		if (LegControl)
		{
			const double Along = FMath::Clamp(static_cast<double>(LegControl->Weight), 0.0, 1.0) * FMath::Clamp(static_cast<double>(LegControl->EffectorAlpha), 0.0, 1.0);
			const FQuat Turned = LegControl->bUseEffectorRotation
				? FQuat::Slerp(Goal.Rotation, (LegControl->EffectorRotation * Leg.Sole->FootInSole).GetNormalized(), Along) : Goal.Rotation;
			// Os dois extremos com a mesma rotação: a sola segue uma linha, e não o arco do tornozelo.
			const FVector Offset = Turned.RotateVector(Leg.Sole->SoleInFoot);
			const FVector Sole = Goal.Location + Goal.Rotation.RotateVector(Leg.Sole->SoleInFoot);
			Goal.Location = FMath::Lerp(Sole, LegControl->EffectorLocation + LegControl->EffectorOffset, Along) - Offset;
			Goal.Rotation = Turned;
			Goal.Lift = Goal.Slide = Goal.Tilt = 0.0;
			Goal.bMoved = true;
			bDrivenLegs = true;
		}

		// O degrau de baixo está além da perna: a pelve cede só o que falta, e nunca mais do que o pé vai descer.
		if (Adjustment.Lift < 0.0 && !LegControl)
		{
			const double Descent = -Adjustment.Lift * FootWeight;
			const FVector Lowered = Leg.Foot.GetLocation() - Up * Descent;
			const double Missing = GetVerticalExcess(Chain[Leg.Slots->Upper].GetLocation(), Lowered, Leg.Length * DropReach);
			DropTarget = FMath::Max(DropTarget, FMath::Clamp(Missing, 0.0, Descent));
		}
	}

	Step(Dynamics.PelvisDrop, FMath::Min(DropTarget, static_cast<double>(PelvisSettings.MaxDrop)), PelvisSettings.Frequency, Evaluation.DeltaTime);
	const double Drop = FMath::Max(0.0, Dynamics.PelvisDrop.Value) * Input.Weight * Input.PelvisWeight;
	if (Drop > LocationTolerance)
	{
		Chain.Move(Rig.Pelvis, Up * -Drop);
		Evaluation.PelvisOffset.Z -= Drop;
	}

	// Inclinar e deslocar a pelve afasta um quadril do pé. Com a perna quase esticada, o IK puxaria o pé do chão: a pelve desce o
	// bastante para ele ficar. Sem mola, porque um quadro de atraso já seria um escorregão; a curva suave evita o tranco.
	double Needs[2] = { 0.0, 0.0 };
	double Softness = 0.0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FEvaluation::FLeg& Leg = Evaluation.Legs[Side];
		const FVector Hip = Chain[Leg.Slots->Upper].GetLocation();
		const FVector EntryHip = Leg.Entry.Upper.GetLocation();
		const FVector Ankle = Goals[Side].Location - Up * FMath::Min(Goals[Side].Lift, 0.0);
		const double Reach = FMath::Max(FVector::Dist(EntryHip, Leg.Entry.End.GetLocation()), Leg.Length * HoldReach);
		const double LegSoftness = 0.5 * FMath::Min(1.0, FVector::Dist(Hip, EntryHip));
		Needs[Side] = SoftPositive(GetVerticalExcess(Hip, Ankle, Reach), LegSoftness);
		Softness = FMath::Max(Softness, LegSoftness);
	}
	const double Hold = FMath::Min(Needs[0] + SoftPositive(Needs[1] - Needs[0], Softness), MaxHoldDrop);
	if ((Chain.IsTouched(Rig.Pelvis) || Evaluation.Legs[0].Planted > 0.0 || Evaluation.Legs[1].Planted > 0.0) && Hold > LocationTolerance && !bDrivenLegs)
	{
		Chain.Move(Rig.Pelvis, Up * -Hold);
		Evaluation.PelvisOffset.Z -= Hold;
	}

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FEvaluation::FLeg& Leg = Evaluation.Legs[Side];
		FFootGoal& Goal = Goals[Side];
		if (!Goal.bMoved && !Chain.IsTouched(Leg.Slots->Upper))
		{
			continue;
		}
		const FVector Hip = Chain[Leg.Slots->Upper].GetLocation();
		if (Goal.Lift < 0.0)
		{
			const FVector Ankle = Goal.Location - Up * Goal.Lift;
			Goal.Lift = -GetReachableDescent(Hip, Ankle, -Goal.Lift, Leg.Length);
			Goal.Location = Ankle + Up * Goal.Lift;
		}
		FTransform Toes;
		double HeelRise = 0.0;
		if (Leg.Planted > 0.0 && Leg.Sole->bValid)
		{
			const FQuat Moved = Goal.Rotation * Leg.Entry.End.GetRotation().Inverse();
			Toes.SetRotation((Moved * Leg.Toes.GetRotation()).GetNormalized());
			Toes.SetLocation(Goal.Location + Moved.RotateVector(Leg.Toes.GetLocation() - Leg.Entry.End.GetLocation()));

			// A sola já está onde o controle prendeu o pé: falta só o que o piso o inclinou.
			FBodyFrame Sole;
			Sole.Forward = (Goal.Rotation * Leg.Foot.GetRotation().Inverse()).RotateVector(Leg.SolePoints.Toe - Leg.SolePoints.Heel).GetSafeNormal(UE_SMALL_NUMBER, Evaluation.Axes.Forward);
			Sole.Right = (Up ^ Sole.Forward).GetSafeNormal(UE_SMALL_NUMBER, Evaluation.Axes.Right);
			Sole.Up = Sole.Forward ^ Sole.Right;
			HeelRise = Leg.Planted * FootWeight * GetHeelRise(Leg.Entry, Hip, Goal.Location, Toes.GetLocation(), Sole, FMath::DegreesToRadians(AnkleRange));
			if (HeelRise > FMath::DegreesToRadians(AngleTolerance))
			{
				const FQuat HeelUp(Sole.Right, HeelRise);
				Goal.Location = Toes.GetLocation() + HeelUp.RotateVector(Goal.Location - Toes.GetLocation());
				Goal.Rotation = (HeelUp * Goal.Rotation).GetNormalized();
			}
			else
			{
				HeelRise = 0.0;
			}
		}
		// A perna parte da pose recebida, não da que a pelve arrastou: o joelho não deve herdar o giro do quadril.
		FLimbPose Limb = Leg.Entry;
		SolveLimb(Limb, Hip, Goal.Location, Evaluation.Axes.Forward);
		const FHMResolvedBodyControl* LegControl = FindLegControl(Side == 0);
		if (LegControl && !LegControl->ElbowDirection.IsNearlyZero())
		{
			// O joelho gira em torno da linha do quadril ao tornozelo, que fica onde está.
			const FVector Line = (Limb.End.GetLocation() - Hip).GetSafeNormal();
			const FVector Knee = FVector::VectorPlaneProject(Limb.Lower.GetLocation() - Hip, Line);
			const FVector Wanted = FVector::VectorPlaneProject(LegControl->ElbowDirection, Line);
			if (!Line.IsZero() && Knee.SizeSquared() > 0.25 && !Wanted.IsNearlyZero(0.05))
			{
				const double Angle = FMath::Atan2(Line | (Knee ^ Wanted), Knee | Wanted) * FMath::Clamp(static_cast<double>(LegControl->Weight), 0.0, 1.0);
				const FQuat Swivel(Line, Angle);
				Limb.Upper.SetRotation((Swivel * Limb.Upper.GetRotation()).GetNormalized());
				Limb.Lower.SetRotation((Swivel * Limb.Lower.GetRotation()).GetNormalized());
				Limb.Lower.SetLocation(Hip + Swivel.RotateVector(Limb.Lower.GetLocation() - Hip));
			}
		}
		Chain.Set(Leg.Slots->Upper, Limb.Upper.GetRotation(), Limb.Upper.GetLocation());
		Chain.Set(Leg.Slots->Lower, Limb.Lower.GetRotation(), Limb.Lower.GetLocation());
		Chain.Set(Leg.Slots->End, Goal.Rotation, Limb.End.GetLocation());
		if (HeelRise > 0.0)
		{
			Chain.Set(Leg.Slots->Extra, Toes.GetRotation(), Toes.GetLocation());
		}

		// Só o que a perna alcançou, para a telemetria não relatar um pé no chão que ficou no ar.
		const double Achieved = Goal.Lift + Limb.End.GetLocation().Z - Goal.Location.Z;
		(Side == 0 ? LastOutput.LeftFootLift : LastOutput.RightFootLift) = static_cast<float>(Achieved);
		(Side == 0 ? LastOutput.LeftFootSlide : LastOutput.RightFootSlide) = static_cast<float>(Goal.Slide);
		(Side == 0 ? LastOutput.LeftFootTilt : LastOutput.RightFootTilt) = static_cast<float>(Goal.Tilt);
	}
}

void FAnimNode_HMBodyMechanics::ApplyControls(FEvaluation& Evaluation, bool bPelvis)
{
	int32 RotationIndex = 0;
	if (!bPelvis)
	{
		for (const bool bLeft : { true, false })
		{
			const EHMBodyRegion Arm = bLeft ? EHMBodyRegion::LeftArm : EHMBodyRegion::RightArm;
			const EHMBodyRegion Hand = bLeft ? EHMBodyRegion::LeftHand : EHMBodyRegion::RightHand;
			Dynamics.bHandTurning[bLeft ? 0 : 1] &= Input.Controls.ContainsByPredicate([Arm, Hand](const FHMResolvedBodyControl& Control)
			{
				return (Control.Region == Arm || Control.Region == Hand) && Control.bUseEffector && Control.bUseEffectorRotation;
			});
		}
	}
	for (const FHMResolvedBodyControl& Control : Input.Controls)
	{
		const double ControlWeight = FMath::Min(Control.Weight, 1.0f);
		for (const TPair<FName, FQuat>& Rotation : Control.BoneRotations)
		{
			const int32 Slot = Evaluation.ControlBones[RotationIndex++];
			if (Slot != INDEX_NONE && (Slot == Rig.Pelvis) == bPelvis)
			{
				Evaluation.Chain.Turn(Slot, FQuat::Slerp(FQuat::Identity, Rotation.Value.GetNormalized(), ControlWeight));
			}
		}
		if (!bPelvis && Control.bUseGaze && Control.Region == EHMBodyRegion::Head)
		{
			ApplyGaze(Evaluation, Control, ControlWeight);
		}
		if (!bPelvis && Control.bUseEffector)
		{
			ApplyEffector(Evaluation, Control, ControlWeight);
		}
	}
}

void FAnimNode_HMBodyMechanics::SamplePose(const FEvaluation& Evaluation)
{
	const HumanMotion::BodyMechanics::FPoseChain& Chain = Evaluation.Chain;
	const auto GetLocation = [&Chain](int32 Slot) { return Slot != INDEX_NONE ? Chain[Slot].GetLocation() : FVector::ZeroVector; };

	LastPose.Forward = Evaluation.Axes.Forward;
	LastPose.Pelvis = GetLocation(Rig.Pelvis);
	LastPose.Spine.Reset();
	for (const int32 Slot : Rig.Spine)
	{
		LastPose.Spine.Add(GetLocation(Slot));
	}
	LastPose.Neck = !Rig.Neck.IsEmpty() ? GetLocation(Rig.Neck[0]) : GetLocation(Rig.Head);
	LastPose.Head = Rig.Head != INDEX_NONE ? GetLocation(Rig.Head) : LastPose.Neck;
	LastPose.Facing = Rig.Head != INDEX_NONE ? (Chain[Rig.Head].GetRotation() * Rig.FaceInHead).GetForwardVector() : Evaluation.Axes.Forward;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FLimbSlots& Slots = Side == 0 ? Rig.LeftArm : Rig.RightArm;
		FHMBodyPoseSample::FArm& Arm = LastPose.Arms[Side];
		Arm.bValid = Slots.HasChain();
		if (Arm.bValid)
		{
			Arm.Shoulder = GetLocation(Slots.Upper);
			Arm.Clavicle = Slots.Extra != INDEX_NONE ? GetLocation(Slots.Extra) : Arm.Shoulder;
			Arm.Elbow = GetLocation(Slots.Lower);
			Arm.Hand = Chain[Slots.End];
		}
		const FLimbSlots& Leg = Side == 0 ? Rig.LeftLeg : Rig.RightLeg;
		const FEvaluation::FLeg& Source = Evaluation.Legs[Side];
		FVector Knee = GetLocation(Leg.Lower);
		FVector Ankle = GetLocation(Leg.End);
		if (Source.Planted > 0.0)
		{
			// O joelho acompanha o pé preso. Com o da pose recebida, a canela mudaria de comprimento para quem mede o corpo por aqui.
			HumanMotion::BodyMechanics::FLimbPose Limb = Source.Entry;
			HumanMotion::BodyMechanics::SolveLimb(Limb, GetLocation(Leg.Upper), Source.Foot.GetLocation(), Evaluation.Axes.Forward);
			Knee = Limb.Lower.GetLocation();
			Ankle = Limb.End.GetLocation();
		}
		LastPose.Legs[Side] = { GetLocation(Leg.Upper), Knee, Ankle, Source.Sole->bValid ? Source.SolePoints.Heel : Ankle,
			Source.Sole->bValid ? Source.SolePoints.Toe : Ankle };
	}
	LastPose.bValid = true;
}

void FAnimNode_HMBodyMechanics::TurnHead(FEvaluation& Evaluation, const FQuat& Rotation) const
{
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	const FVector Turn = Rotation.GetShortestArcWith(FQuat::Identity).ToRotationVector();
	const double InNeck = Rig.Neck.IsEmpty() ? 0.0 : (Rig.Head == INDEX_NONE ? 1.0 : NeckShare);
	for (const int32 Slot : Rig.Neck)
	{
		Evaluation.Chain.Turn(Slot, FQuat::MakeFromRotationVector(Turn * (InNeck / Rig.Neck.Num())));
	}
	if (Rig.Head != INDEX_NONE)
	{
		Evaluation.Chain.Turn(Rig.Head, FQuat::MakeFromRotationVector(Turn * (1.0 - InNeck)));
	}
}

void FAnimNode_HMBodyMechanics::ApplyBodyControls(FEvaluation& Evaluation)
{
	using namespace HumanMotion::BodyMechanics;
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	for (const FHMResolvedBodyControl& Control : Input.Controls)
	{
		const FVector Facing = FVector::VectorPlaneProject(Control.BodyFacing, Evaluation.Axes.Up);
		if ((Control.Region == EHMBodyRegion::Root || Control.Region == EHMBodyRegion::Pelvis) && !Facing.IsNearlyZero(0.01))
		{
			const double Angle = FMath::Atan2(Facing | Evaluation.Axes.Right, Facing | Evaluation.Axes.Forward) * FMath::Min(Control.Weight, 1.0f);
			const FQuat Spin(Evaluation.Axes.Up, Angle);
			Evaluation.Chain.Turn(Rig.Pelvis, Spin);
			Evaluation.Axes = FBodyFrame::Make(Spin.RotateVector(Evaluation.Axes.Forward));
		}
	}

	FVector Offset = FVector::ZeroVector;
	FVector Turn = FVector::ZeroVector;
	for (const FHMResolvedBodyControl& Control : Input.Controls)
	{
		const double ControlWeight = FMath::Min(Control.Weight, 1.0f);
		const bool bRoot = Control.Region == EHMBodyRegion::Root;
		if (bRoot || Control.Region == EHMBodyRegion::Pelvis)
		{
			Offset += Control.PelvisOffset * ControlWeight;
			if (Control.bUsePelvisLocation)
			{
				Offset += (Control.PelvisLocation - Evaluation.Chain[Rig.Pelvis].GetLocation()) * ControlWeight;
			}
		}
		if (bRoot || Control.Region == EHMBodyRegion::Spine || Control.Region == EHMBodyRegion::Chest)
		{
			Turn += Control.TrunkTurn * ControlWeight;
		}
	}

	FPoseChain& Chain = Evaluation.Chain;
	const FBodyFrame& Axes = Evaluation.Axes;
	if (!Offset.IsNearlyZero(LocationTolerance))
	{
		Chain.Move(Rig.Pelvis, Offset);
		Evaluation.PelvisOffset += FVector(Offset | Axes.Forward, Offset | Axes.Right, Offset | Axes.Up);
	}
	if (Turn.IsNearlyZero(AngleTolerance))
	{
		return;
	}
	Chain.Turn(Rig.Pelvis, Axes.MakeTurn(Turn * GetTrunkShare(0, Rig.Spine.Num())));
	for (int32 Index = 0; Index < Rig.Spine.Num(); ++Index)
	{
		Chain.Turn(Rig.Spine[Index], Axes.MakeTurn(Turn * GetTrunkShare(Index + 1, Rig.Spine.Num())));
	}
	// A inclinação leva os ombros; o braço que ninguém pediu continua na vertical, e o rosto não aponta para o chão. Virar é diferente:
	// os braços e o rosto vão junto.
	const FVector Bend(Turn.X, Turn.Y, 0.0);
	for (const FLimbSlots* Arm : { &Rig.LeftArm, &Rig.RightArm })
	{
		if (Arm->Upper != INDEX_NONE)
		{
			Chain.Turn(Arm->Upper, Axes.MakeTurn(Bend * -HangingArmShare));
		}
	}
	TurnHead(Evaluation, Axes.MakeTurn(Bend * -TrunkGazeShare));
}

void FAnimNode_HMBodyMechanics::ApplyGaze(FEvaluation& Evaluation, const FHMResolvedBodyControl& Control, double ControlWeight) const
{
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	if (Rig.Head == INDEX_NONE)
	{
		return;
	}
	const FTransform& HeadBone = Evaluation.Chain[Rig.Head];
	const FVector Wanted = Control.GazeLocation - HeadBone.GetLocation();
	if (Wanted.SizeSquared() < 1.0)
	{
		return;
	}
	// Os limites são os do pescoço, então contam a partir do tórax, onde quer que o tronco o tenha posto.
	const FQuat Chest = Evaluation.Chain[Rig.Spine.Last()].GetRotation() * Rig.FaceInChest;
	FRotator Relative = Chest.UnrotateVector(Wanted).Rotation();
	Relative.Yaw = FMath::Clamp(Relative.Yaw, -FMath::Abs(Control.GazeLimits.X), FMath::Abs(Control.GazeLimits.X));
	Relative.Pitch = FMath::Clamp(Relative.Pitch, -FMath::Abs(Control.GazeLimits.Z), FMath::Abs(Control.GazeLimits.Y));
	const FVector Direction = Chest.RotateVector(Relative.Vector());
	const FVector Up = FMath::Lerp(Chest.GetUpVector(), Evaluation.Axes.Up, GazeUprightShare);
	const FQuat Goal = FRotationMatrix::MakeFromXZ(Direction, Up).ToQuat();

	const FQuat Needed = (Goal * (HeadBone.GetRotation() * Rig.FaceInHead).Inverse()).GetShortestArcWith(FQuat::Identity);
	TurnHead(Evaluation, FQuat::Slerp(FQuat::Identity, Needed, ControlWeight));
}

void FAnimNode_HMBodyMechanics::ApplyEffector(FEvaluation& Evaluation, const FHMResolvedBodyControl& Control, double ControlWeight)
{
	using namespace HumanMotion::BodyMechanics;
	using namespace HumanMotion::BodyMechanicsNodePrivate;

	const bool bLeft = Control.Region == EHMBodyRegion::LeftArm || Control.Region == EHMBodyRegion::LeftHand;
	const bool bRight = Control.Region == EHMBodyRegion::RightArm || Control.Region == EHMBodyRegion::RightHand;
	const FLimbSlots& Arm = bLeft ? Rig.LeftArm : Rig.RightArm;
	if ((!bLeft && !bRight) || !Arm.HasChain())
	{
		return;
	}

	FPoseChain& Chain = Evaluation.Chain;
	const auto ReadArm = [&Chain, &Arm]
	{
		FLimbPose Limb;
		Limb.Upper = Chain[Arm.Upper];
		Limb.Lower = Chain[Arm.Lower];
		Limb.End = Chain[Arm.End];
		return Limb;
	};
	// Interpola o lugar da mão, e não as rotações: assim o caminho dela é uma linha, e não o que sobrar da soma de três arcos.
	const double Along = ControlWeight * FMath::Clamp(static_cast<double>(Control.EffectorAlpha), 0.0, 1.0);
	const FVector Goal = FMath::Lerp(Chain[Arm.End].GetLocation(), Control.EffectorLocation, Along) + Control.EffectorOffset * ControlWeight;
	const double Length = ReadArm().GetLength();
	if (Length < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}

	// Para alcançar longe, o ombro também vai.
	if (Arm.Extra != INDEX_NONE)
	{
		const FVector Clavicle = Chain[Arm.Extra].GetLocation();
		const FVector RestShoulder = Chain[Arm.Upper].GetLocation();
		const FVector Toward = Control.bUseShoulderOffset ? RestShoulder + Control.ShoulderOffset : Goal;
		const FVector Turn = FQuat::FindBetweenVectors(RestShoulder - Clavicle, Toward - Clavicle).ToRotationVector();
		const double Angle = Turn.Size();
		const double Help = Control.bUseShoulderOffset ? Angle * Along : FMath::DegreesToRadians(MaxClavicleHelp) * Along
			* FMath::SmoothStep(ClavicleHelpStart, ClavicleHelpFull, FVector::Dist(RestShoulder, Goal) / Length);
		if (Angle > UE_KINDA_SMALL_NUMBER && Help > UE_KINDA_SMALL_NUMBER)
		{
			Chain.Turn(Arm.Extra, FQuat::MakeFromRotationVector(Turn * (FMath::Min(Help, Angle) / Angle)));
		}
	}

	// O limite de alcance entra com o peso. Aplicado desde o começo, dobraria de repente um braço que a animação deixou esticado.
	FLimbPose Limb = ReadArm();
	const FVector Shoulder = Limb.Upper.GetLocation();
	const double Distance = FVector::Dist(Shoulder, Goal);
	const double Limit = Length * ArmReach;
	const double Unlimited = FMath::Min(Distance, FMath::Max(Limit, FVector::Dist(Shoulder, Limb.End.GetLocation())));
	const double Reach = FMath::Lerp(Unlimited, GetSoftReach(Distance, Limit * ArmSoftStart, Limit), Along);
	const FVector Target = Distance > UE_KINDA_SMALL_NUMBER ? Shoulder + (Goal - Shoulder) * (Reach / Distance) : Goal;
	const FVector ArmAxis = (Limb.End.GetLocation() - Limb.Upper.GetLocation()).GetSafeNormal();
	const FVector GoalAxis = (Control.EffectorLocation - Shoulder).GetSafeNormal();
	FElbowGoal Elbow;
	Elbow.Frame = FElbowFrame::Make(Evaluation.Axes, bLeft);
	Elbow.Swivel = Elbow.Frame.GetSwivel(GoalAxis, Control.ElbowDirection);
	Elbow.Weight = Control.ElbowDirection.IsNearlyZero() || GoalAxis.IsZero() ? 0.0 : Along;
	SolveLimb(Limb, Shoulder, Target, Elbow.Frame.GetNaturalBend(ArmAxis), &Elbow);

	FQuat HandRotation = Limb.End.GetRotation();
	if (Control.bUseEffectorRotation)
	{
		const FVector Forearm = Limb.End.GetLocation() - Limb.Lower.GetLocation();
		// Uma animação que já dobra mais o punho não muda por causa do limite.
		const double Received = FMath::Acos(FMath::Clamp(Forearm.GetSafeNormal() | HandRotation.RotateVector(Control.FingerAxis.GetSafeNormal()), -1.0, 1.0));
		const int32 Side = bLeft ? 0 : 1;
		HandRotation = TurnToward(HandRotation, Control.EffectorRotation.GetNormalized(),
			ControlWeight * FMath::Clamp(static_cast<double>(Control.EffectorRotationAlpha), 0.0, 1.0), !Dynamics.bHandTurning[Side], Dynamics.HandTurns[Side]);
		Dynamics.bHandTurning[Side] = true;
		if (Control.WristRange > 0.0f)
		{
			HandRotation = (GetWristRelief(Forearm, HandRotation.RotateVector(Control.FingerAxis), FMath::Max(FMath::DegreesToRadians(static_cast<double>(Control.WristRange)), Received))
				* HandRotation).GetNormalized();
		}
	}
	Chain.Set(Arm.Upper, Limb.Upper.GetRotation(), Limb.Upper.GetLocation());
	Chain.Set(Arm.Lower, Limb.Lower.GetRotation(), Limb.Lower.GetLocation());
	Chain.Set(Arm.End, HandRotation, Limb.End.GetLocation());
	CurlFingers(Evaluation, bLeft, FMath::Clamp(static_cast<double>(Control.FingerCurl), 0.0, 1.0) * ControlWeight);
}

void FAnimNode_HMBodyMechanics::CurlFingers(FEvaluation& Evaluation, bool bLeft, double Amount) const
{
	// Flexão somada em cada junta para a mão fechar numa barra de uns 3 cm. graus.
	constexpr double JointAngles[3] = { 48.0, 62.0, 38.0 };

	const TArray<int32, TInlineAllocator<12>>& Slots = Evaluation.Fingers[bLeft ? 0 : 1];
	if (Slots.Num() != 12 || Amount <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	HumanMotion::BodyMechanics::FPoseChain& Chain = Evaluation.Chain;
	const FVector Hand = Chain[(bLeft ? Rig.LeftArm : Rig.RightArm).End].GetLocation();
	const FVector Fingers = (Chain[Slots[3]].GetLocation() - Hand).GetSafeNormal();
	const FVector Across = Chain[Slots[9]].GetLocation() - Chain[Slots[0]].GetLocation();
	// As mãos são espelhadas: ver UHMReachComponent::MeasureHands.
	const FVector PalmOut = (bLeft ? Fingers ^ Across : Across ^ Fingers).GetSafeNormal();
	const FVector Axis = (Fingers ^ PalmOut).GetSafeNormal();
	if (Axis.IsZero())
	{
		return;
	}
	for (int32 Finger = 0; Finger < 4; ++Finger)
	{
		for (int32 Joint = 0; Joint < 3; ++Joint)
		{
			Chain.Turn(Slots[Finger * 3 + Joint], FQuat(Axis, FMath::DegreesToRadians(JointAngles[Joint] * Amount)));
		}
	}
}

const FHMResolvedBodyControl* FAnimNode_HMBodyMechanics::FindLegControl(bool bLeft) const
{
	const EHMBodyRegion Leg = bLeft ? EHMBodyRegion::LeftLeg : EHMBodyRegion::RightLeg;
	const EHMBodyRegion Foot = bLeft ? EHMBodyRegion::LeftFoot : EHMBodyRegion::RightFoot;
	// O último da lista é o da região mais específica.
	const int32 Index = Input.Controls.FindLastByPredicate([Leg, Foot](const FHMResolvedBodyControl& Control)
	{
		return Control.bUseEffector && (Control.Region == Leg || Control.Region == Foot);
	});
	return Index != INDEX_NONE ? &Input.Controls[Index] : nullptr;
}
