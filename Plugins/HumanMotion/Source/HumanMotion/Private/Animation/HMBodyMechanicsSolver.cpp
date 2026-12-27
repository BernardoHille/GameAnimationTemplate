// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Animation/HMBodyMechanicsSolver.h"
#include "TwoBoneIK.h"

namespace HumanMotion::BodyMechanicsSolverPrivate
{
	/** Peso da direção de reserva da dobra, em cm de afastamento do joelho, e o afastamento a partir do qual ela não entra. */
	constexpr double BendRegularization = 0.05;
	constexpr double BendCertain = 0.2;
	/** Quanto o punho ainda cede depois do que lhe foi dado. graus. */
	constexpr double WristSlack = 15.0;
	/** Quanto o cotovelo de um braço à frente do corpo vai para fora e para baixo, em relação a ir para trás. */
	constexpr double ElbowOutward = 0.6;
	constexpr double ElbowDownward = 0.5;
	/** Extensão da perna em que um pé que desce começa a desacelerar, e a que ele não passa. Em relação ao comprimento. */
	constexpr double LegSoftStart = 0.95;
	constexpr double LegReach = 0.985;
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
	/** Um pé bem apoiado fica abaixo de 20 cm/s; o que a trava soltou passa de 150. cm/s. */
	constexpr double StepOutStart = 60.0;
	constexpr double StepOutFull = 180.0;
	/**
	 * Quanto o pé apoiado pode andar para sair de uma quina: para começar e, já saindo, para desistir. Mais do que isso, ele está mesmo
	 * sobre o degrau de cima. Uma coisa ou outra: a meio caminho entre as duas ele pararia no ar.
	 */
	constexpr double MaxSlideStart = 10.0;
	constexpr double MaxSlide = 13.0;
	constexpr double MinSlide = 0.5;
	/** Maior passo encurtado diante de uma parede: mais que um pé, e a perna já não o acompanharia. */
	constexpr double MaxWallSlide = 35.0;
	/** Quanto a pose recebida pode se afastar de um pé preso antes de ele ir com ela. cm e graus. */
	constexpr double MaxPlantDistance = 14.0;
	constexpr double MaxPlantAngle = 40.0;
	/** Curva em que o calcanhar começa a subir, para cada lado do limite do tornozelo, e até onde ele sobe. graus. */
	constexpr double HeelSoftness = 8.0;
	constexpr double MaxHeelRise = 60.0;
	/** 60 graus em 2^14 partes: o tornozelo não se move um centésimo de milímetro por causa do arredondamento. */
	constexpr int32 HeelPasses = 14;

	/**
	 * Repartição de um giro do tronco, por eixo: X = lateral, Y = flexão, Z = em torno da vertical. Quem se inclina para a mesa dobra o
	 * quadril tanto quanto a coluna; quem se vira com os pés parados gira o tórax, porque a lombar quase não gira nesse eixo.
	 */
	const FVector PelvisTrunkShare(0.2, 0.5, 0.25);
	const FVector LumbarTrunkWeight(1.0, 1.0, 0.25);
	const FVector ThoracicTrunkWeight(0.6, 0.25, 1.0);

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

	FElbowFrame FElbowFrame::Make(const FBodyFrame& Axes, bool bLeft)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		FElbowFrame Frame;
		Frame.RestAxis = (Axes.Forward - Axes.Up).GetSafeNormal();
		Frame.RestBend = RejectFrom((bLeft ? -ElbowOutward : ElbowOutward) * Axes.Right - Axes.Forward - ElbowDownward * Axes.Up, Frame.RestAxis).GetSafeNormal();
		return Frame;
	}

	FVector FElbowFrame::GetNaturalBend(const FVector& Axis) const
	{
		return FQuat::FindBetweenNormals(RestAxis, Axis).RotateVector(RestBend);
	}

	double FElbowFrame::GetSwivel(const FVector& Axis, const FVector& Bend) const
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		const FVector Natural = GetNaturalBend(Axis);
		const FVector Side = RejectFrom(Bend, Axis);
		return Side.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Atan2((Natural ^ Side) | Axis, Natural | Side) : 0.0;
	}

	FVector FElbowFrame::GetBend(const FVector& Axis, double Swivel) const
	{
		return FQuat(Axis, Swivel).RotateVector(GetNaturalBend(Axis));
	}

	void SolveLimb(FLimbPose& Limb, const FVector& UpperLocation, const FVector& Target, const FVector& FallbackBend, const FElbowGoal* Goal)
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
		if (Goal && Goal->Weight > 0.0)
		{
			// Medido onde a animação deixou o braço. Levado até a direção nova, esse ângulo pode passar de meia volta no meio do caminho,
			// e o cotovelo saltaria para o outro lado.
			const double Received = Goal->Frame.GetSwivel(OldAxis, (Offset + Reserve).GetSafeNormal());
			const FVector Wanted = Goal->Frame.GetBend(NewAxis, FMath::Lerp(Received, Goal->Swivel, FMath::Min(Goal->Weight, 1.0)));
			const FQuat Swivel(NewAxis, FMath::Atan2((Bend ^ Wanted) | NewAxis, Bend | Wanted));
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

	FQuat GetWristRelief(const FVector& Forearm, const FVector& Fingers, double Range)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		const FQuat Bend = FQuat::FindBetweenVectors(Forearm, Fingers);
		const double Angle = Bend.GetAngle();
		if (!(Angle > Range) || Range <= 0.0)
		{
			return FQuat::Identity;
		}
		const double Kept = GetSoftReach(Angle, Range, Range + FMath::DegreesToRadians(WristSlack));
		return FQuat(Bend.GetRotationAxis(), Kept - Angle);
	}

	double GetHeelRise(const FLimbPose& Leg, const FVector& Hip, const FVector& Ankle, const FVector& Ball, const FBodyFrame& Sole, double Range)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		// O que ainda falta subir, com o calcanhar já em Rise: a perna dobra mais um pouco quando o tornozelo se aproxima do quadril.
		const auto GetMissing = [&](double Rise)
		{
			FLimbPose Bent = Leg;
			SolveLimb(Bent, Hip, Ball + FQuat(Sole.Right, Rise).RotateVector(Ankle - Ball), Sole.Forward);
			const FVector Shin = Bent.Lower.GetLocation() - Bent.End.GetLocation();
			return SoftPositive(FMath::Atan2(Shin | Sole.Forward, Shin | Sole.Up) - Range, FMath::DegreesToRadians(HeelSoftness)) - Rise;
		};
		if (GetMissing(0.0) <= 0.0)
		{
			return 0.0;
		}
		// Bisseção: com o quadril muito baixo, repetir a conta a partir do resultado anterior oscila em vez de chegar.
		double Low = 0.0;
		double High = FMath::DegreesToRadians(MaxHeelRise);
		for (int32 Pass = 0; Pass < HeelPasses; ++Pass)
		{
			const double Middle = 0.5 * (Low + High);
			(GetMissing(Middle) > 0.0 ? Low : High) = Middle;
		}
		return 0.5 * (Low + High);
	}

	FQuat TurnToward(const FQuat& From, const FQuat& To, double Share, bool bRestart, FQuat& Turn)
	{
		FQuat Whole = (To * From.Inverse()).GetNormalized();
		if (bRestart || Share <= UE_KINDA_SMALL_NUMBER ? Whole.W < 0.0 : (Whole | Turn) < 0.0)
		{
			Whole = Whole * -1.0;
		}
		Turn = Whole;
		// Passada a meia volta, continua a crescer pelo mesmo lado: por isso o ângulo vai até 360 graus, e não até 180.
		const double Sine = FVector(Whole.X, Whole.Y, Whole.Z).Size();
		if (Sine < UE_DOUBLE_SMALL_NUMBER)
		{
			return From;
		}
		return (FQuat(FVector(Whole.X, Whole.Y, Whole.Z) / Sine, 2.0 * FMath::Atan2(Sine, Whole.W) * Share) * From).GetNormalized();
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

	FVector GetTrunkShare(int32 Segment, int32 NumSpine)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		if (NumSpine <= 0)
		{
			return Segment == 0 ? FVector::OneVector : FVector::ZeroVector;
		}
		if (Segment == 0)
		{
			return PelvisTrunkShare;
		}
		const auto GetWeight = [NumSpine](int32 Vertebra)
		{
			const double Height = NumSpine > 1 ? static_cast<double>(Vertebra - 1) / (NumSpine - 1) : 0.5;
			return FMath::Lerp(LumbarTrunkWeight, ThoracicTrunkWeight, Height);
		};
		FVector Sum = FVector::ZeroVector;
		for (int32 Vertebra = 1; Vertebra <= NumSpine; ++Vertebra)
		{
			Sum += GetWeight(Vertebra);
		}
		return (FVector::OneVector - PelvisTrunkShare) * GetWeight(Segment) / Sum;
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

	double GetReachableDescent(const FVector& Hip, const FVector& Ankle, double Descent, double LegLength)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		// Quem a animação já deixou mais esticado parte de onde está: o limite não pode erguer o pé.
		const double Current = FVector::Dist(Hip, Ankle);
		const double Limit = FMath::Max(LegLength * LegReach, Current);
		const double Reach = GetSoftReach(FVector::Dist(Hip, Ankle - FVector::UpVector * Descent), FMath::Max(LegLength * LegSoftStart, Current), Limit);
		return FMath::Clamp(-GetVerticalExcess(Hip, Ankle, Reach), 0.0, FMath::Max(Descent, 0.0));
	}

	double GetWander(double Time, double Period)
	{
		constexpr double GoldenRatio = 1.6180339887498949;
		const double Phase = UE_DOUBLE_TWO_PI * Time / FMath::Max(Period, 1.0);
		return 0.65 * FMath::Sin(Phase) + 0.35 * FMath::Sin(Phase * GoldenRatio);
	}

	// --- Pés ---

	FFootAdjustment GetFootAdjustment(const FSolePoints& Sole, const FHMFootGround& Ground, double Contact, double Speed, const FHMFootContactSettings& Settings, double Slid)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		FFootAdjustment Adjustment;
		if (!Settings.bObstacleClearance)
		{
			return Adjustment;
		}
		Adjustment.Wall = FMath::Clamp(static_cast<double>(Ground.WallOverlap), 0.0, MaxWallSlide);
		if (!Ground.bValid)
		{
			return Adjustment;
		}

		const double Planted = FMath::SmoothStep(PlantStart, PlantFull, Contact);
		const double Moving = FMath::SmoothStep(0.0, ClearanceFullSpeed, Speed);
		// Parado, o pé em um passo de ajuste também recua da quina: subir nela o deixaria no ar quando ele voltasse a apoiar.
		const double Settled = FMath::Max(Planted, 1.0 - Moving);
		const auto GetSlideShare = [Settled](double Overlap, bool bSliding) { return Overlap > 0.0 && Overlap <= (bSliding ? MaxSlide : MaxSlideStart) ? Settled : 0.0; };
		const double ToeSlide = GetSlideShare(Ground.ToeOverlap, Slid < -MinSlide);
		const double HeelSlide = GetSlideShare(Ground.HeelOverlap, Slid > MinSlide);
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

	double GetStepOutLift(double Speed, double Contact, const FHMFootContactSettings& Settings)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		return Settings.StepOutLift * FMath::SmoothStep(StepOutStart, StepOutFull, Speed) * FMath::SmoothStep(PlantStart, PlantFull, Contact);
	}

	FTransform FFootPlant::Blend(const FTransform& Received) const
	{
		if (Alpha <= 0.0)
		{
			return Received;
		}
		const double Share = GetWeight();
		return FTransform((FQuat::Slerp(FQuat::Identity, Turn, Share) * Received.GetRotation()).GetNormalized(), Received.GetLocation() + Offset * Share);
	}

	FTransform FFootPlant::Update(const FTransform& Received, bool bWanted, double ReleaseTime, double DeltaTime)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		if (bWanted && !bHeld && (!bWasWanted || Alpha <= 0.0))
		{
			// De onde ele aparece, que pode ainda ser o caminho de volta de outra vez.
			Held = Blend(Received);
			Alpha = 1.0;
			bHeld = true;
		}
		bWasWanted = bWanted;
		const bool bFar = FVector::Dist(Received.GetLocation(), Held.GetLocation()) > MaxPlantDistance
			|| Received.GetRotation().AngularDistance(Held.GetRotation()) > FMath::DegreesToRadians(MaxPlantAngle);
		bHeld = bHeld && bWanted && !bFar;
		if (bHeld)
		{
			// Solto, o pé leva esta diferença consigo e a desfaz. Preso a um ponto do mundo até o fim, ele ficaria para trás num salto.
			Offset = Held.GetLocation() - Received.GetLocation();
			Turn = (Held.GetRotation() * Received.GetRotation().Inverse()).GetShortestArcWith(FQuat::Identity).GetNormalized();
		}
		else if (Alpha > 0.0)
		{
			Alpha = ReleaseTime > 0.0 ? FMath::Max(0.0, Alpha - DeltaTime / ReleaseTime) : 0.0;
		}
		return Blend(Received);
	}

	double GetYieldedLift(double Lift, double Needed, double Rise, double Contact)
	{
		using namespace HumanMotion::BodyMechanicsSolverPrivate;

		const double Excess = FMath::Max(0.0, Lift - FMath::Max(Needed, 0.0));
		return FMath::Clamp(Rise, 0.0, Excess) * FMath::SmoothStep(PlantStart, PlantFull, Contact);
	}
}
