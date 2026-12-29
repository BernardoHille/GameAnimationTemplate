// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Traversal/HMObstacle.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"

FHMObstacle HumanMotion::Traversal::Measure(const UWorld& World, const AActor* Self, const FVector& Feet, const FVector& Facing, double Radius, double HalfHeight,
	const FHMObstacleLimits& Limits)
{
	// Altura entre dois raios de busca da face, e passo ao procurar a borda de lá. cm.
	constexpr double RowStep = 6.0;
	constexpr double DepthStep = 4.0;
	// Quanto o topo pode variar e ainda ser o mesmo topo: uma aba, uma bandeja de porções rasa.
	constexpr double TopRoughness = 7.0;
	constexpr double MinTopNormal = 0.85;

	FHMObstacle Out;
	const FVector Up = FVector::UpVector;
	const FVector Ahead = Facing.GetSafeNormal2D();
	if (Ahead.IsZero())
	{
		return Out;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(HMObstacle), false, Self);
	const auto Trace = [&](const FVector& Start, const FVector& End, FHitResult& Hit) { return World.LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, Query); };
	const auto Refuse = [&Out](EHMTraversalRefusal Why, const FHitResult* Hit = nullptr)
	{
		Out.Refusal = Why;
		Out.Blocker = Hit ? Hit->GetActor() : nullptr;
		return Out;
	};

	// A face: a primeira superfície em pé, de baixo para cima. As fileiras seguintes dizem onde ela termina.
	const double Range = Radius + Limits.Reach;
	FHitResult Face;
	bool bFace = false;
	double Open = -1.0;
	for (double Row = 25.0; Row <= Limits.MaxHeight + 12.0; Row += RowStep)
	{
		FHitResult Hit;
		const FVector Start = Feet + Up * Row;
		const double Length = bFace ? (Face.ImpactPoint - Feet).Size2D() + 14.0 : Range;
		const bool bHit = Trace(Start, Start + Ahead * Length, Hit) && FMath::Abs(Hit.ImpactNormal.Z) < 0.5;
		if (!bFace && bHit)
		{
			Face = Hit;
			bFace = true;
		}
		else if (bFace && !bHit)
		{
			Open = Row;
			break;
		}
		else if (bFace && bHit && Hit.Distance < Face.Distance)
		{
			Face = Hit;
		}
	}
	if (!bFace)
	{
		return Out;
	}
	const FVector Normal = Face.ImpactNormal.GetSafeNormal2D();
	if (Normal.IsZero() || (-Normal | Ahead) < FMath::Cos(FMath::DegreesToRadians(Limits.MaxAngle)))
	{
		return Out;
	}
	if (Open < 0.0)
	{
		return Refuse(EHMTraversalRefusal::TooHigh, &Face);
	}
	Out.Direction = -Normal;
	Out.Distance = static_cast<float>(FMath::Max(0.0, FMath::Abs((Face.ImpactPoint - Feet) | Normal) - Radius));

	// O topo, medido de cima por onde o corpo vai passar.
	const FVector FacePoint = FVector(Face.ImpactPoint.X, Face.ImpactPoint.Y, Feet.Z);
	FHitResult Top;
	const FVector Over = FacePoint + Out.Direction * 7.0;
	if (!Trace(Over + Up * (Open + 2.0), Over + Up * 10.0, Top) || Top.bStartPenetrating)
	{
		return Refuse(EHMTraversalRefusal::BadTop, &Top);
	}
	Out.Height = static_cast<float>(Top.ImpactPoint.Z - Feet.Z);
	Out.FrontLedge = FacePoint + Up * Out.Height;
	if (Top.ImpactNormal.Z < MinTopNormal)
	{
		return Refuse(EHMTraversalRefusal::BadTop, &Top);
	}
	if (Out.Height < Limits.MinHeight)
	{
		return Refuse(EHMTraversalRefusal::TooLow, &Top);
	}
	if (Out.Height > Limits.MaxHeight)
	{
		return Refuse(EHMTraversalRefusal::TooHigh, &Top);
	}

	double Depth = -1.0;
	for (double Along = 7.0; Along <= Limits.MaxDepth + DepthStep; Along += DepthStep)
	{
		FHitResult Down;
		const FVector At = Out.FrontLedge + Out.Direction * Along;
		if (!Trace(At + Up * TopRoughness, At - Up * TopRoughness, Down) && !Down.bStartPenetrating)
		{
			Depth = Along - 0.5 * DepthStep;
			break;
		}
	}
	const auto Fits = [&](const FVector& Start, const FVector& End, double BodyRadius, double BodyHalfHeight, FHitResult& Hit)
	{
		return !World.SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(BodyRadius, BodyHalfHeight), Query);
	};
	FHitResult Ceiling;
	const FVector Middle = Out.FrontLedge + Out.Direction * (Depth > 0.0 ? 0.5 * Depth : 20.0);
	Out.Headroom = Trace(Middle + Up * 4.0, Middle + Up * 260.0, Ceiling) ? static_cast<float>(Ceiling.Distance + 4.0) : 260.0f;

	if (Depth < 0.0)
	{
		// Fundo demais: só serve se der para ficar em pé em cima.
		Out.Kind = EHMTraversalKind::Mantle;
		Out.Depth = Limits.MaxDepth;
		Out.Landing = Out.FrontLedge + Out.Direction * (Radius + 18.0);
		Out.BackLedge = Out.Landing;
		const FVector Center = Out.Landing + Up * (HalfHeight + 4.0);
		FHitResult Hit;
		if (!Fits(Center, Center + Up, Radius, HalfHeight, Hit))
		{
			return Refuse(EHMTraversalRefusal::TooDeep, &Hit);
		}
		return Refuse(EHMTraversalRefusal::None);
	}
	Out.Depth = static_cast<float>(Depth);
	Out.BackLedge = Out.FrontLedge + Out.Direction * Depth;

	// O corpo encolhido passa deitado para a frente, das mãos na borda de cá à descida do outro lado.
	const double BodyHalf = FMath::Max<double>(Limits.BodyRadius, 0.5 * (Limits.Clearance - 6.0));
	const FVector Lift = Up * (6.0 + BodyHalf);
	FHitResult Body;
	if (!Fits(Out.FrontLedge - Out.Direction * 16.0 + Lift, Out.BackLedge + Out.Direction * 26.0 + Lift, Limits.BodyRadius, BodyHalf, Body))
	{
		return Refuse(EHMTraversalRefusal::NoClearance, &Body);
	}

	// O pouso: piso firme e espaço para a cápsula inteira.
	const FVector Beyond = Out.BackLedge + Out.Direction * (Radius + 22.0);
	FHitResult Floor;
	if (!Trace(Beyond + Up * 10.0, Beyond - Up * (Out.Height + 260.0), Floor) || Floor.ImpactNormal.Z < 0.7)
	{
		return Refuse(EHMTraversalRefusal::NoLanding, &Floor);
	}
	Out.Landing = Floor.ImpactPoint;
	Out.FloorDelta = static_cast<float>(Out.Landing.Z - Feet.Z);
	Out.Kind = Out.FloorDelta < -Limits.MaxFloorDelta ? EHMTraversalKind::Vault : EHMTraversalKind::Hurdle;
	const FVector Stand = Out.Landing + Up * (HalfHeight + 4.0);
	FHitResult Room;
	if (Out.FloorDelta > Limits.MaxFloorDelta || !Fits(Stand, Stand + Up, Radius - 1.0, HalfHeight - 1.0, Room))
	{
		return Refuse(EHMTraversalRefusal::NoLanding, &Room);
	}
	return Refuse(EHMTraversalRefusal::None);
}
