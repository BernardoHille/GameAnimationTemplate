// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Locomotion/HMPreciseMove.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Microdeslocamento contra uma cópia das contas do CharacterMovement em chão plano (CalcVelocity, ApplyVelocityBraking, PhysWalking e
 * GetSimulationTimeStep). Os limites vêm da especificação: 1,5 cm e 3 graus, sem passar mais de 1 cm do ponto e sem voltar.
 */
namespace HumanMotion::PreciseMoveTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	constexpr double Distances[] = { 10.0, 20.0, 30.0, 50.0, 75.0, 100.0, 150.0, 320.0 };
	constexpr int32 FrameRates[] = { 24, 30, 60, 90, 120, 144 };
	constexpr double MaxError = 1.5;
	constexpr double MaxYawError = 3.0;
	constexpr double MaxOvershoot = 1.0;

	/** Personagem conduzido só pela entrada. Os valores iniciais são os da caminhada do perfil Realistic. */
	struct FWalker
	{
		double MaxWalkSpeed = 165.0;
		double MaxAcceleration = 500.0;
		double Braking = 640.0;
		double GroundFriction = 6.0;
		double BrakingFrictionFactor = 0.0;
		/** Tempo sem entrada até a frenagem começar. */
		double BrakingDelay = 0.0;
		/** Parede perpendicular a X. */
		double WallX = 1.0e9;

		FVector2D Location = FVector2D::ZeroVector;
		FVector2D Velocity = FVector2D::ZeroVector;
		double Yaw = 0.0;

		void Move(const FVector2D& Input, double DeltaSeconds)
		{
			constexpr double MaxTimeStep = 0.05;
			constexpr int32 MaxIterations = 8;
			const double Magnitude = FMath::Min(Input.Size(), 1.0);
			double Left = DeltaSeconds;
			for (int32 Iteration = 1; Iteration <= MaxIterations && Left > 1.0e-6; ++Iteration)
			{
				const double Step = Left > MaxTimeStep && Iteration < MaxIterations ? FMath::Min(MaxTimeStep, 0.5 * Left) : Left;
				Left -= Step;
				CalcVelocity(Input.GetSafeNormal(), Magnitude, Step);
				const FVector2D Old = Location;
				Location += Velocity * Step;
				Location.X = FMath::Min(Location.X, WallX);
				Velocity = (Location - Old) / Step;
			}
		}

	private:
		double WithoutInput = 0.0;

		static bool Exceeds(const FVector2D& Vector, double Limit) { return Vector.SizeSquared() > FMath::Square(Limit) * 1.01; }

		void CalcVelocity(const FVector2D& InputDirection, double Magnitude, double Step)
		{
			const double Limit = MaxWalkSpeed * Magnitude;
			const bool bHasInput = Magnitude > 0.0;
			const bool bOverLimit = Exceeds(Velocity, Limit);
			WithoutInput = bHasInput ? 0.0 : WithoutInput + Step;
			if (!bHasInput || bOverLimit)
			{
				const FVector2D Old = Velocity;
				Brake(bHasInput ? Step : FMath::Clamp(WithoutInput - BrakingDelay, 0.0, Step));
				if (bOverLimit && Velocity.SizeSquared() < FMath::Square(Limit) && (InputDirection | Old) > 0.0)
				{
					Velocity = Old.GetSafeNormal() * Limit;
				}
			}
			else
			{
				Velocity -= (Velocity - InputDirection * Velocity.Size()) * FMath::Min(Step * GroundFriction, 1.0);
			}
			if (bHasInput)
			{
				const double NewLimit = Exceeds(Velocity, Limit) ? Velocity.Size() : Limit;
				Velocity += InputDirection * (MaxAcceleration * Magnitude * Step);
				Velocity = Velocity.GetSafeNormal() * FMath::Min(Velocity.Size(), NewLimit);
			}
		}

		void Brake(double Step)
		{
			if (Velocity.IsZero() || Step <= 0.0)
			{
				return;
			}
			constexpr double MaxBrakingStep = 1.0 / 33.0;
			constexpr double StopSpeed = 10.0;
			const double Friction = GroundFriction * BrakingFrictionFactor;
			const FVector2D Old = Velocity;
			const FVector2D Reverse = Velocity.GetSafeNormal() * -Braking;
			double Left = Step;
			while (Left > 1.0e-6)
			{
				const double Piece = Left > MaxBrakingStep && Friction > 0.0 ? FMath::Min(MaxBrakingStep, 0.5 * Left) : Left;
				Left -= Piece;
				Velocity += (Velocity * -Friction + Reverse) * Piece;
				if ((Velocity | Old) <= 0.0)
				{
					Velocity = FVector2D::ZeroVector;
					return;
				}
			}
			if (Velocity.SizeSquared() <= FMath::Square(StopSpeed))
			{
				Velocity = FVector2D::ZeroVector;
			}
		}
	};

	struct FScenario
	{
		FWalker Walker;
		FHMPreciseMoveRequest Request;
		/** O que se informa ao módulo sobre o personagem. O real está em Walker. */
		double NominalSpeed = 165.0;
		double NominalAcceleration = 500.0;
		double NominalBraking = 640.0;
		int32 FrameRate = 60;
		/** Quadros sorteados entre 24 e 144 por segundo. */
		bool bUnevenFrames = false;
		/** Instante do único quadro de LongFrame. Negativo = nenhum. */
		double LongFrameAt = -1.0;
		double LongFrame = 0.1;
		/** Quadros entre a saída do módulo e o personagem a receber. */
		int32 InputDelay = 0;
		double LocationNoise = 0.0;
		double VelocityNoise = 0.0;
		double CancelAt = -1.0;
		bool bExecutesTurn = true;
		int32 Seed = 1;
	};

	struct FRun
	{
		EHMPreciseOutcome Outcome = EHMPreciseOutcome::None;
		double Time = 0.0;
		double Error = 0.0;
		double YawError = 0.0;
		double Overshoot = 0.0;
		double Traveled = 0.0;
		double Turned = 0.0;
		double MaxYawRate = 0.0;
		double MaxYawAcceleration = 0.0;
		/** Maior queda de velocidade por segundo, fora a parada final. */
		double MaxSpeedLoss = 0.0;
		double ReleaseSpeed = 0.0;
		double FinalInput = 0.0;
		/** Maior giro feito antes de sair do lugar. */
		double TurnBeforeWalking = 0.0;
		int32 NumReversals = 0;
		bool bFinite = true;
	};

	FHMPreciseMoveSample Measure(const FScenario& Scenario, const FWalker& Walker)
	{
		FHMPreciseMoveSample Sample;
		Sample.Location = Walker.Location;
		Sample.Velocity = Walker.Velocity;
		Sample.Yaw = Walker.Yaw;
		Sample.MaxSpeed = Scenario.NominalSpeed;
		Sample.Acceleration = Scenario.NominalAcceleration;
		Sample.Braking = Scenario.NominalBraking;
		return Sample;
	}

	FRun Run(const FScenario& Scenario)
	{
		constexpr double RunLimit = 12.0;
		FRun Result;
		FWalker Walker = Scenario.Walker;
		FRandomStream Random(Scenario.Seed);
		const auto Noise = [&Random](double Size) { return Size * Random.FRandRange(-1.0f, 1.0f); };
		const FVector2D Axis = (Scenario.Request.Location - Walker.Location).GetSafeNormal();
		const double StartYaw = Walker.Yaw;

		FHMPreciseMove Move;
		Move.Start(Scenario.Request);
		TArray<FHMPreciseMoveOutput> Outputs;
		double LastRate = 0.0;
		double LastSign = 0.0;
		bool bLongFrameDone = false;
		while (Move.IsActive() && Result.Time < RunLimit)
		{
			double DeltaSeconds = 1.0 / Scenario.FrameRate;
			DeltaSeconds = Scenario.bUnevenFrames ? 1.0 / Random.FRandRange(24.0f, 144.0f) : DeltaSeconds;
			if (Scenario.LongFrameAt >= 0.0 && !bLongFrameDone && Result.Time >= Scenario.LongFrameAt)
			{
				bLongFrameDone = true;
				DeltaSeconds = Scenario.LongFrame;
			}
			if (Scenario.CancelAt >= 0.0 && Result.Time >= Scenario.CancelAt)
			{
				Move.Cancel();
			}

			FHMPreciseMoveSample Sample = Measure(Scenario, Walker);
			Sample.Location += FVector2D(Noise(Scenario.LocationNoise), Noise(Scenario.LocationNoise));
			Sample.Velocity += FVector2D(Noise(Scenario.VelocityNoise), Noise(Scenario.VelocityNoise));
			const FHMPreciseMoveOutput& Output = Move.Update(Sample, DeltaSeconds);
			Outputs.Add(Output);
			Result.bFinite &= !Output.Input.ContainsNaN() && FMath::IsFinite(Output.Yaw) && Output.Input.Size() <= 1.0 + UE_DOUBLE_KINDA_SMALL_NUMBER;
			Result.MaxYawRate = FMath::Max(Result.MaxYawRate, FMath::Abs(Output.YawRate));
			Result.MaxYawAcceleration = FMath::Max(Result.MaxYawAcceleration, FMath::Abs(Output.YawRate - LastRate) / DeltaSeconds);
			LastRate = Output.YawRate;

			const double OldSpeed = Walker.Velocity.Size();
			const double OldYaw = Walker.Yaw;
			const int32 Received = Outputs.Num() - 1 - Scenario.InputDelay;
			const FHMPreciseMoveOutput Applied = Received >= 0 ? Outputs[Received] : FHMPreciseMoveOutput();
			Walker.Yaw = Scenario.bExecutesTurn && Received >= 0 ? Applied.Yaw : Walker.Yaw;
			Walker.Move(Applied.Input, DeltaSeconds);

			const double Speed = Walker.Velocity.Size();
			const double Along = Walker.Velocity | Axis;
			const double Sign = FMath::Abs(Along) > 1.0 ? FMath::Sign(Along) : 0.0;
			Result.NumReversals += Sign * LastSign < 0.0 ? 1 : 0;
			LastSign = Sign != 0.0 ? Sign : LastSign;
			Result.ReleaseSpeed = Speed > 0.0 ? Speed : Result.ReleaseSpeed;
			Result.MaxSpeedLoss = Speed > 0.0 ? FMath::Max(Result.MaxSpeedLoss, (OldSpeed - Speed) / DeltaSeconds) : Result.MaxSpeedLoss;
			Result.Traveled += Speed * DeltaSeconds;
			Result.Turned += FMath::Abs(FMath::FindDeltaAngleDegrees(OldYaw, Walker.Yaw));
			Result.TurnBeforeWalking = Result.Traveled < 1.0 ? FMath::Abs(FMath::FindDeltaAngleDegrees(StartYaw, Walker.Yaw)) : Result.TurnBeforeWalking;
			Result.Overshoot = FMath::Max(Result.Overshoot, (Walker.Location - Scenario.Request.Location) | Axis);
			Result.Time += DeltaSeconds;
		}
		Result.Outcome = Move.GetResult().Outcome;
		Result.FinalInput = Move.GetOutput().Input.Size();
		Result.Error = FVector2D::Distance(Walker.Location, Scenario.Request.Location);
		Result.YawError = Scenario.Request.Yaw.IsSet() ? FMath::Abs(FMath::FindDeltaAngleDegrees(Walker.Yaw, Scenario.Request.Yaw.GetValue())) : 0.0;
		return Result;
	}

	FScenario MakeScenario(double Distance, double Bearing = 0.0)
	{
		FScenario Scenario;
		const double Radians = FMath::DegreesToRadians(Bearing);
		Scenario.Request.Location = FVector2D(FMath::Cos(Radians), FMath::Sin(Radians)) * Distance;
		return Scenario;
	}

	/** Chegou dentro das tolerâncias, sem passar do ponto e sem voltar. */
	bool HasArrived(const FRun& Run)
	{
		return Run.Outcome == EHMPreciseOutcome::Arrived && Run.bFinite && Run.Error <= MaxError && Run.YawError <= MaxYawError
			&& Run.Overshoot <= MaxOvershoot && Run.NumReversals == 0 && Run.FinalInput == 0.0;
	}

	FString Describe(const TCHAR* What, double Distance, const FScenario& Scenario, const FRun& Run)
	{
		return FString::Printf(TEXT("%s, %.0f cm a %d fps: %s em %.2f s, erro %.2f cm e %.1f graus, passou %.2f cm, %d inversões"), What, Distance,
			Scenario.FrameRate, LexToString(Run.Outcome), Run.Time, Run.Error, Run.YawError, Run.Overshoot, Run.NumReversals);
	}

	void TestOutcome(FAutomationTestBase& Test, const TCHAR* What, EHMPreciseOutcome Actual, EHMPreciseOutcome Expected)
	{
		Test.TestEqual(What, LexToString(Actual), LexToString(Expected));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveFrameRateTest, "HumanMotion.Core.PreciseMove.FrameRate", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveFrameRateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	for (const double Distance : Distances)
	{
		double Shortest = std::numeric_limits<double>::max();
		double Longest = 0.0;
		for (const int32 FrameRate : FrameRates)
		{
			FScenario Scenario = MakeScenario(Distance);
			Scenario.FrameRate = FrameRate;
			const FRun Result = Run(Scenario);
			TestTrue(Describe(TEXT("Taxa fixa"), Distance, Scenario, Result), HasArrived(Result));
			// Mais lento que o passo mais curto da animação só na parada, e mais rápido que a menor parada da locomoção, nunca.
			TestTrue(FString::Printf(TEXT("%.0f cm a %d fps: velocidade ao soltar a entrada %.1f cm/s"), Distance, FrameRate, Result.ReleaseSpeed),
				Result.ReleaseSpeed >= 9.0 && Result.ReleaseSpeed < 20.0);
			Shortest = FMath::Min(Shortest, Result.Time);
			Longest = FMath::Max(Longest, Result.Time);
		}
		// Partida, chegada e fim caem cada um num quadro: a 24 fps, três quadros são 0,125 s.
		TestTrue(FString::Printf(TEXT("%.0f cm: de %.2f a %.2f s conforme a taxa de quadros"), Distance, Shortest, Longest), Longest - Shortest <= 0.125);
	}

	for (const double Distance : Distances)
	{
		for (int32 Seed = 1; Seed <= 10; ++Seed)
		{
			FScenario Scenario = MakeScenario(Distance);
			Scenario.bUnevenFrames = true;
			Scenario.Seed = Seed;
			const FRun Result = Run(Scenario);
			TestTrue(Describe(TEXT("Taxa variável"), Distance, Scenario, Result), HasArrived(Result));
		}
		for (double LongFrameAt = 0.0; LongFrameAt < 2.8; LongFrameAt += 0.05)
		{
			FScenario Scenario = MakeScenario(Distance);
			Scenario.LongFrameAt = LongFrameAt;
			const FRun Result = Run(Scenario);
			TestTrue(Describe(*FString::Printf(TEXT("Quadro de 100 ms em %.2f s"), LongFrameAt), Distance, Scenario, Result), HasArrived(Result));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveRealBrakingTest, "HumanMotion.Core.PreciseMove.RealBraking", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveRealBrakingTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	for (const double Distance : Distances)
	{
		for (const int32 FrameRate : FrameRates)
		{
			// 320 cm/s² é a frenagem de quem só reduz a entrada: nela a margem do planejamento é que segura a chegada, não o conforto.
			for (const double NominalBraking : { 640.0, 320.0 })
			{
				for (const double BrakingScale : { 0.5, 1.0, 2.0 })
				{
					for (const int32 InputDelay : { 0, 1 })
					{
						FScenario Scenario = MakeScenario(Distance);
						Scenario.FrameRate = FrameRate;
						Scenario.NominalBraking = NominalBraking;
						Scenario.Walker.Braking = NominalBraking * BrakingScale;
						Scenario.Walker.BrakingDelay = 0.05;
						Scenario.InputDelay = InputDelay;
						const FString Case = FString::Printf(TEXT("Frenagem de %.0f x %.1f, 50 ms, %d quadro de atraso"), NominalBraking, BrakingScale, InputDelay);
						const FRun Clean = Run(Scenario);
						TestTrue(Describe(*Case, Distance, Scenario, Clean), HasArrived(Clean));
						Scenario.LocationNoise = 0.2;
						Scenario.VelocityNoise = 3.0;
						const FRun Noisy = Run(Scenario);
						TestTrue(Describe(*(Case + TEXT(", com ruído")), Distance, Scenario, Noisy), HasArrived(Noisy));
					}
				}
			}

			// Personagem original andando com a velocidade da corrida, e um que freia também com atrito.
			FScenario Original = MakeScenario(Distance);
			Original.FrameRate = FrameRate;
			Original.Walker.MaxWalkSpeed = Original.NominalSpeed = 500.0;
			Original.Walker.MaxAcceleration = Original.NominalAcceleration = 800.0;
			Original.Walker.Braking = Original.NominalBraking = 500.0;
			const FRun OriginalResult = Run(Original);
			TestTrue(Describe(TEXT("Original"), Distance, Original, OriginalResult), HasArrived(OriginalResult));
			Original.Walker.BrakingFrictionFactor = 2.0;
			const FRun FrictionResult = Run(Original);
			TestTrue(Describe(TEXT("Frenagem com atrito"), Distance, Original, FrictionResult), HasArrived(FrictionResult));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveTurningTest, "HumanMotion.Core.PreciseMove.Turning", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveTurningTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	for (const double Distance : { 5.0, 30.0, 55.0, 75.0, 150.0 })
	{
		for (const double Bearing : { 0.0, 90.0, 180.0, -135.0 })
		{
			for (const double FinalYaw : { 0.0, 60.0, 180.0, -90.0 })
			{
				for (const int32 FrameRate : { 24, 60, 144 })
				{
					FScenario Scenario = MakeScenario(Distance, Bearing);
					Scenario.Request.Yaw = FinalYaw;
					Scenario.FrameRate = FrameRate;
					const FRun Result = Run(Scenario);
					const FString What = Describe(*FString::Printf(TEXT("Rumo %.0f, frente final %.0f"), Bearing, FinalYaw), Distance, Scenario, Result);
					const bool bPostural = Distance <= Scenario.Request.PosturalDistance;
					TestTrue(What, bPostural ? Result.Outcome == EHMPreciseOutcome::Postural && Result.Traveled == 0.0 && Result.YawError <= MaxYawError : HasArrived(Result));
					TestTrue(FString::Printf(TEXT("%s: giro a %.0f graus/s e %.0f graus/s²"), *What, Result.MaxYawRate, Result.MaxYawAcceleration),
						Result.MaxYawRate <= Scenario.Request.MaxYawRate + 0.01 && Result.MaxYawAcceleration <= Scenario.Request.YawAcceleration + 0.01);

					const double Direct = FMath::Abs(FMath::UnwindDegrees(FinalYaw));
					const double ToPath = FMath::Abs(FMath::UnwindDegrees(Bearing));
					if (Distance <= Scenario.Request.StepDistance)
					{
						// De lado ou de costas: gira só o necessário para a orientação pedida.
						TestNearlyEqual(FString::Printf(TEXT("%s: giro total"), *What), Result.Turned, Direct, 0.5);
					}
					else
					{
						TestTrue(FString::Printf(TEXT("%s: virou %.0f graus antes de andar"), *What, Result.TurnBeforeWalking), Result.TurnBeforeWalking >= ToPath - 45.0);
					}
				}
			}
		}
	}

	// Sem orientação pedida, o corpo fica virado para onde andou, ou não vira.
	FScenario Free = MakeScenario(150.0, 90.0);
	TestNearlyEqual(TEXT("Caminho longo sem orientação: vira para ele"), Run(Free).Turned, 90.0, 0.5);
	Free = MakeScenario(40.0, 90.0);
	TestEqual(TEXT("Caminho curto sem orientação: não vira"), Run(Free).Turned, 0.0);

	// Quem anima o corpo parado precisa saber para onde ele vai virar, e não só quanto já virou neste quadro.
	FHMPreciseMove Move;
	FHMPreciseMoveRequest InPlace;
	InPlace.Yaw = 90.0;
	FHMPreciseMoveSample Sample;
	Sample.MaxSpeed = 165.0;
	Sample.Acceleration = 500.0;
	Sample.Braking = 640.0;
	TestTrue(TEXT("Virar no lugar"), Move.Start(InPlace));
	const FHMPreciseMoveOutput& Output = Move.Update(Sample, 1.0 / 60.0);
	TestTrue(TEXT("Informa a orientação buscada desde o primeiro quadro"), Output.bHasYawGoal && FMath::IsNearlyEqual(Output.YawGoal, 90.0) && FMath::Abs(Output.Yaw) < 5.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveScaleTest, "HumanMotion.Core.PreciseMove.Scale", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveScaleTest::RunTest(const FString& Parameters)
{
	const TPair<double, EHMStepScale> Expected[] = {
		{ 5.0, EHMStepScale::PosturalAdjustment }, { 10.0, EHMStepScale::WeightShift }, { 20.0, EHMStepScale::SmallStep }, { 30.0, EHMStepScale::SmallStep },
		{ 50.0, EHMStepScale::ShortWalk }, { 75.0, EHMStepScale::ShortWalk }, { 100.0, EHMStepScale::ShortWalk }, { 150.0, EHMStepScale::Reposition } };
	for (const TPair<double, EHMStepScale>& Case : Expected)
	{
		TestEqual(FString::Printf(TEXT("%.0f cm"), Case.Key), LexToString(FHMPreciseMove::GetStepScale(Case.Key, 7.0)), LexToString(Case.Value));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveGivesUpTest, "HumanMotion.Core.PreciseMove.GivesUp", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveGivesUpTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	for (const int32 FrameRate : FrameRates)
	{
		FScenario Wall = MakeScenario(50.0);
		Wall.FrameRate = FrameRate;
		Wall.Walker.WallX = 20.0;
		const FRun Blocked = Run(Wall);
		TestOutcome(*this, *FString::Printf(TEXT("Parede no caminho a %d fps"), FrameRate), Blocked.Outcome, EHMPreciseOutcome::Blocked);
		// 20 cm levam cerca de 0,35 s, e a espera é de 0,5 s.
		TestTrue(FString::Printf(TEXT("Desiste da parede em %.2f s"), Blocked.Time), Blocked.Time < 1.2);
		TestEqual(TEXT("Desistiu com a entrada em zero"), Blocked.FinalInput, 0.0);
	}

	FScenario Touching = MakeScenario(50.0);
	Touching.Walker.WallX = 49.0;
	TestOutcome(*this, TEXT("Parede dentro da tolerância"), Run(Touching).Outcome, EHMPreciseOutcome::Arrived);

	FScenario NoTurn = MakeScenario(150.0, 180.0);
	NoTurn.bExecutesTurn = false;
	TestOutcome(*this, TEXT("Giro que ninguém executa"), Run(NoTurn).Outcome, EHMPreciseOutcome::Blocked);

	FScenario Late = MakeScenario(320.0);
	Late.Request.TimeLimit = 1.0;
	TestOutcome(*this, TEXT("Tempo limite"), Run(Late).Outcome, EHMPreciseOutcome::TimedOut);

	// Empurrado para longe em toda parada, até esgotar as correções.
	FHMPreciseMove Move;
	FScenario Pushed = MakeScenario(20.0);
	Pushed.Request.TimeLimit = 30.0;
	FWalker Walker;
	Move.Start(Pushed.Request);
	for (int32 Frame = 0; Frame < 3000 && Move.IsActive(); ++Frame)
	{
		const bool bWasSettling = Move.GetState() == EHMPrecisePhase::Settling;
		Walker.Move(Move.Update(Measure(Pushed, Walker), 1.0 / 60.0).Input, 1.0 / 60.0);
		if (!bWasSettling && Move.GetState() == EHMPrecisePhase::Settling)
		{
			Walker.Location.Y += 10.0;
		}
	}
	TestOutcome(*this, TEXT("Correções esgotadas"), Move.GetResult().Outcome, EHMPreciseOutcome::Missed);
	TestTrue(TEXT("Informa o que faltou"), Move.GetResult().Residual.Size() > Pushed.Request.PosturalDistance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveCancelTest, "HumanMotion.Core.PreciseMove.Cancel", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveCancelTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	for (const int32 FrameRate : FrameRates)
	{
		// Quem consegue frear a 2000 cm/s² também para com calma.
		for (const double Braking : { 640.0, 2000.0 })
		{
			for (double CancelAt = 0.0; CancelAt < 2.0; CancelAt += 0.1)
			{
				FScenario Scenario = MakeScenario(150.0, 90.0);
				Scenario.Request.Yaw = 0.0;
				Scenario.FrameRate = FrameRate;
				Scenario.CancelAt = CancelAt;
				Scenario.Walker.Braking = Scenario.NominalBraking = Braking;
				const FRun Result = Run(Scenario);
				const FString What = FString::Printf(TEXT("Cancelado em %.1f s a %d fps, frenagem %.0f"), CancelAt, FrameRate, Braking);
				TestOutcome(*this, *What, Result.Outcome, EHMPreciseOutcome::Cancelled);
				TestEqual(*FString::Printf(TEXT("%s: entrada final"), *What), Result.FinalInput, 0.0);
				// A 165 cm/s, frear a 230 cm/s² leva 0,7 s; o giro para antes.
				TestTrue(FString::Printf(TEXT("%s: %.2f s para parar"), *What, Result.Time - CancelAt), Result.Time - CancelAt < 0.85);
				TestTrue(FString::Printf(TEXT("%s: perdeu %.0f cm/s² e girou a %.0f graus/s²"), *What, Result.MaxSpeedLoss, Result.MaxYawAcceleration),
					Result.MaxSpeedLoss <= 260.0 && Result.MaxYawAcceleration <= Scenario.Request.YawAcceleration + 0.01);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveImmediateCancelTest, "HumanMotion.Core.PreciseMove.ImmediateCancel", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveImmediateCancelTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	// O jogador retoma o controle no meio do giro e outro o vira: o próximo deslocamento parte do que o corpo faz, não do que o anterior fazia.
	constexpr double DeltaSeconds = 1.0 / 60.0;
	const FScenario Behind = MakeScenario(150.0, 180.0);
	FWalker Walker;
	FHMPreciseMove Move;
	Move.Start(Behind.Request);
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Walker.Yaw = Move.Update(Measure(Behind, Walker), DeltaSeconds).Yaw;
	}
	TestTrue(TEXT("Estava girando"), FMath::Abs(Move.GetOutput().YawRate) > 100.0);
	Move.Cancel(true);
	TestFalse(TEXT("Termina na chamada"), Move.IsActive());
	TestOutcome(*this, TEXT("Resultado imediato"), Move.GetResult().Outcome, EHMPreciseOutcome::Cancelled);
	TestEqual(TEXT("Entrada zero"), Move.GetOutput().Input.Size(), 0.0);

	Walker.Yaw = FMath::UnwindDegrees(Walker.Yaw + 15.0);
	FHMPreciseMoveRequest Next;
	Next.Location = FVector2D(3.0, 0.0);
	Next.Yaw = FMath::UnwindDegrees(Walker.Yaw + 90.0);
	TestTrue(TEXT("Novo pedido"), Move.Start(Next));
	const FHMPreciseMoveOutput& Output = Move.Update(Measure(Behind, Walker), DeltaSeconds);
	const double FastestStart = Next.YawAcceleration * DeltaSeconds;
	TestTrue(FString::Printf(TEXT("Gira a partir do repouso: %.1f graus/s"), Output.YawRate), FMath::Abs(Output.YawRate) <= FastestStart + 0.01);
	const double Jump = FMath::Abs(FMath::FindDeltaAngleDegrees(Walker.Yaw, Output.Yaw));
	TestTrue(FString::Printf(TEXT("Sem salto de orientação: %.2f graus"), Jump), Jump <= FastestStart * DeltaSeconds);

	Move.Cancel(true);
	Move.Cancel();
	TestFalse(TEXT("Cancelar o que já terminou não o reabre"), Move.IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveRetargetTest, "HumanMotion.Core.PreciseMove.Retarget", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveRetargetTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	// O alvo anda enquanto o corpo se aproxima, e o ponto é pedido de novo. Nos últimos centímetros isso não pode virar uma parada seca com o
	// resto por conta da postura.
	for (const int32 FrameRate : FrameRates)
	{
		for (double RetargetAt = 8.0; RetargetAt > 1.5; RetargetAt -= 0.5)
		{
			for (const FVector2D& Shift : { FVector2D(0.0, 0.0), FVector2D(3.0, 0.0), FVector2D(2.0, 2.0) })
			{
				FScenario Scenario = MakeScenario(60.0);
				FWalker Walker;
				FHMPreciseMove Move;
				Move.Start(Scenario.Request);
				double ReleaseSpeed = 0.0;
				bool bRetargeted = false;
				for (int32 Frame = 0; Frame < 10 * FrameRate && Move.IsActive(); ++Frame)
				{
					if (!bRetargeted && FVector2D::Distance(Walker.Location, Scenario.Request.Location) <= RetargetAt)
					{
						bRetargeted = true;
						Scenario.Request.Location += Shift;
						Move.Start(Scenario.Request);
					}
					Walker.Move(Move.Update(Measure(Scenario, Walker), 1.0 / FrameRate).Input, 1.0 / FrameRate);
					ReleaseSpeed = Move.GetOutput().Input.IsZero() ? ReleaseSpeed : Walker.Velocity.Size();
				}
				const double Error = FVector2D::Distance(Walker.Location, Scenario.Request.Location);
				const FString What = FString::Printf(TEXT("Ponto pedido de novo a %.1f cm, deslocado (%.0f, %.0f), a %d fps: %s, erro %.2f cm, entrada solta a %.0f cm/s"),
					RetargetAt, Shift.X, Shift.Y, FrameRate, LexToString(Move.GetResult().Outcome), Error, ReleaseSpeed);
				TestTrue(What, bRetargeted && Move.GetResult().Outcome == EHMPreciseOutcome::Arrived && Error <= MaxError && ReleaseSpeed < 25.0);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMPreciseMoveInvalidValuesTest, "HumanMotion.Core.PreciseMove.InvalidValues", HumanMotion::PreciseMoveTestsPrivate::TestFlags)
bool FHMPreciseMoveInvalidValuesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PreciseMoveTestsPrivate;

	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Infinity = std::numeric_limits<double>::infinity();

	FHMPreciseMove Move;
	FHMPreciseMoveRequest Request;
	Request.Location = FVector2D(NaN, 0.0);
	TestFalse(TEXT("Ponto não finito"), Move.Start(Request));
	TestOutcome(*this, TEXT("Motivo da recusa"), Move.GetResult().Outcome, EHMPreciseOutcome::Invalid);
	Request = FHMPreciseMoveRequest();
	Request.Yaw = Infinity;
	TestFalse(TEXT("Orientação não finita"), Move.Start(Request));
	Request = FHMPreciseMoveRequest();
	Request.LocationTolerance = 0.0;
	TestFalse(TEXT("Tolerância zero"), Move.Start(Request));
	TestFalse(TEXT("Recusado não fica ativo"), Move.IsActive());

	// Um quadro ruim em cada sete, em cada campo da medida.
	constexpr int32 NumFields = 7;
	for (int32 Field = 0; Field < NumFields; ++Field)
	{
		const FScenario Scenario = MakeScenario(100.0);
		FWalker Walker;
		bool bFinite = true;
		Move.Start(Scenario.Request);
		for (int32 Frame = 0; Frame < 600 && Move.IsActive(); ++Frame)
		{
			FHMPreciseMoveSample Sample = Measure(Scenario, Walker);
			double DeltaSeconds = 1.0 / 60.0;
			double* const Fields[NumFields] = { &Sample.Location.X, &Sample.Velocity.Y, &Sample.Yaw, &Sample.MaxSpeed, &Sample.Acceleration, &Sample.Braking, &DeltaSeconds };
			if (Frame % 7 == 3)
			{
				*Fields[Field] = Frame % 2 == 0 ? NaN : Infinity;
			}
			const FHMPreciseMoveOutput& Output = Move.Update(Sample, DeltaSeconds);
			bFinite &= !Output.Input.ContainsNaN() && FMath::IsFinite(Output.Yaw) && FMath::IsFinite(Output.YawRate);
			Walker.Move(Output.Input, 1.0 / 60.0);
		}
		TestTrue(FString::Printf(TEXT("Campo %d: saída sempre finita"), Field), bFinite);
		TestOutcome(*this, *FString::Printf(TEXT("Campo %d: chega mesmo assim"), Field), Move.GetResult().Outcome, EHMPreciseOutcome::Arrived);
	}

	// Sem medida que preste, não pode andar para sempre.
	Request = FHMPreciseMoveRequest();
	Request.Location = FVector2D(100.0, 0.0);
	Move.Start(Request);
	FHMPreciseMoveSample Broken;
	Broken.Location.X = NaN;
	double Time = 0.0;
	for (; Time < 2.0 && Move.IsActive(); Time += 1.0 / 60.0)
	{
		Move.Update(Broken, 1.0 / 60.0);
	}
	TestTrue(FString::Printf(TEXT("Medida sempre inválida: desiste em %.2f s"), Time), Time < 0.6);
	return true;
}

#endif
