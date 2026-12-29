// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Interaction/HMMechanismMotion.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Traversal/HMClimbPlan.h"
#include "Traversal/HMObstacle.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Mecanismos conduzidos pela mão, plano da escada e medida de um obstáculo num mundo de caixas. */
namespace HumanMotion::TraversalCoreTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double Frame60 = 1.0 / 60.0;

	/** Conduz até a fração de soltar, dá o impulso e deixa correr. Devolve onde parou, 0..1. */
	double OpenLikeAHand(const FHMMechanismSettings& Settings, double Range, double DeltaTime, double& OutTime)
	{
		FHMMechanismMotion Motion;
		OutTime = 0.0;
		while (Motion.Position < Settings.ReleaseFraction * Range && OutTime < 20.0)
		{
			Motion.Drive(Range, Settings.DriveSpeed, Settings.DriveAcceleration, false, Range, DeltaTime);
			OutTime += DeltaTime;
		}
		while (Motion.Push(Settings, Settings.PushFraction * Range, DeltaTime) && OutTime < 20.0)
		{
			OutTime += DeltaTime;
		}
		while (Motion.IsMoving() && OutTime < 20.0)
		{
			Motion.Coast(Settings, Range, DeltaTime);
			OutTime += DeltaTime;
		}
		return Motion.Position / Range;
	}

	void SpawnBox(UWorld& World, const FVector& Low, const FVector& High)
	{
		AActor* Actor = World.SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Box->SetBoxExtent(0.5 * (High - Low), false);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Actor->SetRootComponent(Box);
		Box->SetWorldLocation(0.5 * (High + Low));
		Box->RegisterComponent();
	}

	/** Um balcão atravessado a 60 cm de quem está na origem, olhando para +X. */
	FHMObstacle MeasureCounter(double Height, double Depth, double Ceiling, bool bBlockedLanding)
	{
		FTestWorldWrapper Wrapper;
		if (!Wrapper.CreateTestWorld(EWorldType::Game))
		{
			return FHMObstacle();
		}
		UWorld& World = *Wrapper.GetTestWorld();
		SpawnBox(World, FVector(-500.0, -500.0, -20.0), FVector(500.0, 500.0, 0.0));
		if (Height > 0.0)
		{
			SpawnBox(World, FVector(60.0, -150.0, 0.0), FVector(60.0 + Depth, 150.0, Height));
		}
		if (Ceiling > 0.0)
		{
			SpawnBox(World, FVector(60.0, -150.0, Ceiling), FVector(60.0 + Depth, 150.0, 300.0));
		}
		if (bBlockedLanding)
		{
			SpawnBox(World, FVector(62.0 + Depth, -150.0, 0.0), FVector(200.0 + Depth, 150.0, 170.0));
		}
		return HumanMotion::Traversal::Measure(World, nullptr, FVector::ZeroVector, FVector::ForwardVector, 30.0, 88.0, FHMObstacleLimits());
	}

	/** Mureta e onze degraus de 30 cm, com o primeiro um metro abaixo do tampo. */
	FHMLadderShape MakeLadder(int32 NumRungs = 11)
	{
		FHMLadderShape Shape;
		for (int32 Index = 0; Index < NumRungs; ++Index)
		{
			Shape.Rungs.Add(FVector(0.0, 0.0, -60.0 - 30.0 * Index));
		}
		Shape.bEdge = true;
		Shape.BottomFloor = Shape.Rungs.Last().Z - 30.0;
		return Shape;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMMechanismPushTest, "HumanMotion.Core.Mechanism.PushReachesTheEnd", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMMechanismPushTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	// Porta de 95 graus: solta no meio, o impulso a leva para perto do batente, sem ninguém a empurrar até lá.
	const FHMMechanismSettings Settings;
	for (const double Range : { 95.0, 40.0 })
	{
		double Time = 0.0;
		const double Rest = OpenLikeAHand(Settings, Range, Frame60, Time);
		TestTrue(FString::Printf(TEXT("curso %.0f: parou em %.2f"), Range, Rest), Rest > 0.85 && Rest <= 1.0);
		TestTrue(FString::Printf(TEXT("curso %.0f: parou sozinha em %.1f s"), Range, Time), Time < 12.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMMechanismRateTest, "HumanMotion.Core.Mechanism.SameAtAnyFrameRate", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMMechanismRateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	const FHMMechanismSettings Settings;
	double Time = 0.0;
	const double Reference = OpenLikeAHand(Settings, 95.0, 1.0 / 240.0, Time);
	for (const double Rate : { 30.0, 60.0, 120.0 })
	{
		TestEqual(FString::Printf(TEXT("posição final a %.0f quadros por segundo"), Rate), OpenLikeAHand(Settings, 95.0, 1.0 / Rate, Time), Reference, 0.04);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMMechanismLimitsTest, "HumanMotion.Core.Mechanism.NeverLeavesItsTravel", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMMechanismLimitsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	const FHMMechanismSettings Settings;
	FHMMechanismMotion Motion;
	Motion.Position = 80.0;
	// Solta depressa demais: bate, volta um pouco e para. Nunca passa do batente.
	Motion.Velocity = 400.0;
	for (int32 Frame = 0; Frame < 1200 && Motion.IsMoving(); ++Frame)
	{
		Motion.Coast(Settings, 95.0, Frame60);
		TestTrue(TEXT("dentro do curso"), Motion.Position >= 0.0 && Motion.Position <= 95.0);
	}
	TestFalse(TEXT("parou"), Motion.IsMoving());
	// Bate a menos de 400, sobra a fração do quique, e o atrito a gasta em v² / 2a.
	const double Rebound = FMath::Square(400.0 * Settings.Bounce) / (2.0 * Settings.Friction);
	TestTrue(TEXT("voltou só o que o quique permite"), Motion.Position >= 95.0 - Rebound && Motion.Position < 95.0);

	// Conduzida até um ponto, chega e para nele.
	Motion = FHMMechanismMotion();
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		Motion.Drive(50.0, 65.0, 150.0, true, 95.0, Frame60);
	}
	TestEqual(TEXT("parou onde se pediu"), Motion.Position, 50.0, 0.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMClimbPlanHoldsTest, "HumanMotion.Core.Climb.PlanHoldsTheRungs", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMClimbPlanHoldsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	const FHMLadderShape Shape = MakeLadder();
	const FHMClimberBody Body;
	const TArray<FHMClimbPose> Plan = HumanMotion::Climb::MakePlan(Shape, Body);
	if (!TestTrue(TEXT("há um plano"), Plan.Num() > Shape.Rungs.Num()))
	{
		return false;
	}
	int32 NumRests = 0;
	const FHMClimbPose* Last = nullptr;
	for (const FHMClimbPose& Pose : Plan)
	{
		if (!Pose.bRest)
		{
			continue;
		}
		++NumRests;
		for (const EHMClimbLimb Foot : { EHMClimbLimb::LeftFoot, EHMClimbLimb::RightFoot })
		{
			// A sola em cima de um degrau que existe, ao lado do outro pé.
			const FHMClimbLimb& Limb = Pose.Get(Foot);
			const bool bOnRung = Shape.Rungs.ContainsByPredicate([&](const FVector& Rung) { return FMath::Abs(Limb.Location.Z - Rung.Z - Shape.RungRadius) < 0.1 && FMath::Abs(Limb.Location.X - Rung.X) < 3.0; });
			TestTrue(TEXT("pé num degrau"), bOnRung && Limb.bHeld);
			// A perna estende até o pé de baixo e dobra para o de cima, mas nunca mais comprida que ela.
			TestTrue(TEXT("perna ao alcance"), FVector::Dist(Pose.Pelvis, Limb.Location) < Body.PelvisHeight + 6.0);
		}
		for (const EHMClimbLimb Hand : { EHMClimbLimb::LeftHand, EHMClimbLimb::RightHand })
		{
			const FHMClimbLimb& Limb = Pose.Get(Hand);
			TestTrue(TEXT("mão segura"), Limb.bHeld);
			TestTrue(TEXT("mão não passa do alcance"), Limb.Location.Z - Pose.Pelvis.Z < Body.MaxHandHeight + 32.0);
			TestTrue(TEXT("mão acima da pelve"), Limb.Location.Z > Pose.Pelvis.Z);
		}
		if (Last)
		{
			// De um repouso ao seguinte, um degrau para baixo, com um pé e a mão do outro lado.
			TestEqual(TEXT("desceu um degrau"), Last->Pelvis.Z - Pose.Pelvis.Z, Shape.GetSpacing(), 1.0);
			const bool bLeftFoot = !Last->Get(EHMClimbLimb::LeftFoot).Location.Equals(Pose.Get(EHMClimbLimb::LeftFoot).Location, 1.0);
			const bool bRightFoot = !Last->Get(EHMClimbLimb::RightFoot).Location.Equals(Pose.Get(EHMClimbLimb::RightFoot).Location, 1.0);
			TestTrue(TEXT("um pé de cada vez"), bLeftFoot != bRightFoot);
		}
		Last = &Pose;
	}
	TestEqual(TEXT("um repouso por degrau"), NumRests, Shape.Rungs.Num() - 1);
	TestEqual(TEXT("termina em pé no piso"), Plan.Last().Pelvis.Z, Shape.BottomFloor + Body.PelvisHeight, 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMClimbPlanBlendTest, "HumanMotion.Core.Climb.UpIsDownBackwards", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMClimbPlanBlendTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	const TArray<FHMClimbPose> Plan = HumanMotion::Climb::MakePlan(MakeLadder(), FHMClimberBody());
	for (int32 Index = 0; Index + 1 < Plan.Num(); ++Index)
	{
		for (const double Alpha : { 0.0, 0.25, 0.5, 0.8, 1.0 })
		{
			const FHMClimbPose Down = HumanMotion::Climb::Blend(Plan[Index], Plan[Index + 1], Alpha, true);
			const FHMClimbPose Up = HumanMotion::Climb::Blend(Plan[Index + 1], Plan[Index], 1.0 - Alpha, false);
			TestTrue(TEXT("a pelve passa pelo mesmo lugar"), Down.Pelvis.Equals(Up.Pelvis, 0.01));
			for (int32 Limb = 0; Limb < static_cast<int32>(EHMClimbLimb::Count); ++Limb)
			{
				TestTrue(TEXT("os membros também"), Down.Limbs[Limb].Location.Equals(Up.Limbs[Limb].Location, 0.01));
			}
			int32 NumHeld = 0;
			for (const FHMClimbLimb& Limb : Down.Limbs)
			{
				NumHeld += Limb.bHeld ? 1 : 0;
			}
			if (Plan[Index].bRest && Plan[Index + 1].bRest)
			{
				TestTrue(TEXT("nunca menos de dois apoios nos degraus"), NumHeld >= 2);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMClimbPlanInvalidTest, "HumanMotion.Core.Climb.RefusesTooFewRungs", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMClimbPlanInvalidTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	TestTrue(TEXT("dois degraus não são uma escada"), HumanMotion::Climb::MakePlan(MakeLadder(2), FHMClimberBody()).IsEmpty());
	TestTrue(TEXT("nenhum também não"), HumanMotion::Climb::MakePlan(FHMLadderShape(), FHMClimberBody()).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMObstacleMeasureTest, "HumanMotion.Core.Traversal.MeasuresTheObstacle", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMObstacleMeasureTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	const FHMObstacle Counter = MeasureCounter(95.0, 40.0, 0.0, false);
	TestTrue(TEXT("um balcão se transpõe"), Counter.IsUsable());
	TestEqual(TEXT("altura"), Counter.Height, 95.0f, 1.0f);
	TestEqual(TEXT("espessura"), Counter.Depth, 40.0f, 4.0f);
	TestEqual(TEXT("borda de cá"), Counter.FrontLedge.X, 60.0, 2.0);
	TestTrue(TEXT("o pouso fica do outro lado, no piso"), Counter.Landing.X > 100.0 && FMath::Abs(Counter.Landing.Z) < 3.0);
	// Um passa-pratos: o mesmo balcão com uma parede por cima do vão.
	TestTrue(TEXT("um vão de 110 cm ainda serve"), MeasureCounter(95.0, 40.0, 205.0, false).IsUsable());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMObstacleRefusalTest, "HumanMotion.Core.Traversal.RefusesWhatDoesNotFit", HumanMotion::TraversalCoreTestsPrivate::TestFlags)
bool FHMObstacleRefusalTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TraversalCoreTestsPrivate;

	TestFalse(TEXT("nada à frente"), MeasureCounter(0.0, 40.0, 0.0, false).IsUsable());
	TestFalse(TEXT("baixo demais"), MeasureCounter(25.0, 40.0, 0.0, false).IsUsable());
	TestFalse(TEXT("alto demais"), MeasureCounter(210.0, 40.0, 0.0, false).IsUsable());
	TestFalse(TEXT("um vão de 60 cm não deixa passar"), MeasureCounter(95.0, 40.0, 155.0, false).IsUsable());
	TestFalse(TEXT("o pouso está ocupado"), MeasureCounter(95.0, 40.0, 0.0, true).IsUsable());
	return true;
}

#endif
