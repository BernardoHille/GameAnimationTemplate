// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Animation/HMBodyMechanicsSolver.h"
#include "TwoBoneIK.h"

namespace HumanMotion::BodyMechanicsSolverPrivate
{
	/** Peso da direção de reserva da dobra, em cm de afastamento do joelho, e o afastamento a partir do qual ela não entra. */
	constexpr double BendRegularization = 0.05;
	constexpr double BendCertain = 0.2;
	/** Menor distância entre raiz e ponta, em relação ao comprimento: dobra além disso dobraria o membro sobre si mesmo. */
	constexpr double MinReachRatio = 0.2;

	/** Um pé inclina até aqui para livrar a ponta; o que faltar é resolvido erguendo-o. */
	constexpr double MaxToeTilt = 12.0;
	constexpr double MaxFootPitch = 30.0;
	/** Desnível sob o pé que conta como quina. Abaixo do primeiro valor é piso liso, e a folga só faria o pé pairar. */
	constexpr double EdgeStart = 1.0;
	constexpr double EdgeFull = 6.0;
	/** Contato em que o pé passa a ter de encostar no piso. */
	constexpr double PlantStart = 0.5;
	constexpr double PlantFull = 0.7;
	constexpr double ClearanceFullSpeed = 60.0;
	/** Quanto o pé apoiado pode andar para sair de uma quina. Mais do que isso, ele está mesmo sobre o degrau de cima. */
	constexpr double SlideFull = 9.0;
	constexpr double SlideNone = 12.0;

	FVector RejectFrom(const FVector& Vector, const FVector& Axis)
	{
		return Vector - (Vector | Axis) * Axis;
	}
}

namespace HumanMotion::BodyMechanics
{
	FBodyFrame FBodyFrame::Make(const FVector& InForward)
	{
		FBodyFrame Frame;
		Frame.Forward = InForward.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::YAxisVector);
		Frame.Right = Frame.Up ^ Frame.Forward;
		return Frame;
	}

	FQuat FBodyFrame::MakeTurn(const FVector& Degrees) const
	{
		const FVector Radians = FMath::DegreesToRadians(Degrees);
		return FQuat::MakeFromRotationVector(Right * Radians.Y + Up * Radians.Z - Forward * Radians.X);
	}

	// --- Cadeia ---

	int32 FPoseChain::Add(const FTransform& Transform, uint64 AncestorMask)
	{
		check(Transforms.Num() < MaxBones);
		Ancestors.Add(AncestorMask);
		return Transforms.Add(Transform);
	}

	void FPoseChain::AddAncestor(int32 Bone, int32 Ancestor)
	{
		Ancestors[Bone] |= uint64(1) << Ancestor;
	}

	void FPoseChain::Move(int32 Bone, const FVector& Delta)
	{
		const uint64 Mask = uint64(1) << Bone;
		for (int32 Index = 0; Index < Transforms.Num(); ++Index)
		{
			if (Index == Bone || (Ancestors[Index] & Mask) != 0)
			{
				Transforms[Index].AddToTranslation(Delta);
				Touched |= uint64(1) << Index;
			}
		}
	}

	void FPoseChain::Turn(int32 Bone, const FQuat& Rotation)
	{
		Set(Bone, (Rotation * Transforms[Bone].GetRotation()).GetNormalized(), Transforms[Bone].GetLocation());
	}

	void FPoseChain::Set(int32 Bone, const FQuat& Rotation, const FVector& Location)
	{
		const FVector OldLocation = Transforms[Bone].GetLocation();
		const FQuat Delta = Rotation * Transforms[Bone].GetRotation().Inverse();
		const uint64 Mask = uint64(1) << Bone;
		for (int32 Index = 0; Index < Transforms.Num(); ++Index)
		{
			if (Index != Bone && (Ancestors[Index] & Mask) != 0)
			{
				FTransform& Transform = Transforms[Index];
				Transform.SetTranslation(Location + Delta.RotateVector(Transform.GetLocation() - OldLocation));
				Transform.SetRotation((Delta * Transform.GetRotation()).GetNormalized());
				Touched |= uint64(1) << Index;
			}
		}
		// Atribuído, e não composto: o pé precisa terminar exatamente onde a trava dele o deixou.
		Transforms[Bone].SetRotation(Rotation);
		Transforms[Bone].SetTranslation(Location);
		Touched |= Mask;
	}

	// --- Membros ---

	double FLimbPose::GetLength() const
	{
		return FVector::Dist(Upper.GetLocation(), Lower.GetLocation()) + FVector::Dist(Lower.GetLocation(), End.GetLocation());
	}

	void SolveLimb(FLimbPose& Limb, const FVector& UpperLocation, const FVector& Target, const FVector& FallbackBend, const FVector& Pole, double PoleWeight)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		const FVector Root = Limb.Upper.GetLocation();
		const FVector Joint = Limb.Lower.GetLocation();
		const FVector End = Limb.End.GetLocation();
		const double UpperLength = FVector::Dist(Root, Joint);
		const double LowerLength = FVector::Dist(Joint, End);
		const double OldDistance = FVector::Dist(Root, End);
		if (UpperLength < UE_KINDA_SMALL_NUMBER || LowerLength < UE_KINDA_SMALL_NUMBER || OldDistance < UE_KINDA_SMALL_NUMBER)
		{
			// Membro degenerado: não há direção a preservar. Acompanha a raiz e nada mais.
			const FVector Delta = UpperLocation - Root;
			Limb.Upper.AddToTranslation(Delta);
			Limb.Lower.AddToTranslation(Delta);
			Limb.End.AddToTranslation(Delta);
			return;
		}

		const FVector OldAxis = (End - Root) / OldDistance;
		const double Distance = FVector::Dist(UpperLocation, Target);
		const FVector NewAxis = Distance > UE_KINDA_SMALL_NUMBER ? (Target - UpperLocation) / Distance : OldAxis;

		// Primeiro o membro inteiro gira pelo caminho mais curto até apontar para o alvo, levando o próprio plano de dobra.
		FQuat Swing = FQuat::FindBetweenNormals(OldAxis, NewAxis);
		const FVector Offset = RejectFrom(Joint - Root, OldAxis);
		const FVector Reserve = RejectFrom(FallbackBend, OldAxis).GetSafeNormal() * (BendRegularization * FMath::Max(0.0, 1.0 - Offset.Size() / BendCertain));
		FVector Bend = Swing.RotateVector((Offset + Reserve).GetSafeNormal());
		const FVector PoleBend = RejectFrom(Pole, NewAxis).GetSafeNormal();
		if (PoleWeight > 0.0 && !PoleBend.IsZero())
		{
			const double Angle = FMath::Atan2((Bend ^ PoleBend) | NewAxis, Bend | PoleBend);
			const FQuat Swivel(NewAxis, Angle * FMath::Min(PoleWeight, 1.0));
			Swing = Swivel * Swing;
			Bend = Swivel.RotateVector(Bend);
		}

		// Depois a dobra se abre ou fecha dentro do plano, até a distância certa. O mínimo nunca é maior que o da pose recebida.
		const double Length = UpperLength + LowerLength;
		const double MinDistance = FMath::Min(OldDistance, Length * MinReachRatio);
		const FVector Effector = Distance >= MinDistance ? Target : UpperLocation + NewAxis * MinDistance;
		FVector NewJoint;
		FVector NewEnd;
		AnimationCore::SolveTwoBoneIK(UpperLocation, Joint, End, UpperLocation + Bend * UpperLength, Effector, NewJoint, NewEnd,
			UpperLength, LowerLength, false, 1.0, 1.0);

		const FQuat UpperTurn = FQuat::FindBetweenNormals(Swing.RotateVector((Joint - Root) / UpperLength), (NewJoint - UpperLocation).GetSafeNormal()) * Swing;
		const FQuat LowerTurn = FQuat::FindBetweenNormals(Swing.RotateVector((End - Joint) / LowerLength), (NewEnd - NewJoint).GetSafeNormal()) * Swing;
		Limb.Upper.SetRotation((UpperTurn * Limb.Upper.GetRotation()).GetNormalized());
		Limb.Upper.SetTranslation(UpperLocation);
		Limb.Lower.SetRotation((LowerTurn * Limb.Lower.GetRotation()).GetNormalized());
		Limb.Lower.SetTranslation(NewJoint);
		Limb.End.SetRotation((LowerTurn * Limb.End.GetRotation()).GetNormalized());
		Limb.End.SetTranslation(NewEnd);
	}

	double GetSoftReach(double Distance, double SoftStart, double Limit)
	{
		const double Range = Limit - SoftStart;
		if (Distance <= SoftStart || Range < UE_KINDA_SMALL_NUMBER)
		{
			return FMath::Min(Distance, Limit);
		}
		return Limit - Range * FMath::Exp((SoftStart - Distance) / Range);
	}

	// --- Curvas ---

	double SoftPositive(double Value, double Softness)
	{
		if (Value >= Softness || Softness < UE_KINDA_SMALL_NUMBER)
		{
			return FMath::Max(0.0, Value);
		}
		return Value <= -Softness ? 0.0 : FMath::Square(Value + Softness) / (4.0 * Softness);
	}

	FVector SoftClamp(const FVector& Value, double Limit)
	{
		const double Size = Value.Size();
		if (Size < UE_KINDA_SMALL_NUMBER || Limit < UE_KINDA_SMALL_NUMBER)
		{
			return Limit < UE_KINDA_SMALL_NUMBER ? FVector::ZeroVector : Value;
		}
		return Value * (Limit * FMath::Tanh(Size / Limit) / Size);
	}

	double GetForwardPitch(const FVector& Segment, const FBodyFrame& Axes)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Segment | Axes.Forward, Segment | Axes.Up));
	}

	double GetStridePhase(const FVector& LeftFoot, const FVector& RightFoot, double LegLength, const FBodyFrame& Axes)
	{
		const double Stride = ((LeftFoot - RightFoot) | Axes.Forward) / FMath::Max(LegLength, 1.0);
		return FMath::Sin(UE_DOUBLE_HALF_PI * FMath::Clamp(Stride, -1.0, 1.0));
	}

	double GetVerticalExcess(const FVector& Top, const FVector& Bottom, double Reach)
	{
		const double Allowed = FMath::Sqrt(FMath::Max(0.0, FMath::Square(Reach) - FVector::DistSquared2D(Top, Bottom)));
		return Top.Z - Bottom.Z - Allowed;
	}

	double GetWander(double Time, double Period)
	{
		constexpr double GoldenRatio = 1.6180339887498949;
		const double Phase = UE_DOUBLE_TWO_PI * Time / FMath::Max(Period, 1.0);
		return 0.65 * FMath::Sin(Phase) + 0.35 * FMath::Sin(Phase * GoldenRatio);
	}

	// --- Pés ---

	FFootAdjustment GetFootAdjustment(const FSolePoints& Sole, const FHMFootGround& Ground, double Contact, double Speed, const FHMFootContactSettings& Settings)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		FFootAdjustment Adjustment;
		if (!Ground.bValid || !Settings.bObstacleClearance)
		{
			return Adjustment;
		}

		const double Planted = FMath::SmoothStep(PlantStart, PlantFull, Contact);
		const double Moving = FMath::SmoothStep(0.0, ClearanceFullSpeed, Speed);
		// Parado, o pé em um passo de ajuste também recua da quina: subir nela o deixaria no ar quando ele voltasse a apoiar.
		const double Settled = FMath::Max(Planted, 1.0 - Moving);
		const auto GetSlideShare = [Settled](double Overlap) { return Overlap > 0.0 ? Settled * (1.0 - FMath::SmoothStep(SlideFull, SlideNone, Overlap)) : 0.0; };
		const double ToeSlide = GetSlideShare(Ground.ToeOverlap);
		const double HeelSlide = GetSlideShare(Ground.HeelOverlap);
		Adjustment.Slide = HeelSlide * Ground.HeelOverlap - ToeSlide * Ground.ToeOverlap;

		// O que o pé resolve andando deixa de exigir altura.
		const double BallFloor = Ground.BallHeight;
		const double HeelFloor = FMath::Lerp(static_cast<double>(Ground.HeelHeight), BallFloor, HeelSlide);
		const double ToeFloor = FMath::Lerp(static_cast<double>(Ground.ToeHeight), BallFloor, ToeSlide);
		const double AheadFloor = FMath::Max(ToeFloor, static_cast<double>(Ground.AheadHeight));

		// A folga existe para cruzar quinas. Sobre um degrau plano, com o pé descendo para pousar, ela só o deixaria no ar.
		const double Swing = FMath::SmoothStep(0.0, 1.0, 1.0 - Contact);
		// Parado, não há quina a cruzar, mesmo que a curva de contato diga que o pé está livre.
		const double Crossing = Swing * Moving;
		const double Clearance = Settings.SwingClearance * Crossing * FMath::SmoothStep(EdgeStart, EdgeFull, static_cast<double>(Ground.EdgeHeight));
		const double Heel = HeelFloor + Clearance - Sole.Heel.Z;
		const double Ball = BallFloor + Clearance - Sole.Ball.Z;
		const double Toe = FMath::Lerp(ToeFloor, AheadFloor, Crossing) + Clearance - Sole.Toe.Z;

		const double Base = FMath::Max(Heel, Ball);
		double Need = FMath::Max(Base, Toe);
		const double SoleLength = FVector::Dist2D(Sole.Heel, Sole.Toe);
		const double ToeExtra = Toe - FMath::Max(Base, 0.0);
		if (ToeExtra > 0.0 && SoleLength > 1.0)
		{
			const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Sole.Toe.Z - Sole.Heel.Z, SoleLength));
			const double MaxTilt = FMath::Clamp(MaxFootPitch - Pitch, 0.0, MaxToeTilt);
			Adjustment.Tilt = FMath::Min(FMath::RadiansToDegrees(FMath::Asin(ToeExtra / SoleLength)), MaxTilt);
			Need = FMath::Max(Base, Toe - SoleLength * FMath::Sin(FMath::DegreesToRadians(Adjustment.Tilt)));
		}

		Adjustment.Lift = Need > 0.0
			? FMath::Min(Need, static_cast<double>(Settings.MaxLift))
			: FMath::Max(Need, -static_cast<double>(Settings.MaxReach)) * Planted;
		return Adjustment;
	}

	double GetYieldedLift(double Lift, double Needed, double Rise, double Contact)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		const double Excess = FMath::Max(0.0, Lift - FMath::Max(Needed, 0.0));
		return FMath::Clamp(Rise, 0.0, Excess) * FMath::SmoothStep(PlantStart, PlantFull, Contact);
	}
}
