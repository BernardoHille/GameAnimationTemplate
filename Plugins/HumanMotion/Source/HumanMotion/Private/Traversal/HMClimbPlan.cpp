// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Traversal/HMClimbPlan.h"

namespace HumanMotion::ClimbPlanPrivate
{
	/** Vão entre apoios de mão a partir do qual a palma se apoia na parede. cm. */
	constexpr double WideGap = 60.0;
	/** Afastamento de um pé e de uma mão ao trocar de degrau, para passar por fora dele. cm. */
	constexpr double FootClearance = 13.0;
	constexpr double HandClearance = 9.0;
	/** Folga da sola sobre a mureta ao passar por ela. cm. */
	constexpr double EdgeClearance = 20.0;

	struct FHold
	{
		FVector Location = FVector::ZeroVector;
		EHMClimbHold Kind = EHMClimbHold::Bar;
	};

	double MinimumJerk(double Alpha)
	{
		const double T = FMath::Clamp(Alpha, 0.0, 1.0);
		return T * T * T * (T * (T * 6.0 - 15.0) + 10.0);
	}

	/** De cima para baixo. Onde o vão é largo demais, a parede completa. */
	TArray<FHold> GetHolds(const FHMLadderShape& Shape)
	{
		TArray<FHold> Holds;
		if (Shape.bEdge)
		{
			Holds.Add({ FVector(0.5 * (Shape.EdgeOuter + Shape.EdgeInner), 0.0, Shape.EdgeTop), EHMClimbHold::Edge });
		}
		for (const FVector& Rung : Shape.Rungs)
		{
			if (!Holds.IsEmpty())
			{
				const double Top = Holds.Last().Location.Z;
				const double Gap = Top - Rung.Z;
				const int32 NumBetween = Gap > WideGap ? FMath::FloorToInt32(Gap / WideGap) : 0;
				for (int32 Index = 1; Index <= NumBetween; ++Index)
				{
					Holds.Add({ FVector(Shape.WallX, 0.0, Top - Gap * Index / (NumBetween + 1)), EHMClimbHold::Wall });
				}
			}
			Holds.Add({ Rung, EHMClimbHold::Bar });
		}
		return Holds;
	}

	FQuat MakeRotation(const FVector& X, const FVector& Z) { return FRotationMatrix::MakeFromXZ(X, Z).ToQuat(); }

	FHMClimbLimb GrabHold(const FHold& Hold, double Side, double Offset, const FHMLadderShape& Shape, const FVector& Facing)
	{
		FHMClimbLimb Hand;
		Hand.bHeld = true;
		Hand.Location = Hold.Location + FVector::YAxisVector * (Side * Offset);
		switch (Hold.Kind)
		{
		case EHMClimbHold::Bar:
		{
			// Dedos por cima da barra, palma para a parede.
			const FVector Palm = FVector(-0.94, 0.0, -0.34).GetSafeNormal();
			Hand.Rotation = MakeRotation(FVector(-0.34, 0.0, 0.94), Palm);
			Hand.Location -= Palm * Shape.RungRadius;
			Hand.Grip = 1.0;
			break;
		}
		case EHMClimbHold::Edge:
			Hand.Rotation = MakeRotation(Facing, -FVector::UpVector);
			Hand.Grip = 0.3;
			break;
		case EHMClimbHold::Wall:
			Hand.Rotation = MakeRotation(FVector::UpVector, -FVector::XAxisVector);
			Hand.Grip = 0.0;
			break;
		}
		Hand.Arc = FVector::XAxisVector * HandClearance;
		return Hand;
	}

	FHMClimbLimb PlaceFoot(const FVector& Sole, const FVector& Toes, bool bHeld = true)
	{
		FHMClimbLimb Foot;
		Foot.bHeld = bHeld;
		Foot.Location = Sole;
		Foot.Rotation = MakeRotation(Toes, FVector::UpVector);
		Foot.Arc = FVector::XAxisVector * FootClearance;
		return Foot;
	}
}

double FHMLadderShape::GetSpacing() const
{
	return Rungs.Num() > 1 ? (Rungs[0].Z - Rungs.Last().Z) / (Rungs.Num() - 1) : 30.0;
}

FVector HumanMotion::Climb::GetBottomStand(const FHMLadderShape& Shape, const FHMClimberBody& Body)
{
	return FVector(Shape.Rungs.IsEmpty() ? Body.BodyDistance : Shape.Rungs.Last().X + Body.BodyDistance, 0.0, Shape.BottomFloor);
}

TArray<FHMClimbPose> HumanMotion::Climb::MakePlan(const FHMLadderShape& Shape, const FHMClimberBody& Body)
{
	using namespace HumanMotion::ClimbPlanPrivate;

	TArray<FHMClimbPose> Plan;
	if (!Shape.IsValid())
	{
		return Plan;
	}
	const TArray<FHold> Holds = GetHolds(Shape);
	const int32 NumRungs = Shape.Rungs.Num();
	const FVector ToWall = -FVector::XAxisVector;

	const auto GetPelvisHeight = [&](int32 Lower) { return Shape.Rungs[FMath::Clamp(Lower, 0, NumRungs - 1)].Z + Body.LegReach; };
	const auto FindHold = [&](int32 Lower) -> const FHold&
	{
		const double Wanted = GetPelvisHeight(Lower) + Body.HandHeight;
		// A mão fica onde está no degrau seguinte: precisa continuar ao alcance quando o corpo já desceu mais um.
		const double Highest = GetPelvisHeight(Lower + 1) + Body.MaxHandHeight;
		const FHold* Best = nullptr;
		for (const FHold& Hold : Holds)
		{
			if (Hold.Location.Z <= Highest && (!Best || FMath::Abs(Hold.Location.Z - Wanted) <= FMath::Abs(Best->Location.Z - Wanted) + 0.5))
			{
				Best = &Hold;
			}
		}
		return Best ? *Best : Holds.Last();
	};
	// Lower é o degrau do pé mais baixo. O direito fica nos ímpares; com ele anda a mão esquerda.
	const auto MakeRungPose = [&](int32 Lower)
	{
		const bool bRightLower = Lower % 2 != 0;
		const auto OnRung = [&](int32 Index, double Side)
		{
			// A ponta do pé passa um pouco do degrau, e o calcanhar cede.
			return PlaceFoot(Shape.Rungs[Index] + FVector(1.0, Side * Body.FootSide, Shape.RungRadius), FVector(-1.0, 0.0, 0.10).GetSafeNormal());
		};
		FHMClimbPose Pose;
		Pose.bRest = true;
		Pose.Duration = 0.60;
		Pose.Yaw = 180.0;
		Pose.Pitch = 6.0;
		// Olhando para a parede, a esquerda é +Y.
		Pose.Pelvis = FVector(Shape.Rungs[Lower].X + Body.BodyDistance, bRightLower ? -2.0 : 2.0, GetPelvisHeight(Lower));
		Pose.Get(EHMClimbLimb::LeftFoot) = OnRung(bRightLower ? Lower - 1 : Lower, 1.0);
		Pose.Get(EHMClimbLimb::RightFoot) = OnRung(bRightLower ? Lower : Lower - 1, -1.0);
		Pose.Get(EHMClimbLimb::LeftHand) = GrabHold(FindHold(bRightLower ? Lower : Lower - 1), 1.0, Body.HandSide, Shape, ToWall);
		Pose.Get(EHMClimbLimb::RightHand) = GrabHold(FindHold(bRightLower ? Lower - 1 : Lower), -1.0, Body.HandSide, Shape, ToWall);
		if (FindHold(Lower).Kind == EHMClimbHold::Wall || FindHold(Lower - 1).Kind == EHMClimbHold::Wall)
		{
			// Sem barra para puxar, o corpo se chega à parede: ela fica atrás dos degraus, e o braço não a alcança de longe.
			Pose.Pelvis.X -= 4.0;
			Pose.Pitch = 17.0;
		}
		// O pé acha o apoio primeiro; a mão troca quando o peso já está nele.
		for (const EHMClimbLimb Foot : { EHMClimbLimb::LeftFoot, EHMClimbLimb::RightFoot })
		{
			Pose.Get(Foot).Begin = 0.05;
			Pose.Get(Foot).End = 0.72;
		}
		for (const EHMClimbLimb Hand : { EHMClimbLimb::LeftHand, EHMClimbLimb::RightHand })
		{
			Pose.Get(Hand).Begin = 0.38;
			Pose.Get(Hand).End = 0.96;
		}
		return Pose;
	};

	const FHMClimbPose First = MakeRungPose(1);
	{
		// Em pé, de lado para a escada: a mureta corre para a frente do corpo.
		const FVector Forward = FVector::YAxisVector;
		const double Ground = Shape.TopStand.Z;
		const double Top = Shape.bEdge ? Shape.EdgeTop : Ground;
		const double Middle = Shape.bEdge ? 0.5 * (Shape.EdgeOuter + Shape.EdgeInner) : Shape.WallX;
		const FHold Rim = { FVector(Middle, 0.0, Top), EHMClimbHold::Edge };

		FHMClimbPose Stand;
		Stand.Pelvis = Shape.TopStand + FVector::UpVector * Body.PelvisHeight;
		Stand.Yaw = 90.0;
		Stand.Get(EHMClimbLimb::LeftFoot) = PlaceFoot(Shape.TopStand + FVector(Body.FootSide, 6.0, 0.0), Forward);
		Stand.Get(EHMClimbLimb::RightFoot) = PlaceFoot(Shape.TopStand + FVector(-Body.FootSide, 2.0, 0.0), Forward);
		for (const double Side : { 1.0, -1.0 })
		{
			FHMClimbLimb& Hand = Stand.Get(Side > 0.0 ? EHMClimbLimb::LeftHand : EHMClimbLimb::RightHand);
			Hand.Location = Stand.Pelvis + FVector(Side * 27.0, 6.0, -7.0);
			Hand.Rotation = MakeRotation(FVector(0.0, 0.2, -1.0).GetSafeNormal(), FVector(-Side, 0.0, 0.0));
		}
		Stand.Duration = 0.6;
		Plan.Add(Stand);

		// Abaixa-se e põe a mão da frente na mureta; a outra só chega nela com o corpo já por cima.
		FHMClimbPose Crouch = Stand;
		Crouch.Pelvis = FVector(FMath::Lerp(Shape.TopStand.X, Middle, 0.30), -8.0, FMath::Min(Ground + 64.0, Top + 34.0));
		Crouch.Pitch = 64.0;
		Crouch.Get(EHMClimbLimb::LeftHand) = GrabHold(Rim, 1.0, 36.0, Shape, Forward);
		Crouch.Get(EHMClimbLimb::LeftHand).Arc = FVector::UpVector * 10.0;
		Crouch.Get(EHMClimbLimb::LeftHand).Begin = 0.15;
		Crouch.Get(EHMClimbLimb::RightHand).Location = Crouch.Pelvis + FVector(-24.0, 34.0, 2.0);
		Crouch.Get(EHMClimbLimb::RightHand).Rotation = MakeRotation(FVector(0.2, 0.8, -0.55).GetSafeNormal(), -FVector::UpVector);
		Crouch.Duration = 0.85;
		Plan.Add(Crouch);

		// A perna de dentro passa por cima, com o peso nas mãos.
		FHMClimbPose Straddle = Crouch;
		Straddle.Pelvis = FVector(Middle + 1.0, -10.0, Top + 19.0);
		Straddle.Pitch = 60.0;
		Straddle.Get(EHMClimbLimb::RightHand) = GrabHold(Rim, 1.0, 17.0, Shape, Forward);
		Straddle.Get(EHMClimbLimb::RightHand).Arc = FVector::UpVector * 8.0;
		Straddle.Get(EHMClimbLimb::RightHand).Begin = 0.1;
		FHMClimbLimb& Leading = Straddle.Get(EHMClimbLimb::LeftFoot);
		Leading = PlaceFoot(FVector(Shape.EdgeInner + 17.0, 4.0, Top - 46.0), FVector(-0.5, 0.85, -0.25).GetSafeNormal(), false);
		Leading.Arc = FVector::UpVector * FMath::Max(10.0, Top + EdgeClearance - 0.5 * (Ground + Leading.Location.Z));
		Straddle.Duration = 0.85;
		Plan.Add(Straddle);

		// O pé acha o primeiro degrau, o corpo gira para a parede e a outra perna passa encolhida.
		FHMClimbPose Swing = Straddle;
		Swing.Pelvis = FVector(26.0, -4.0, FMath::Min(Top + 4.0, Shape.Rungs[0].Z + 88.0));
		Swing.Yaw = 140.0;
		Swing.Pitch = 34.0;
		Swing.Get(EHMClimbLimb::LeftFoot) = First.Get(EHMClimbLimb::LeftFoot);
		Swing.Get(EHMClimbLimb::LeftFoot).Begin = 0.0;
		Swing.Get(EHMClimbLimb::LeftFoot).End = 0.6;
		FHMClimbLimb& Trailing = Swing.Get(EHMClimbLimb::RightFoot);
		Trailing = PlaceFoot(FVector(Shape.EdgeInner + 22.0, -14.0, Top - 28.0), FVector(-0.75, 0.6, -0.1).GetSafeNormal(), false);
		Trailing.Begin = 0.25;
		Trailing.Arc = FVector::UpVector * FMath::Max(10.0, Top + EdgeClearance - 0.5 * (Ground + Trailing.Location.Z));
		Swing.Duration = 0.95;
		Plan.Add(Swing);

		// De frente para os degraus: o segundo pé desce, a mão direita vem para o lado dela, e depois a esquerda (na primeira pose da escada).
		FHMClimbPose Turned = First;
		Turned.bRest = false;
		Turned.Pitch = 14.0;
		Turned.Pelvis.Z = FMath::Lerp(First.Pelvis.Z, Swing.Pelvis.Z, 0.25);
		Turned.Get(EHMClimbLimb::LeftHand) = Swing.Get(EHMClimbLimb::LeftHand);
		Turned.Get(EHMClimbLimb::RightHand) = GrabHold(Rim, -1.0, Body.HandSide, Shape, ToWall);
		Turned.Get(EHMClimbLimb::RightHand).Arc = FVector::UpVector * 8.0;
		Turned.Get(EHMClimbLimb::RightHand).Begin = 0.45;
		Turned.Get(EHMClimbLimb::RightFoot).Begin = 0.0;
		Turned.Get(EHMClimbLimb::RightFoot).End = 0.9;
		Turned.Duration = 0.85;
		Plan.Add(Turned);
	}

	for (int32 Lower = 1; Lower < NumRungs; ++Lower)
	{
		Plan.Add(MakeRungPose(Lower));
		if (Lower == 1)
		{
			Plan.Last().Duration = 0.45;
			Plan.Last().Get(EHMClimbLimb::LeftHand).Begin = 0.0;
			Plan.Last().Get(EHMClimbLimb::LeftHand).Arc = FVector::UpVector * 8.0;
		}
	}

	// Um pé no piso, depois o outro; as mãos largam quando o corpo já está em pé.
	{
		const FHMClimbPose Last = Plan.Last();
		const FVector Floor = GetBottomStand(Shape, Body);
		const bool bRightFirst = NumRungs % 2 != 0;
		const auto OnFloor = [&](double Side) { return PlaceFoot(Floor + FVector(-13.0, Side * Body.FootSide, 0.0), ToWall); };

		FHMClimbPose Touch = Last;
		Touch.bRest = false;
		Touch.Pelvis.Z = FMath::Min(Last.Pelvis.Z, Floor.Z + Body.PelvisHeight - 5.0);
		Touch.Pitch = 5.0;
		Touch.Get(bRightFirst ? EHMClimbLimb::RightFoot : EHMClimbLimb::LeftFoot) = OnFloor(bRightFirst ? -1.0 : 1.0);
		Touch.Duration = 0.55;
		Plan.Add(Touch);

		FHMClimbPose Stand = Touch;
		Stand.Pelvis = Floor + FVector::UpVector * (Body.PelvisHeight - 1.0);
		Stand.Pitch = 2.0;
		Stand.Get(bRightFirst ? EHMClimbLimb::LeftFoot : EHMClimbLimb::RightFoot) = OnFloor(bRightFirst ? 1.0 : -1.0);
		Stand.Duration = 0.5;
		Plan.Add(Stand);
	}
	return Plan;
}

FHMClimbPose HumanMotion::Climb::Blend(const FHMClimbPose& From, const FHMClimbPose& To, double Alpha, bool bForward)
{
	using namespace HumanMotion::ClimbPlanPrivate;

	const double T = FMath::Clamp(Alpha, 0.0, 1.0);
	// Entre degraus o corpo não chega a parar: metade do caminho é a velocidade constante.
	const bool bFlowing = From.bRest && To.bRest;
	const double Body = bFlowing ? FMath::Lerp(T, FMath::SmoothStep(0.0, 1.0, T), 0.5) : FMath::SmoothStep(0.0, 1.0, T);
	FHMClimbPose Pose = To;
	Pose.Pelvis = FMath::Lerp(From.Pelvis, To.Pelvis, Body);
	Pose.Yaw = FMath::Lerp(From.Yaw, To.Yaw, Body);
	Pose.Pitch = FMath::Lerp(From.Pitch, To.Pitch, Body);
	// Quem descreve como o membro se move é a pose de baixo. Subindo, o mesmo trecho é percorrido ao contrário.
	const FHMClimbPose& Way = bForward ? To : From;
	for (int32 Index = 0; Index < static_cast<int32>(EHMClimbLimb::Count); ++Index)
	{
		const FHMClimbLimb& A = From.Limbs[Index];
		const FHMClimbLimb& B = To.Limbs[Index];
		const FHMClimbLimb& Path = Way.Limbs[Index];
		FHMClimbLimb& Limb = Pose.Limbs[Index];
		const bool bMoves = !A.Location.Equals(B.Location, 0.5) || !A.Rotation.Equals(B.Rotation, 0.01);
		if (!bMoves)
		{
			Limb.bHeld = A.bHeld && B.bHeld;
			continue;
		}
		const double Begin = bForward ? Path.Begin : 1.0 - Path.End;
		const double End = bForward ? Path.End : 1.0 - Path.Begin;
		const double S = MinimumJerk((T - Begin) / FMath::Max(End - Begin, 0.05));
		Limb.Location = FMath::Lerp(A.Location, B.Location, S) + Path.Arc * (4.0 * S * (1.0 - S));
		Limb.Rotation = FQuat::Slerp(A.Rotation, B.Rotation, S);
		// Abre antes de sair e só fecha ao chegar.
		Limb.Grip = S < 0.5 ? A.Grip * FMath::Max(0.0, 1.0 - S * 8.0) : B.Grip * FMath::Max(0.0, 1.0 - (1.0 - S) * 6.0);
		Limb.bHeld = S <= 0.0 ? A.bHeld : S >= 1.0 && B.bHeld;
	}
	return Pose;
}
