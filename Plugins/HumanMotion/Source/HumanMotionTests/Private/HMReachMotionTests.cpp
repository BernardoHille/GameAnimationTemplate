// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Animation/HMBodyMechanicsSolver.h"
#include "CoreMinimal.h"
#include "Interaction/HMReachMotion.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMReachTypes.h"
#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Testes do movimento da mão no tempo. Os valores esperados saem da definição escrita nos cabeçalhos ou da geometria da cena, nunca da
 * saída do código.
 */
namespace HumanMotion::ReachMotionTestsPrivate
{
	using namespace HumanMotion::Reach;

	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Infinity = std::numeric_limits<double>::infinity();

	// --- Cena ---------------------------------------------------------------------------------------------------

	/** Braços do corpo medido no esqueleto, em pé e relaxado, no referencial do corpo. */
	FHMArmGeometry MakeRelaxedArm(EHMHand Hand)
	{
		FHMArmGeometry Arm;
		Arm.bValid = true;
		const bool bLeft = Hand == EHMHand::Left;
		Arm.Shoulder = bLeft ? FVector(0.037, -18.106, 132.023) : FVector(-2.969, 16.963, 131.581);
		Arm.Elbow = bLeft ? FVector(-2.896, -24.190, 106.241) : FVector(-5.503, 23.103, 105.771);
		Arm.Wrist = bLeft ? FVector(3.269, -26.153, 84.849) : FVector(0.461, 26.932, 84.575);
		Arm.UpperLength = 26.65f;
		Arm.LowerLength = 22.35f;
		Arm.PalmOffset = FVector(7.5, 0.0, 2.3);
		Arm.FingertipOffset = FVector(17.0, 0.0, 0.8);
		return Arm;
	}

	/** Um alcance de uma mão até um ponto de uma superfície. */
	struct FReachCase
	{
		FReachCase(EHMHand InHand, const FVector& Contact, const FVector& Normal)
			: Hand(InHand)
			, Arm(MakeRelaxedArm(InHand))
		{
			Goal.Location = Contact;
			Goal.Normal = Normal;
			// Palma contra a superfície; os dedos seguem do ombro para o alvo num tampo, e para cima numa parede.
			const FVector Fingers = FMath::Abs(Normal.Z) > 0.5 ? (Contact - Arm.Shoulder).GetSafeNormal2D() : FVector::UpVector;
			EndRotation = FRotationMatrix::MakeFromXZ(Fingers, -Normal).ToQuat();
			const FVector ToThigh(0.0, Hand == EHMHand::Left ? 1.0 : -1.0, 0.0);
			StartRotation = FRotationMatrix::MakeFromXZ(Arm.Wrist - Arm.Elbow, ToThigh).ToQuat();
			Wrist = Contact - EndRotation.RotateVector(Arm.PalmOffset);
		}

		bool Reach(int32 Detour)
		{
			return MakeReachPath(Timing, Hand, Arm.Shoulder, Arm.Wrist, Goal, Wrist, Arm.Shoulder + Lean, Detour, Path);
		}

		void Retract(EReturnRoute Route = EReturnRoute::OverEdge)
		{
			Path = MakeRetractPath(Timing, Hand, Arm.Shoulder + Lean, Wrist, Arm.Shoulder, Arm.Wrist, Goal.Normal, Route);
		}

		FVector GetWrist(double S) const
		{
			return FMath::Lerp(Arm.Wrist, Wrist, S) + Path.GetOffset(S);
		}

		double GetPreContactStart() const
		{
			return Path.GetPreContactStart(FVector::Dist(Arm.Wrist, Wrist));
		}

		/** A mão vai com o antebraço, com o cotovelo na dobra natural, e gira a partir daí para o contato: como na pose. */
		FQuat GetHandRotation(double S) const
		{
			const FVector ToWrist = GetWrist(S) - Arm.Shoulder;
			const double Upper = Arm.UpperLength;
			const double Lower = Arm.LowerLength;
			const double Distance = FMath::Clamp(ToWrist.Size(), Upper - Lower + 0.1, Upper + Lower - 0.1);
			const FVector Axis = ToWrist.GetSafeNormal();
			const double Along = (Upper * Upper + Distance * Distance - Lower * Lower) / (2.0 * Distance);
			const FVector Bend = HumanMotion::BodyMechanics::FElbowFrame::Make(HumanMotion::BodyMechanics::FBodyFrame::Make(FVector::ForwardVector), Hand == EHMHand::Left).GetNaturalBend(Axis);
			const FVector Elbow = Axis * Along + Bend * FMath::Sqrt(FMath::Max(Upper * Upper - Along * Along, 0.0));
			const FQuat Carried = FQuat::FindBetweenVectors(Arm.Wrist - Arm.Elbow, Axis * Distance - Elbow) * StartRotation;
			return FQuat::Slerp(Carried, EndRotation, GetHandTurn(S));
		}

		/** Folga entre a mão e um tampo maciço cuja borda está a Edge do corpo. A mão vai do punho à ponta dos dedos e afina na ponta. */
		double GetTableClearance(double S, double Edge, double Top) const
		{
			const FQuat Rotation = GetHandRotation(S);
			double Clearance = UE_DOUBLE_BIG_NUMBER;
			for (int32 Index = 0; Index <= 10; ++Index)
			{
				const double Along = Arm.FingertipOffset.X * Index / 10.0;
				const double Radius = FMath::GetMappedRangeValueClamped(FVector2D(Arm.PalmOffset.X, Arm.FingertipOffset.X), FVector2D(Arm.PalmOffset.Z, Arm.FingertipOffset.Z), Along);
				const FVector Point = GetWrist(S) + Rotation.RotateVector(FVector(Along, 0.0, 0.0));
				const FVector2D Outside(FMath::Max(Edge - Point.X, 0.0), FMath::Max(Point.Z - Top, 0.0));
				const double Distance = Outside.IsZero() ? -FMath::Min(Point.X - Edge, Top - Point.Z) : Outside.Size();
				Clearance = FMath::Min(Clearance, Distance - Radius);
			}
			return Clearance;
		}

		FHMReachTiming Timing;
		EHMHand Hand;
		FHMArmGeometry Arm;
		FHMReachGoal Goal;
		FVector Wrist = FVector::ZeroVector;
		/** Quanto o tronco leva o ombro até a mão chegar. */
		FVector Lean = FVector::ZeroVector;
		FQuat StartRotation = FQuat::Identity;
		FQuat EndRotation = FQuat::Identity;
		FHandPath Path;
	};

	/** Segue uma transição quadro a quadro e guarda o que ela alcançou. */
	struct FRun
	{
		void Advance(FTransition& Transition, double Seconds, double Step = 0.001)
		{
			const int32 NumSteps = FMath::RoundToInt32(Seconds / Step);
			for (int32 Index = 0; Index < NumSteps; ++Index)
			{
				const double Before = Transition.GetValue();
				const double OldVelocity = Transition.GetVelocity();
				Transition.Update(Step);
				Lowest = FMath::Min(Lowest, Transition.GetValue());
				Highest = FMath::Max(Highest, Transition.GetValue());
				// Valor contra velocidade: a diferença de um passo é a média das velocidades nas pontas dele, a menos do jerk.
				const double Slope = (Transition.GetValue() - Before) / Step;
				SlopeError = FMath::Max(SlopeError, FMath::Abs(Slope - 0.5 * (OldVelocity + Transition.GetVelocity())));
				MaxAcceleration = FMath::Max(MaxAcceleration, FMath::Abs(Transition.GetVelocity() - OldVelocity) / Step);
			}
		}

		double Lowest = UE_DOUBLE_BIG_NUMBER;
		double Highest = -UE_DOUBLE_BIG_NUMBER;
		double SlopeError = 0.0;
		double MaxAcceleration = 0.0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMinimumJerkTest, "HumanMotion.Core.ReachMotion.MinimumJerk", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreMinimumJerkTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	double WorstError = 0.0;
	for (int32 Index = 0; Index <= 100; ++Index)
	{
		const double T = Index / 100.0;
		WorstError = FMath::Max(WorstError, FMath::Abs(GetMinimumJerk(T) - (10.0 * FMath::Pow(T, 3.0) - 15.0 * FMath::Pow(T, 4.0) + 6.0 * FMath::Pow(T, 5.0))));
	}
	TestTrue(TEXT("Com o pico no meio, é 10t³ - 15t⁴ + 6t⁵"), WorstError < 1.0e-12);

	for (const double Peak : { 0.25, 0.4, 0.5, 0.6 })
	{
		constexpr double Step = 1.0e-4;
		double Fastest = 0.0;
		double FastestTime = 0.0;
		bool bForward = true;
		for (int32 Index = 0; Index < 10000; ++Index)
		{
			const double Speed = (GetMinimumJerk((Index + 1) * Step, Peak) - GetMinimumJerk(Index * Step, Peak)) / Step;
			bForward &= Speed >= 0.0;
			if (Speed > Fastest)
			{
				Fastest = Speed;
				FastestTime = (Index + 0.5) * Step;
			}
		}
		const auto What = [Peak](const TCHAR* Text) { return FString::Printf(TEXT("Pico em %.2f: %s"), Peak, Text); };
		TestTrue(What(TEXT("nunca volta")), bForward);
		TestNearlyEqual(What(TEXT("a velocidade é maior no instante pedido")), FastestTime, Peak, 0.001);
		TestEqual(What(TEXT("começa em 0")), GetMinimumJerk(0.0, Peak), 0.0);
		TestNearlyEqual(What(TEXT("termina em 1")), GetMinimumJerk(1.0, Peak), 1.0, 1.0e-12);
		// Sem velocidade nem aceleração nas pontas, o que se anda perto delas é da ordem de t³.
		TestTrue(What(TEXT("sai do repouso")), GetMinimumJerk(0.001, Peak) < 1.0e-6);
		TestTrue(What(TEXT("chega ao repouso")), 1.0 - GetMinimumJerk(0.999, Peak) < 1.0e-6);
	}
	TestEqual(TEXT("Antes do começo"), GetMinimumJerk(-1.0, 0.4), 0.0);
	TestNearlyEqual(TEXT("Depois do fim"), GetMinimumJerk(2.0, 0.4), 1.0, 1.0e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTransitionInterruptionTest, "HumanMotion.Core.ReachMotion.Interruption", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreTransitionInterruptionTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	// Ida interrompida em cada ponto por um cancelamento comum, um urgente, um lento e um pedido de continuar.
	FRandomStream Random(2026);
	double WorstVelocityJump = 0.0;
	double WorstExcursion = -UE_DOUBLE_BIG_NUMBER;
	double WorstEnd = 0.0;
	FRun All;
	for (int32 Case = 0; Case < 400; ++Case)
	{
		FTransition Transition;
		Transition.Start(1.0, Random.FRandRange(0.45f, 1.5f), 0.4);
		const int32 NumRequests = 1 + Case % 4;
		for (int32 Request = 0; Request < NumRequests; ++Request)
		{
			All.Advance(Transition, Random.FRandRange(0.02f, 0.6f));
			const double Velocity = Transition.GetVelocity();
			const double Value = Transition.GetValue();
			Transition.Start(Random.FRand() < 0.5f ? 0.0 : 1.0, Request % 2 == 0 ? 0.18 : Random.FRandRange(0.3f, 1.5f), 0.4);
			WorstVelocityJump = FMath::Max3(WorstVelocityJump, FMath::Abs(Transition.GetVelocity() - Velocity), FMath::Abs(Transition.GetValue() - Value));
		}
		All.Advance(Transition, 1.6);
		TestTrue(TEXT("Termina"), Transition.IsDone());
		WorstEnd = FMath::Max(WorstEnd, FMath::Abs(Transition.GetValue() - Transition.GetTarget()) + FMath::Abs(Transition.GetVelocity()));
	}
	TestEqual(TEXT("Um novo pedido não mexe no valor nem na velocidade"), WorstVelocityJump, 0.0);
	TestEqual(TEXT("Termina parado no alvo"), WorstEnd, 0.0);
	TestTrue(FString::Printf(TEXT("Entre os alvos 0 e 1 o valor fica em 0..1 (%.6f a %.6f)"), All.Lowest, All.Highest), All.Lowest > -1.0e-4 && All.Highest < 1.0001);
	TestTrue(FString::Printf(TEXT("A velocidade é a derivada do valor (erro %.4f)"), All.SlopeError), All.SlopeError < 0.02);

	// Quem muda de ideia várias vezes em décimos de segundo é pego com pouca velocidade e muita aceleração, que também não pode levar o
	// movimento para fora do intervalo.
	struct FRequest
	{
		double Wait;
		double Target;
		double Duration;
	};
	const TArray<FRequest> Chains[] = {
		{ { 0.0, 1.0, 0.139 }, { 0.051, 0.0, 0.129 }, { 0.030, 1.0, 1.128 } },
		{ { 0.0, 1.0, 0.155 }, { 0.042, 0.0, 0.122 }, { 0.032, 1.0, 0.818 }, { 0.459, 1.0, 1.036 } },
		{ { 0.0, 1.0, 0.661 }, { 0.319, 0.0, 0.145 }, { 0.054, 1.0, 0.129 }, { 0.031, 0.0, 0.891 } }
	};
	FRun Hasty;
	for (const TArray<FRequest>& Chain : Chains)
	{
		FTransition Transition;
		for (const FRequest& Request : Chain)
		{
			Hasty.Advance(Transition, Request.Wait);
			Transition.Start(Request.Target, Request.Duration, 0.4);
		}
		Hasty.Advance(Transition, 1.3);
	}
	TestTrue(FString::Printf(TEXT("Também com pedidos seguidos (%.6f a %.6f)"), Hasty.Lowest, Hasty.Highest), Hasty.Lowest > -1.0e-4 && Hasty.Highest < 1.0001);
	TestTrue(FString::Printf(TEXT("Sem tranco para caber nele (%.0f por s²)"), Hasty.MaxAcceleration), Hasty.MaxAcceleration < 1000.0);

	// Alvos quaisquer: passa do intervalo entre o começo e o fim só o que a velocidade obriga. A aceleração sai de dois quadros vizinhos.
	for (int32 Case = 0; Case < 400; ++Case)
	{
		constexpr double Step = 1.0e-5;
		FTransition Transition;
		Transition.Start(1.0, Random.FRandRange(0.45f, 1.5f), 0.4);
		Transition.Update(Random.FRandRange(0.05f, 1.0f));
		const double OldVelocity = Transition.GetVelocity();
		Transition.Update(Step);
		const double Acceleration = (Transition.GetVelocity() - OldVelocity) / Step;
		const double Allowed = 0.075 * FMath::Abs(Transition.GetVelocity()) + 0.0019 * FMath::Abs(Acceleration) + 1.0e-4;
		const double From = Transition.GetValue();
		const double Target = Random.FRandRange(-0.5f, 1.5f);
		Transition.Start(Target, Random.FRandRange(0.15f, 2.0f));
		FRun Run;
		Run.Advance(Transition, 2.1);
		WorstExcursion = FMath::Max3(WorstExcursion, Run.Highest - FMath::Max(From, Target) - Allowed, FMath::Min(From, Target) - Run.Lowest - Allowed);
	}
	TestTrue(FString::Printf(TEXT("Excursão dentro do limite (sobra %.5f)"), -WorstExcursion), WorstExcursion <= 0.0);

	// Aceleração contínua no instante da interrupção: a mudança encolhe junto com o passo.
	const auto GetAccelerationJump = [](double Step)
	{
		double Worst = 0.0;
		for (int32 Index = 1; Index < 20; ++Index)
		{
			FTransition Before;
			Before.Start(1.0, 0.9, 0.4);
			Before.Update(0.9 * Index / 20.0);
			FTransition After = Before;
			After.Start(0.0, 0.45);
			Before.Update(Step);
			After.Update(Step);
			Worst = FMath::Max(Worst, FMath::Abs(After.GetVelocity() - Before.GetVelocity()) / Step);
		}
		return Worst;
	};
	const double Coarse = GetAccelerationJump(1.0e-3);
	const double Fine = GetAccelerationJump(1.0e-4);
	TestTrue(FString::Printf(TEXT("Aceleração contínua na interrupção (%.4f com 1 ms, %.4f com 0,1 ms)"), Coarse, Fine), Fine < 0.15 * Coarse);

	// Repetir o pedido em curso não muda nada.
	FTransition Kept;
	Kept.Start(1.0, 1.0);
	Kept.Update(0.37);
	FTransition Repeated = Kept;
	Repeated.Start(1.0, Repeated.GetRemaining());
	Kept.Update(0.3);
	Repeated.Update(0.3);
	TestNearlyEqual(TEXT("Pedir de novo o mesmo alvo com o tempo que resta não muda a curva"), Repeated.GetValue(), Kept.GetValue(), 1.0e-9);

	// Do repouso, a curva é a do jerk mínimo, com o pico pedido.
	FTransition Rested;
	Rested.Reset(2.0);
	Rested.Start(5.0, 0.8, 0.3);
	double RestError = 0.0;
	for (int32 Index = 1; Index < 80; ++Index)
	{
		Rested.Update(0.01);
		RestError = FMath::Max(RestError, FMath::Abs(Rested.GetValue() - (2.0 + 3.0 * GetMinimumJerk(Index / 80.0, 0.3))));
	}
	TestTrue(TEXT("Do repouso, é o jerk mínimo com o pico pedido"), RestError < 1.0e-9);

	FTransition Jump;
	Jump.Start(0.7, 0.0);
	TestTrue(TEXT("Duração zero salta"), Jump.GetValue() == 0.7 && Jump.GetVelocity() == 0.0 && Jump.IsDone());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTransitionFrameRateTest, "HumanMotion.Core.ReachMotion.FrameRate", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreTransitionFrameRateTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	// Os pedidos caem em múltiplos de 1/6 s, comuns a todas as taxas. A referência avança de 1/6 em 1/6 de uma vez.
	const auto Run = [](int32 FrameRate, bool bHitch)
	{
		TArray<double> Values;
		FTransition Transition;
		Transition.Start(1.0, 0.9, 0.4);
		const int32 PerSlot = FrameRate / 6;
		for (int32 Slot = 1; Slot <= 18; ++Slot)
		{
			int32 Remaining = PerSlot;
			if (bHitch && Slot % 3 == 1)
			{
				// Um quadro de cerca de 100 ms no lugar de vários.
				const int32 Skipped = FMath::RoundToInt32(0.1 * FrameRate);
				Transition.Update(static_cast<double>(Skipped) / FrameRate);
				Remaining -= Skipped;
			}
			for (; Remaining > 0; --Remaining)
			{
				Transition.Update(1.0 / FrameRate);
			}
			Values.Add(Transition.GetValue());
			if (Slot == 3 || Slot == 11)
			{
				Transition.Start(0.0, Slot == 3 ? 0.45 : 0.7, 0.4);
			}
			else if (Slot == 5)
			{
				Transition.Start(1.0, 0.8, 0.4);
			}
		}
		return Values;
	};
	const TArray<double> Reference = Run(6, false);
	for (const int32 FrameRate : { 24, 30, 60, 120, 144 })
	{
		for (const bool bHitch : { false, true })
		{
			const TArray<double> Values = Run(FrameRate, bHitch);
			double Worst = 0.0;
			for (int32 Index = 0; Index < Values.Num(); ++Index)
			{
				Worst = FMath::Max(Worst, FMath::Abs(Values[Index] - Reference[Index]));
			}
			TestTrue(FString::Printf(TEXT("%d quadros por segundo%s: diferença %.1e"), FrameRate, bHitch ? TEXT(", com quadros de 100 ms") : TEXT(""), Worst), Worst < 1.0e-9);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachMotionInvalidTest, "HumanMotion.Core.ReachMotion.InvalidData", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreReachMotionInvalidTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	for (const double Bad : { NaN, Infinity, -Infinity })
	{
		FTransition Transition;
		Transition.Start(1.0, 0.8, 0.4);
		Transition.Update(0.3);
		const double Value = Transition.GetValue();
		Transition.Update(Bad);
		Transition.Update(-0.1);
		Transition.Start(Bad, 0.5);
		Transition.Start(0.0, Bad);
		TestTrue(TEXT("Tempo, alvo e duração inválidos não mexem no movimento"), Transition.GetValue() == Value && Transition.GetTarget() == 1.0);
		Transition.Update(0.5);
		TestEqual(TEXT("Que segue até o alvo"), Transition.GetValue(), 1.0);
		Transition.Reset(Bad);
		TestEqual(TEXT("Reset inválido fica onde está"), Transition.GetValue(), 1.0);
		Transition.Start(0.0, 0.5, Bad);
		Transition.Update(0.2);
		TestTrue(TEXT("Pico inválido vale o do meio"), FMath::IsNearlyEqual(Transition.GetValue(), 1.0 - GetMinimumJerk(0.4), 1.0e-9));

		FHMReachTiming Timing;
		TestEqual(TEXT("Distância inválida vale zero"), GetReachDuration(Timing, Bad, 0.0), GetReachDuration(Timing, 0.0, 0.0));
		Timing.ReachBase = static_cast<float>(Bad);
		TestTrue(TEXT("Perfil inválido dá uma duração utilizável"), FMath::IsWithinInclusive(GetReachDuration(Timing, 50.0, 0.5), 0.1, 1.5));

		FReachCase Scene(EHMHand::Right, FVector(50.0, 17.0, 75.0), FVector::UpVector);
		TestTrue(TEXT("Caminho válido"), Scene.Reach(0));
		TestTrue(TEXT("Posição inválida no caminho"), Scene.Path.GetOffset(Bad).IsZero());
		TestTrue(TEXT("Distância inválida no caminho"), FMath::IsWithinInclusive(Scene.Path.GetPreContactStart(Bad), 0.0, 1.0));
		FReachCase Broken = Scene;
		Broken.Wrist.X = Bad;
		TestFalse(TEXT("Alvo inválido não tem caminho"), Broken.Reach(0));
		TestTrue(TEXT("E o desvio é nulo"), Broken.Path.GetOffset(0.5).IsZero());
		Broken.Retract();
		TestTrue(TEXT("Nem volta"), Broken.Path.GetOffset(0.5).IsZero());
		Scene.Goal.Normal.X = Bad;
		Scene.Timing.PathArc = static_cast<float>(Bad);
		TestTrue(TEXT("Normal e curvatura inválidas são ignoradas"), Scene.Reach(0) && !Scene.Path.GetOffset(0.5).ContainsNaN());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachDurationTest, "HumanMotion.Core.ReachMotion.Duration", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreReachDurationTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	FHMReachTiming Timing;
	Timing.ReachBase = 0.4f;
	Timing.ReachPerMeter = 0.5f;
	Timing.ReachPerEffort = 0.3f;
	Timing.MinReachTime = 0.45f;
	Timing.MaxReachTime = 1.2f;
	TestNearlyEqual(TEXT("Base + meio metro + metade do esforço"), GetReachDuration(Timing, 50.0, 0.5), 0.4 + 0.25 + 0.15, 1.0e-6);
	TestNearlyEqual(TEXT("Nunca menos que o mínimo"), GetReachDuration(Timing, 0.0, 0.0), 0.45, 1.0e-6);
	TestNearlyEqual(TEXT("Nem mais que o máximo"), GetReachDuration(Timing, 500.0, 1.0), 1.2, 1.0e-6);
	TestNearlyEqual(TEXT("O esforço satura em 1"), GetReachDuration(Timing, 50.0, 3.0), 0.4 + 0.25 + 0.3, 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachArrivalTest, "HumanMotion.Core.ReachMotion.ArrivalAlongNormal", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreReachArrivalTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	FRandomStream Random(7);
	const FHMReachTiming Timing;
	const FVector Shoulder(-3.0, 17.0, 131.0);
	for (const double Distance : { 3.0, 8.0, 12.0, 20.0, 50.0, 100.0 })
	{
		// Num percurso curto a distância de pré-contato se reduz à metade dele.
		const double PreContact = FMath::Min(static_cast<double>(Timing.PreContactDistance), 0.5 * Distance);
		double Lateral = 0.0;
		double StartError = 0.0;
		double Deepest = 0.0;
		double Ends = 0.0;
		for (int32 Case = 0; Case < 200; ++Case)
		{
			const FVector End(Random.FRandRange(20.0f, 60.0f), Random.FRandRange(-30.0f, 40.0f), Random.FRandRange(20.0f, 190.0f));
			const FVector Start = End + Random.VRand() * Distance;
			FHMReachGoal Goal;
			Goal.Location = End;
			Goal.Normal = Random.VRand();
			if (((Start - End) | Goal.Normal) < 0.0)
			{
				Goal.Normal *= -1.0;
			}
			FHandPath Path;
			if (Case % 8 < 7)
			{
				MakeReachPath(Timing, EHMHand::Right, Shoulder, Start, Goal, End, Shoulder, Case % 8, Path);
			}
			else
			{
				Path = MakeRetractPath(Timing, EHMHand::Right, Shoulder, End, Shoulder, Start, Goal.Normal);
			}
			const auto GetPosition = [&](double S) { return FVector((Start - End) * (1.0 - S) + Path.GetOffset(S)); };
			const double PreContactStart = Path.GetPreContactStart(Distance);
			StartError = FMath::Max(StartError, FMath::Abs((GetPosition(PreContactStart) | Goal.Normal) - PreContact));
			Ends = FMath::Max3(Ends, Path.GetOffset(1.0e-9).Size(), Path.GetOffset(1.0 - 1.0e-9).Size());
			for (int32 Index = 0; Index <= 100; ++Index)
			{
				const FVector Position = GetPosition(Index / 100.0);
				Deepest = FMath::Min(Deepest, Position | Goal.Normal);
				if (Index / 100.0 >= PreContactStart)
				{
					Lateral = FMath::Max(Lateral, FVector::VectorPlaneProject(Position, Goal.Normal).Size());
				}
			}
		}
		const auto What = [Distance](const TCHAR* Text, double Error) { return FString::Printf(TEXT("%.0f cm: %s (%.4f cm)"), Distance, Text, Error); };
		TestTrue(What(TEXT("no pré-contato a mão está sobre a normal"), Lateral), Lateral < 0.2);
		TestTrue(What(TEXT("e ele começa à distância certa"), StartError), StartError < 0.2);
		TestTrue(What(TEXT("a mão não atravessa a superfície"), Deepest), Deepest > -1.0e-6);
		TestTrue(What(TEXT("sem desvio nas pontas"), Ends), Ends < 1.0e-5);
	}

	// Alvo que anda 30 cm durante o alcance: com Span em dia, a chegada continua sobre a normal.
	FReachCase Scene(EHMHand::Right, FVector(50.0, 17.0, 120.0), -FVector::ForwardVector);
	Scene.Reach(0);
	double Lateral = 0.0;
	for (int32 Index = 0; Index <= 100; ++Index)
	{
		const double S = Index / 100.0;
		const FVector Moved = Scene.Wrist + FVector(0.0, 30.0, 10.0) * S;
		Scene.Path.Span = Scene.Arm.Wrist - Moved;
		if (S >= Scene.Path.GetPreContactStart(Scene.Path.Span.Size()))
		{
			const FVector Position = FMath::Lerp(Scene.Arm.Wrist, Moved, S) + Scene.Path.GetOffset(S);
			Lateral = FMath::Max(Lateral, FVector::VectorPlaneProject(Position - Moved, Scene.Goal.Normal).Size());
		}
	}
	TestTrue(FString::Printf(TEXT("Alvo em movimento: desvio lateral %.3f cm"), Lateral), Lateral < 0.2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachTableTest, "HumanMotion.Core.ReachMotion.TableEdge", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreReachTableTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	// Mão pendente ao lado da coxa, com os dedos abaixo do tampo de uma mesa, de uma bancada e de um balcão.
	for (int32 Case = 0; Case < 6; ++Case)
	{
		const EHMHand Hand = Case % 2 == 0 ? EHMHand::Left : EHMHand::Right;
		const double Top = 75.0 + 15.0 * (Case / 2);
		// Do eixo do corpo à borda. Quanto mais alta ela é, mais os dedos já apontam para a frente ao passar por ela.
		const double Edge = Case < 4 ? 20.0 : 25.0;
		const double Margin = Case < 2 ? 2.0 : 0.5;
		const double Side = Hand == EHMHand::Left ? -1.0 : 1.0;
		for (const double Depth : { 35.0, 50.0, 65.0 })
		{
			for (const double Across : { -15.0, 17.0, 40.0 })
			{
				FReachCase Scene(Hand, FVector(Depth, Side * Across, Top), FVector::UpVector);
				// O caminho natural fica de fora: ele conta com a borda perto do alvo, e só vale depois de conferido.
				for (int32 Detour = 1; Detour <= 7; ++Detour)
				{
					const bool bRetract = Detour == 7;
					// O caminho por dentro, último recurso, passa rente à borda: basta não a atravessar.
					const double Least = Detour == 6 ? 0.0 : Margin;
					if (bRetract)
					{
						Scene.Retract();
					}
					else
					{
						Scene.Reach(Detour);
					}
					double Clearance = UE_DOUBLE_BIG_NUMBER;
					const double Last = Scene.GetPreContactStart();
					for (int32 Index = 0; Index <= 60; ++Index)
					{
						Clearance = FMath::Min(Clearance, Scene.GetTableClearance(Last * Index / 60.0, Edge, Top));
					}
					TestTrue(FString::Printf(TEXT("Tampo de %.0f cm, alvo a %.0f, %.0f, %s %d: folga de %.1f cm"), Top, Depth, Side * Across, bRetract ? TEXT("volta") : TEXT("caminho"), Detour, Clearance), Clearance > Least);
				}
			}
		}
	}

	// Sobre uma prateleira à altura do peito falta subir muito: a mão sobe rente ao corpo, sem dar a volta por trás dele. Nem quando acabou
	// de andar e começa com o braço atrás: ao chegar à altura do ombro, ela já está ao lado dele.
	for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
	{
		for (const double Top : { 110.0, 130.0, 150.0 })
		{
			for (const double Depth : { 35.0, 50.0 })
			{
				FReachCase Scene(Hand, FVector(Depth, Hand == EHMHand::Left ? -20.0 : 20.0, Top), FVector::UpVector);
				Scene.Reach(1);
				double Rearmost = UE_DOUBLE_BIG_NUMBER;
				for (int32 Index = 0; Index <= 60; ++Index)
				{
					Rearmost = FMath::Min(Rearmost, Scene.GetWrist(Index / 60.0).X - Scene.Arm.Shoulder.X);
				}
				TestTrue(FString::Printf(TEXT("Prateleira de %.0f cm, alvo a %.0f: a mão passa a %.1f cm atrás do ombro"), Top, Depth, -Rearmost), Rearmost > -12.0);

				if (Top >= 150.0)
				{
					Scene.Arm.Wrist.X -= 20.0;
					Scene.Arm.Elbow.X -= 10.0;
					Scene.Reach(1);
					Rearmost = UE_DOUBLE_BIG_NUMBER;
					for (int32 Index = 0; Index <= 60; ++Index)
					{
						const FVector Swung = Scene.GetWrist(Index / 60.0);
						Rearmost = Swung.Z > Scene.Arm.Shoulder.Z - 10.0 ? FMath::Min(Rearmost, Swung.X - Scene.Arm.Shoulder.X) : Rearmost;
					}
					TestTrue(FString::Printf(TEXT("Prateleira de %.0f cm, alvo a %.0f, braço para trás: à altura do ombro, %.1f cm atrás dele"), Top, Depth, -Rearmost), Rearmost > -12.0);
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachDetourTest, "HumanMotion.Core.ReachMotion.Detours", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreReachDetourTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	const FVector Mirror(1.0, -1.0, 1.0);
	const auto GetExtreme = [](const FHandPath& Path, const FHandPath& Natural, const FVector& Direction)
	{
		double Extreme = 0.0;
		for (double S = 0.05; S < 1.0; S += 0.05)
		{
			const double Difference = (Path.GetOffset(S) - Natural.GetOffset(S)) | Direction;
			Extreme = FMath::Abs(Difference) > FMath::Abs(Extreme) ? Difference : Extreme;
		}
		return Extreme;
	};
	for (const bool bTable : { true, false })
	{
		const FVector Normal = bTable ? FVector::UpVector : -FVector::ForwardVector;
		FReachCase Scene(EHMHand::Right, FVector(50.0, 17.0, bTable ? 75.0 : 120.0), Normal);
		TArray<FHandPath> Paths;
		for (int32 Detour = 0; Scene.Reach(Detour) && Detour < 20; ++Detour)
		{
			Paths.Add(Scene.Path);
		}
		if (!TestEqual(TEXT("O natural e seis alternativas"), Paths.Num(), 7))
		{
			return false;
		}
		TestFalse(TEXT("Não há caminho negativo"), Scene.Reach(-1));
		constexpr double Visible = 3.0;
		if (bTable)
		{
			TestTrue(TEXT("1: sobe antes de avançar"), GetExtreme(Paths[1], Paths[0], FVector::ForwardVector) < -Visible && GetExtreme(Paths[1], Paths[0], FVector::UpVector) > Visible);
		}
		else
		{
			TestTrue(TEXT("1: sem tampo, o próprio caminho natural"), Paths[1].Arc.Equals(Paths[0].Arc, UE_DOUBLE_KINDA_SMALL_NUMBER));
		}
		TestTrue(TEXT("2: mais alto"), GetExtreme(Paths[2], Paths[1], FVector::UpVector) > Visible);
		TestTrue(TEXT("3: mais por fora"), GetExtreme(Paths[3], Paths[1], FVector::RightVector) > Visible);
		TestTrue(TEXT("4: mais alto e por fora"), GetExtreme(Paths[4], Paths[1], FVector::UpVector) > Visible && GetExtreme(Paths[4], Paths[1], FVector::RightVector) > Visible);
		TestTrue(TEXT("5: recolhido"), GetExtreme(Paths[5], Paths[1], FVector::ForwardVector) < -1.0);
		TestTrue(TEXT("6: por dentro"), GetExtreme(Paths[6], Paths[1], FVector::RightVector) < -Visible);

		// Mesmo pedido, espelhado para a outra mão.
		FHMReachGoal Mirrored = Scene.Goal;
		Mirrored.Normal *= Mirror;
		double Difference = 0.0;
		for (int32 Detour = 0; Detour < Paths.Num(); ++Detour)
		{
			FHandPath Left;
			MakeReachPath(Scene.Timing, EHMHand::Left, Scene.Arm.Shoulder * Mirror, Scene.Arm.Wrist * Mirror, Mirrored, Scene.Wrist * Mirror, Scene.Arm.Shoulder * Mirror, Detour, Left);
			for (double S = 0.1; S < 1.0; S += 0.1)
			{
				Difference = FMath::Max(Difference, FVector::Dist(Left.GetOffset(S), Paths[Detour].GetOffset(S) * Mirror));
			}
		}
		TestTrue(TEXT("A outra mão faz o mesmo, espelhado"), Difference < 1.0e-9);
	}

	// O caminho levado para o mundo é o mesmo caminho.
	FReachCase Scene(EHMHand::Right, FVector(50.0, 0.0, 75.0), FVector::UpVector);
	Scene.Reach(0);
	const FTransform ToWorld(FRotator(0.0, 63.0, 0.0), FVector(300.0, -200.0, 50.0), FVector(1.1));
	const FHandPath World = Transform(Scene.Path, ToWorld);
	TestNearlyEqual(TEXT("Em outro referencial"), World.GetOffset(0.4), ToWorld.TransformVector(Scene.Path.GetOffset(0.4)), 1.0e-4f);
	TestNearlyEqual(TEXT("Com a mesma chegada"), World.GetPreContactStart(World.Span.Size()), Scene.GetPreContactStart(), 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreRetractPathTest, "HumanMotion.Core.ReachMotion.Retract", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreRetractPathTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	for (const bool bTable : { true, false })
	{
		FReachCase Reach(EHMHand::Right, FVector(50.0, 17.0, bTable ? 75.0 : 120.0), bTable ? FVector::UpVector : -FVector::ForwardVector);
		FReachCase Retract = Reach;
		// Igual com igual: na mesa, os dois caminhos que passam por uma borda rente ao corpo.
		Reach.Reach(bTable ? 1 : 0);
		Retract.Retract();
		double ReachHeight = 0.0;
		double RetractHeight = 0.0;
		double ReachWidth = 0.0;
		double RetractWidth = 0.0;
		constexpr int32 NumSamples = 50;
		for (int32 Index = 1; Index < NumSamples; ++Index)
		{
			const double S = static_cast<double>(Index) / NumSamples;
			ReachHeight += Reach.GetWrist(S).Z / (NumSamples - 1);
			RetractHeight += Retract.GetWrist(S).Z / (NumSamples - 1);
			ReachWidth += Reach.GetWrist(S).Y / (NumSamples - 1);
			RetractWidth += Retract.GetWrist(S).Y / (NumSamples - 1);
		}
		const FString Where = bTable ? TEXT("Mesa") : TEXT("Parede");
		TestTrue(FString::Printf(TEXT("%s: volta mais baixa (%.1f contra %.1f cm)"), *Where, RetractHeight, ReachHeight), RetractHeight < ReachHeight - 1.0);
		TestTrue(FString::Printf(TEXT("%s: volta mais junto ao corpo (%.1f contra %.1f cm)"), *Where, RetractWidth, ReachWidth), RetractWidth < ReachWidth - 1.0);
		TestTrue(TEXT("Começa no contato"), Retract.GetWrist(1.0).Equals(Retract.Wrist, 1.0e-9));
		TestTrue(TEXT("Termina no repouso"), Retract.GetWrist(0.0).Equals(Retract.Arm.Wrist, 1.0e-9));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreRetractInFrontTest, "HumanMotion.Core.ReachMotion.RetractInFront", HumanMotion::ReachMotionTestsPrivate::TestFlags)
bool FHMCoreRetractInFrontTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	// Mão num corrimão, entre a cintura e o cotovelo. Quem a solta não a leva para trás do ombro: ali o cotovelo só cabe levantado.
	for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
	{
		for (const double Top : { 85.0, 95.0, 105.0 })
		{
			for (const double Depth : { 30.0, 40.0, 50.0 })
			{
				FReachCase Scene(Hand, FVector(Depth, Hand == EHMHand::Left ? -22.0 : 22.0, Top), FVector::UpVector);
				double Rearmost[2] = { UE_DOUBLE_BIG_NUMBER, UE_DOUBLE_BIG_NUMBER };
				double Highest = -UE_DOUBLE_BIG_NUMBER;
				for (const EReturnRoute Route : { EReturnRoute::InFront, EReturnRoute::OverEdge })
				{
					Scene.Retract(Route);
					for (int32 Index = 0; Index <= 60; ++Index)
					{
						const FVector Wrist = Scene.GetWrist(Index / 60.0);
						double& Rear = Rearmost[Route == EReturnRoute::InFront ? 0 : 1];
						// Só enquanto a mão está erguida: em repouso ela pende ao lado do quadril.
						Rear = Wrist.Z > Scene.Arm.Wrist.Z + 12.0 ? FMath::Min(Rear, Wrist.X - Scene.Arm.Shoulder.X) : Rear;
						Highest = Route == EReturnRoute::InFront ? FMath::Max(Highest, Wrist.Z - Scene.Wrist.Z) : Highest;
					}
				}
				const FString Where = FString::Printf(TEXT("Corrimão a %.0f cm de altura e %.0f do corpo"), Top, Depth);
				TestTrue(FString::Printf(TEXT("%s: a mão passa a %.1f cm à frente do ombro; recuando por causa dos dedos, a %.1f"), *Where, Rearmost[0], Rearmost[1]), Rearmost[0] > 0.0 && Rearmost[1] < Rearmost[0]);
				TestTrue(FString::Printf(TEXT("%s: e ainda se ergue %.1f cm sobre ele"), *Where, Highest), Highest > 5.0);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreRetractTuckedTest, "HumanMotion.Core.ReachMotion.RetractTucked", HumanMotion::ReachMotionTestsPrivate::TestFlags)
bool FHMCoreRetractTuckedTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	// Mão perto do corpo, sobre um tampo entre a cintura e o ombro. Ao soltar, o braço se dobra e volta: não se abre para o lado.
	const FVector Leans[] = { FVector::ZeroVector, FVector(10.0, 0.0, -2.0), FVector(23.0, 0.0, -3.0) };
	for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
	{
		const double Outward = Hand == EHMHand::Left ? -1.0 : 1.0;
		for (const EReturnRoute Route : { EReturnRoute::Direct, EReturnRoute::InFront, EReturnRoute::OverEdge })
		{
			double Widest = -UE_DOUBLE_BIG_NUMBER;
			FString Where;
			for (int32 Case = 0; Case < 5 * 6 * 6 * 3; ++Case)
			{
				const FVector Lean = Leans[Case / 180];
				const FVector Wrist(25.0 + 8.0 * (Case % 5), Outward * (-12.0 + 7.0 * (Case / 5 % 6)), 80.0 + 8.0 * (Case / 30 % 6));
				FReachCase Scene(Hand, FVector(62.0, 0.0, 95.0), FVector::UpVector);
				Scene.Lean = Lean;
				Scene.Wrist = FVector(Scene.Arm.Shoulder.X + Wrist.X, Scene.Arm.Shoulder.Y + Wrist.Y, Wrist.Z);
				Scene.Retract(Route);
				// Aberto, medido a partir do ombro, além do que a mão já estava ou do que ela pende em repouso.
				const double Allowed = FMath::Max(Outward * (Wrist.Y - Lean.Y), 10.0);
				for (int32 Index = 0; Index <= 60; ++Index)
				{
					const double S = Index / 60.0;
					const double Wide = Outward * (Scene.GetWrist(S).Y - Scene.Arm.Shoulder.Y - Lean.Y * S * (2.0 - S)) - Allowed;
					if (Wide > Widest)
					{
						Widest = Wide;
						Where = FString::Printf(TEXT("mão a %s do ombro, tronco inclinado %.0f cm"), *Wrist.ToCompactString(), Lean.X);
					}
				}
			}
			TestTrue(FString::Printf(TEXT("Mão %s, volta %d: abre %.1f cm (%s)"), Hand == EHMHand::Left ? TEXT("esquerda") : TEXT("direita"), static_cast<int32>(Route), Widest, *Where), Widest < 14.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachAroundBodyTest, "HumanMotion.Core.ReachMotion.AroundBody", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreReachAroundBodyTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	// A face da esquerda de uma caixa à frente, com a mão direita, e o espelho disso: a mão tem de dar a volta, e o tronco está no meio.
	double Deepest = UE_DOUBLE_BIG_NUMBER;
	FVector Worst = FVector::ZeroVector;
	for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
	{
		const double Outward = Hand == EHMHand::Left ? -1.0 : 1.0;
		for (int32 Case = 0; Case < 5 * 5 * 4 * 2; ++Case)
		{
			const FVector Contact(30.0 + 8.0 * (Case % 5), Outward * (10.0 - 10.0 * (Case / 5 % 5)), 60.0 + 25.0 * (Case / 25 % 4));
			FReachCase Reach(Hand, Contact, FVector(0.0, -Outward, 0.0));
			if (Case < 100)
			{
				Reach.Reach(0);
			}
			else
			{
				Reach.Retract();
			}
			for (int32 Index = 0; Index <= 100; ++Index)
			{
				// Tronco de 19 por 26 cm entre a bacia e os ombros. Em 1 a mão toca a pele.
				const FVector Position = Reach.GetWrist(Index / 100.0);
				const double Depth = Position.Z > 80.0 && Position.Z < 140.0 ? FVector2D(Position.X / 9.5, Position.Y / 13.0).Size() : UE_DOUBLE_BIG_NUMBER;
				if (Depth < Deepest)
				{
					Deepest = Depth;
					Worst = Contact;
				}
			}
		}
	}
	TestTrue(FString::Printf(TEXT("A mão passa pela frente do tronco: %.2f do raio, alvo %s"), Deepest, *Worst.ToCompactString()), Deepest > 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachAroundShoulderTest, "HumanMotion.Core.ReachMotion.AroundShoulder", HumanMotion::ReachMotionTestsPrivate::TestFlags)

bool FHMCoreReachAroundShoulderTest::RunTest(const FString&)
{
	using namespace HumanMotion::ReachMotionTestsPrivate;

	// O tampo de uma caixa quase à altura do ombro, com o tronco inclinado: a mão sobe rente ao corpo enquanto o ombro vem para a frente.
	for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
	{
		const double Outward = Hand == EHMHand::Left ? -1.0 : 1.0;
		double Nearest[2] = { UE_DOUBLE_BIG_NUMBER, UE_DOUBLE_BIG_NUMBER };
		for (int32 Case = 0; Case < 4 * 4 * 3 * 2; ++Case)
		{
			FReachCase Reach(Hand, FVector(62.0 + 7.0 * (Case % 4), Outward * (8.0 + 8.0 * (Case / 4 % 4)), 95.0 + 12.0 * (Case / 16 % 3)), FVector::UpVector);
			Reach.Lean = FVector(23.0, 0.0, -3.0);
			const int32 Way = Case / 48;
			if (Way == 0)
			{
				Reach.Reach(0);
			}
			else
			{
				Reach.Retract();
			}
			for (int32 Index = 0; Index <= 100; ++Index)
			{
				const double S = Index / 100.0;
				Nearest[Way] = FMath::Min(Nearest[Way], FVector::Dist(Reach.GetWrist(S), Reach.Arm.Shoulder + Reach.Lean * (S * (2.0 - S))));
			}
		}
		const TCHAR* Side = Hand == EHMHand::Left ? TEXT("esquerda") : TEXT("direita");
		TestTrue(FString::Printf(TEXT("Mão %s: a ida passa a %.1f cm do ombro"), Side, Nearest[0]), Nearest[0] > 20.0);
		TestTrue(FString::Printf(TEXT("Mão %s: a volta passa a %.1f cm do ombro"), Side, Nearest[1]), Nearest[1] > 20.0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
