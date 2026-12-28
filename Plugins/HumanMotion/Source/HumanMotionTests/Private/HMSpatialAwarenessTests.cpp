// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Interaction/HMSpatialQueries.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Consultas espaciais e componente de percepção num mundo de teste, com a física de verdade e sem jogo em andamento.
 */
namespace HumanMotion::SpatialAwarenessTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float WalkableNormalZ = 0.71f;
	constexpr float BodyRadius = 30.0f;
	constexpr float BodyHalfHeight = 88.0f;
	constexpr float MaxStep = 45.0f;

	/** Corpo medido no esqueleto UEFN, em repouso. */
	FHMBodyGeometry MakeRelaxedBody()
	{
		FHMBodyGeometry Body;
		Body.bValid = true;
		Body.Height = 172.0f;
		Body.Pelvis = FVector(0.436, -0.695, 92.102);
		Body.Spine = { FVector(-0.414, -0.502, 98.825), FVector(-0.751, -0.664, 106.063), FVector(-1.183, -0.814, 112.047), FVector(-1.803, -0.969, 120.110), FVector(-1.929, -0.922, 130.116) };
		Body.Neck = FVector(0.459, 0.153, 141.123);
		Body.Head = FVector(3.906, 0.204, 150.449);
		Body.Arms[0].bValid = true;
		Body.Arms[0].Clavicle = FVector(-0.820, -2.825, 134.537);
		Body.Arms[0].Shoulder = FVector(0.037, -18.106, 132.023);
		Body.Arms[0].Elbow = FVector(-2.896, -24.190, 106.241);
		Body.Arms[0].Wrist = FVector(3.269, -26.153, 84.849);
		Body.Arms[0].UpperLength = 26.65f;
		Body.Arms[0].LowerLength = 22.35f;
		Body.Arms[0].PalmOffset = FVector(7.5, 0.0, 2.3);
		Body.Arms[0].FingertipOffset = FVector(17.0, 0.0, 0.8);
		Body.Legs[0].Hip = FVector(1.457, -8.483, 89.875);
		Body.Legs[0].Ankle = FVector(1.313, -15.443, 9.375);
		Body.Legs[0].UpperLength = 39.00f;
		Body.Legs[0].LowerLength = 42.56f;
		Body.Arms[1].bValid = true;
		Body.Arms[1].Clavicle = FVector(-1.595, 1.747, 134.259);
		Body.Arms[1].Shoulder = FVector(-2.969, 16.963, 131.581);
		Body.Arms[1].Elbow = FVector(-5.503, 23.103, 105.771);
		Body.Arms[1].Wrist = FVector(0.461, 26.932, 84.575);
		Body.Arms[1].UpperLength = 26.65f;
		Body.Arms[1].LowerLength = 22.35f;
		Body.Arms[1].PalmOffset = FVector(7.5, 0.0, 2.3);
		Body.Arms[1].FingertipOffset = FVector(17.0, 0.0, 0.8);
		Body.Legs[1].Hip = FVector(-0.441, 6.885, 89.196);
		Body.Legs[1].Ankle = FVector(-8.880, 14.775, 9.483);
		Body.Legs[1].UpperLength = 39.00f;
		Body.Legs[1].LowerLength = 42.56f;
		return Body;
	}

	AActor* SpawnBox(UWorld& World, const FVector& Center, const FVector& Extent)
	{
		AActor* Actor = World.SpawnActor<AActor>();
		if (Actor)
		{
			UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
			Box->SetBoxExtent(Extent, false);
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Actor->SetRootComponent(Box);
			Box->SetWorldLocation(Center);
			Box->RegisterComponent();
		}
		return Actor;
	}

	/** Um objeto sem colisão com um ponto que aceita qualquer orientação da mão. */
	UHMInteractionTargetComponent* SpawnTarget(UWorld& World, const FVector& Location)
	{
		AActor* Actor = World.SpawnActor<AActor>();
		if (!Actor)
		{
			return nullptr;
		}
		UHMInteractionTargetComponent* Target = NewObject<UHMInteractionTargetComponent>(Actor);
		Target->Points[0].bUseNormal = false;
		Actor->SetRootComponent(Target);
		Target->SetWorldLocation(Location);
		Target->RegisterComponent();
		return Target;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreSpatialQueriesTest, "HumanMotion.Core.SpatialAwareness.Queries", HumanMotion::SpatialAwarenessTestsPrivate::TestFlags)
bool FHMCoreSpatialQueriesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::SpatialAwarenessTestsPrivate;

	FTestWorldWrapper Wrapper;
	if (!TestTrue(TEXT("Mundo de teste"), Wrapper.CreateTestWorld(EWorldType::Game)))
	{
		return false;
	}
	UWorld& World = *Wrapper.GetTestWorld();
	// Piso com a face em Z = 0 e uma parede com a face em X = 95.
	const AActor* Floor = SpawnBox(World, FVector(0.0, 0.0, -10.0), FVector(500.0, 500.0, 10.0));
	const AActor* Wall = SpawnBox(World, FVector(100.0, 0.0, 100.0), FVector(5.0, 100.0, 100.0));
	if (!TestTrue(TEXT("Piso e parede"), Floor && Wall))
	{
		return false;
	}

	const FVector Eyes(0.0, 0.0, 150.0);
	const FVector OnWall(94.7, 0.0, 120.0);
	const FVector BehindWall(150.0, 0.0, 120.0);
	const FVector WallNormal(-1.0, 0.0, 0.0);
	FHMSpatialQueries Sight(World, {}, ECC_Visibility, 100);
	TestTrue(TEXT("Um ponto na face da parede é visto"), Sight.IsVisible(Eyes, OnWall, WallNormal, nullptr).Get(false));
	TestFalse(TEXT("Atrás dela, não"), Sight.IsVisible(Eyes, BehindWall, FVector::ZeroVector, nullptr).Get(true));
	TestTrue(TEXT("A não ser que ela seja o próprio alvo"), Sight.IsVisible(Eyes, BehindWall, FVector::ZeroVector, Wall).Get(false));
	TestFalse(TEXT("Uma superfície virada para o outro lado não é vista"), Sight.IsVisible(Eyes, OnWall, -WallNormal, Wall).Get(true));

	TestTrue(TEXT("Em cima de um objeto mais alto que os olhos, ao alcance do braço, o ponto vale"),
		Sight.IsVisible(Eyes, FVector(50.0, 0.0, 168.0), FVector::UpVector, nullptr).Get(false));

	const AActor* Ignored[] = { Wall };
	FHMSpatialQueries Through(World, Ignored, ECC_Visibility, 100);
	TestTrue(TEXT("Quem está na lista de ignorados não esconde"), Through.IsVisible(Eyes, BehindWall, FVector::ZeroVector, nullptr).Get(false));

	FHMSpatialQueries Broke(World, {}, ECC_Visibility, 0);
	TestFalse(TEXT("Sem orçamento não há resposta"), Broke.IsVisible(Eyes, OnWall, WallNormal, nullptr).IsSet());
	TestTrue(TEXT("E dá para saber que foi isso"), Broke.IsExhausted() && Broke.GetNumQueries() == 0);

	FHMSpatialQueries Room(World, {}, ECC_Pawn, 100);
	FVector Feet;
	FVector Normal;
	TestTrue(TEXT("Há piso"), Room.FindFloor(FVector::ZeroVector, 40.0f, 40.0f, WalkableNormalZ, Feet, Normal));
	TestNearlyEqual(TEXT("Na altura dele"), Feet.Z, 0.0, 0.5);
	TestFalse(TEXT("Dentro da parede não há piso"), Room.FindFloor(FVector(100.0, 0.0, 50.0), 40.0f, 60.0f, WalkableNormalZ, Feet, Normal));
	TestTrue(TEXT("O corpo cabe longe da parede"), Room.HasRoom(FVector::ZeroVector, BodyRadius, BodyHalfHeight));
	TestFalse(TEXT("E não cabe a 15 cm dela"), Room.HasRoom(FVector(80.0, 0.0, 0.0), BodyRadius, BodyHalfHeight));
	TestTrue(TEXT("O caminho até perto da parede está livre"), Room.IsPathClear(FVector::ZeroVector, FVector(60.0, 0.0, 0.0), BodyRadius, BodyHalfHeight, MaxStep));
	TestFalse(TEXT("Através dela, não"), Room.IsPathClear(FVector::ZeroVector, FVector(200.0, 0.0, 0.0), BodyRadius, BodyHalfHeight, MaxStep));

	const FHMClearanceSettings Clearance;
	const FVector Shoulder(50.0, 17.0, 132.0);
	TestTrue(TEXT("Braço ao longo do corpo, longe da parede"),
		Sight.IsArmClear(Shoulder, Shoulder - FVector(0.0, 0.0, 26.0), Shoulder - FVector(0.0, 0.0, 48.0), Shoulder - FVector(0.0, 0.0, 56.0), true, Clearance, nullptr));
	TestFalse(TEXT("Antebraço atravessando a parede"),
		Sight.IsArmClear(Shoulder, Shoulder + FVector(26.0, 0.0, 0.0), Shoulder + FVector(60.0, 0.0, 0.0), Shoulder + FVector(68.0, 0.0, 0.0), true, Clearance, nullptr));

	// De pé, o braço vai de caído a estendido para a frente. Com as poucas amostras do pedido, o cotovelo anda quase um palmo entre duas delas.
	FHMClearanceSettings Coarse;
	Coarse.PathSamples = 3;
	FHMReachSweep Raise;
	Raise.UpperLength = 26.65f;
	Raise.LowerLength = 22.35f;
	Raise.StartShoulder = Raise.EndShoulder = FVector(0.0, 17.0, 132.0);
	Raise.StartElbow = Raise.StartShoulder + FVector(-4.0, 0.0, -26.35);
	Raise.StartWrist = Raise.StartElbow + FVector(6.0, 0.0, -21.5);
	Raise.EndElbow = Raise.EndShoulder + FVector(24.0, 0.0, -11.6);
	Raise.EndWrist = Raise.EndElbow + FVector(18.0, 0.0, 13.2);
	Raise.ElbowDirection = FVector(0.0, 0.0, -1.0);
	Raise.StartHandOffset = FVector(0.0, 0.0, -7.5);
	Raise.EndHandOffset = FVector(7.5, 0.0, 0.0);
	TestTrue(TEXT("Sem nada no caminho, o braço passa"), HumanMotion::Reach::CheckReach(Sight, Raise, Coarse) == EHMReachReason::None);
	// Uma caixa que só as pontas de dedos bem compridos alcançam no meio do caminho.
	Raise.FingerLength = 30.0f;
	bool bFingersClear = false;
	TestTrue(TEXT("Os dedos também"), HumanMotion::Reach::CheckReach(Sight, Raise, Coarse, 0.0, &bFingersClear) == EHMReachReason::None && bFingersClear);
	if (TestNotNull(TEXT("Caixa"), SpawnBox(World, FVector(70.0, 17.0, 60.0), FVector(8.0, 40.0, 60.0))))
	{
		TestTrue(TEXT("Dedos que raspam não impedem o alcance"), HumanMotion::Reach::CheckReach(Sight, Raise, Coarse, 0.0, &bFingersClear) == EHMReachReason::None);
		TestFalse(TEXT("Mas ficam registrados"), bFingersClear);
	}
	if (TestNotNull(TEXT("Barra"), SpawnBox(World, FVector(11.0, 17.0, 115.0), FVector(2.0, 40.0, 2.0))))
	{
		TestTrue(TEXT("Uma barra de 4 cm entre duas amostras detém o braço"), HumanMotion::Reach::CheckReach(Sight, Raise, Coarse) == EHMReachReason::ArmObstructed);
	}
	TestFalse(TEXT("Dentro do orçamento"), Sight.IsExhausted());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreSpatialAwarenessComponentTest, "HumanMotion.Core.SpatialAwareness.Component", HumanMotion::SpatialAwarenessTestsPrivate::TestFlags)
bool FHMCoreSpatialAwarenessComponentTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::SpatialAwarenessTestsPrivate;

	FTestWorldWrapper Wrapper;
	if (!TestTrue(TEXT("Mundo de teste"), Wrapper.CreateTestWorld(EWorldType::Game)))
	{
		return false;
	}
	UWorld& World = *Wrapper.GetTestWorld();
	const FVector Feet(300.0, -200.0, 50.0);
	const FRotator Facing(0.0, 90.0, 0.0);
	AActor* Character = World.SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Personagem"), Character))
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Character);
	Character->SetRootComponent(Root);
	Root->RegisterComponent();
	Character->SetActorLocationAndRotation(Feet, Facing);
	UHMSpatialAwarenessComponent* Awareness = NewObject<UHMSpatialAwarenessComponent>(Character);
	Awareness->RegisterComponent();
	TestFalse(TEXT("Antes do jogo começar não gasta tick"), Awareness->IsComponentTickEnabled());
	Character->DispatchBeginPlay();
	TestTrue(TEXT("Depois, atualiza"), Awareness->IsComponentTickEnabled());
	TestTrue(TEXT("Antes da física"), Awareness->PrimaryComponentTick.TickGroup == TG_PrePhysics);

	const auto Run = [Awareness](int32 NumFrames)
	{
		for (int32 Index = 0; Index < NumFrames; ++Index)
		{
			Awareness->TickComponent(1.0f / 60.0f, LEVELTICK_All, &Awareness->PrimaryComponentTick);
		}
	};
	// À frente, na altura do peito.
	UHMInteractionTargetComponent* Target = SpawnTarget(World, Feet + Facing.RotateVector(FVector(45.0, 15.0, 115.0)));
	if (!TestNotNull(TEXT("Alvo"), Target))
	{
		return false;
	}
	FHMInteractionPointRef Ref;
	Ref.Target = Target;
	Ref.Point = Target->Points[0].Id;

	Run(60);
	TestTrue(TEXT("Sem um corpo medido não há candidatos"), Awareness->GetCandidates().IsEmpty());
	Awareness->SetBody(MakeRelaxedBody());
	Run(60);
	const FHMInteractionCandidate* Candidate = Awareness->FindCandidate(Ref);
	if (TestNotNull(TEXT("O alvo é percebido"), Candidate))
	{
		TestNearlyEqual(TEXT("À distância certa"), static_cast<double>(Candidate->Distance), FVector2D(45.0, 15.0).Size(), 0.1);
		TestTrue(TEXT("Visto e ao alcance"), Candidate->bVisibilityKnown && Candidate->bVisible && Candidate->Reach.IsReachable());
	}
	TestTrue(TEXT("E escolhido"), Awareness->GetSelected() == Ref);
	TestTrue(TEXT("O custo é contado"), Awareness->GetStats().TotalUpdates > 0 && Awareness->GetStats().TotalQueries > 0);

	Awareness->SetBody(MakeRelaxedBody(), FVector(1.0, 0.0, 0.0));
	TestNearlyEqual(TEXT("A frente dada junto com o corpo vale no lugar da do ator"), Awareness->GetBodyFrame().Rotator().Yaw, 0.0, 1.0e-3);
	Awareness->SetBody(MakeRelaxedBody());
	TestNearlyEqual(TEXT("Sem ela, a do ator"), Awareness->GetBodyFrame().Rotator().Yaw, Facing.Yaw, 1.0e-3);

	Target->Reserve(Ref.Point, &World);
	Run(30);
	TestFalse(TEXT("Reservado por outro, é solto"), Awareness->GetSelected().IsSet());
	Target->Release(Ref.Point, &World);
	Run(30);
	TestTrue(TEXT("Liberado, volta"), Awareness->GetSelected() == Ref);

	Target->GetOwner()->Destroy();
	Run(1);
	TestTrue(TEXT("Destruído, some já no quadro seguinte"), Awareness->GetCandidates().IsEmpty() && !Awareness->GetSelected().IsSet());
	TestNull(TEXT("E não é mais encontrado"), Awareness->FindCandidate(Ref));

	SpawnTarget(World, Feet + Facing.RotateVector(FVector(45.0, 15.0, 115.0)));
	Run(60);
	TestTrue(TEXT("Outro alvo é escolhido"), Awareness->GetSelected().IsSet());
	Awareness->SetPerceptionEnabled(false);
	TestTrue(TEXT("Desligada, solta tudo"), Awareness->GetCandidates().IsEmpty() && !Awareness->GetSelected().IsSet());
	TestFalse(TEXT("E não gasta tick"), Awareness->IsComponentTickEnabled());

	Character->Destroy();
	return true;
}

#endif
