// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimTypes.h"
#include "Animation/HMBodyMechanicsSolver.h"
#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"
#include "Locomotion/HMLocomotionMath.h"
#include "Locomotion/HMLocomotionTypes.h"
#include "AnimNode_HMBodyMechanics.generated.h"

class UHMLocomotionComponent;

/** Ossos de um braço ou de uma perna, da raiz do membro para a ponta. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMLimbBones
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Bones")
	FBoneReference Upper;

	UPROPERTY(EditAnywhere, Category = "Bones")
	FBoneReference Lower;

	/** Tornozelo ou punho. */
	UPROPERTY(EditAnywhere, Category = "Bones")
	FBoneReference End;

	/** Clavícula, no braço; ponta do pé (ball), na perna. */
	UPROPERTY(EditAnywhere, Category = "Bones")
	FBoneReference Extra;

	/** Curva de contato, só nas pernas. */
	UPROPERTY(EditAnywhere, Category = "Curves")
	FName ContactCurve;
};

/**
 * Camada procedural do corpo: recebe a pose final da animação e corrige postura, inclinação, contrarrotação, respiração, pés em
 * degraus e regiões controladas por outros sistemas. Um nó só, para haver uma leitura e uma escrita de pose.
 *
 * Ordem: tronco e pelve -> cabeça -> [cópia das articulações] -> pelve e tronco dos controles -> pés, que voltam ao lugar de onde a
 * pelve os tirou -> olhar, giros e mãos dos controles.
 * Os dados chegam por cópia em PreUpdate, na game thread. A avaliação não toca em ator nem componente.
 * Com peso zero e sem controles devolve a pose recebida, bit a bit. Os controles não dependem do perfil: valem também no Original.
 */
USTRUCT(BlueprintInternalUseOnly)
struct HUMANMOTION_API FAnimNode_HMBodyMechanics : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FAnimNode_HMBodyMechanics();

	UPROPERTY(EditAnywhere, Category = "Bones")
	FBoneReference Pelvis;

	/** Da lombar ao tórax. */
	UPROPERTY(EditAnywhere, Category = "Bones")
	TArray<FBoneReference> Spine;

	UPROPERTY(EditAnywhere, Category = "Bones")
	TArray<FBoneReference> Neck;

	UPROPERTY(EditAnywhere, Category = "Bones")
	FBoneReference Head;

	UPROPERTY(EditAnywhere, Category = "Bones")
	FHMLimbBones LeftArm;

	UPROPERTY(EditAnywhere, Category = "Bones")
	FHMLimbBones RightArm;

	UPROPERTY(EditAnywhere, Category = "Bones")
	FHMLimbBones LeftLeg;

	UPROPERTY(EditAnywhere, Category = "Bones")
	FHMLimbBones RightLeg;

	/** Como as curvas de contato chegam ao fim do Animation Blueprint principal. */
	UPROPERTY(EditAnywhere, Category = "Curves")
	bool bContactIsInvertedPercent = false;

	/** Pontos da sola, medidos como em UHMSkeletonProfile. */
	UPROPERTY(EditAnywhere, Category = "Sole", meta = (Units = "cm"))
	float HeelBackOffset = 4.0f;

	UPROPERTY(EditAnywhere, Category = "Sole", meta = (Units = "cm"))
	float ToeForwardOffset = 6.0f;

	// FAnimNode_Base
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;
	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* InAnimInstance) override;
	virtual bool NeedsDynamicReset() const override { return true; }
	virtual void ResetDynamics(ETeleportType InTeleportType) override;
	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;

	// FAnimNode_SkeletalControlBase
	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;

	/** Resultado da última avaliação. Só na game thread, com a avaliação paralela terminada. */
	const FHMBodyMechanicsOutput& GetOutput() const { return LastOutput; }
	const FHMBodyPoseSample& GetPose() const { return LastPose; }

private:
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;

	/** Altura da sola no mundo, como a animação a deixou no quadro anterior. */
	struct FFootHeight
	{
		bool bValid = false;
		double Value = 0.0;
	};

	/** Bola do pé no quadro anterior, no mundo. */
	struct FFootTrack
	{
		bool bValid = false;
		FVector Ball = FVector::ZeroVector;
	};

	/** Estado que passa de um quadro para o outro. Tudo aqui é zerado em ResetState. */
	struct FDynamics
	{
		HumanMotion::Locomotion::FCriticalSpring LeanLateral;
		HumanMotion::Locomotion::FCriticalSpring LeanForward;
		HumanMotion::Locomotion::FCriticalSpring ShoulderLateral;
		HumanMotion::Locomotion::FCriticalSpring Posture;
		HumanMotion::Locomotion::FCriticalSpring HeadLead;
		HumanMotion::Locomotion::FCriticalSpring PelvisDrop;
		HumanMotion::Locomotion::FCriticalSpring WeightShift;
		HumanMotion::Locomotion::FCriticalSpring LeftLift;
		HumanMotion::Locomotion::FCriticalSpring RightLift;
		HumanMotion::Locomotion::FCriticalSpring LeftTilt;
		HumanMotion::Locomotion::FCriticalSpring RightTilt;
		HumanMotion::Locomotion::FCriticalSpring LeftSlide;
		HumanMotion::Locomotion::FCriticalSpring RightSlide;
		/** Recuo de cada pé diante de uma parede, em cm. Ver FFootAdjustment::Wall. */
		double LeftWall = 0.0;
		double RightWall = 0.0;
		FFootHeight LeftHeight;
		FFootHeight RightHeight;
		FFootTrack LeftTrack;
		FFootTrack RightTrack;
		HumanMotion::BodyMechanics::FFootPlant LeftPlant;
		HumanMotion::BodyMechanics::FFootPlant RightPlant;
		/** 0 = no chão, 1 = no ar. bGrounded muda de um quadro para o outro; o corpo, não. */
		HumanMotion::Locomotion::FCriticalSpring Airborne;
		/**
		 * Fase do balanço, em períodos de SwayPeriod. Avança com Input.IdleTime, mas não volta quando ele recomeça: o balanço saltaria
		 * enquanto o peso ainda some. Acumulada, e não tempo / período: mudar o período depois de minutos parado daria várias voltas.
		 */
		double IdleCycles = 0.0;
		float LastIdleTime = 0.0f;
		FQuat HeadReference = FQuat::Identity;
		bool bHasHeadReference = false;
		/** Giro da mão até a orientação pedida, por lado. Ver TurnToward. */
		FQuat HandTurns[2] = { FQuat::Identity, FQuat::Identity };
		bool bHandTurning[2] = { false, false };
	};

	/** Posições de um membro na cadeia de trabalho. INDEX_NONE = o esqueleto, ou este LOD, não tem o osso. */
	struct FLimbSlots
	{
		int32 Extra = INDEX_NONE;
		int32 Upper = INDEX_NONE;
		int32 Lower = INDEX_NONE;
		int32 End = INDEX_NONE;

		bool HasChain() const { return Upper != INDEX_NONE && Lower != INDEX_NONE && End != INDEX_NONE; }
	};

	/** Pontos da sola no referencial dos ossos, medidos na pose de referência. */
	struct FSoleOffsets
	{
		bool bValid = false;
		FVector HeelInFoot = FVector::ZeroVector;
		FVector BallInBall = FVector::ZeroVector;
		FVector ToeInBall = FVector::ZeroVector;
		/** O chão debaixo da bola visto do osso do pé, e o osso visto da sola (X = ponta, Z = cima). */
		FVector SoleInFoot = FVector::ZeroVector;
		FQuat FootInSole = FQuat::Identity;
	};

	/** Ossos encontrados no esqueleto e no LOD atuais. Refeito a cada troca. */
	struct FRig
	{
		TArray<FCompactPoseBoneIndex> Bones;
		/** Para cada osso, um bit por osso da lista que está acima dele. */
		TArray<uint64> Ancestors;
		TArray<int32> Spine;
		TArray<int32> Neck;
		int32 Pelvis = INDEX_NONE;
		int32 Head = INDEX_NONE;
		FLimbSlots LeftArm;
		FLimbSlots RightArm;
		FLimbSlots LeftLeg;
		FLimbSlots RightLeg;
		FSoleOffsets LeftSole;
		FSoleOffsets RightSole;
		/** Frente e topo do corpo na pose de referência, vistos da cabeça e da vértebra mais alta. */
		FQuat FaceInHead = FQuat::Identity;
		FQuat FaceInChest = FQuat::Identity;
		/** Falanges dos quatro dedos, da base à ponta, por mão. Só entram na cadeia de trabalho quando alguém fecha a mão. */
		TArray<FCompactPoseBoneIndex, TInlineAllocator<12>> Fingers[2];
	};

	/** Dados que só existem durante uma avaliação. */
	struct FEvaluation;

	void ResetState();
	void CopySettings(const UHMCharacterLocomotionProfile& Profile, float DeltaTime);
	void SanitizeInput();

	/** Falso = nada a fazer: a pose recebida segue intacta e as molas voltam a zero. */
	bool SolvePose(FComponentSpacePoseContext& Output, double DeltaTime, TArray<FBoneTransform>& OutBoneTransforms);
	void UpdateDynamics(const FEvaluation& Evaluation);
	void ApplyTrunk(FEvaluation& Evaluation);
	void StabilizeHead(FEvaluation& Evaluation);
	/** Prende os pés onde estão, se algum controle pede. */
	void PlantFeet(FEvaluation& Evaluation);
	void ApplyLegs(FEvaluation& Evaluation);
	void SamplePose(const FEvaluation& Evaluation);
	/** O que move a pelve vai antes das pernas, que devolvem os pés ao lugar; o resto vai depois. */
	void ApplyControls(FEvaluation& Evaluation, bool bPelvis);
	/** Pelve deslocada e tronco girado pelos controles, somados. */
	void ApplyBodyControls(FEvaluation& Evaluation);
	void ApplyGaze(FEvaluation& Evaluation, const FHMResolvedBodyControl& Control, double ControlWeight) const;
	void ApplyEffector(FEvaluation& Evaluation, const FHMResolvedBodyControl& Control, double ControlWeight);
	/** Fecha os dedos em torno do eixo que os leva à palma. Depois de a mão estar no lugar. */
	void CurlFingers(FEvaluation& Evaluation, bool bLeft, double Amount) const;
	/** O controle que conduz um pé, ou nenhum. */
	const FHMResolvedBodyControl* FindLegControl(bool bLeft) const;
	/** Divide um giro entre o pescoço e a cabeça. */
	void TurnHead(FEvaluation& Evaluation, const FQuat& Rotation) const;

	/** Cópias feitas em PreUpdate. */
	FHMBodyMechanicsInput Input;
	FHMLeanSettings Lean;
	FHMPostureSettings Posture;
	FHMFootContactSettings Feet;
	FHMPelvisSettings PelvisSettings;
	FHMSecondaryMotionSettings Secondary;
	FHMBreathingSettings Breathing;
	FHMIdleSettings IdleMotion;

	/** Resultado da última avaliação. */
	FHMBodyMechanicsOutput LastOutput;
	FHMBodyPoseSample LastPose;

	TWeakObjectPtr<UHMLocomotionComponent> Component;
	double NextSearchSeconds = 0.0;
	FDynamics Dynamics;
	FRig Rig;
	/** Detecta que o nó ficou sem atualizar (LOD, peso zero): o estado das molas é de outra pose. */
	FGraphTraversalCounter UpdateCounter;
	float PendingDeltaTime = 0.0f;
	bool bRigValid = false;
	bool bHasSettings = false;
};
