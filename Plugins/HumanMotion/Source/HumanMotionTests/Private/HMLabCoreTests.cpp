// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Lab/HMTouchTarget.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Testes de unidade do alvo de toque do laboratório. Se o alvo mentir sobre onde está ou a que velocidade anda, os testes de movimento
 * medem o alvo, e não o personagem.
 */
namespace HumanMotion::LabCoreTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	constexpr double FrameRates[] = { 24.0, 60.0, 144.0 };
	const FName PointId(TEXT("Touch"));

	struct FTouchBench
	{
		FTestWorldWrapper World;

		bool Start(FAutomationTestBase& Test)
		{
			if (!Test.TestTrue(TEXT("Mundo de teste"), World.CreateTestWorld(EWorldType::Game)))
			{
				return false;
			}
			// Sem isto, viria o GameMode do projeto, com tudo o que ele carrega.
			World.GetTestWorld()->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
			return Test.TestTrue(TEXT("Jogo iniciado"), World.BeginPlayInTestWorld());
		}

		/** As propriedades valem no BeginPlay, como as de um ator do mapa. */
		AHMTouchTarget* Spawn(const FTransform& Transform, TFunctionRef<void(AHMTouchTarget&)> Setup)
		{
			AHMTouchTarget* Actor = World.GetTestWorld()->SpawnActorDeferred<AHMTouchTarget>(AHMTouchTarget::StaticClass(), Transform);
			if (Actor)
			{
				Actor->TargetId = TEXT("Touch_Test");
				Actor->Target->Points[0].Id = PointId;
				Setup(*Actor);
				Actor->FinishSpawning(Transform);
			}
			return Actor;
		}

		void Run(double Seconds, double FrameRate, TFunctionRef<void()> EachFrame = [] {})
		{
			const int32 NumFrames = FMath::RoundToInt32(Seconds * FrameRate);
			for (int32 Frame = 0; Frame < NumFrames; ++Frame)
			{
				World.TickTestWorld(static_cast<float>(1.0 / FrameRate));
				EachFrame();
			}
		}
	};

	FHMInteractionPointState GetPoint(const AHMTouchTarget& Actor)
	{
		FHMInteractionPointState State;
		Actor.Target->GetPointState(PointId, State);
		return State;
	}
}

// ===================================================================================================================
// O vai e vem
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLabShuttleTest, "HumanMotion.Core.Lab.ShuttleMotion", HumanMotion::LabCoreTestsPrivate::TestFlags)
bool FHMCoreLabShuttleTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Lab;

	constexpr double Length = 40.0;
	constexpr double Ramp = 0.3;
	for (const double Speed : { 5.0, 15.0, 30.0, 60.0 })
	{
		const FString Name = FString::Printf(TEXT("%.0f cm/s: "), Speed);
		// Cada rampa cobre metade do que cobriria à velocidade cheia, e há duas por ida.
		const double Travel = Length / Speed + Ramp;
		TestNearlyEqual(*(Name + TEXT("duração da ida")), GetShuttleTravelTime(Length, Speed, Ramp), Travel, 1.0e-9);
		TestNearlyEqual(*(Name + TEXT("parte da ponta")), GetShuttlePosition(0.0, Length, Speed, Ramp), 0.0, 1.0e-9);
		TestNearlyEqual(*(Name + TEXT("meio do caminho na metade do tempo")), GetShuttlePosition(0.5 * Travel, Length, Speed, Ramp), 0.5 * Length, 1.0e-9);
		TestNearlyEqual(*(Name + TEXT("chega à outra ponta")), GetShuttlePosition(Travel, Length, Speed, Ramp), Length, 1.0e-9);
		TestNearlyEqual(*(Name + TEXT("volta")), GetShuttlePosition(2.0 * Travel, Length, Speed, Ramp), 0.0, 1.0e-6);

		constexpr double Step = 1.0e-4;
		const auto GetSpeed = [&](double Time) { return (GetShuttlePosition(Time + Step, Length, Speed, Ramp) - GetShuttlePosition(Time - Step, Length, Speed, Ramp)) / (2.0 * Step); };
		TestNearlyEqual(*(Name + TEXT("a velocidade pedida, fora das rampas")), GetSpeed(0.5 * Travel), Speed, 1.0e-6 * Speed);
		TestNearlyEqual(*(Name + TEXT("a mesma na volta")), GetSpeed(1.5 * Travel), -Speed, 1.0e-6 * Speed);
		TestTrue(*(Name + TEXT("parada na ponta")), FMath::Abs(GetSpeed(Travel)) < 0.01 * Speed);

		for (const bool bReturning : { false, true })
		{
			const double Time = FindShuttleTime(12.0, bReturning, Length, Speed, Ramp);
			TestNearlyEqual(*(Name + TEXT("o instante de um lugar")), GetShuttlePosition(Time, Length, Speed, Ramp), 12.0, 1.0e-6);
			TestEqual(*(Name + TEXT("no sentido certo")), Time > Travel, bReturning);
		}
		for (const double Time : { 0.1, 0.5 * Travel, Travel - 0.05, Travel + 0.2, 2.0 * Travel - 0.1, 3.0 * Travel - 0.2 })
		{
			TestNearlyEqual(*(Name + TEXT("a rapidez é a derivada da posição")), GetShuttleSpeed(Time, Length, Speed, Ramp), FMath::Abs(GetSpeed(Time)), 1.0e-3);
		}
	}

	// Relógio: 1 s com meia rampa de subida de 0,5 s vale 0,75 s, em qualquer divisão do tempo.
	for (const int32 NumFrames : { 1, 10, 24, 144 })
	{
		double Rate = 0.0;
		double Time = 0.0;
		for (int32 Frame = 0; Frame < NumFrames; ++Frame)
		{
			Time += AdvanceClock(Rate, 1.0, 2.0, 1.0 / NumFrames);
		}
		TestNearlyEqual(*FString::Printf(TEXT("Relógio em %d quadros"), NumFrames), Time, 0.75, 1.0e-9);
		TestEqual(TEXT("Ritmo final"), Rate, 1.0);
	}

	const double NaN = std::numeric_limits<double>::quiet_NaN();
	const double Infinity = std::numeric_limits<double>::infinity();
	for (const double Bad : { NaN, Infinity, 0.0, -1.0 })
	{
		TestEqual(TEXT("Percurso inválido: não sai do lugar"), GetShuttlePosition(1.0, Bad, 15.0, 0.3), 0.0);
		TestEqual(TEXT("Velocidade inválida: não sai do lugar"), GetShuttlePosition(1.0, 40.0, Bad, 0.3), 0.0);
		TestTrue(TEXT("Rampa inválida: ainda finito"), FMath::IsFinite(GetShuttlePosition(1.0, 40.0, 15.0, Bad)));
	}
	TestEqual(TEXT("Tempo inválido: não sai do lugar"), GetShuttlePosition(NaN, 40.0, 15.0, 0.3), 0.0);
	return true;
}

// ===================================================================================================================
// O ator
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLabTargetVelocityTest, "HumanMotion.Core.Lab.MovingTargetVelocity", HumanMotion::LabCoreTestsPrivate::TestFlags)
bool FHMCoreLabTargetVelocityTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LabCoreTestsPrivate;

	// Numa parede e girado: a velocidade tem de sair no mundo, e não no referencial do alvo.
	const FTransform Place(FRotator(0.0, 35.0, 90.0), FVector(300.0, -200.0, 110.0));
	const FVector Along = Place.TransformVectorNoScale(FVector::YAxisVector);
	for (const double FrameRate : FrameRates)
	{
		for (const float Speed : { 5.0f, 15.0f, 30.0f, 60.0f })
		{
			FTouchBench Bench;
			if (!Bench.Start(*this))
			{
				return false;
			}
			// Percurso longo: a 60 cm/s ainda sobra trecho reto para medir.
			AHMTouchTarget* Actor = Bench.Spawn(Place, [Speed](AHMTouchTarget& Target)
			{
				Target.Motion = EHMTouchMotion::Line;
				Target.MotionSize = 200.0f;
				Target.MotionSpeed = Speed;
			});
			if (!TestNotNull(TEXT("Alvo"), Actor))
			{
				return false;
			}
			const FString Name = FString::Printf(TEXT("%.0f cm/s a %.0f fps: "), Speed, FrameRate);

			Bench.Run(0.2, FrameRate);
			TestTrue(*(Name + TEXT("parado até mandarem")), Actor->GetActorLocation().Equals(Place.GetLocation(), 1.0e-3));
			TestTrue(*(Name + TEXT("parado, velocidade zero")), GetPoint(*Actor).Velocity.IsNearlyZero());

			double Fastest = 0.0;
			const auto Watch = [&] { Fastest = FMath::Max(Fastest, GetPoint(*Actor).Velocity.Size()); };
			Actor->SetMotionEnabled(true);
			Bench.Run(0.4, FrameRate, Watch);
			double WorstError = 0.0;
			Bench.Run(0.5, FrameRate, [&]
			{
				Watch();
				WorstError = FMath::Max(WorstError, (GetPoint(*Actor).Velocity - Along * Speed).Size());
			});
			TestTrue(*FString::Printf(TEXT("%serro da velocidade medida %.4f cm/s"), *Name, WorstError), WorstError < 0.01 * Speed);
			TestTrue(*(Name + TEXT("a partida não passa da velocidade pedida")), Fastest < 1.01 * Speed);

			const FVector Before = Actor->GetActorLocation();
			Actor->SetMotionSpeed(2.0f * Speed);
			Bench.Run(1.0 / FrameRate, FrameRate);
			// O passo pedido é o da velocidade antiga; o da nova seria o dobro.
			TestTrue(*(Name + TEXT("mudar a velocidade não tira o alvo do lugar")), FVector::Dist(Before, Actor->GetActorLocation()) < 1.5 * Speed / FrameRate);

			Actor->SetMotionEnabled(false);
			Bench.Run(0.5, FrameRate);
			const FVector Stopped = Actor->GetActorLocation();
			Bench.Run(0.2, FrameRate);
			TestTrue(*(Name + TEXT("para")), Actor->GetActorLocation().Equals(Stopped, 1.0e-3));
			TestTrue(*(Name + TEXT("depois de parar, velocidade zero")), GetPoint(*Actor).Velocity.IsNearlyZero());
			TestFalse(*(Name + TEXT("parado, não gasta tick")), Actor->IsActorTickEnabled());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLabSpeedChangeTest, "HumanMotion.Core.Lab.SpeedChange", HumanMotion::LabCoreTestsPrivate::TestFlags)
bool FHMCoreLabSpeedChangeTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LabCoreTestsPrivate;

	constexpr double FrameRate = 240.0;
	FTouchBench Bench;
	if (!Bench.Start(*this))
	{
		return false;
	}
	for (const float Speed : { 15.0f, 60.0f })
	{
		for (const float NewSpeed : { 5.0f, 30.0f })
		{
			// No meio do curso, na freada, na ponta e na volta.
			for (const double Seconds : { 0.5, 1.45, 1.6, 2.2, 2.9 })
			{
				AHMTouchTarget* Actor = Bench.Spawn(FTransform::Identity, [Speed](AHMTouchTarget& Target)
				{
					Target.Motion = EHMTouchMotion::Line;
					Target.MotionSpeed = Speed;
					Target.bMoveOnBeginPlay = true;
				});
				if (!TestNotNull(TEXT("Alvo"), Actor))
				{
					return false;
				}
				Bench.Run(Seconds, FrameRate);
				const FVector First = Actor->GetActorLocation();
				Bench.Run(1.0 / FrameRate, FrameRate);
				const FVector Second = Actor->GetActorLocation();
				Actor->SetMotionSpeed(NewSpeed);
				Bench.Run(1.0 / FrameRate, FrameRate);
				const double Jump = ((Actor->GetActorLocation() - Second) - (Second - First)).Size() * FrameRate;
				// Num quadro, a própria rampa muda a velocidade em até 1,25 cm/s (1,5 * 60 / 0,3 / 240). Um tranco de verdade passa de 10.
				TestTrue(*FString::Printf(TEXT("De %.0f para %.0f cm/s aos %.2f s: tranco de %.2f cm/s"), Speed, NewSpeed, Seconds, Jump), Jump < 4.0);
				Actor->Destroy();
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLabTouchStateTest, "HumanMotion.Core.Lab.TouchState", HumanMotion::LabCoreTestsPrivate::TestFlags)
bool FHMCoreLabTouchStateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LabCoreTestsPrivate;

	FTouchBench Bench;
	if (!Bench.Start(*this))
	{
		return false;
	}
	AHMTouchTarget* Actor = Bench.Spawn(FTransform(FVector(0.0, 0.0, 75.0)), [](AHMTouchTarget&) {});
	if (!TestNotNull(TEXT("Alvo"), Actor))
	{
		return false;
	}
	TestTrue(TEXT("Encontrado pelo nome"), AHMTouchTarget::Find(Bench.World.GetTestWorld(), TEXT("Touch_Test")) == Actor);
	TestNull(TEXT("Nome que não existe"), AHMTouchTarget::Find(Bench.World.GetTestWorld(), TEXT("Touch_Nenhum")));
	TestFalse(TEXT("Quieto, não gasta tick"), Actor->IsActorTickEnabled());
	TestTrue(TEXT("Ocioso"), Actor->GetState() == EHMTouchState::Idle);
	TestTrue(TEXT("Nunca tocado"), Actor->GetSecondsSinceTouch() < 0.0f);

	Actor->SetSelected(true);
	TestTrue(TEXT("Escolhido"), Actor->GetState() == EHMTouchState::Selected);

	Actor->Target->NotifyContact(PointId, Actor, EHMHand::Right);
	Bench.Run(0.5, 60.0);
	TestTrue(TEXT("Tocado, mesmo estando escolhido"), Actor->GetState() == EHMTouchState::Touched);
	TestEqual(TEXT("Durante o contato, zero"), Actor->GetSecondsSinceTouch(), 0.0f);
	Actor->Target->NotifyContactEnded(PointId, Actor, EHMHand::Right);
	TestTrue(TEXT("Solto, volta a escolhido"), Actor->GetState() == EHMTouchState::Selected);
	Bench.Run(1.0, 60.0);
	TestNearlyEqual(TEXT("Tempo desde o toque"), Actor->GetSecondsSinceTouch(), 1.0f, 0.02f);
	TestEqual(TEXT("Um toque"), Actor->GetNumTouches(), 1);
	Bench.Run(2.0, 60.0);
	TestFalse(TEXT("Apagada a luz, o tick se desliga"), Actor->IsActorTickEnabled());

	Actor->ResetTarget();
	TestTrue(TEXT("Reiniciado: ocioso"), Actor->GetState() == EHMTouchState::Idle);
	TestTrue(TEXT("Reiniciado: nunca tocado"), Actor->GetSecondsSinceTouch() < 0.0f && Actor->GetNumTouches() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLabSurpriseTest, "HumanMotion.Core.Lab.Surprise", HumanMotion::LabCoreTestsPrivate::TestFlags)
bool FHMCoreLabSurpriseTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LabCoreTestsPrivate;

	const FTransform Place(FVector(0.0, 0.0, 98.0));
	for (const double FrameRate : FrameRates)
	{
		const double Frame = 1.0 / FrameRate;
		for (const EHMTouchSurprise Surprise : { EHMTouchSurprise::Vanish, EHMTouchSurprise::Flee })
		{
			const bool bVanish = Surprise == EHMTouchSurprise::Vanish;
			const FString Name = FString::Printf(TEXT("%s a %.0f fps: "), bVanish ? TEXT("some") : TEXT("foge"), FrameRate);
			FTouchBench Bench;
			if (!Bench.Start(*this))
			{
				return false;
			}
			AHMTouchTarget* Actor = Bench.Spawn(Place, [Surprise](AHMTouchTarget& Target)
			{
				Target.Surprise = Surprise;
				Target.SurpriseDelay = 0.5f;
				Target.ReturnDelay = 1.0f;
				Target.FleeOffset = FVector(60.0, 0.0, 0.0);
				Target.FleeSpeed = 150.0f;
			});
			AActor* User = Bench.World.GetTestWorld()->SpawnActor<AActor>();
			if (!TestNotNull(TEXT("Alvo"), Actor) || !TestNotNull(TEXT("Quem usa"), User))
			{
				return false;
			}
			const auto HasReacted = [&] { return bVanish ? Actor->IsHidden() : !Actor->GetActorLocation().Equals(Place.GetLocation(), 0.01); };

			Bench.Run(1.0, FrameRate);
			TestFalse(*(Name + TEXT("sem ninguém, nada acontece")), HasReacted());

			// Uma desistência antes da hora desarma, e a contagem recomeça na próxima.
			Actor->Target->Reserve(PointId, User);
			Bench.Run(0.3, FrameRate);
			Actor->Target->Release(PointId, User);
			Bench.Run(0.5, FrameRate);
			TestFalse(*(Name + TEXT("desistiram antes: nada")), HasReacted());

			Actor->Target->Reserve(PointId, User);
			double Delay = 0.0;
			while (!HasReacted() && Delay < 2.0)
			{
				Bench.Run(Frame, FrameRate);
				Delay += Frame;
			}
			// Um quadro para notar a reserva e outro do arredondamento; a fuga parte de zero e leva até 0,03 s para se ver.
			TestTrue(*FString::Printf(TEXT("%sreage na hora marcada (%.3f s)"), *Name, Delay), Delay > 0.5 - Frame && Delay < 0.5 + 2.5 * Frame + (bVanish ? 0.0 : 0.03));
			TestEqual(*(Name + TEXT("disponível só se ainda está lá")), GetPoint(*Actor).Point.bEnabled, !bVanish);
			TestEqual(*(Name + TEXT("colisão só se ainda está lá")), Actor->GetActorEnableCollision(), !bVanish);

			Bench.Run(3.0, FrameRate);
			TestTrue(*(Name + TEXT("não volta enquanto alguém o quer")), HasReacted());
			if (!bVanish)
			{
				TestNearlyEqual(*(Name + TEXT("fugiu o que devia")), Actor->GetActorLocation(), FVector(60.0, 0.0, 98.0), 0.01f);
			}

			Actor->Target->Release(PointId, User);
			Bench.Run(5.0, FrameRate);
			TestFalse(*(Name + TEXT("solto, volta")), HasReacted());
			TestTrue(*(Name + TEXT("de novo disponível")), GetPoint(*Actor).Point.bEnabled && Actor->GetActorEnableCollision());

			// Reiniciar a estação no meio de tudo devolve o começo do jogo.
			if (bVanish)
			{
				Actor->Vanish();
			}
			else
			{
				Actor->Flee();
				Bench.Run(0.2, FrameRate);
			}
			TestTrue(*(Name + TEXT("também por ordem direta")), HasReacted());
			Actor->ResetTarget();
			TestFalse(*(Name + TEXT("reiniciado")), HasReacted());
			TestTrue(*(Name + TEXT("o salto de volta não é velocidade")), GetPoint(*Actor).Velocity.IsNearlyZero());
		}
	}

	FTouchBench Bench;
	if (!Bench.Start(*this))
	{
		return false;
	}
	AHMTouchTarget* Actor = Bench.Spawn(Place, [](AHMTouchTarget&) {});
	if (!TestNotNull(TEXT("Alvo a destruir"), Actor))
	{
		return false;
	}
	const TWeakObjectPtr<AHMTouchTarget> Weak = Actor;
	Actor->Vanish(true);
	TestFalse(TEXT("Destruído"), Weak.IsValid());
	TestNull(TEXT("Destruído, não é mais encontrado"), AHMTouchTarget::Find(Bench.World.GetTestWorld(), TEXT("Touch_Test")));
	return true;
}

#endif
