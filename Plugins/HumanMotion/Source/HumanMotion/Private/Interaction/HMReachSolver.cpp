// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMReachSolver.h"

#include "Animation/HMBodyMechanicsSolver.h"

namespace HumanMotion::ReachSolverPrivate
{
	using HumanMotion::BodyMechanics::SoftPositive;

	// --- Custos: 1 = o ponto em que a parte já pesa tanto quanto as outras ---

	/** graus e cm em que cada movimento custa 1. O giro e a flexão são baratos; a inclinação lateral, quase um último recurso. */
	constexpr double RollCost = 7.0;
	constexpr double PitchCost = 22.0;
	constexpr double YawCost = 16.0;
	constexpr double ShiftForwardCost = 7.0;
	constexpr double ShiftSideCost = 5.0;
	constexpr double DropCost = 6.0;
	/** Abaixo dos joelhos agachar custa menos: é o que evita dobrar só a coluna. */
	constexpr double LowDropCost = 16.0;
	/** Joelhos que cedem junto com a flexão do quadril, em fração da perna com o tronco a 90 graus. */
	constexpr double DropPerBend = 0.07;
	/** E pelve que recua com ela, também em fração da perna. */
	constexpr double BackPerBend = 0.05;
	/** Centro de massa fora do lugar de repouso. É o que leva a pelve para trás quando o tronco vai para a frente. */
	constexpr double MassCost = 6.0;
	/** Braço entre a extensão confortável e a máxima. */
	constexpr double ArmCost = 1.3;
	constexpr double ArmSoftness = 0.25;
	/** Setor confortável do ombro: até este ângulo para fora da frente do tórax. */
	constexpr double SectorAngle = 45.0;
	constexpr double SectorCost = 0.22;
	constexpr double CrossingCost = 0.45;
	/** Influência zero encarece a pelve por este fator, em vez de proibi-la: ela ainda resolve o que nada mais resolve. */
	constexpr double IdlePelvisFactor = 3.0;

	/** Limites: custo por cm (ou grau) além deles, contado a partir de uma folga que mantém a solução do lado de dentro. */
	constexpr double LimitStiffness = 10.0;
	constexpr double LimitMargin = 0.05;

	// --- Anatomia que não depende do perfil ---

	/** Perna mais esticada que isto trava o joelho. Quem já está em pé mais reto que isto fica como está. */
	constexpr double MaxLegExtension = 0.985;
	/** Mão atrás do plano frontal do tórax, em fração do braço. */
	constexpr double MaxBehind = 0.10;
	/** Extensão leve do tronco para um alvo acima da cabeça. graus. */
	constexpr double HighTargetLean = 4.0;
	/** A escápula quase não desce: fração do giro da clavícula que sobra para baixo. */
	constexpr double ClavicleDepression = 0.35;
	/** Erro de orientação do punho que ainda parece contato. graus. */
	constexpr double MaxWristError = 10.0;

	/** Tronco e pelve até onde o movimento ainda é só do braço, ou só do braço e do tronco. graus e cm. */
	constexpr double DirectTrunk = 6.0;
	constexpr double DirectPelvis = 1.5;
	constexpr double UpperBodyPelvis = 4.0;

	/** Custo de atravessar o braço na frente do corpo, na escala do esforço, por braço de distância além da linha média. */
	constexpr double CrossingWeight = 0.35;

	constexpr int32 NumVariables = 6;
	constexpr int32 MaxCosts = 16;
	constexpr int32 MaxLimits = 32;
	constexpr int32 MaxIterations = 26;
	constexpr int32 DampedIteration = 6;
	constexpr double MaxStep = 22.0;
	constexpr double StepTolerance = 0.003;
	/** Passo abaixo do qual a derivada do passo anterior ainda serve. */
	constexpr double ReuseStep = 0.1;
	/** Limites ainda violados por mais que isto depois de tantos passos: a postura não existe. cm ou graus. */
	constexpr double HopelessExcess = 1.5;
	constexpr int32 HopelessIteration = 4;

	/** Corpo e limites preparados uma vez por avaliação. Posições acima da pelve relativas à articulação que as leva. */
	struct FModel
	{
		const FHMReachLimits* Limits = nullptr;
		int32 Arm = 1;
		/** +1 = direita. */
		double Side = 1.0;
		double UpperLength = 0.0;
		double LowerLength = 0.0;
		double ArmLength = 0.0;
		double LegLength = 0.0;
		double ShoulderHeight = 0.0;
		double ShoulderWidth = 0.0;
		FVector PalmOffset = FVector::ZeroVector;
		FVector FingertipOffset = FVector::ZeroVector;
		double HandLength = 0.0;

		FVector Pelvis = FVector::ZeroVector;
		/** Do segmento k ao k+1, começando na pelve. */
		TArray<FVector, TInlineAllocator<9>> Links;
		TArray<FVector, TInlineAllocator<9>> Shares;
		FVector Hips[2];
		FVector Clavicle = FVector::ZeroVector;
		FVector Shoulder = FVector::ZeroVector;
		FVector OtherShoulder = FVector::ZeroVector;
		FVector Head = FVector::ZeroVector;
		/** Cabeça, outro braço e a parte do tronco que o ombro dele leva: rígidos com o tórax, somados uma vez só. Massa e momento. */
		double CarriedMass = 0.0;
		FVector CarriedMoment = FVector::ZeroVector;

		FVector Ankles[2];
		double ThighLength[2];
		double ShinLength[2];
		double MaxLeg[2];
		double FootMassOffset = 0.0;
		/** Centro de massa em repouso, com as pernas contadas em linha reta: a referência do custo, e não a do equilíbrio. */
		FVector RestMass = FVector::ZeroVector;
		/** Bordas da base de apoio: normal para dentro (X, Y) e distância (Z). */
		TArray<FVector, TInlineAllocator<12>> Edges;
	};

	struct FTrunk
	{
		FQuat Rotation = FQuat::Identity;
		/** Última vértebra. */
		FVector Top = FVector::ZeroVector;
		FVector Pelvis = FVector::ZeroVector;
		FVector Hips[2];
	};

	/** O que se escolhe num braço cuja mão já está no alvo. graus. */
	struct FGrip
	{
		/** Quanto o cotovelo sai do lugar natural. Positivo = para fora do corpo. */
		double Swing = 0.0;
		/** Direção dos dedos na superfície, a partir da preferida. */
		double Fingers = 0.0;
	};

	struct FTarget
	{
		FVector Location = FVector::ZeroVector;
		FVector Offset = FVector::ZeroVector;
		/** Unitários ou zero. Com normal, Fingers está sempre preenchido e é perpendicular a ela. */
		FVector Normal = FVector::ZeroVector;
		FVector Fingers = FVector::ZeroVector;
		bool bFreeFingers = true;
		/** A ponta dos dedos encosta com a mão inclinada: deitada na superfície, a palma a atravessaria. */
		bool bTilted = false;
		/** Orientação que a mão procura. Fixa durante uma busca. */
		FQuat Hand = FQuat::Identity;
		FGrip Grip;
		/** Grip vem de uma solução anterior e só dá lugar a outro bem melhor. */
		bool bHeld = false;

		/** Nada pedido: a mão segue o antebraço. */
		bool FollowsForearm() const { return Normal.IsZero() && bFreeFingers; }
	};

	struct FArm
	{
		FVector Shoulder = FVector::ZeroVector;
		FVector Elbow = FVector::ZeroVector;
		FVector Wrist = FVector::ZeroVector;
		FQuat Hand = FQuat::Identity;
		double WristError = 0.0;
	};

	double Smooth(double Start, double End, double Value)
	{
		return FMath::SmoothStep(Start, End, Value);
	}

	FVector Reject(const FVector& Vector, const FVector& Axis)
	{
		return Vector - (Vector | Axis) * Axis;
	}

	const BodyMechanics::FBodyFrame& GetAxes()
	{
		static const BodyMechanics::FBodyFrame Axes = BodyMechanics::FBodyFrame::Make(FVector::XAxisVector);
		return Axes;
	}

	/** Joelho de uma perna com o pé no lugar, dobrando para a frente. */
	FVector GetKnee(const FVector& Hip, const FVector& Ankle, double Thigh, double Shin)
	{
		const FVector Leg = Ankle - Hip;
		const double Distance = FMath::Max(Leg.Size(), UE_KINDA_SMALL_NUMBER);
		const FVector Axis = Leg / Distance;
		const double Along = FMath::Clamp((FMath::Square(Thigh) - FMath::Square(Shin) + FMath::Square(Distance)) / (2.0 * Distance), -Thigh, Thigh);
		const double Out = FMath::Sqrt(FMath::Max(0.0, FMath::Square(Thigh) - FMath::Square(Along)));
		return Hip + Axis * Along + Reject(FVector::XAxisVector, Axis).GetSafeNormal() * Out;
	}

	/**
	 * Frações de massa e posição do centro de cada segmento a partir da ponta proximal: Winter, Biomechanics and Motor Control of Human
	 * Movement, tabela de antropometria compilada de Dempster. Tronco 0,497 (0,50 entre quadris e ombros), cabeça e pescoço 0,081 (altura do ouvido), braço
	 * 0,028 (0,436), antebraço 0,016 (0,430), mão 0,006, coxa 0,100 (0,433), perna 0,0465 (0,433), pé 0,0145. Somam 1.
	 */
	constexpr double TrunkMass = 0.497;
	constexpr double HeadMass = 0.081;
	/** O tronco conta como quatro partes iguais, nos quadris e nos ombros: o centro fica no meio deles. */
	constexpr double CornerMass = 0.25 * TrunkMass;
	constexpr double UpperArmMass = 0.028;
	constexpr double ForearmMass = 0.016;
	constexpr double HandMass = 0.006;
	constexpr double ThighMass = 0.100;
	constexpr double ShinMass = 0.0465;
	constexpr double FootMass = 0.0145;
	constexpr double UpperArmCenter = 0.436;
	constexpr double ForearmCenter = 0.430;
	constexpr double LegCenter = 0.433;

	/** Mão na ponta do antebraço: a distância do punho ao centro dela é pequena diante do resto e fica no próprio punho. */
	FVector GetArmMoment(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist)
	{
		return FMath::Lerp(Shoulder, Elbow, UpperArmCenter) * UpperArmMass + FMath::Lerp(Elbow, Wrist, ForearmCenter) * ForearmMass + Wrist * HandMass;
	}

	FVector GetLegMoment(const FVector& Hip, const FVector& Knee, const FVector& Ankle, double FootOffset)
	{
		return FMath::Lerp(Hip, Knee, LegCenter) * ThighMass + FMath::Lerp(Knee, Ankle, LegCenter) * ShinMass
			+ (Ankle + FVector(FootOffset, 0.0, 0.0)) * FootMass;
	}

	/** Do tornozelo ao meio do pé. */
	double GetFootMassOffset(const FHMBodyGeometry& Body)
	{
		return 0.5 * (Body.ToeLength - Body.HeelLength);
	}

	FTrunk PoseModel(const FModel& Model, const FVector& Turn, const FVector& Offset)
	{
		FTrunk Trunk;
		Trunk.Pelvis = Model.Pelvis + Offset;
		Trunk.Rotation = GetAxes().MakeTurn(Turn * Model.Shares[0]);
		Trunk.Hips[0] = Trunk.Pelvis + Trunk.Rotation.RotateVector(Model.Hips[0]);
		Trunk.Hips[1] = Trunk.Pelvis + Trunk.Rotation.RotateVector(Model.Hips[1]);
		Trunk.Top = Trunk.Pelvis;
		for (int32 Index = 0; Index < Model.Links.Num(); ++Index)
		{
			Trunk.Top += Trunk.Rotation.RotateVector(Model.Links[Index]);
			Trunk.Rotation = GetAxes().MakeTurn(Turn * Model.Shares[Index + 1]) * Trunk.Rotation;
		}
		return Trunk;
	}

	struct FMass
	{
		FVector Center = FVector::ZeroVector;
		/** Com as pernas em linha reta. O joelho de uma perna quase esticada avança de repente quando ela cede, e no custo isso prenderia a pelve no alto. */
		FVector Smooth = FVector::ZeroVector;
	};

	FMass GetMass(const FModel& Model, const FTrunk& Trunk, const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist)
	{
		FMass Mass;
		Mass.Center = Trunk.Top * Model.CarriedMass + Trunk.Rotation.RotateVector(Model.CarriedMoment)
			+ (Trunk.Hips[0] + Trunk.Hips[1] + Shoulder) * CornerMass + GetArmMoment(Shoulder, Elbow, Wrist);
		Mass.Smooth = Mass.Center;
		for (int32 Leg = 0; Leg < 2; ++Leg)
		{
			const FVector& Hip = Trunk.Hips[Leg];
			const FVector& Ankle = Model.Ankles[Leg];
			const double Thigh = Model.ThighLength[Leg];
			const double Shin = Model.ShinLength[Leg];
			Mass.Center += GetLegMoment(Hip, GetKnee(Hip, Ankle, Thigh, Shin), Ankle, Model.FootMassOffset);
			Mass.Smooth += GetLegMoment(Hip, FMath::Lerp(Hip, Ankle, Thigh / (Thigh + Shin)), Ankle, Model.FootMassOffset);
		}
		return Mass;
	}

	FModel MakeModel(const FHMBodyGeometry& Body, const FHMReachLimits& Limits, EHMHand Hand)
	{
		FModel Model;
		Model.Limits = &Limits;
		Model.Arm = Hand == EHMHand::Left ? 0 : 1;
		Model.Side = Hand == EHMHand::Left ? -1.0 : 1.0;
		const FHMArmGeometry& Arm = Body.Arms[Model.Arm];
		const FHMArmGeometry& Other = Body.Arms[1 - Model.Arm];
		Model.UpperLength = Arm.UpperLength;
		Model.LowerLength = Arm.LowerLength;
		Model.ArmLength = Arm.GetLength();
		Model.PalmOffset = Arm.PalmOffset;
		Model.FingertipOffset = Arm.FingertipOffset;
		Model.HandLength = Arm.FingertipOffset.Size();
		Model.Pelvis = Body.Pelvis;

		const int32 NumSpine = Body.Spine.Num();
		FVector Joint = Body.Pelvis;
		Model.Shares.Add(BodyMechanics::GetTrunkShare(0, NumSpine));
		for (int32 Index = 0; Index < NumSpine; ++Index)
		{
			Model.Links.Add(Body.Spine[Index] - Joint);
			Model.Shares.Add(BodyMechanics::GetTrunkShare(Index + 1, NumSpine));
			Joint = Body.Spine[Index];
		}
		Model.Clavicle = Arm.Clavicle - Joint;
		Model.Shoulder = Arm.Shoulder - Joint;
		// Sem o outro braço medido, ele é o espelho deste: serve só ao centro de massa.
		const auto Mirror = [&Body](const FVector& Point) { return FVector(Point.X, 2.0 * Body.Pelvis.Y - Point.Y, Point.Z); };
		Model.OtherShoulder = (Other.bValid ? Other.Shoulder : Mirror(Arm.Shoulder)) - Joint;
		const FVector OtherElbow = (Other.bValid ? Other.Elbow : Mirror(Arm.Elbow)) - Joint;
		const FVector OtherWrist = (Other.bValid ? Other.Wrist : Mirror(Arm.Wrist)) - Joint;
		Model.Head = Body.Head - Joint;
		Model.CarriedMass = CornerMass + HeadMass + UpperArmMass + ForearmMass + HandMass;
		Model.CarriedMoment = Model.OtherShoulder * CornerMass + Model.Head * HeadMass + GetArmMoment(Model.OtherShoulder, OtherElbow, OtherWrist);
		Model.ShoulderHeight = Arm.Shoulder.Z;
		Model.ShoulderWidth = 0.5 * FMath::Abs(Model.Shoulder.Y - Model.OtherShoulder.Y);

		Model.FootMassOffset = GetFootMassOffset(Body);
		for (int32 Leg = 0; Leg < 2; ++Leg)
		{
			const FHMLegGeometry& Geometry = Body.Legs[Leg];
			Model.Hips[Leg] = Geometry.Hip - Body.Pelvis;
			Model.Ankles[Leg] = Geometry.Ankle;
			Model.ThighLength[Leg] = Geometry.UpperLength;
			Model.ShinLength[Leg] = Geometry.LowerLength;
			Model.MaxLeg[Leg] = FMath::Max(MaxLegExtension * Geometry.GetLength(), FVector::Dist(Geometry.Hip, Geometry.Ankle));
			Model.LegLength += 0.5 * Geometry.GetLength();
		}
		Model.RestMass = GetMass(Model, PoseModel(Model, FVector::ZeroVector, FVector::ZeroVector), Arm.Shoulder, Arm.Elbow, Arm.Wrist).Smooth;

		const Reach::FSupport Support = Reach::MakeSupport(Body);
		for (int32 Index = 0; Index < Support.Hull.Num(); ++Index)
		{
			const FVector2D& From = Support.Hull[Index];
			const FVector2D Edge = (Support.Hull[(Index + 1) % Support.Hull.Num()] - From).GetSafeNormal();
			const FVector2D Inward(-Edge.Y, Edge.X);
			Model.Edges.Add(FVector(Inward.X, Inward.Y, -(Inward | From)));
		}
		return Model;
	}

	/** Ombro com a ajuda da clavícula, que gira em direção ao punho conforme a distância que falta. */
	FVector GetShoulder(const FModel& Model, const FTrunk& Trunk, const FVector& Wrist)
	{
		const FHMReachLimits& Limits = *Model.Limits;
		const FVector Clavicle = Trunk.Top + Trunk.Rotation.RotateVector(Model.Clavicle);
		const FVector Bone = Trunk.Rotation.RotateVector(Model.Shoulder - Model.Clavicle);
		const double Extension = FVector::Dist(Clavicle + Bone, Wrist) / Model.ArmLength;
		const double Natural = Smooth(0.6, Limits.MaxExtension, Extension);
		const double Needed = Smooth(0.5 * (Limits.ComfortableExtension + Limits.MaxExtension), Limits.MaxExtension + 0.08, Extension);
		const double Angle = FMath::DegreesToRadians(Limits.MaxClavicle) * FMath::Lerp(Needed, Natural, static_cast<double>(Limits.ClavicleInfluence));

		FVector Direction = (Wrist - Clavicle).GetSafeNormal();
		const FVector Up = Trunk.Rotation.GetAxisZ();
		Direction += Up * ((1.0 - ClavicleDepression) * SoftPositive(-(Direction | Up), 0.1));
		// O produto vetorial já traz o seno do ângulo: a ajuda some quando a clavícula já aponta para o alvo.
		const FQuat Assist = FQuat::MakeFromRotationVector((Bone.GetSafeNormal() ^ Direction) * Angle);
		return Clavicle + Assist.RotateVector(Bone);
	}

	/**
	 * Para onde o cotovelo aponta, no referencial do tórax, para um braço na direção Arm. Para baixo e para fora à frente do corpo; para
	 * trás com o braço baixo ou a mão perto; para fora com o braço alto ou cruzado. As proporções mudam com a altura para que a direção
	 * pedida nunca fique paralela ao braço, onde ela deixaria de existir e o cotovelo inverteria.
	 */
	FVector GetElbowPole(const FVector& Arm, double Extension, double Side)
	{
		const double Low = Smooth(0.15, 0.95, -Arm.Z);
		const double High = Smooth(0.25, 0.95, Arm.Z);
		const double Crossed = Smooth(0.1, 0.9, -Side * Arm.Y);
		const double Near = 1.0 - Smooth(0.45, 0.8, Extension);
		const double Down = 1.0 - 0.75 * Low - 0.5 * High - 0.25 * Crossed;
		const double Out = 0.45 + 0.45 * High + 0.3 * Crossed;
		const double Back = 0.05 + 0.95 * Low + 0.4 * Near * (1.0 - High);
		return FVector(-Back, Side * Out, -Down);
	}

	/** Cotovelo com os comprimentos reais. Alvo mais longe que o membro deixa o braço reto na direção dele. */
	FVector PlaceElbow(const FVector& Shoulder, const FVector& Axis, double Distance, const FVector& Bend, double Upper, double Lower)
	{
		const double Squares = FMath::Square(Upper) + FMath::Square(Distance) - FMath::Square(Lower);
		const double Cosine = FMath::Clamp(Squares / FMath::Max(2.0 * Upper * Distance, UE_KINDA_SMALL_NUMBER), -1.0, 1.0);
		return Shoulder + (Axis * Cosine + Bend * FMath::Sqrt(1.0 - FMath::Square(Cosine))) * Upper;
	}

	FQuat MakeHand(const FVector& Fingers, const FVector& Palm)
	{
		return FRotationMatrix::MakeFromXZ(Fingers, Palm).ToQuat();
	}

	/** Limita o punho em relação ao antebraço. Devolve em Error o que faltou da orientação pedida. */
	FQuat LimitWrist(const FHMReachLimits& Limits, const FQuat& Wanted, const FVector& Forearm, double& Error)
	{
		const FVector Local = Wanted.UnrotateVector(Forearm);
		const double Bend = FMath::Atan2(Local.Z, Local.X);
		const double Deviation = FMath::Asin(FMath::Clamp(Local.Y, -1.0, 1.0));
		const double MaxFlexion = FMath::DegreesToRadians(static_cast<double>(Limits.MaxWristFlexion));
		const double MaxExtension = FMath::DegreesToRadians(static_cast<double>(Limits.MaxWristExtension));
		const double MaxDeviation = FMath::DegreesToRadians(static_cast<double>(Limits.MaxWristDeviation));
		const double ClampedBend = FMath::Clamp(Bend, -MaxFlexion, MaxExtension);
		const double ClampedDeviation = FMath::Clamp(Deviation, -MaxDeviation, MaxDeviation);
		if (Bend == ClampedBend && Deviation == ClampedDeviation)
		{
			Error = 0.0;
			return Wanted;
		}
		const double Across = FMath::Cos(ClampedDeviation);
		const FVector Allowed(Across * FMath::Cos(ClampedBend), FMath::Sin(ClampedDeviation), Across * FMath::Sin(ClampedBend));
		const FQuat Correction = FQuat::FindBetweenNormals(Wanted.RotateVector(Allowed), Forearm);
		Error = FMath::RadiansToDegrees(Correction.GetAngle());
		return Correction * Wanted;
	}

	/** Palma com o punho reto, para uma pronação em relação ao plano do cotovelo: 0 = polegar para o lado oposto ao cotovelo, 90 graus = pronado. */
	FVector GetNaturalPalm(const FVector& Forearm, const FVector& Under, double Pronation, double Side)
	{
		double Sine, Cosine;
		FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(Pronation));
		return Under * Sine + (Under ^ Forearm) * (Side * Cosine);
	}

	/** Mão sem superfície a encarar: meia pronação, como quem vai pegar algo. */
	constexpr double FreePronation = 45.0;
	/** Inclinação da mão que toca com a ponta dos dedos, e a extensão do punho que ela procura deixar. graus. */
	constexpr double MinTilt = 15.0;
	constexpr double MaxTilt = 70.0;
	constexpr double TiltedExtension = 25.0;

	/** Braço entre um ombro e um punho dados. O que falta escolher é quanto o cotovelo gira em torno da linha que os une. */
	struct FArmPlane
	{
		double Distance = 0.0;
		FVector Axis;
		FVector Pole;
		/** Do eixo ao cotovelo: o lugar natural e, a 90 graus dele, para fora do corpo. */
		FVector Natural;
		FVector Outward;
		/** Antebraço = Axis · Along - cotovelo · Across. */
		double Along = 1.0;
		double Across = 0.0;

		FArmPlane(const FModel& Model, const FQuat& Thorax, const FVector& ToWrist)
		{
			Distance = FMath::Max(ToWrist.Size(), UE_KINDA_SMALL_NUMBER);
			Axis = ToWrist / Distance;
			Pole = Thorax.RotateVector(GetElbowPole(Thorax.UnrotateVector(Axis), Distance / Model.ArmLength, Model.Side));
			Natural = Reject(Pole, Axis).GetSafeNormal();
			Outward = (Axis ^ Natural) * Model.Side;
			const double Squares = FMath::Square(Model.LowerLength) + FMath::Square(Distance) - FMath::Square(Model.UpperLength);
			Along = FMath::Clamp(Squares / FMath::Max(2.0 * Model.LowerLength * Distance, UE_KINDA_SMALL_NUMBER), -1.0, 1.0);
			Across = FMath::Sqrt(1.0 - FMath::Square(Along));
		}

		/** Swing em graus, positivo para fora do corpo. */
		FVector GetBend(double Swing) const
		{
			double Sine, Cosine;
			FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(Swing));
			return Natural * Cosine + Outward * Sine;
		}
		FVector GetForearm(const FVector& Bend) const { return Axis * Along - Bend * Across; }
		/** Perpendicular ao antebraço, do lado do cotovelo. */
		FVector GetUnder(const FVector& Bend) const { return Bend * Along + Axis * Across; }
	};

	/** Até onde o cotovelo sai do lugar natural a favor do punho, para dentro e para fora, e onde cada lado custa 1. graus. */
	constexpr double MaxInwardSwing = 50.0;
	constexpr double MaxOutwardSwing = 100.0;
	constexpr double InwardSwingCost = 40.0;
	constexpr double OutwardSwingCost = 60.0;
	/** Quanto o antebraço gira sobre si mesmo: confortável e no máximo, nos dois sentidos. graus. */
	constexpr double ComfortablePronation = 70.0;
	constexpr double MaxPronation = 95.0;
	constexpr double ComfortableSupination = 60.0;
	constexpr double MaxSupination = 90.0;
	/** Parte do limite do punho que se usa sem incômodo, e a folga com que a mão se acomoda dentro dele. graus. */
	constexpr double ComfortableWrist = 0.65;
	constexpr double GripMargin = 2.0;
	/** Graus além de um limite que custam 1: quase uma parede. O antebraço cede mais que o punho, porque o ombro gira junto com ele. */
	constexpr double WristExcessCost = 4.0;
	constexpr double PronationExcessCost = 5.0;
	/** Dedos livres seguem o antebraço e, de leve, preferem apontar para cima e para a frente. */
	constexpr double DeviationWeight = 0.55;
	constexpr double FingerPreference = 0.35;
	/** Antebraço mais perto do eixo do tórax que isto, em semieixos do tronco, já aperta as costelas; em 1 ele as atravessa. */
	constexpr double ArmRoom = 1.3;
	constexpr double BodyContactCost = 12.0;
	/**
	 * Vantagem que faz largar a escolha anterior. Em todo plano há uma linha em que virar os dedos para dentro ou para baixo custa o mesmo;
	 * sem isto, a mão pousada bem ali giraria de um lado para o outro a cada balanço do corpo.
	 */
	constexpr double HoldAdvantage = 1.0;
	constexpr double HoldRatio = 0.15;

	/** Semieixos do tronco, relativos à distância do ombro ao eixo do corpo. */
	constexpr double TorsoHalfWidth = 0.75;
	constexpr double TorsoHalfDepth = 0.55;

	/** Onde uma articulação está no que ela suporta: nada até Comfortable, 1 em Limit, e uma quase parede daí em diante. */
	struct FStrain
	{
		double Effort = 0.0;
		double Excess = 0.0;

		FStrain(double Value, double Comfortable, double Limit, double ExcessCost)
			: Effort(FMath::Max(0.0, Value - Comfortable) / FMath::Max(Limit - Comfortable, 1.0))
			, Excess(FMath::Max(0.0, Value - Limit) / ExcessCost)
		{
		}
	};

	/**
	 * Com o ombro parado e a mão no alvo ainda sobram duas escolhas: para que lado o cotovelo aponta e, se o alvo não pede, para onde os
	 * dedos apontam na superfície. As duas são feitas juntas, por conforto: a mão muda o lugar do punho e, com ele, o do antebraço, e
	 * escolher uma com a outra parada faria as duas se perseguirem. De frente para uma parede baixa o cotovelo se abre e os dedos vão para
	 * dentro; ao pé dela o braço desce supinado; sob um tampo o cotovelo se fecha.
	 */
	struct FGripProblem
	{
		static constexpr int32 NumCosts = 10;

		struct FCandidate
		{
			FGrip Grip;
			FVector Fingers;
			FVector Palm;
			double Costs[NumCosts] = {};
			double Total = UE_DOUBLE_BIG_NUMBER;

			FQuat GetHand() const { return MakeHand(Fingers, Palm); }
		};

		FGripProblem(const FModel& InModel, const FTarget& InTarget, const FQuat& InThorax, const FVector& InTop, const FVector& InShoulder)
			: Model(InModel)
			, Target(InTarget)
			, Thorax(InThorax)
			, Top(InTop)
			, Shoulder(InShoulder)
			, Preferred(InTarget.bFreeFingers ? GetPreferredFingers(InTarget.Normal) : InTarget.Fingers)
			, Sideways(Preferred ^ InTarget.Normal)
		{
		}

		/**
		 * Procura em toda a faixa e desce no melhor lugar. Com bCompare, também no segundo melhor, se for outro: o custo costuma ter um mínimo
		 * para cada lado do cotovelo, e a amostra não diz qual é o mais baixo.
		 */
		FCandidate Search(bool bCompare) const
		{
			constexpr int32 NumFingers = 12;
			constexpr int32 NumSwings = 4;
			FCandidate Samples[NumFingers];
			FCandidate Best;
			const int32 NumAngles = Target.bFreeFingers ? NumFingers : 1;
			for (int32 Angle = 0; Angle < NumAngles; ++Angle)
			{
				const FCandidate Hand = MakeCandidate({ 0.0, 360.0 * Angle / NumFingers });
				const FArmPlane Plane(Model, Thorax, GetWrist(Hand) - Shoulder);
				for (int32 Index = 0; Index < NumSwings; ++Index)
				{
					FCandidate Candidate = Hand;
					Candidate.Grip.Swing = FMath::Lerp(-MaxInwardSwing, MaxOutwardSwing, static_cast<double>(Index) / (NumSwings - 1));
					Score(Plane, Candidate);
					Samples[Angle] = Candidate.Total < Samples[Angle].Total ? Candidate : Samples[Angle];
				}
				Best = Samples[Angle].Total < Best.Total ? Samples[Angle] : Best;
			}
			FCandidate Second;
			for (int32 Angle = 0; bCompare && Angle < NumAngles; ++Angle)
			{
				constexpr double Apart = 45.0;
				const FCandidate& Sample = Samples[Angle];
				const bool bApart = FMath::Abs(FMath::FindDeltaAngleDegrees(Sample.Grip.Fingers, Best.Grip.Fingers)) > Apart || FMath::Abs(Sample.Grip.Swing - Best.Grip.Swing) > Apart;
				Second = bApart && Sample.Total < Second.Total ? Sample : Second;
			}
			const int32 NumSteps = bCompare ? 8 : 3;
			Best = Descend(Best.Grip, NumSteps);
			if (Second.Total < UE_DOUBLE_BIG_NUMBER)
			{
				Second = Descend(Second.Grip, NumSteps);
				Best = Second.Total < Best.Total ? Second : Best;
			}
			return Best;
		}

		/** Mínimo mais próximo de Start, por Levenberg-Marquardt. */
		FCandidate Descend(const FGrip& Start, int32 NumSteps) const
		{
			constexpr double Delta = 0.05;
			constexpr double MaxTurn = 25.0;
			constexpr double Tolerance = 0.1;
			FCandidate Best = Evaluate(Start);
			double Damping = 1.0e-3;
			double SwingSlopes[NumCosts];
			double FingerSlopes[NumCosts] = {};
			bool bMoved = true;
			for (int32 Step = 0; Step < NumSteps; ++Step)
			{
				if (bMoved)
				{
					GetSlopes(Best, Evaluate({ Best.Grip.Swing + Delta, Best.Grip.Fingers }), Delta, SwingSlopes);
					if (Target.bFreeFingers)
					{
						GetSlopes(Best, Evaluate({ Best.Grip.Swing, Best.Grip.Fingers + Delta }), Delta, FingerSlopes);
					}
				}
				double SwingSquare = 0.0, FingerSquare = 0.0, Product = 0.0, SwingPull = 0.0, FingerPull = 0.0;
				for (int32 Index = 0; Index < NumCosts; ++Index)
				{
					SwingSquare += FMath::Square(SwingSlopes[Index]);
					FingerSquare += FMath::Square(FingerSlopes[Index]);
					Product += SwingSlopes[Index] * FingerSlopes[Index];
					SwingPull -= SwingSlopes[Index] * Best.Costs[Index];
					FingerPull -= FingerSlopes[Index] * Best.Costs[Index];
				}
				SwingSquare = SwingSquare * (1.0 + Damping) + UE_DOUBLE_SMALL_NUMBER;
				FingerSquare = FingerSquare * (1.0 + Damping) + UE_DOUBLE_SMALL_NUMBER;
				const double Determinant = SwingSquare * FingerSquare - FMath::Square(Product);
				double Swing = (SwingPull * FingerSquare - FingerPull * Product) / Determinant;
				double Fingers = (FingerPull * SwingSquare - SwingPull * Product) / Determinant;
				const double Scale = FMath::Min(1.0, MaxTurn / FMath::Max3(FMath::Abs(Swing), FMath::Abs(Fingers), UE_DOUBLE_SMALL_NUMBER));
				Swing = FMath::Clamp(Best.Grip.Swing + Swing * Scale, -MaxInwardSwing, MaxOutwardSwing) - Best.Grip.Swing;
				Fingers *= Scale;
				const FCandidate Next = Evaluate({ Best.Grip.Swing + Swing, Best.Grip.Fingers + Fingers });
				bMoved = Next.Total < Best.Total;
				Best = bMoved ? Next : Best;
				if (FMath::Max(FMath::Abs(Swing), FMath::Abs(Fingers)) < Tolerance)
				{
					break;
				}
				Damping = bMoved ? Damping * 0.25 : FMath::Max(Damping, 1.0e-2) * 8.0;
			}
			return Best;
		}

		/** A escolha que uma solução anterior fez, vista deste alvo. */
		FGrip Recover(const FHMBodyReachSolution& Previous) const
		{
			const FArmPlane Plane(Model, Thorax, Previous.Wrist - Previous.Shoulder);
			const FVector Fingers = Previous.HandRotation.GetAxisX();
			FGrip Grip;
			Grip.Swing = FMath::RadiansToDegrees(FMath::Atan2(Previous.ElbowDirection | Plane.Outward, Previous.ElbowDirection | Plane.Natural));
			Grip.Swing = FMath::Clamp(Grip.Swing, -MaxInwardSwing, MaxOutwardSwing);
			Grip.Fingers = Target.bFreeFingers ? FMath::RadiansToDegrees(FMath::Atan2(Fingers | Sideways, Fingers | Preferred)) : 0.0;
			return Grip;
		}

	private:
		/** Para cima e para a frente; numa superfície de frente para essa direção, para o lado. */
		static FVector GetPreferredFingers(const FVector& Normal)
		{
			const FVector Lateral = Reject(FVector::YAxisVector, Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
			return Reject(FVector(1.0, 0.0, 1.0), Normal).GetSafeNormal(0.01, Lateral);
		}

		/** Mão deitada na superfície ou, com os dedos inclinados, a meio da faixa: Score a acerta para o antebraço. */
		FCandidate MakeCandidate(const FGrip& Grip) const
		{
			FCandidate Candidate;
			Candidate.Grip = Grip;
			double Sine, Cosine;
			FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(Grip.Fingers));
			Candidate.Fingers = Preferred * Cosine + Sideways * Sine;
			Candidate.Palm = Target.Normal.IsZero() ? Reject(-FVector::ZAxisVector, Candidate.Fingers).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector) : -Target.Normal;
			if (Target.bTilted && !Target.Normal.IsZero())
			{
				Tilt(Candidate, 0.5 * (MinTilt + MaxTilt));
			}
			return Candidate;
		}

		static void Tilt(FCandidate& Candidate, double Angle)
		{
			double Sine, Cosine;
			FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(Angle));
			const FVector Fingers = Candidate.Fingers;
			Candidate.Fingers = Fingers * Cosine + Candidate.Palm * Sine;
			Candidate.Palm = Candidate.Palm * Cosine - Fingers * Sine;
		}

		FVector GetWrist(const FCandidate& Candidate) const
		{
			return Target.Location - Candidate.Fingers * Target.Offset.X - (Candidate.Palm ^ Candidate.Fingers) * Target.Offset.Y - Candidate.Palm * Target.Offset.Z;
		}

		FCandidate Evaluate(const FGrip& Grip) const
		{
			FCandidate Candidate = MakeCandidate(Grip);
			// Só a mão que se acomoda ao antebraço muda o punho de uma passada para a outra.
			const int32 NumPasses = Target.bTilted || Target.Normal.IsZero() ? 3 : 1;
			for (int32 Pass = 0; Pass < NumPasses; ++Pass)
			{
				Score(FArmPlane(Model, Thorax, GetWrist(Candidate) - Shoulder), Candidate);
			}
			return Candidate;
		}

		void Score(const FArmPlane& Plane, FCandidate& Candidate) const
		{
			const FHMReachLimits& Limits = *Model.Limits;
			const double Swing = Candidate.Grip.Swing;
			const FVector Bend = Plane.GetBend(Swing);
			const FVector Forearm = Plane.GetForearm(Bend);
			const FVector Under = Plane.GetUnder(Bend);
			if (Target.Normal.IsZero())
			{
				Candidate.Palm = Reject(GetNaturalPalm(Forearm, Under, FreePronation, Model.Side), Candidate.Fingers).GetSafeNormal(UE_SMALL_NUMBER, Candidate.Palm);
			}
			else if (Target.bTilted)
			{
				const FGrip Grip = Candidate.Grip;
				double Sine, Cosine;
				FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(Grip.Fingers));
				Candidate.Fingers = Preferred * Cosine + Sideways * Sine;
				Candidate.Palm = -Target.Normal;
				const double Raised = FMath::RadiansToDegrees(FMath::Atan2(Forearm | Candidate.Palm, FMath::Max(Forearm | Candidate.Fingers, 0.0)));
				Tilt(Candidate, FMath::Clamp(Raised - TiltedExtension, MinTilt, MaxTilt));
			}

			const FVector Hinge = Candidate.Palm ^ Candidate.Fingers;
			const double Flex = FMath::RadiansToDegrees(FMath::Atan2(Forearm | Candidate.Palm, Forearm | Candidate.Fingers));
			const double Deviation = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Forearm | Hinge, -1.0, 1.0)));
			// Pelo eixo em que o punho dobra, que não sai do lugar quando ele dobra.
			const double Pronation = FMath::RadiansToDegrees(FMath::Atan2(Hinge | (Under ^ Forearm), -Model.Side * (Hinge | Under)));
			const double MaxFlex = FMath::Max((Flex > 0.0 ? Limits.MaxWristExtension : Limits.MaxWristFlexion) - GripMargin, 1.0);
			const double MaxDeviation = FMath::Max(Limits.MaxWristDeviation - GripMargin, 1.0);
			const FStrain FlexStrain(FMath::Abs(Flex), ComfortableWrist * MaxFlex, MaxFlex, WristExcessCost);
			const FStrain DeviationStrain(FMath::Abs(Deviation), ComfortableWrist * MaxDeviation, MaxDeviation, WristExcessCost);
			const FStrain PronationStrain(FMath::Abs(Pronation), Pronation > 0.0 ? ComfortablePronation : ComfortableSupination, Pronation > 0.0 ? MaxPronation : MaxSupination, PronationExcessCost);
			const auto GetRoom = [&](double FromWrist)
			{
				const FVector Point = Thorax.UnrotateVector(Shoulder + Plane.Axis * Plane.Distance - Forearm * FromWrist - Top);
				return FVector2D(Point.X / (TorsoHalfDepth * Model.ShoulderWidth), Point.Y / (TorsoHalfWidth * Model.ShoulderWidth)).Size();
			};
			const double Room = FMath::Min(GetRoom(Model.LowerLength), GetRoom(0.5 * Model.LowerLength));

			double* const Costs = Candidate.Costs;
			Costs[0] = Swing / (Swing > 0.0 ? OutwardSwingCost : InwardSwingCost);
			Costs[1] = DeviationWeight * Deviation / MaxDeviation;
			Costs[2] = Target.bFreeFingers ? FingerPreference * FMath::Sin(FMath::DegreesToRadians(0.5 * Candidate.Grip.Fingers)) : 0.0;
			Costs[3] = FlexStrain.Effort;
			Costs[4] = FlexStrain.Excess;
			Costs[5] = DeviationStrain.Effort;
			Costs[6] = DeviationStrain.Excess;
			Costs[7] = PronationStrain.Effort;
			Costs[8] = PronationStrain.Excess;
			Costs[9] = BodyContactCost * FMath::Max(0.0, ArmRoom - Room);
			Candidate.Total = 0.0;
			for (int32 Index = 0; Index < NumCosts; ++Index)
			{
				Candidate.Total += FMath::Square(Costs[Index]);
			}
		}

		static void GetSlopes(const FCandidate& Base, const FCandidate& Moved, double Delta, double (&OutSlopes)[NumCosts])
		{
			for (int32 Index = 0; Index < NumCosts; ++Index)
			{
				OutSlopes[Index] = (Moved.Costs[Index] - Base.Costs[Index]) / Delta;
			}
		}

		const FModel& Model;
		const FTarget& Target;
		const FQuat& Thorax;
		const FVector Top;
		const FVector Shoulder;
		/** Direção preferida dos dedos na superfície, e a 90 graus dela. */
		const FVector Preferred;
		const FVector Sideways;
	};

	enum class EGripFit : uint8
	{
		/** O melhor lugar da amostra: basta para saber de onde partir. */
		Estimate,
		/** O melhor de toda a faixa. */
		Choose,
		/** Só em volta do que já se escolheu. */
		Refine,
	};

	/** Acomoda a mão e o cotovelo numa postura. */
	void FitTarget(const FModel& Model, FTarget& Target, const FQuat& Thorax, const FVector& Top, const FVector& Shoulder, EGripFit Fit)
	{
		if (Target.FollowsForearm())
		{
			const FArmPlane Plane(Model, Thorax, Target.Location - Shoulder);
			const FVector Forearm = Plane.GetForearm(Plane.Natural);
			Target.Hand = MakeHand(Forearm, GetNaturalPalm(Forearm, Plane.GetUnder(Plane.Natural), FreePronation, Model.Side));
			return;
		}
		const FGripProblem Problem(Model, Target, Thorax, Top, Shoulder);
		FGripProblem::FCandidate Best;
		if (Fit == EGripFit::Refine || Target.bHeld)
		{
			constexpr int32 NumSteps = 4;
			Best = Problem.Descend(Target.Grip, NumSteps);
		}
		if (Fit != EGripFit::Refine)
		{
			const FGripProblem::FCandidate Found = Problem.Search(Fit == EGripFit::Choose);
			const double Threshold = Target.bHeld ? Best.Total * (1.0 - HoldRatio) - HoldAdvantage : Best.Total;
			Best = Found.Total < Threshold ? Found : Best;
		}
		Target.Grip = Best.Grip;
		Target.Hand = Best.GetHand();
	}

	/** Dispõe o braço para o ombro dado. Arm entra com o punho da passada anterior e sai com o novo; a mão gira com o antebraço. */
	void PoseArm(const FModel& Model, const FTarget& Target, const FQuat& Thorax, FArm& Arm)
	{
		const FArmPlane Plane(Model, Thorax, Arm.Wrist - Arm.Shoulder);
		if (Target.FollowsForearm())
		{
			// Mão e antebraço em linha: um só segmento, do cotovelo até o contato.
			FVector Palm = Arm.Hand.GetAxisZ();
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				const FVector Side = Palm ^ Arm.Hand.GetAxisX();
				const FVector End = Target.Location - Palm * Target.Offset.Z - Side * Target.Offset.Y;
				const FVector ToEnd = End - Arm.Shoulder;
				const double EndDistance = FMath::Max(ToEnd.Size(), UE_KINDA_SMALL_NUMBER);
				const FVector EndAxis = ToEnd / EndDistance;
				const FVector Bend = Reject(Plane.Pole, EndAxis).GetSafeNormal();
				Arm.Elbow = PlaceElbow(Arm.Shoulder, EndAxis, EndDistance, Bend, Model.UpperLength, Model.LowerLength + Target.Offset.X);
				const FVector Forearm = (End - Arm.Elbow).GetSafeNormal();
				Palm = GetNaturalPalm(Forearm, Reject(Bend, Forearm).GetSafeNormal(), FreePronation, Model.Side);
				Arm.Hand = MakeHand(Forearm, Palm);
			}
			Arm.Wrist = Target.Location - Arm.Hand.RotateVector(Target.Offset);
			Arm.WristError = 0.0;
			return;
		}
		Arm.Elbow = PlaceElbow(Arm.Shoulder, Plane.Axis, Plane.Distance, Plane.GetBend(Target.Grip.Swing), Model.UpperLength, Model.LowerLength);
		Arm.Hand = LimitWrist(*Model.Limits, Target.Hand, (Arm.Wrist - Arm.Elbow).GetSafeNormal(), Arm.WristError);
		Arm.Wrist = Target.Location - Arm.Hand.RotateVector(Target.Offset);
	}

	FVector GetRestShoulder(const FModel& Model)
	{
		FVector Shoulder = Model.Pelvis + Model.Shoulder;
		for (const FVector& Link : Model.Links)
		{
			Shoulder += Link;
		}
		return Shoulder;
	}

	/** Alvo com a orientação da mão resolvida para o antebraço provável: o da solução anterior ou, sem ela, o do corpo em repouso. */
	FTarget MakeTarget(const FModel& Model, const FHMReachGoal& Goal, const FHMBodyReachSolution* Previous = nullptr)
	{
		FTarget Target;
		Target.Location = Goal.Location;
		Target.Offset = Goal.Contact == EHMHandContact::Palm ? Model.PalmOffset : Model.FingertipOffset;
		Target.bTilted = Goal.Contact == EHMHandContact::Fingertips;
		Target.Normal = Goal.Normal.GetSafeNormal();
		Target.Fingers = Goal.Fingers.GetSafeNormal();
		if (!Target.Normal.IsZero())
		{
			Target.Fingers = Reject(Target.Fingers, Target.Normal).GetSafeNormal(0.01);
		}
		Target.bFreeFingers = Target.Fingers.IsZero();
		if (Previous && !Target.FollowsForearm())
		{
			const FTrunk Trunk = PoseModel(Model, Previous->TrunkTurn, Previous->PelvisOffset);
			Target.bHeld = true;
			Target.Grip = FGripProblem(Model, Target, Trunk.Rotation, Trunk.Top, Previous->Shoulder).Recover(*Previous);
			FitTarget(Model, Target, Trunk.Rotation, Trunk.Top, Previous->Shoulder, EGripFit::Refine);
			return Target;
		}

		// O tronco já terá trazido o ombro para perto; o braço fica entre a extensão confortável e a máxima.
		const FVector ToGoal = Goal.Location - GetRestShoulder(Model);
		const double Reached = BodyMechanics::GetSoftReach(ToGoal.Size(), Model.Limits->ComfortableExtension * Model.ArmLength, Model.Limits->MaxExtension * Model.ArmLength);
		const FVector Brought = ToGoal - ToGoal.GetSafeNormal() * Reached;
		FitTarget(Model, Target, FQuat::Identity, GetRestShoulder(Model) - Model.Shoulder + Brought, GetRestShoulder(Model) + Brought, EGripFit::Estimate);
		return Target;
	}

	struct FVariables
	{
		FVector Turn = FVector::ZeroVector;
		FVector Offset = FVector::ZeroVector;

		double& operator[](int32 Index) { return Index < 3 ? Turn[Index] : Offset[Index - 3]; }
	};

	struct FRows
	{
		double Costs[MaxCosts];
		/** Quanto falta para o limite (negativo) ou quanto passou dele. */
		double Excess[MaxLimits];
		int32 NumCosts = 0;
		int32 NumLimits = 0;

		void Add(double Value) { Costs[NumCosts++] = Value; }
		void Limit(double Value, double Margin = LimitMargin) { Excess[NumLimits++] = Value + Margin; }

		/** De linhas calculadas num ponto vizinho para a derivada em relação ao deslocamento até ele. */
		void Differentiate(const FRows& Base, double Delta)
		{
			for (int32 Row = 0; Row < NumCosts; ++Row)
			{
				Costs[Row] = (Costs[Row] - Base.Costs[Row]) / Delta;
			}
			for (int32 Row = 0; Row < NumLimits; ++Row)
			{
				Excess[Row] = (Excess[Row] - Base.Excess[Row]) / Delta;
			}
		}

		double GetLargestExcess() const
		{
			double Largest = 0.0;
			for (int32 Row = 0; Row < NumLimits; ++Row)
			{
				Largest = FMath::Max(Largest, Excess[Row]);
			}
			return Largest;
		}
	};

	/** O que o alvo pede da postura, independente da busca. */
	struct FStyle
	{
		FVector TurnCost;
		FVector OffsetCost;
		double Lean = 0.0;
		double Shift = 0.0;
		/** Pelve com o tronco dobrado a 90 graus: para trás e para baixo. */
		double BendBack = 0.0;
		double BendDrop = 0.0;
		double Mass = 0.0;
		double Comfortable = 0.8;
	};

	FStyle MakeStyle(const FModel& Model, const FVector& Wrist)
	{
		const FHMReachLimits& Limits = *Model.Limits;
		const FVector Shoulder = GetRestShoulder(Model);
		const double Pelvis = Limits.PelvisInfluence;
		const double PelvisCost = FMath::Lerp(1.0 / IdlePelvisFactor, 1.0, Pelvis);
		const double Lowness = 1.0 - Smooth(0.25 * Model.LegLength, 0.85 * Model.LegLength, Wrist.Z);
		const double Highness = Smooth(0.45, 1.0, (Wrist.Z - Shoulder.Z) / Model.ArmLength);
		const double Demand = Smooth(0.65, 1.55, FVector::Dist(Shoulder, Wrist) / Model.ArmLength);

		FStyle Style;
		Style.TurnCost = FVector(1.0 / RollCost, 1.0 / PitchCost, 1.0 / YawCost);
		Style.OffsetCost = FVector(1.0 / ShiftForwardCost, 1.0 / ShiftSideCost, 1.0 / FMath::Lerp(DropCost, LowDropCost, Lowness)) / PelvisCost;
		Style.Lean = -HighTargetLean * Highness * Limits.TrunkInfluence;
		Style.Shift = Limits.WeightShift * Pelvis * Demand * FMath::Tanh((Wrist.Y - Model.RestMass.Y) / (0.6 * Model.ArmLength));
		Style.BendBack = -BackPerBend * Model.LegLength * Pelvis;
		Style.BendDrop = -DropPerBend * Model.LegLength * Pelvis;
		Style.Mass = Pelvis / MassCost;
		Style.Comfortable = FMath::Lerp(Limits.MaxExtension, Limits.ComfortableExtension, Limits.TrunkInfluence);
		return Style;
	}

	/** Ponto no referencial do tórax, a partir do ombro medido em repouso. */
	FVector ToThorax(const FTrunk& Trunk, const FVector& Point)
	{
		return Trunk.Rotation.UnrotateVector(Point - Trunk.Top);
	}

	/** Todos os custos de uma postura. A ordem das linhas é sempre a mesma: a derivada é a diferença entre duas chamadas. */
	void AddRows(const FModel& Model, const FStyle& Style, const FVariables& State, const FTrunk& Trunk, const FArm& Arm, const FVector& ArmDelta,
		bool bBalance, FRows& Rows)
	{
		const FHMReachLimits& Limits = *Model.Limits;
		const FVector Shoulder = GetShoulder(Model, Trunk, Arm.Wrist);
		const double Distance = FVector::Dist(Shoulder, Arm.Wrist);
		const double Extension = Distance / Model.ArmLength;
		const double Range = FMath::Max(Limits.MaxExtension - Limits.ComfortableExtension, 0.05);

		Rows.Add(ArmCost * SoftPositive((Extension - Style.Comfortable) / Range, ArmSoftness));
		Rows.Limit(Distance - Limits.MaxExtension * Model.ArmLength);
		Rows.Limit(Limits.MinExtension * Model.ArmLength - Distance);

		// Setor do ombro: a mão quer ficar à frente do tórax, nem aberta demais nem do outro lado.
		const FVector Local = ToThorax(Trunk, Arm.Wrist);
		const FVector FromShoulder = (Local - Model.Shoulder) / Model.ArmLength;
		double SectorSine, SectorCosine;
		FMath::SinCos(&SectorSine, &SectorCosine, FMath::DegreesToRadians(SectorAngle));
		const double Across = -Model.Side * Local.Y / Model.ArmLength;
		Rows.Add(SoftPositive(Model.Side * FromShoulder.Y * SectorCosine - FromShoulder.X * SectorSine, 0.15) * Limits.TrunkInfluence / SectorCost);
		Rows.Add(SoftPositive(Across, 0.1) * Limits.TrunkInfluence / CrossingCost);
		Rows.Limit((-FromShoulder.X - MaxBehind) * Model.ArmLength);
		Rows.Limit((Across - Limits.MaxCrossing) * Model.ArmLength);

		// Postura.
		const FVector& Turn = State.Turn;
		const FVector& Offset = State.Offset;
		const double Bend = FMath::Sin(FMath::DegreesToRadians(FMath::Max(Turn.Y, 0.0)));
		Rows.Add(Turn.X * Style.TurnCost.X);
		Rows.Add((Turn.Y - Style.Lean) * Style.TurnCost.Y);
		Rows.Add(Turn.Z * Style.TurnCost.Z);
		Rows.Add((Offset.X - Style.BendBack * Bend) * Style.OffsetCost.X);
		Rows.Add((Offset.Y - Style.Shift) * Style.OffsetCost.Y);
		Rows.Add((Offset.Z - Style.BendDrop * FMath::Square(Bend)) * Style.OffsetCost.Z);
		Rows.Limit(FMath::Abs(Turn.X) - Limits.MaxSideLean);
		Rows.Limit(Turn.Y - Limits.MaxForwardLean);
		Rows.Limit(-Turn.Y - Limits.MaxBackwardLean);
		Rows.Limit(FMath::Abs(Turn.Z) - Limits.MaxTwist);
		Rows.Limit(Offset.Size2D() - Limits.MaxPelvisShift);
		Rows.Limit(-Offset.Z - Limits.MaxPelvisDrop * Model.LegLength);
		for (int32 Leg = 0; Leg < 2; ++Leg)
		{
			Rows.Limit(FVector::Dist(Trunk.Hips[Leg], Model.Ankles[Leg]) - Model.MaxLeg[Leg], 0.0);
		}

		// Equilíbrio.
		const FMass Mass = GetMass(Model, Trunk, Shoulder, Arm.Elbow + ArmDelta, Arm.Wrist);
		Rows.Add((Mass.Smooth.X - Model.RestMass.X) * Style.Mass);
		Rows.Add((Mass.Smooth.Y - Model.RestMass.Y - Style.Shift) * Style.Mass);
		if (bBalance)
		{
			for (const FVector& Edge : Model.Edges)
			{
				Rows.Limit(Limits.MinBalanceMargin - (Mass.Center.X * Edge.X + Mass.Center.Y * Edge.Y + Edge.Z));
			}
		}
	}

	/** Resolve A·x = b com A simétrica positiva. */
	bool SolveSymmetric(double (&A)[NumVariables][NumVariables], double (&B)[NumVariables])
	{
		for (int32 Row = 0; Row < NumVariables; ++Row)
		{
			for (int32 Column = 0; Column <= Row; ++Column)
			{
				double Sum = A[Row][Column];
				for (int32 Index = 0; Index < Column; ++Index)
				{
					Sum -= A[Row][Index] * A[Column][Index];
				}
				if (Row == Column)
				{
					if (!(Sum > UE_DOUBLE_SMALL_NUMBER))
					{
						return false;
					}
					A[Row][Row] = FMath::Sqrt(Sum);
				}
				else
				{
					A[Row][Column] = Sum / A[Column][Column];
				}
			}
		}
		for (int32 Row = 0; Row < NumVariables; ++Row)
		{
			for (int32 Index = 0; Index < Row; ++Index)
			{
				B[Row] -= A[Row][Index] * B[Index];
			}
			B[Row] /= A[Row][Row];
		}
		for (int32 Row = NumVariables - 1; Row >= 0; --Row)
		{
			for (int32 Index = Row + 1; Index < NumVariables; ++Index)
			{
				B[Row] -= A[Index][Row] * B[Index];
			}
			B[Row] /= A[Row][Row];
		}
		return true;
	}

	/**
	 * Passo que minimiza os custos linearizados com os limites que ele encontra pelo caminho. Um limite só entra na conta se o próprio passo
	 * o atravessa: sem isso, a busca pularia para dentro e para fora dele sem nunca assentar.
	 */
	bool SolveStep(const FRows& Base, const FRows (&Slopes)[NumVariables], double Damping, double (&OutStep)[NumVariables])
	{
		double Hessian[NumVariables][NumVariables] = {};
		double Gradient[NumVariables] = {};
		for (int32 Index = 0; Index < NumVariables; ++Index)
		{
			Hessian[Index][Index] = Damping;
		}
		const auto AddRow = [](double (&InHessian)[NumVariables][NumVariables], double (&InGradient)[NumVariables], const double (&Slope)[NumVariables],
			double Value, double Weight)
		{
			for (int32 Index = 0; Index < NumVariables; ++Index)
			{
				const double Scaled = Slope[Index] * Weight;
				InGradient[Index] -= Scaled * Value;
				for (int32 Other = 0; Other <= Index; ++Other)
				{
					InHessian[Index][Other] += Scaled * Slope[Other];
				}
			}
		};
		for (int32 Row = 0; Row < Base.NumCosts; ++Row)
		{
			double Slope[NumVariables];
			for (int32 Index = 0; Index < NumVariables; ++Index)
			{
				Slope[Index] = Slopes[Index].Costs[Row];
			}
			AddRow(Hessian, Gradient, Slope, Base.Costs[Row], 1.0);
		}
		double LimitSlopes[MaxLimits][NumVariables];
		uint32 Active = 0;
		for (int32 Row = 0; Row < Base.NumLimits; ++Row)
		{
			for (int32 Index = 0; Index < NumVariables; ++Index)
			{
				LimitSlopes[Row][Index] = Slopes[Index].Excess[Row];
			}
			Active |= Base.Excess[Row] > 0.0 ? 1u << Row : 0u;
		}

		constexpr int32 MaxPasses = 8;
		for (int32 Pass = 0; Pass < MaxPasses; ++Pass)
		{
			double Matrix[NumVariables][NumVariables];
			FMemory::Memcpy(Matrix, Hessian, sizeof(Matrix));
			FMemory::Memcpy(OutStep, Gradient, sizeof(Gradient));
			for (int32 Row = 0; Row < Base.NumLimits; ++Row)
			{
				if ((Active & (1u << Row)) != 0)
				{
					AddRow(Matrix, OutStep, LimitSlopes[Row], Base.Excess[Row], FMath::Square(LimitStiffness));
				}
			}
			if (!SolveSymmetric(Matrix, OutStep))
			{
				return false;
			}
			uint32 Crossed = 0;
			for (int32 Row = 0; Row < Base.NumLimits; ++Row)
			{
				double Value = Base.Excess[Row];
				for (int32 Index = 0; Index < NumVariables; ++Index)
				{
					Value += LimitSlopes[Row][Index] * OutStep[Index];
				}
				Crossed |= Value > 0.0 ? 1u << Row : 0u;
			}
			if (Crossed == Active)
			{
				break;
			}
			Active = Crossed;
		}
		return true;
	}

	/** Postura encontrada para um alvo e o que falta nela, se faltar. */
	struct FPosture
	{
		FVariables State;
		FTrunk Trunk;
		FArm Arm;
		FVector Mass = FVector::ZeroVector;
		double Balance = 0.0;

		/** Só geometria do braço e do tronco: verdadeiro mesmo se o punho ou o equilíbrio falharem. */
		bool bReached = false;
		/** Quanto falta para a mão chegar com o braço no máximo. cm. */
		double Shortage = 0.0;
		bool bInsideBody = false;
		bool bTooClose = false;
		bool bFeasible = false;
	};

	/** Corpo numa postura qualquer, com a mão pedida no alvo e o braço ainda por dispor. */
	FPosture MakePosture(const FModel& Model, const FTarget& Target, const FVariables& State)
	{
		FPosture Posture;
		Posture.State = State;
		Posture.Trunk = PoseModel(Model, State.Turn, State.Offset);
		Posture.Arm.Hand = Target.Hand;
		Posture.Arm.Wrist = Target.Location - Target.Hand.RotateVector(Target.Offset);
		return Posture;
	}

	struct FSearch
	{
		/** Exige o centro de massa sobre os pés. */
		bool bBalance = true;
		/** Só interessa se a postura existe: a busca larga assim que os limites se mostram incompatíveis. */
		bool bGiveUp = false;
	};

	/**
	 * Minimiza os custos por Gauss-Newton. O punho e a mão são refeitos a cada passo com a postura corrente, então terminam coerentes com
	 * ela. Cada variável tem o próprio custo, então o ponto de partida só muda o número de passos; a exceção é a borda do alcance, onde vários
	 * limites apertados ao mesmo tempo deixam mais de uma postura possível.
	 */
	FPosture FindPosture(const FModel& Model, const FTarget& Target, const FVariables& Start, const FSearch& Search)
	{
		FPosture Posture = MakePosture(Model, Target, Start);
		FArm& Arm = Posture.Arm;
		FRows Slopes[NumVariables];
		double Relaxation = 1.0;
		double Largest = UE_DOUBLE_BIG_NUMBER;
		double LastStep[NumVariables] = {};
		for (int32 Iteration = 0; Iteration < MaxIterations; ++Iteration)
		{
			const FVector OldWrist = Arm.Wrist;
			Arm.Shoulder = GetShoulder(Model, Posture.Trunk, Arm.Wrist);
			PoseArm(Model, Target, Posture.Trunk.Rotation, Arm);
			const FStyle Style = MakeStyle(Model, Arm.Wrist);

			FRows Base;
			AddRows(Model, Style, Posture.State, Posture.Trunk, Arm, FVector::ZeroVector, Search.bBalance, Base);
			if (Search.bGiveUp && Iteration >= HopelessIteration && Base.GetLargestExcess() > HopelessExcess)
			{
				break;
			}
			for (int32 Index = 0; Largest > ReuseStep && Index < NumVariables; ++Index)
			{
				constexpr double Delta = 1.0e-3;
				FVariables Moved = Posture.State;
				Moved[Index] += Delta;
				FTrunk Trunk = Posture.Trunk;
				if (Index < 3)
				{
					Trunk = PoseModel(Model, Moved.Turn, Moved.Offset);
				}
				else
				{
					const FVector Translation = Moved.Offset - Posture.State.Offset;
					Trunk.Top += Translation;
					Trunk.Hips[0] += Translation;
					Trunk.Hips[1] += Translation;
				}
				Slopes[Index] = FRows();
				// O cotovelo acompanha metade do ombro quando a mão está parada.
				AddRows(Model, Style, Moved, Trunk, Arm, (Trunk.Top - Posture.Trunk.Top) * 0.5, Search.bBalance, Slopes[Index]);
				Slopes[Index].Differentiate(Base, Delta);
			}
			// Um alvo fora de alcance empurra a postura contra vários limites de uma vez; o amortecimento a faz parar.
			const double Damping = 1.0e-4 * FMath::Pow(4.0, static_cast<double>(FMath::Max(0, Iteration - DampedIteration)));
			double Step[NumVariables];
			if (!SolveStep(Base, Slopes, Damping, Step))
			{
				break;
			}
			Largest = 0.0;
			for (int32 Index = 0; Index < NumVariables; ++Index)
			{
				Largest = FMath::Max(Largest, FMath::Abs(Step[Index]));
			}
			// Relaxação de Aitken. A derivada não vê o punho mudar com o ombro; entre dois limites isso bastaria para a busca oscilar.
			if (Iteration > 0 && Largest < MaxStep)
			{
				double Along = 0.0;
				double Change = 0.0;
				for (int32 Index = 0; Index < NumVariables; ++Index)
				{
					Along += LastStep[Index] * (LastStep[Index] - Step[Index]);
					Change += FMath::Square(LastStep[Index] - Step[Index]);
				}
				Relaxation = Change > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(Relaxation * Along / Change, 0.25, 1.0) : 1.0;
			}
			FMemory::Memcpy(LastStep, Step, sizeof(Step));
			const double Scale = Largest > MaxStep ? MaxStep / Largest : Relaxation;
			for (int32 Index = 0; Index < NumVariables; ++Index)
			{
				Posture.State[Index] += Step[Index] * Scale;
			}
			Posture.Trunk = PoseModel(Model, Posture.State.Turn, Posture.State.Offset);
			if (Largest < StepTolerance && FVector::DistSquared(OldWrist, Arm.Wrist) < FMath::Square(StepTolerance))
			{
				break;
			}
		}
		return Posture;
	}

	/** Folga com que um limite conferido no fim ainda conta como respeitado. cm ou graus. */
	constexpr double CheckTolerance = 0.02;

	double GetMargin(const FModel& Model, const FVector& Mass)
	{
		double Margin = UE_DOUBLE_BIG_NUMBER;
		for (const FVector& Edge : Model.Edges)
		{
			Margin = FMath::Min(Margin, Mass.X * Edge.X + Mass.Y * Edge.Y + Edge.Z);
		}
		return Model.Edges.Num() > 0 ? Margin : 0.0;
	}

	/** O ponto está dentro do próprio corpo: tronco elíptico, ombros, cabeça e pernas, com medidas tiradas do esqueleto. */
	bool IsInsideBody(const FModel& Model, const FTrunk& Trunk, const FVector& Point)
	{
		const FVector Neck = Trunk.Top + Trunk.Rotation.RotateVector(FVector(0.0, 0.0, 0.5 * Model.Head.Z));
		const FVector Closest = FMath::ClosestPointOnSegment(Point, Trunk.Pelvis, Neck);
		const FVector Offset = Trunk.Rotation.UnrotateVector(Point - Closest);
		const double HalfWidth = TorsoHalfWidth * Model.ShoulderWidth;
		const double HalfDepth = TorsoHalfDepth * Model.ShoulderWidth;
		if (FMath::Square(Offset.X / HalfDepth) + FMath::Square(Offset.Y / HalfWidth) + FMath::Square(Offset.Z / HalfDepth) < 1.0)
		{
			return true;
		}
		const FVector Near = Trunk.Top + Trunk.Rotation.RotateVector(Model.Shoulder);
		const FVector Far = Trunk.Top + Trunk.Rotation.RotateVector(Model.OtherShoulder);
		if (FMath::PointDistToSegment(Point, Near, Far) < 0.4 * Model.ShoulderWidth)
		{
			return true;
		}
		const double HeadRadius = 0.6 * Model.ShoulderWidth;
		const FVector HeadCenter = Trunk.Top + Trunk.Rotation.RotateVector(Model.Head + FVector(0.0, 0.0, 0.5 * HeadRadius));
		if (FVector::DistSquared(Point, HeadCenter) < FMath::Square(HeadRadius))
		{
			return true;
		}
		const double LegRadius = 0.075 * Model.LegLength;
		for (int32 Leg = 0; Leg < 2; ++Leg)
		{
			const FVector Knee = GetKnee(Trunk.Hips[Leg], Model.Ankles[Leg], Model.ThighLength[Leg], Model.ShinLength[Leg]);
			if (FMath::PointDistToSegment(Point, Trunk.Hips[Leg], Knee) < LegRadius || FMath::PointDistToSegment(Point, Knee, Model.Ankles[Leg]) < LegRadius)
			{
				return true;
			}
		}
		return false;
	}

	/** Põe a postura dentro dos limites, assenta o braço nela e confere tudo de novo, agora sem margem para a busca ter errado. */
	void FinishPosture(const FModel& Model, const FTarget& Target, FPosture& Posture)
	{
		const FHMReachLimits& Limits = *Model.Limits;
		FVector& Turn = Posture.State.Turn;
		FVector& Offset = Posture.State.Offset;
		Turn.X = FMath::Clamp(Turn.X, -static_cast<double>(Limits.MaxSideLean), static_cast<double>(Limits.MaxSideLean));
		Turn.Y = FMath::Clamp(Turn.Y, -static_cast<double>(Limits.MaxBackwardLean), static_cast<double>(Limits.MaxForwardLean));
		Turn.Z = FMath::Clamp(Turn.Z, -static_cast<double>(Limits.MaxTwist), static_cast<double>(Limits.MaxTwist));
		const FVector Horizontal = FVector(Offset.X, Offset.Y, 0.0).GetClampedToMaxSize(Limits.MaxPelvisShift);
		Offset = FVector(Horizontal.X, Horizontal.Y, FMath::Max(Offset.Z, -Limits.MaxPelvisDrop * Model.LegLength));
		Posture.Trunk = PoseModel(Model, Turn, Offset);

		FArm& Arm = Posture.Arm;
		constexpr int32 MaxPasses = 16;
		constexpr int32 FreePasses = 4;
		for (int32 Pass = 0; Pass < MaxPasses; ++Pass)
		{
			const FVector OldWrist = Arm.Wrist;
			Arm.Shoulder = GetShoulder(Model, Posture.Trunk, Arm.Wrist);
			PoseArm(Model, Target, Posture.Trunk.Rotation, Arm);
			if (FVector::DistSquared(OldWrist, Arm.Wrist) < FMath::Square(1.0e-3))
			{
				break;
			}
			if (Pass >= FreePasses)
			{
				Arm.Wrist = (OldWrist + Arm.Wrist) * 0.5;
			}
		}
		Arm.Shoulder = GetShoulder(Model, Posture.Trunk, Arm.Wrist);

		const double Distance = FVector::Dist(Arm.Shoulder, Arm.Wrist);
		const double MaxDistance = Limits.MaxExtension * Model.ArmLength;
		const double MinDistance = Limits.MinExtension * Model.ArmLength;
		bool bLegs = true;
		for (int32 Leg = 0; Leg < 2; ++Leg)
		{
			bLegs &= FVector::Dist(Posture.Trunk.Hips[Leg], Model.Ankles[Leg]) <= Model.MaxLeg[Leg] + CheckTolerance;
		}
		const FVector Local = ToThorax(Posture.Trunk, Arm.Wrist);
		const bool bSector = Model.Shoulder.X - Local.X <= MaxBehind * Model.ArmLength + CheckTolerance
			&& -Model.Side * Local.Y <= Limits.MaxCrossing * Model.ArmLength + CheckTolerance;
		Posture.bTooClose = Distance < MinDistance - CheckTolerance;
		Posture.Shortage = FMath::Max(0.0, Distance - MaxDistance);
		Posture.bReached = bLegs && bSector && !Posture.bTooClose && Distance <= MaxDistance + CheckTolerance;

		// O osso nunca estica: sem alcance, a mão fica no ponto mais próximo a que o braço chega.
		const FVector Axis = (Arm.Wrist - Arm.Shoulder).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
		const double Allowed = FMath::Clamp(Distance, MinDistance, MaxDistance);
		Arm.Wrist = Arm.Shoulder + Axis * Allowed;
		const FVector Bend = Reject(Arm.Elbow - Arm.Shoulder, Axis).GetSafeNormal(UE_SMALL_NUMBER, FVector::ZeroVector);
		Arm.Elbow = PlaceElbow(Arm.Shoulder, Axis, Allowed, Bend.IsZero() ? Reject(-FVector::ZAxisVector, Axis).GetSafeNormal() : Bend, Model.UpperLength, Model.LowerLength);

		// O que o punho ainda excede na postura final também é erro.
		double Residual = 0.0;
		LimitWrist(Limits, Arm.Hand, (Arm.Wrist - Arm.Elbow).GetSafeNormal(), Residual);
		Arm.WristError += Residual > CheckTolerance ? Residual : 0.0;

		Posture.Mass = GetMass(Model, Posture.Trunk, Arm.Shoulder, Arm.Elbow, Arm.Wrist).Center;
		Posture.Balance = GetMargin(Model, Posture.Mass);
		Posture.bInsideBody = IsInsideBody(Model, Posture.Trunk, Target.Location) || IsInsideBody(Model, Posture.Trunk, Arm.Wrist)
			|| IsInsideBody(Model, Posture.Trunk, Arm.Elbow) || IsInsideBody(Model, Posture.Trunk, (Arm.Elbow + Arm.Wrist) * 0.5);
		Posture.bFeasible = Posture.bReached && !Posture.bInsideBody && Arm.WristError <= MaxWristError && Posture.Balance >= Limits.MinBalanceMargin;
	}

	/** Procura e confere. A mão se acomoda ao antebraço encontrado fora da busca, para uma não perseguir o outro. */
	FPosture Evaluate(const FModel& Model, const FTarget& Target, const FVariables& Start, const FSearch& Search = FSearch())
	{
		// Para saber se a postura existe basta a primeira acomodação; as outras só a afinam.
		const int32 FreeFits = Search.bGiveUp ? 1 : 4;
		/** Só enquanto o punho não fecha: girar os dedos muda o antebraço, e as primeiras acomodações podem alternar entre dois lados. */
		constexpr int32 MaxFits = 6;
		constexpr double FitTolerance = 0.01;
		constexpr double SwingTolerance = 0.5;
		FTarget Fitted = Target;
		FPosture Posture = FindPosture(Model, Fitted, Start, Search);
		FinishPosture(Model, Fitted, Posture);
		const bool bFits = !Target.FollowsForearm();
		const double MaxShortage = Search.bGiveUp ? 0.25 * Model.HandLength : Model.HandLength;
		for (int32 Fit = 0; bFits && Fit < (Posture.Arm.WristError > MaxWristError ? MaxFits : FreeFits) && Posture.Shortage < MaxShortage; ++Fit)
		{
			const FQuat Hand = Fitted.Hand;
			const FGrip Grip = Fitted.Grip;
			FitTarget(Model, Fitted, Posture.Trunk.Rotation, Posture.Trunk.Top, Posture.Arm.Shoulder, Fit == 0 ? EGripFit::Choose : EGripFit::Refine);
			if (Hand.AngularDistance(Fitted.Hand) < FitTolerance && FMath::Abs(Grip.Swing - Fitted.Grip.Swing) < SwingTolerance)
			{
				break;
			}
			Posture = FindPosture(Model, Fitted, Posture.State, Search);
			FinishPosture(Model, Fitted, Posture);
		}
		return Posture;
	}

	/** Quanto cada parte usa do que tem, 0..1. */
	double GetEffort(const FModel& Model, const FPosture& Posture)
	{
		const FHMReachLimits& Limits = *Model.Limits;
		const auto GetUse = [](double Value, double Limit) { return FMath::Min(1.0, FMath::Abs(Value) / FMath::Max(Limit, 1.0)); };
		const FVector& Turn = Posture.State.Turn;
		const FVector& Offset = Posture.State.Offset;
		const double Uses[] = {
			GetUse(Turn.X, Limits.MaxSideLean),
			Turn.Y > 0.0 ? GetUse(Turn.Y, Limits.MaxForwardLean) : 0.0,
			GetUse(Turn.Z, Limits.MaxTwist),
			GetUse(Offset.Z, Limits.MaxPelvisDrop * Model.LegLength),
			GetUse(Offset.Size2D(), Limits.MaxPelvisShift) };
		double Sum = 0.0;
		for (const double Use : Uses)
		{
			Sum += FMath::Cube(Use);
		}
		const double Body = FMath::Min(1.0, FMath::Pow(Sum, 1.0 / 3.0));

		const double Extension = FVector::Dist(Posture.Arm.Shoulder, Posture.Arm.Wrist) / Model.ArmLength;
		const double Stretch = FMath::GetRangePct(static_cast<double>(Limits.MinExtension), static_cast<double>(Limits.MaxExtension), Extension);
		const double Raised = Smooth(-0.4, 1.0, (Posture.Arm.Wrist.Z - Posture.Arm.Shoulder.Z) / Model.ArmLength);
		const double ArmUse = 1.0 - (1.0 - FMath::Clamp(Stretch, 0.0, 1.0)) * (1.0 - 0.4 * Raised);
		return FMath::Clamp(1.0 - (1.0 - 0.28 * ArmUse) * (1.0 - Body), 0.0, 1.0);
	}

	void WriteSolution(const FModel& Model, const FPosture& Posture, FHMBodyReachSolution& Solution)
	{
		const FArm& Arm = Posture.Arm;
		Solution.TrunkTurn = Posture.State.Turn;
		Solution.PelvisOffset = Posture.State.Offset;
		Solution.Shoulder = Arm.Shoulder;
		Solution.Elbow = Arm.Elbow;
		Solution.Wrist = Arm.Wrist;
		const FVector Axis = (Arm.Wrist - Arm.Shoulder).GetSafeNormal();
		Solution.ElbowDirection = Reject(Arm.Elbow - Arm.Shoulder, Axis).GetSafeNormal();
		Solution.HandRotation = Arm.Hand;
		Solution.WristError = static_cast<float>(Arm.WristError);
		Solution.Extension = static_cast<float>(FVector::Dist(Arm.Shoulder, Arm.Wrist) / Model.ArmLength);
		Solution.Effort = static_cast<float>(GetEffort(Model, Posture));
		Solution.CenterOfMass = Posture.Mass;
		Solution.BalanceMargin = static_cast<float>(Posture.Balance);
	}

	/** Um só valor que não é número chegaria, pelo centro de massa, à solução inteira. */
	bool IsUsable(const FHMBodyGeometry& Body, int32 ArmIndex)
	{
		const auto IsLength = [](double Value) { return FMath::IsFinite(Value) && Value > UE_KINDA_SMALL_NUMBER; };
		const FHMArmGeometry& Arm = Body.Arms[ArmIndex];
		const FHMArmGeometry& Other = Body.Arms[1 - ArmIndex];
		bool bUsable = Body.bValid && Arm.bValid && IsLength(Arm.UpperLength) && IsLength(Arm.LowerLength)
			&& !Arm.PalmOffset.ContainsNaN() && !Arm.FingertipOffset.ContainsNaN() && !Body.Pelvis.ContainsNaN() && !Body.Head.ContainsNaN()
			&& FMath::IsFinite(Body.HeelLength) && FMath::IsFinite(Body.ToeLength) && FMath::IsFinite(Body.FootWidth);
		for (const FHMArmGeometry* Side : { &Arm, &Other })
		{
			bUsable &= !Side->bValid || (!Side->Clavicle.ContainsNaN() && !Side->Shoulder.ContainsNaN() && !Side->Elbow.ContainsNaN() && !Side->Wrist.ContainsNaN());
		}
		for (const FVector& Joint : Body.Spine)
		{
			bUsable &= !Joint.ContainsNaN();
		}
		for (const FHMLegGeometry& Leg : Body.Legs)
		{
			bUsable &= !Leg.Hip.ContainsNaN() && !Leg.Ankle.ContainsNaN() && IsLength(Leg.UpperLength) && IsLength(Leg.LowerLength)
				&& FMath::IsFinite(Leg.Yaw);
		}
		return bUsable;
	}

	bool IsUsable(const FHMReachLimits& Limits)
	{
		const float Values[] = {
			Limits.ComfortableExtension, Limits.MaxExtension, Limits.MinExtension, Limits.MaxClavicle, Limits.MaxWristFlexion, Limits.MaxWristExtension,
			Limits.MaxWristDeviation, Limits.MaxCrossing, Limits.MaxTwist, Limits.MaxForwardLean, Limits.MaxBackwardLean, Limits.MaxSideLean,
			Limits.MaxPelvisDrop, Limits.MaxPelvisShift, Limits.MinBalanceMargin, Limits.TrunkInfluence, Limits.PelvisInfluence,
			Limits.ClavicleInfluence, Limits.WeightShift,
		};
		bool bFinite = true;
		for (const float Value : Values)
		{
			bFinite &= FMath::IsFinite(Value);
		}
		return bFinite;
	}

	bool IsReusable(const FHMBodyReachSolution* Previous, EHMHand Hand)
	{
		return Previous && Previous->Hand == Hand && Previous->IsReachable() && !Previous->TrunkTurn.ContainsNaN() && !Previous->PelvisOffset.ContainsNaN()
			&& !Previous->Shoulder.ContainsNaN() && !Previous->Wrist.ContainsNaN() && !Previous->ElbowDirection.ContainsNaN() && !Previous->HandRotation.ContainsNaN();
	}

	// --- Reposicionamento ---

	/** Quanto o braço alcança para o lado dele e para o outro, além do que o tronco gira. graus. */
	constexpr double OutwardAngle = 75.0;
	constexpr double InwardAngle = 42.0;

	enum class EPlacement : uint8
	{
		Reachable,
		/** Dentro do corpo em pé, ou colado ao ombro. */
		TooClose,
		/** Atrás: nem com o tronco todo girado o braço chega sem passar por dentro do corpo. */
		Behind
	};

	/** O que já se sabe do alvo antes de procurar uma postura para ele. */
	EPlacement GetPlacement(const FModel& Model, const FVector& Location)
	{
		if (IsInsideBody(Model, PoseModel(Model, FVector::ZeroVector, FVector::ZeroVector), Location)
			|| FVector::Dist(Location, GetRestShoulder(Model)) < Model.Limits->MinExtension * Model.ArmLength)
		{
			return EPlacement::TooClose;
		}
		const FVector FromPelvis = Location - Model.Pelvis;
		const double Outward = FMath::RadiansToDegrees(FMath::Atan2(Model.Side * FromPelvis.Y, FromPelvis.X));
		return Outward > Model.Limits->MaxTwist + OutwardAngle || Outward < -Model.Limits->MaxTwist - InwardAngle ? EPlacement::Behind : EPlacement::Reachable;
	}

	/** Giro até o qual andar em frente basta; além dele o corpo se vira. graus. */
	constexpr double StraightAngle = 35.0;
	constexpr int32 RefineSteps = 5;
	/** Quanto além do mínimo o corpo se reposiciona: na borda exata do alcance, parar um pouco antes já perderia o alvo. graus e cm. */
	constexpr double TurnSlack = 5.0;
	constexpr double StepSlack = 4.0;

	/** O alvo visto depois de o corpo andar Shift e virar Yaw graus para a direita. */
	FHMReachGoal MoveGoal(const FHMReachGoal& Goal, double Yaw, const FVector& Shift)
	{
		const FQuat Turn(FVector::ZAxisVector, FMath::DegreesToRadians(-Yaw));
		FHMReachGoal Moved = Goal;
		Moved.Location = Turn.RotateVector(Goal.Location - Shift);
		Moved.Normal = Turn.RotateVector(Goal.Normal);
		Moved.Fingers = Turn.RotateVector(Goal.Fingers);
		return Moved;
	}

	struct FReposition
	{
		bool bFound = false;
		double Yaw = 0.0;
		/** Na direção horizontal do alvo. Negativo = para trás. */
		double Step = 0.0;
		/** Melhor postura vista, para o motivo quando nada serve. */
		FPosture Closest;
	};

	/** Divide ao meio o intervalo entre onde não alcança e onde alcança. Cada avaliação parte da postura anterior. */
	template <typename FunctionType>
	double Refine(double Unreachable, double Reachable, double Slack, const FVariables& Start, FunctionType&& EvaluateAt)
	{
		const double Comfortable = Reachable;
		FVariables State = Start;
		for (int32 Index = 0; Index < RefineSteps; ++Index)
		{
			const double Middle = 0.5 * (Unreachable + Reachable);
			const FPosture Posture = EvaluateAt(Middle, State);
			if (Posture.bFeasible)
			{
				Reachable = Middle;
				State = Posture.State;
			}
			else
			{
				Unreachable = Middle;
			}
		}
		return FMath::FInterpConstantTo(Reachable, Comfortable, 1.0, Slack);
	}

	/** Menor giro no lugar, ou menor passo em direção ao alvo, que o põe ao alcance. */
	FReposition FindReposition(const FModel& Model, const FHMReachGoal& Goal)
	{
		FReposition Result;
		const FVector Shoulder = GetRestShoulder(Model);
		const double Distance = Goal.Location.Size2D();
		const FVector Direction = Distance > 1.0 ? FVector(Goal.Location.X, Goal.Location.Y, 0.0) / Distance : FVector::XAxisVector;
		// De frente para o alvo é com ele à frente do ombro que alcança, não do nariz.
		const double Offset = FMath::Asin(FMath::Clamp(Shoulder.Y / FMath::Max(Distance, 1.0), -0.6, 0.6));
		const double Facing = FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X) - Offset));
		const double Farthest = Model.ArmLength + Model.HandLength + (Shoulder.Z - Model.Pelvis.Z) + Model.Limits->MaxPelvisShift;

		const auto EvaluateMoved = [&](double Yaw, double Step, const FVariables& Start)
		{
			const FHMReachGoal Moved = MoveGoal(Goal, Yaw, Direction * Step);
			if (GetPlacement(Model, Moved.Location) != EPlacement::Reachable)
			{
				FPosture Posture;
				Posture.State = Start;
				return Posture;
			}
			return Evaluate(Model, MakeTarget(Model, Moved), Start, { .bGiveUp = true });
		};
		const auto TryTurn = [&]()
		{
			const FPosture Posture = EvaluateMoved(Facing, 0.0, FVariables());
			if (Posture.bFeasible)
			{
				Result.bFound = true;
				Result.Yaw = Refine(0.0, Facing, TurnSlack, Posture.State, [&](double Yaw, const FVariables& Start) { return EvaluateMoved(Yaw, 0.0, Start); });
			}
			return Posture.bFeasible;
		};
		const bool bTurn = FMath::Abs(Facing) > StraightAngle;
		if (bTurn && Distance < Farthest && TryTurn())
		{
			return Result;
		}

		// Distâncias a que a mão chega com folga nesta altura, da mais confortável para a mais curta.
		const double Yaw = bTurn ? Facing : 0.0;
		const double Radius = 0.75 * Model.ArmLength + 0.6 * Model.HandLength;
		const double Level = FMath::Sqrt(FMath::Max(0.0, FMath::Square(Radius) - FMath::Square(Goal.Location.Z - Shoulder.Z)));
		const double Near = 0.65 * Model.ArmLength;
		for (const double Wanted : { FMath::Max(Level, 0.85 * Model.ArmLength), Near })
		{
			const double Step = Distance - Wanted;
			const FPosture Posture = EvaluateMoved(Yaw, Step, FVariables());
			if (Posture.bFeasible)
			{
				Result.bFound = true;
				Result.Yaw = Yaw;
				Result.Step = Refine(Step > 0.0 ? FMath::Max(0.0, Distance - Farthest) : 0.0, Step, StepSlack, Posture.State,
					[&](double Middle, const FVariables& Start) { return EvaluateMoved(Yaw, Middle, Start); });
				return Result;
			}
			Result.Closest = Posture;
		}
		if (!bTurn && FMath::Abs(Facing) > 1.0 && Distance < Farthest)
		{
			TryTurn();
		}
		return Result;
	}

	/** Superfície que dá as costas para o ombro. */
	bool IsFacingAway(const FModel& Model, const FHMReachGoal& Goal)
	{
		return (Goal.Normal.GetSafeNormal() | (GetRestShoulder(Model) - Goal.Location).GetSafeNormal()) < 0.0;
	}
}

namespace HumanMotion::Reach
{
	double FSupport::GetMargin(const FVector2D& Point) const
	{
		if (Hull.Num() < 3)
		{
			return 0.0;
		}
		bool bInside = true;
		double Nearest = UE_DOUBLE_BIG_NUMBER;
		for (int32 Index = 0; Index < Hull.Num(); ++Index)
		{
			const FVector2D& From = Hull[Index];
			const FVector2D& To = Hull[(Index + 1) % Hull.Num()];
			bInside &= ((To - From) ^ (Point - From)) >= 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::DistSquared(Point, FMath::ClosestPointOnSegment2D(Point, From, To)));
		}
		return bInside ? FMath::Sqrt(Nearest) : -FMath::Sqrt(Nearest);
	}

	FSupport MakeSupport(const FHMBodyGeometry& Body)
	{
		TArray<FVector2D, TInlineAllocator<8>> Points;
		for (const FHMLegGeometry& Leg : Body.Legs)
		{
			const FVector2D Forward(FRotator(0.0, Leg.Yaw, 0.0).Vector());
			const FVector2D Right(-Forward.Y, Forward.X);
			for (const double X : { -static_cast<double>(Body.HeelLength), static_cast<double>(Body.ToeLength) })
			{
				for (const double Y : { -0.5 * Body.FootWidth, 0.5 * Body.FootWidth })
				{
					Points.Add(FVector2D(Leg.Ankle) + Forward * X + Right * Y);
				}
			}
		}
		Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });

		// Cadeia monótona: a metade de baixo na ida e a de cima na volta, em sentido anti-horário no plano X-Y.
		FSupport Support;
		TArray<FVector2D, TInlineAllocator<12>>& Hull = Support.Hull;
		const auto AddPoint = [&Hull](const FVector2D& Point, int32 Start)
		{
			while (Hull.Num() >= Start + 2 && ((Hull.Last() - Hull.Last(1)) ^ (Point - Hull.Last())) <= UE_KINDA_SMALL_NUMBER)
			{
				Hull.Pop(EAllowShrinking::No);
			}
			Hull.Add(Point);
		};
		for (const FVector2D& Point : Points)
		{
			AddPoint(Point, 0);
		}
		const int32 Upper = Hull.Num() - 1;
		for (int32 Index = Points.Num() - 2; Index >= 0; --Index)
		{
			AddPoint(Points[Index], Upper);
		}
		Hull.Pop(EAllowShrinking::No);
		return Support;
	}

	FHMBodyGeometry PoseTrunk(const FHMBodyGeometry& Body, const FVector& TrunkTurn, const FVector& PelvisOffset)
	{
		const BodyMechanics::FBodyFrame& Axes = ReachSolverPrivate::GetAxes();
		const int32 NumSpine = Body.Spine.Num();
		FHMBodyGeometry Posed = Body;
		Posed.Pelvis = Body.Pelvis + PelvisOffset;
		FQuat Rotation = Axes.MakeTurn(TrunkTurn * BodyMechanics::GetTrunkShare(0, NumSpine));
		for (int32 Leg = 0; Leg < 2; ++Leg)
		{
			Posed.Legs[Leg].Hip = Posed.Pelvis + Rotation.RotateVector(Body.Legs[Leg].Hip - Body.Pelvis);
		}
		FVector OldJoint = Body.Pelvis;
		FVector NewJoint = Posed.Pelvis;
		for (int32 Index = 0; Index < NumSpine; ++Index)
		{
			NewJoint += Rotation.RotateVector(Body.Spine[Index] - OldJoint);
			OldJoint = Body.Spine[Index];
			Posed.Spine[Index] = NewJoint;
			Rotation = Axes.MakeTurn(TrunkTurn * BodyMechanics::GetTrunkShare(Index + 1, NumSpine)) * Rotation;
		}
		const auto Carry = [&](FVector& Point) { Point = NewJoint + Rotation.RotateVector(Point - OldJoint); };
		Carry(Posed.Neck);
		Carry(Posed.Head);
		for (FHMArmGeometry& Arm : Posed.Arms)
		{
			Carry(Arm.Clavicle);
			Carry(Arm.Shoulder);
			Carry(Arm.Elbow);
			Carry(Arm.Wrist);
		}
		return Posed;
	}

	FVector EstimateCenterOfMass(const FHMBodyGeometry& Body)
	{
		using namespace HumanMotion::ReachSolverPrivate;

		FVector Moment = Body.Head * HeadMass + (Body.Legs[0].Hip + Body.Legs[1].Hip + Body.Arms[0].Shoulder + Body.Arms[1].Shoulder) * CornerMass;
		for (const FHMArmGeometry& Arm : Body.Arms)
		{
			Moment += GetArmMoment(Arm.Shoulder, Arm.Elbow, Arm.Wrist);
		}
		for (const FHMLegGeometry& Leg : Body.Legs)
		{
			Moment += GetLegMoment(Leg.Hip, GetKnee(Leg.Hip, Leg.Ankle, Leg.UpperLength, Leg.LowerLength), Leg.Ankle, GetFootMassOffset(Body));
		}
		return Moment;
	}

	FHMBodyReachSolution Solve(const FHMBodyGeometry& Body, const FHMReachGoal& Goal, EHMHand Hand, const FQuery& Query)
	{
		using namespace HumanMotion::ReachSolverPrivate;

		FHMBodyReachSolution Solution;
		Solution.Hand = Hand;
		if (!ensure(Query.Limits) || Hand == EHMHand::None || !IsUsable(*Query.Limits) || !IsUsable(Body, Hand == EHMHand::Left ? 0 : 1)
			|| Goal.Location.ContainsNaN() || Goal.Normal.ContainsNaN() || Goal.Fingers.ContainsNaN())
		{
			return Solution;
		}

		const FHMReachLimits& Limits = *Query.Limits;
		const FModel Model = MakeModel(Body, Limits, Hand);
		const FHMBodyReachSolution* const Previous = IsReusable(Query.Previous, Hand) ? Query.Previous : nullptr;
		const FTarget Target = MakeTarget(Model, Goal, Previous);
		FVariables Start;
		if (Previous)
		{
			Start.Turn = Previous->TrunkTurn;
			Start.Offset = Previous->PelvisOffset;
		}
		const EPlacement Placement = GetPlacement(Model, Goal.Location);
		FPosture Posture;
		if (Placement == EPlacement::Reachable)
		{
			Posture = Evaluate(Model, Target, Start);
		}
		else
		{
			// Não há postura a procurar: o corpo fica como está e só o braço aponta para o alvo.
			Posture = MakePosture(Model, Target, FVariables());
			FinishPosture(Model, Target, Posture);
		}
		WriteSolution(Model, Posture, Solution);
		if (Posture.bFeasible && Placement == EPlacement::Reachable)
		{
			const double Trunk = Solution.TrunkTurn.Size();
			const double Pelvis = Solution.PelvisOffset.Size();
			Solution.Class = Trunk <= DirectTrunk && Pelvis <= DirectPelvis ? EHMReachClass::DirectReach
				: Pelvis <= UpperBodyPelvis ? EHMReachClass::UpperBodyReach
				: EHMReachClass::FullBodyReach;
			Solution.Reason = EHMReachReason::None;
			return Solution;
		}

		const bool bWrist = Placement == EPlacement::Reachable && Posture.bReached && !Posture.bInsideBody && Posture.Arm.WristError > MaxWristError;
		if (!Query.bFindReposition)
		{
			const bool bClose = Placement == EPlacement::TooClose || (Placement == EPlacement::Reachable && (Posture.bInsideBody || Posture.bTooClose));
			Solution.Class = EHMReachClass::OutOfReach;
			Solution.Reason = bClose ? EHMReachReason::TooClose
				: Placement == EPlacement::Behind ? EHMReachReason::BehindBody
				: !bWrist ? EHMReachReason::TooFar
				: IsFacingAway(Model, Goal) ? EHMReachReason::WrongSide : EHMReachReason::WristLimit;
			return Solution;
		}
		const FReposition Reposition = FindReposition(Model, Goal);
		if (Reposition.bFound)
		{
			Solution.TurnNeeded = static_cast<float>(Reposition.Yaw);
			Solution.StepNeeded = static_cast<float>(FMath::Abs(Reposition.Step));
			Solution.Class = Reposition.Step == 0.0 ? EHMReachClass::RequiresTurn
				: Solution.StepNeeded <= Query.StepDistance ? EHMReachClass::RequiresStep
				: EHMReachClass::RequiresApproach;
			if (Placement == EPlacement::TooClose || (Placement == EPlacement::Reachable && (Posture.bInsideBody || Posture.bTooClose)))
			{
				Solution.Reason = EHMReachReason::TooClose;
			}
			else if (bWrist)
			{
				Solution.Reason = IsFacingAway(Model, Goal) ? EHMReachReason::WrongSide : EHMReachReason::WristLimit;
			}
			else if (Reposition.Yaw != 0.0)
			{
				Solution.Reason = EHMReachReason::BehindBody;
			}
			else
			{
				// Só é falta de equilíbrio se, sem essa exigência, a mão chegaria.
				const bool bUnbalanced = Posture.Balance < Limits.MinBalanceMargin + 0.5 && Evaluate(Model, Target, Posture.State, { .bBalance = false }).bReached;
				Solution.Reason = bUnbalanced ? EHMReachReason::Unbalanced : EHMReachReason::TooFar;
			}
			return Solution;
		}

		Solution.Class = EHMReachClass::OutOfReach;
		const FPosture& Closest = Reposition.Closest;
		if (Closest.bReached && !Closest.bInsideBody && Closest.Arm.WristError > MaxWristError)
		{
			Solution.Reason = IsFacingAway(Model, Goal) ? EHMReachReason::WrongSide : EHMReachReason::WristLimit;
		}
		else
		{
			Solution.Reason = Goal.Location.Z > Model.ShoulderHeight ? EHMReachReason::TooHigh : EHMReachReason::TooLow;
		}
		return Solution;
	}

	FHMBodyReachSolution SolveHands(const FHMBodyGeometry& Body, const FHMReachGoal& Goal, const FHandChoice& Choice, const FQuery& Query, FHMBodyReachSolution* OutOther)
	{
		if (OutOther)
		{
			*OutOther = FHMBodyReachSolution();
		}
		const auto GetCost = [&](const FHMBodyReachSolution& Solution)
		{
			const EHMHand Preferred = Choice.Rule == EHMHandRule::PreferLeft ? EHMHand::Left : Choice.Rule == EHMHandRule::PreferRight ? EHMHand::Right : EHMHand::None;
			const double Side = Solution.Hand == EHMHand::Left ? -1.0 : 1.0;
			double Cost = Solution.Effort;
			if (!Solution.IsReachable())
			{
				// Qualquer mão que alcança do lugar ganha da que não alcança; entre as que não alcançam, a que exige mover menos o corpo.
				Cost = 1.0 + static_cast<double>(Solution.Class) + FMath::Abs(Solution.TurnNeeded) / 180.0 + Solution.StepNeeded / 1000.0;
			}
			Cost += ReachSolverPrivate::CrossingWeight * FMath::Max(0.0, -Side * (Solution.Wrist.Y - Body.Pelvis.Y)) / FMath::Max(Body.GetArm(Solution.Hand).GetLength(), 1.0f);
			Cost -= Solution.Hand == Choice.Dominant ? Choice.Bias : 0.0;
			// A preferência do alvo vale mais que a mão dominante: vem de quem o colocou lá.
			Cost -= Solution.Hand == Preferred ? 2.0 * Choice.Bias : 0.0;
			return Cost;
		};

		FHMBodyReachSolution Best;
		double BestCost = UE_DOUBLE_BIG_NUMBER;
		bool bAnyBusy = false;
		for (const EHMHand Hand : { EHMHand::Right, EHMHand::Left })
		{
			if (!IsHandAllowed(Choice.Rule, Hand) || !Body.GetArm(Hand).bValid)
			{
				continue;
			}
			if (Hand == EHMHand::Left ? Choice.bLeftBusy : Choice.bRightBusy)
			{
				bAnyBusy = true;
				continue;
			}
			const FHMBodyReachSolution Solution = Solve(Body, Goal, Hand, Query);
			const double Cost = GetCost(Solution);
			if (Cost < BestCost)
			{
				if (OutOther && Best.Hand != EHMHand::None)
				{
					*OutOther = Best;
				}
				Best = Solution;
				BestCost = Cost;
			}
			else if (OutOther)
			{
				*OutOther = Solution;
			}
		}
		if (Best.Hand == EHMHand::None)
		{
			Best.Class = EHMReachClass::OutOfReach;
			Best.Reason = bAnyBusy ? EHMReachReason::HandBusy : EHMReachReason::HandNotAllowed;
		}
		return Best;
	}

	FHMBodyGeometry Transform(const FHMBodyGeometry& Body, const FTransform& InTransform)
	{
		const double Scale = InTransform.GetMaximumAxisScale();
		const float FloatScale = static_cast<float>(Scale);
		FHMBodyGeometry Result = Body;
		const auto Apply = [&InTransform](FVector& Point) { Point = InTransform.TransformPosition(Point); };
		Result.Height *= FloatScale;
		Result.HeelLength *= FloatScale;
		Result.ToeLength *= FloatScale;
		Result.FootWidth *= FloatScale;
		Apply(Result.Pelvis);
		Apply(Result.Neck);
		Apply(Result.Head);
		for (FVector& Joint : Result.Spine)
		{
			Apply(Joint);
		}
		for (FHMArmGeometry& Arm : Result.Arms)
		{
			Apply(Arm.Clavicle);
			Apply(Arm.Shoulder);
			Apply(Arm.Elbow);
			Apply(Arm.Wrist);
			Arm.UpperLength *= FloatScale;
			Arm.LowerLength *= FloatScale;
			// No referencial da mão: só o tamanho muda.
			Arm.PalmOffset *= Scale;
			Arm.FingertipOffset *= Scale;
		}
		for (FHMLegGeometry& Leg : Result.Legs)
		{
			Apply(Leg.Hip);
			Apply(Leg.Ankle);
			Leg.Yaw = static_cast<float>(InTransform.TransformVectorNoScale(FRotator(0.0, Leg.Yaw, 0.0).Vector()).Rotation().Yaw);
			Leg.UpperLength *= FloatScale;
			Leg.LowerLength *= FloatScale;
		}
		return Result;
	}

	FHMReachGoal Transform(const FHMReachGoal& Goal, const FTransform& InTransform)
	{
		FHMReachGoal Result = Goal;
		Result.Location = InTransform.TransformPosition(Goal.Location);
		Result.Normal = InTransform.TransformVectorNoScale(Goal.Normal);
		Result.Fingers = InTransform.TransformVectorNoScale(Goal.Fingers);
		return Result;
	}
}
