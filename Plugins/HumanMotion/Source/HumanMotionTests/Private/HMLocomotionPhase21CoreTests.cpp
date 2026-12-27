// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Animation/HMBodyMechanicsSolver.h"
#include "Animation/HMMotionMatchingLibrary.h"
#include "Animation/HMMotionSet.h"
#include "Animation/TrajectoryTypes.h"
#include "BodyControl/HMBodyControlArbiter.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"
#include "Locomotion/HMLocomotionMath.h"
#include "Misc/AutomationTest.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "UObject/Package.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/** Testes de unidade da fase 2.1. Os valores esperados saem da definição escrita nos cabeçalhos, nunca da saída do código. */
namespace HumanMotion::Phase21CoreTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();

	/** Reta em +X, com a entrada mantida: de -0,5 s a 1 s, a cada 0,05 s. */
	FTransformTrajectory MakeSteadyTrajectory(double Speed)
	{
		FTransformTrajectory Trajectory;
		for (int32 Index = -10; Index <= 20; ++Index)
		{
			FTransformTrajectorySample& Sample = Trajectory.Samples.AddDefaulted_GetRef();
			Sample.TimeInSeconds = static_cast<float>(Index) * 0.05f;
			Sample.Position = FVector(Speed * Sample.TimeInSeconds, 0.0, 10.0);
		}
		return Trajectory;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTrajectoryStopTest, "HumanMotion.Core.Trajectory.Stop", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreTrajectoryStopTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21CoreTestsPrivate;

	// 100 cm/s freando a 200 cm/s²: para em 0,5 s e 25 cm.
	constexpr double Speed = 100.0;
	constexpr double Braking = 200.0;
	constexpr double StopTime = 0.5;
	constexpr double StopDistance = 25.0;
	const FTransformTrajectory Steady = MakeSteadyTrajectory(Speed);
	const FTransformTrajectory Stopped = UHMMotionMatchingLibrary::StopTrajectory(Steady, StopDistance, StopTime);
	if (!TestEqual(TEXT("Mesmo número de amostras"), Stopped.Samples.Num(), Steady.Samples.Num()))
	{
		return false;
	}
	// A posição atual é a da primeira amostra positiva: o tempo da frenagem conta dela.
	const FTransformTrajectorySample* Now = Steady.Samples.FindByPredicate([](const FTransformTrajectorySample& Sample) { return Sample.TimeInSeconds > 0.0f; });
	double PastError = 0.0;
	double FutureError = 0.0;
	for (int32 Index = 0; Index < Steady.Samples.Num(); ++Index)
	{
		const double Elapsed = Steady.Samples[Index].TimeInSeconds - Now->TimeInSeconds;
		if (Elapsed <= UE_KINDA_SMALL_NUMBER)
		{
			PastError = FMath::Max(PastError, FVector::Dist(Stopped.Samples[Index].Position, Steady.Samples[Index].Position));
			continue;
		}
		const double Braked = FMath::Min(Elapsed, StopTime);
		const double Expected = Now->Position.X + Speed * Braked - 0.5 * Braking * FMath::Square(Braked);
		FutureError = FMath::Max(FutureError, FVector::Dist(Stopped.Samples[Index].Position, FVector(Expected, 0.0, 10.0)));
	}
	TestTrue(TEXT("O passado não muda"), PastError == 0.0);
	TestTrue(FString::Printf(TEXT("O futuro segue a frenagem constante (erro %.4f cm)"), FutureError), FutureError < 0.01);

	const auto GetLast = [&Steady](float Distance, float Time) { return UHMMotionMatchingLibrary::StopTrajectory(Steady, Distance, Time).Samples.Last().Position.X; };
	const double Free = Steady.Samples.Last().Position.X;
	TestEqual(TEXT("Tempo zero não altera"), GetLast(25.0f, 0.0f), Free);
	TestEqual(TEXT("Distância negativa não altera"), GetLast(-1.0f, 0.5f), Free);
	TestEqual(TEXT("NaN não altera"), GetLast(NaN, 0.5f), Free);
	TestEqual(TEXT("Nunca alonga"), GetLast(500.0f, 0.5f), Free);
	TestTrue(TEXT("Trajetória vazia"), UHMMotionMatchingLibrary::StopTrajectory(FTransformTrajectory(), 25.0f, 0.5f).Samples.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTurnAboveSpeedTest, "HumanMotion.Core.Locomotion.TurnAboveSpeed", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreTurnAboveSpeedTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21CoreTestsPrivate;
	namespace Locomotion = HumanMotion::Locomotion;

	constexpr float Walk = 165.0f;
	constexpr float Run = 375.0f;
	UHMCharacterLocomotionProfile* Profile = NewObject<UHMCharacterLocomotionProfile>(GetTransientPackage());
	Profile->Walk.Speed = Walk;
	Profile->Run.Speed = Run;
	Profile->Sprint.Speed = 585.0f;
	TestTrue(TEXT("Parado é caminhada"), Locomotion::FindGaitOfSpeed(*Profile, 0.0f) == EHMGait::Walk);
	TestTrue(TEXT("Na velocidade da caminhada"), Locomotion::FindGaitOfSpeed(*Profile, Walk) == EHMGait::Walk);
	TestTrue(TEXT("Entre a caminhada e a corrida"), Locomotion::FindGaitOfSpeed(*Profile, 0.5f * (Walk + Run)) == EHMGait::Run);
	TestTrue(TEXT("Acima da corrida"), Locomotion::FindGaitOfSpeed(*Profile, Run * 1.2f) == EHMGait::Sprint);

	// Curva de 45 graus sem ganhar velocidade, com o mesmo resultado em qualquer taxa de quadros.
	const FVector2D Velocity(375.0, 0.0);
	const FVector2D Direction = FVector2D(1.0, 1.0).GetSafeNormal();
	constexpr float Friction = 6.0f;
	constexpr double Duration = 0.4;
	TArray<FVector2D> Results;
	for (const int32 Rate : { 30, 60, 120 })
	{
		FVector2D Moving = Velocity;
		for (int32 Frame = 0; Frame < FMath::RoundToInt32(Duration * Rate); ++Frame)
		{
			const FVector2D Next = Locomotion::StepTurn(Moving, Direction, Friction, 1.0f / Rate);
			TestTrue(TEXT("Virar não acelera"), Next.Size() <= Moving.Size() + UE_KINDA_SMALL_NUMBER);
			Moving = Next;
		}
		Results.Add(Moving);
	}
	const auto GetAngle = [&Direction](const FVector2D& Value) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Min(Value.GetSafeNormal() | Direction, 1.0))); };
	TestTrue(TEXT("Em 0,4 s o ângulo cai de 45 para menos de 10 graus"), GetAngle(Results[1]) < 10.0);
	TestTrue(TEXT("30 e 120 quadros por segundo concordam"), FMath::Abs(GetAngle(Results[0]) - GetAngle(Results[2])) < 0.5);
	TestTrue(TEXT("Sem atrito nada muda"), Locomotion::StepTurn(Velocity, Direction, 0.0f, 0.1f).Equals(Velocity, 1.0e-6));
	TestTrue(TEXT("Já alinhado nada muda"), Locomotion::StepTurn(Velocity, FVector2D(1.0, 0.0), Friction, 0.1f).Equals(Velocity, 1.0e-6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTrajectoryTurnTest, "HumanMotion.Core.Trajectory.Turn", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreTrajectoryTurnTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21CoreTestsPrivate;

	// Parado, com 90 graus a virar em 0,5 s: a frente gira aos poucos a partir de agora, e a posição não muda.
	constexpr float Angle = 90.0f;
	constexpr float Seconds = 0.5f;
	const FTransformTrajectory Still = MakeSteadyTrajectory(0.0);
	const FTransformTrajectory Turned = UHMMotionMatchingLibrary::TurnTrajectory(Still, Angle, Seconds);
	if (!TestEqual(TEXT("Mesmo número de amostras"), Turned.Samples.Num(), Still.Samples.Num()))
	{
		return false;
	}
	const FTransformTrajectorySample* Now = Still.Samples.FindByPredicate([](const FTransformTrajectorySample& Sample) { return Sample.TimeInSeconds > 0.0f; });
	double YawError = 0.0;
	bool bMoved = false;
	for (int32 Index = 0; Index < Still.Samples.Num(); ++Index)
	{
		const double Elapsed = Still.Samples[Index].TimeInSeconds - Now->TimeInSeconds;
		const double Expected = Angle * FMath::Clamp(Elapsed / Seconds, 0.0, 1.0);
		YawError = FMath::Max(YawError, FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<double>(Turned.Samples[Index].Facing.Rotator().Yaw), Expected)));
		bMoved |= !Turned.Samples[Index].Position.Equals(Still.Samples[Index].Position, 1.0e-6);
	}
	TestTrue(FString::Printf(TEXT("O passado fica e o futuro gira (erro de %.3f graus)"), YawError), YawError < 0.01);
	TestFalse(TEXT("Nenhuma posição muda"), bMoved);
	TestTrue(TEXT("Para o outro lado"), FMath::Abs(UHMMotionMatchingLibrary::TurnTrajectory(Still, -Angle, Seconds).Samples.Last().Facing.Rotator().Yaw + Angle) < 0.01);
	TestTrue(TEXT("Sem prazo, já está virada na amostra seguinte"), FMath::Abs(UHMMotionMatchingLibrary::TurnTrajectory(Still, Angle, 0.0f).Samples.Last().Facing.Rotator().Yaw - Angle) < 0.01);
	for (const float Bad : { 0.0f, 0.5f, NaN })
	{
		TestTrue(TEXT("Giro nulo ou inválido: nada muda"), UHMMotionMatchingLibrary::TurnTrajectory(Still, Bad, Seconds).Samples.Last().Facing.Equals(Still.Samples.Last().Facing));
	}
	TestTrue(TEXT("Trajetória vazia"), UHMMotionMatchingLibrary::TurnTrajectory(FTransformTrajectory(), Angle, Seconds).Samples.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreWalkOnlyAnalogTest, "HumanMotion.Core.Locomotion.WalkOnlyAnalog", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreWalkOnlyAnalogTest::RunTest(const FString& Parameters)
{
	using HumanMotion::Locomotion::GetGaitSpeed;

	FHMGaitSettings Walk;
	Walk.MinSpeed = 80.0f;
	Walk.Speed = 180.0f;
	FHMAnalogSettings Analog;
	Analog.bEnabled = true;
	Analog.RunEnter = 0.7f;
	TestNearlyEqual(TEXT("Livre, a caminhada acaba onde começa a corrida"), GetGaitSpeed(Walk, EHMGait::Walk, 0.7f, Analog), 180.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Travada na caminhada, metade do curso é metade da faixa"), GetGaitSpeed(Walk, EHMGait::Walk, 0.5f, Analog, true), 130.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Travada, o curso inteiro dá a velocidade cheia"), GetGaitSpeed(Walk, EHMGait::Walk, 1.0f, Analog, true), 180.0f, 1.0e-2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStepOutTest, "HumanMotion.Core.BodyMechanics.StepOut", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreStepOutTest::RunTest(const FString& Parameters)
{
	using HumanMotion::BodyMechanics::GetStepOutLift;

	FHMFootContactSettings Settings;
	TestEqual(TEXT("Desligado por padrão"), GetStepOutLift(300.0, 1.0, Settings), 0.0);
	Settings.StepOutLift = 5.0f;
	TestEqual(TEXT("Apoio parado"), GetStepOutLift(0.0, 1.0, Settings), 0.0);
	TestEqual(TEXT("O deslizamento tolerado no apoio, 30 cm/s, não levanta o pé"), GetStepOutLift(30.0, 1.0, Settings), 0.0);
	TestEqual(TEXT("Arrastado depressa, sobe por inteiro"), GetStepOutLift(300.0, 1.0, Settings), 5.0);
	TestEqual(TEXT("Pé no ar já está no ar"), GetStepOutLift(300.0, 0.0, Settings), 0.0);
	double Previous = 0.0;
	bool bMonotonic = true;
	for (double Speed = 0.0; Speed <= 400.0; Speed += 5.0)
	{
		const double Lift = GetStepOutLift(Speed, 1.0, Settings);
		bMonotonic &= Lift >= Previous && Lift - Previous < 0.5;
		Previous = Lift;
	}
	TestTrue(TEXT("Cresce com a velocidade, sem salto"), bMonotonic);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreElbowSideTest, "HumanMotion.Core.BodyMechanics.ElbowSide", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreElbowSideTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::BodyMechanics;

	// Braço direito pendurado, cotovelo um pouco para trás e para fora. X = frente, Y = direita.
	FLimbPose Rest;
	Rest.Upper = FTransform(FVector(0.0, 20.0, 140.0));
	Rest.Lower = FTransform(FVector(-5.0, 23.0, 114.0));
	Rest.End = FTransform(FVector(4.0, 26.0, 94.0));
	FElbowGoal Elbow;
	Elbow.Frame = FElbowFrame::Make(FBodyFrame::Make(FVector::ForwardVector), false);
	const FVector Shoulder = Rest.Upper.GetLocation();
	const FVector Reserve = Elbow.Frame.GetNaturalBend((Rest.End.GetLocation() - Shoulder).GetSafeNormal());
	const double Length = Rest.GetLength();

	// O pior caminho achado em jogo: a mão sobe por fora do ombro, quase na direção pedida ao cotovelo, e só então vai à frente.
	const FVector Pole = FVector(0.1, 0.75, -0.6).GetSafeNormal();
	const FVector Points[] = { Rest.End.GetLocation(), Shoulder + FVector(-3.0, 24.0, -14.0), Shoulder + FVector(20.0, 18.0, -4.0), Shoulder + FVector(45.0, -8.0, -4.0) };
	Elbow.Swivel = Elbow.Frame.GetSwivel((Points[3] - Shoulder).GetSafeNormal(), Pole);
	constexpr int32 NumSteps = 240;
	FVector PreviousElbow = Rest.Lower.GetLocation();
	double WorstStep = 0.0;
	double WorstLength = 0.0;
	double Highest = -UE_DOUBLE_BIG_NUMBER;
	for (int32 Step = 1; Step <= NumSteps; ++Step)
	{
		const double Along = static_cast<double>(Step) / NumSteps;
		const int32 Segment = FMath::Min(static_cast<int32>(Along * 3.0), 2);
		const FVector Target = FMath::Lerp(Points[Segment], Points[Segment + 1], FMath::SmoothStep(0.0, 1.0, Along * 3.0 - Segment));
		FLimbPose Limb = Rest;
		Elbow.Weight = Along;
		SolveLimb(Limb, Shoulder, Target, Reserve, &Elbow);
		WorstStep = FMath::Max(WorstStep, FVector::Dist(Limb.Lower.GetLocation(), PreviousElbow));
		WorstLength = FMath::Max(WorstLength, FMath::Abs(Limb.GetLength() - Length));
		Highest = FMath::Max(Highest, Limb.Lower.GetLocation().Z - Shoulder.Z);
		PreviousElbow = Limb.Lower.GetLocation();
	}
	// O caminho da mão tem 85 cm em 240 passos, com o pico em 0,7 cm por passo. O cotovelo pode andar o dobro dela, e não vinte vezes mais.
	TestTrue(FString::Printf(TEXT("O cotovelo não salta: maior passo de %.2f cm"), WorstStep), WorstStep < 1.5);
	TestTrue(FString::Printf(TEXT("Nem passa por cima do ombro: chega a %.1f cm dele"), Highest), Highest < 5.0);
	TestTrue(TEXT("O braço não estica"), WorstLength < 0.01);

	FLimbPose Reached = Rest;
	const FVector Goal = Shoulder + FVector(35.0, 0.0, -10.0);
	const FVector Axis = (Goal - Shoulder).GetSafeNormal();
	Elbow.Swivel = Elbow.Frame.GetSwivel(Axis, FVector(0.0, 1.0, 0.0));
	Elbow.Weight = 1.0;
	SolveLimb(Reached, Shoulder, Goal, Reserve, &Elbow);
	const FVector Bend = (Reached.Lower.GetLocation() - Shoulder - ((Reached.Lower.GetLocation() - Shoulder) | Axis) * Axis).GetSafeNormal();
	TestTrue(TEXT("Com peso inteiro, o cotovelo fica exatamente onde se pediu"), (Bend | FVector(0.0, 1.0, 0.0)) > 0.9999);
	TestTrue(TEXT("E a mão no alvo"), Reached.End.GetLocation().Equals(Goal, 0.01));

	// Um braço recebido com o cotovelo quase do lado de dentro, a mão sobe até acima do ombro. Medido na direção nova, o ângulo recebido
	// passava de meia volta no meio do caminho, e o cotovelo saltava até 37 cm de um quadro para o outro.
	double WorstHigh = 0.0;
	Elbow.Swivel = 0.0;
	for (int32 Received = -150; Received <= 150; Received += 30)
	{
		const FVector Hanging = FVector(4.0, 6.0, -46.0).GetSafeNormal();
		constexpr double Extension = 42.0;
		const double UpperLength = FVector::Dist(Rest.Upper.GetLocation(), Rest.Lower.GetLocation());
		const double Along = (FMath::Square(UpperLength) - FMath::Square(Length - UpperLength) + FMath::Square(Extension)) / (2.0 * Extension);
		FLimbPose Arm = Rest;
		Arm.End.SetLocation(Shoulder + Hanging * Extension);
		Arm.Lower.SetLocation(Shoulder + Hanging * Along + Elbow.Frame.GetBend(Hanging, FMath::DegreesToRadians(Received)) * FMath::Sqrt(FMath::Square(UpperLength) - FMath::Square(Along)));
		for (int32 Yaw = -40; Yaw <= 120; Yaw += 40)
		{
			for (const double Pitch : { 30.0, 50.0, 70.0, 85.0 })
			{
				const FVector Path[] = { Arm.End.GetLocation(), Shoulder + FVector(22.0, 14.0, -8.0), Shoulder + FRotator(Pitch, Yaw, 0.0).Vector() * 44.0 };
				FVector Previous = Arm.Lower.GetLocation();
				for (int32 Step = 1; Step <= 120; ++Step)
				{
					const double Share = Step / 120.0;
					const int32 Half = FMath::Min(static_cast<int32>(Share * 2.0), 1);
					FLimbPose Limb = Arm;
					Elbow.Weight = Share;
					SolveLimb(Limb, Shoulder, FMath::Lerp(Path[Half], Path[Half + 1], FMath::SmoothStep(0.0, 1.0, Share * 2.0 - Half)), Reserve, &Elbow);
					WorstHigh = FMath::Max(WorstHigh, FVector::Dist(Limb.Lower.GetLocation(), Previous));
					Previous = Limb.Lower.GetLocation();
				}
			}
		}
	}
	TestTrue(FString::Printf(TEXT("Nos alcances altos, de qualquer braço recebido, o cotovelo não salta: maior passo de %.2f cm"), WorstHigh), WorstHigh < 3.0);

	// A referência é contínua em tudo que a mão alcança, e a dos dois braços é espelhada.
	const FElbowFrame Left = FElbowFrame::Make(FBodyFrame::Make(FVector::ForwardVector), true);
	double WorstTurn = 0.0;
	double WorstMirror = 0.0;
	for (int32 Yaw = -60; Yaw <= 120; Yaw += 2)
	{
		for (int32 Pitch = -88; Pitch <= 80; Pitch += 2)
		{
			const FVector Here = FRotator(Pitch, Yaw, 0.0).Vector();
			const FVector Natural = Elbow.Frame.GetNaturalBend(Here);
			WorstTurn = FMath::Max(WorstTurn, FMath::RadiansToDegrees(FMath::Acos(FMath::Min(Natural | Elbow.Frame.GetNaturalBend(FRotator(Pitch + 2, Yaw, 0.0).Vector()), 1.0))));
			const FVector Mirrored = Left.GetNaturalBend(Here * FVector(1.0, -1.0, 1.0)) * FVector(1.0, -1.0, 1.0);
			WorstMirror = FMath::Max(WorstMirror, FVector::Dist(Natural, Mirrored));
		}
	}
	TestTrue(FString::Printf(TEXT("2 graus da mão giram a dobra natural até %.1f graus"), WorstTurn), WorstTurn < 8.0);
	TestTrue(TEXT("Espelhada no outro braço"), WorstMirror < 1.e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreWristReliefTest, "HumanMotion.Core.BodyMechanics.WristRelief", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreWristReliefTest::RunTest(const FString& Parameters)
{
	using HumanMotion::BodyMechanics::GetWristRelief;

	const FVector Forearm(0.0, 0.0, 20.0);
	const double Range = FMath::DegreesToRadians(40.0);
	double Previous = 0.0;
	bool bSmooth = true;
	bool bSamePlane = true;
	double Largest = 0.0;
	for (int32 Bend = 0; Bend <= 170; ++Bend)
	{
		const FVector Fingers = FQuat(FVector::RightVector, FMath::DegreesToRadians(static_cast<double>(Bend))).RotateVector(FVector::UpVector);
		const FQuat Relief = GetWristRelief(Forearm, Fingers, Range);
		const FVector Kept = Relief.RotateVector(Fingers);
		const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Kept | FVector::UpVector, -1.0, 1.0)));
		if (Bend <= 40)
		{
			TestTrue(FString::Printf(TEXT("%d graus ficam como estão"), Bend), Relief.Equals(FQuat::Identity));
		}
		bSmooth &= Angle >= Previous - 0.001 && Angle - Previous < 1.01;
		bSamePlane &= FMath::Abs(Kept.Y) < 1.e-6 && Kept.X >= -1.e-6;
		Previous = Angle;
		Largest = FMath::Max(Largest, Angle);
	}
	TestTrue(FString::Printf(TEXT("Pedindo até 170 graus, o punho para em %.1f"), Largest), Largest > 50.0 && Largest <= 55.0);
	TestTrue(TEXT("Sem salto e sem voltar atrás"), bSmooth);
	TestTrue(TEXT("A mão volta pelo plano em que dobrou"), bSamePlane);
	TestTrue(TEXT("Sem limite, nada muda"), GetWristRelief(Forearm, FVector::ForwardVector, 0.0).Equals(FQuat::Identity));

	// O giro pedido passa de meia volta enquanto o antebraço desce: a mão segue pelo mesmo lado, e chega onde devia quando o peso é inteiro.
	const FQuat Contact(FVector(0.3, 0.5, 0.8).GetSafeNormal(), 1.1);
	FQuat Turn = FQuat::Identity;
	FQuat Last = FQuat::Identity;
	double Jump = 0.0;
	for (int32 Index = 0; Index <= 80; ++Index)
	{
		const FQuat Carried = FQuat(FVector(0.6, -0.8, 0.0), FMath::DegreesToRadians(-140.0 - Index)) * Contact;
		const FQuat Hand = HumanMotion::BodyMechanics::TurnToward(Carried, Contact, 0.5, Index == 0, Turn);
		Jump = Index > 0 ? FMath::Max(Jump, FMath::RadiansToDegrees(Hand.AngularDistance(Last))) : 0.0;
		Last = Hand;
		FQuat Aside = Turn;
		TestTrue(TEXT("Com o peso inteiro, a orientação pedida"), HumanMotion::BodyMechanics::TurnToward(Carried, Contact, 1.0, false, Aside).AngularDistance(Contact) < 1.0e-3);
		TestTrue(TEXT("Sem peso, a recebida"), HumanMotion::BodyMechanics::TurnToward(Carried, Contact, 0.0, false, Aside).AngularDistance(Carried) < 1.0e-3);
	}
	TestTrue(FString::Printf(TEXT("Giro contínuo: %.2f graus no pior passo de 1 grau"), Jump), Jump < 1.0);
	TestTrue(TEXT("Sem direção, nada muda"), GetWristRelief(FVector::ZeroVector, FVector::ForwardVector, Range).Equals(FQuat::Identity));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreHeelRiseTest, "HumanMotion.Core.BodyMechanics.HeelRise", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreHeelRiseTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::BodyMechanics;

	// Em pé, com o quadril um pouco à frente do tornozelo, e daí para baixo até a perna estar quase toda dobrada.
	FLimbPose Leg;
	Leg.Upper.SetLocation(FVector(3.0, 0.0, 90.0));
	Leg.Lower.SetLocation(FVector(6.0, 0.0, 49.0));
	Leg.End.SetLocation(FVector(0.0, 0.0, 8.0));
	const FVector Ankle = Leg.End.GetLocation();
	const FVector Ball(14.0, 0.0, 3.0);
	const FBodyFrame Sole = FBodyFrame::Make(FVector::ForwardVector);
	const double Range = FMath::DegreesToRadians(38.0);

	double Previous = 0.0;
	double LargestStep = 0.0;
	double Bend = 0.0;
	double Unaided = 0.0;
	double Length = 0.0;
	double Slip = 0.0;
	for (double Height = 90.0; Height >= 32.0; Height -= 0.5)
	{
		const FVector Hip(3.0, 0.0, Height);
		const double Rise = GetHeelRise(Leg, Hip, Ankle, Ball, Sole, Range);
		if (Height >= 82.5)
		{
			TestEqual(FString::Printf(TEXT("Com o quadril a %.1f cm o pé fica inteiro no chão"), Height), Rise, 0.0);
		}
		const auto GetBend = [&](double Heel)
		{
			FLimbPose Bent = Leg;
			const FVector Risen = Ball + FQuat(Sole.Right, Heel).RotateVector(Ankle - Ball);
			SolveLimb(Bent, Hip, Risen, Sole.Forward);
			Length = FMath::Max(Length, FMath::Abs(Bent.GetLength() - Leg.GetLength()));
			Slip = FMath::Max(Slip, FMath::Abs(FVector::Dist(Risen, Ball) - FVector::Dist(Ankle, Ball)));
			const FVector Shin = Bent.Lower.GetLocation() - Bent.End.GetLocation();
			return FMath::RadiansToDegrees(FMath::Atan2(Shin.X, Shin.Z) - Heel);
		};
		Unaided = FMath::Max(Unaided, GetBend(0.0));
		Bend = FMath::Max(Bend, GetBend(Rise));
		LargestStep = FMath::Max(LargestStep, FMath::RadiansToDegrees(Rise - Previous));
		TestTrue(TEXT("Mais baixo, o calcanhar nunca desce"), Rise >= Previous - 1.0e-6);
		Previous = Rise;
	}
	TestTrue(FString::Printf(TEXT("Sem o calcanhar a canela tombaria %.0f graus; com ele, %.1f"), Unaided, Bend), Unaided > 60.0 && Bend < 38.1);
	TestTrue(FString::Printf(TEXT("Contínuo: até %.2f graus por meio centímetro de quadril"), LargestStep), LargestStep < 2.5);
	TestTrue(TEXT("A perna não estica e o pé gira sobre a bola"), Length < 0.01 && Slip < 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreReachableDescentTest, "HumanMotion.Core.BodyMechanics.ReachableDescent", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreReachableDescentTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::BodyMechanics;

	// Perna de 84 cm, com o tornozelo um pouco à frente do quadril. O pé desce 0,3 cm por passo, atrás de um degrau 20 cm abaixo.
	const FVector Hip(0.0, 0.0, 90.0);
	const FVector Ankle(8.0, 0.0, 16.0);
	constexpr double Length = 84.0;
	const auto GetKnee = [&](double Descent)
	{
		const double Distance = FMath::Min(FVector::Dist(Hip, Ankle - FVector::UpVector * Descent), Length);
		return FMath::RadiansToDegrees(2.0 * FMath::Acos(Distance / Length));
	};
	double Previous = 0.0;
	double WorstTurn = 0.0;
	double WorstHard = 0.0;
	double Straightest = 180.0;
	bool bMonotonic = true;
	for (double Wanted = 0.3; Wanted <= 20.0; Wanted += 0.3)
	{
		const double Descent = GetReachableDescent(Hip, Ankle, Wanted, Length);
		bMonotonic &= Descent >= Previous && Descent <= Wanted;
		WorstTurn = FMath::Max(WorstTurn, GetKnee(Previous) - GetKnee(Descent));
		WorstHard = FMath::Max(WorstHard, GetKnee(Wanted - 0.3) - GetKnee(Wanted));
		Straightest = FMath::Min(Straightest, GetKnee(Descent));
		Previous = Descent;
	}
	TestTrue(TEXT("Desce sempre, e nunca além do pedido"), bMonotonic);
	TestTrue(FString::Printf(TEXT("O joelho abre até %.1f graus por passo; sem a curva, até %.1f"), WorstTurn, WorstHard), WorstTurn < 3.0 && WorstHard > 6.0);
	TestTrue(FString::Printf(TEXT("E ainda sobra dobra: %.0f graus"), Straightest), Straightest > 15.0);
	TestTrue(TEXT("Com folga na perna, desce tudo"), FMath::IsNearlyEqual(GetReachableDescent(Hip, Ankle + FVector(0.0, 0.0, 14.0), 6.0, Length), 6.0, 1.0e-6));
	TestEqual(TEXT("Perna que a animação já esticou: o pé não sobe"), GetReachableDescent(Hip, FVector(8.0, 0.0, 6.5), 5.0, Length), 0.0, 0.2);
	TestEqual(TEXT("Nada a descer"), GetReachableDescent(Hip, Ankle, 0.0, Length), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootPlantTest, "HumanMotion.Core.BodyMechanics.FootPlant", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreFootPlantTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::BodyMechanics;

	constexpr double Step = 1.0 / 60.0;
	constexpr double Release = 0.45;
	const auto At = [](double X, double Yaw) { return FTransform(FRotator(0.0, Yaw, 0.0), FVector(X, 0.0, 8.0)); };
	const FTransform Start = At(10.0, 20.0);

	FFootPlant Plant;
	TestTrue(TEXT("Sem pedido, a pose passa intacta"), Plant.Update(Start, false, Release, Step).Equals(Start) && !Plant.IsActive());

	// O clipe troca debaixo do pé: 5 cm e 18 graus em 0,4 s.
	double Drift = 0.0;
	double Turn = 0.0;
	for (int32 Frame = 0; Frame < 24; ++Frame)
	{
		const double Alpha = Frame / 23.0;
		const FTransform Out = Plant.Update(At(10.0 + 5.0 * Alpha, 20.0 + 18.0 * Alpha), true, Release, Step);
		Drift = FMath::Max(Drift, FVector::Dist(Out.GetLocation(), Start.GetLocation()));
		Turn = FMath::Max(Turn, FMath::RadiansToDegrees(Out.GetRotation().AngularDistance(Start.GetRotation())));
	}
	TestTrue(FString::Printf(TEXT("Preso, o pé não anda nem gira: %.3f cm e %.3f graus"), Drift, Turn), Drift < 0.001 && Turn < 0.01);

	// Solto, volta à pose sem salto. Preso de novo no meio da volta, fica onde apareceu.
	const FTransform Late = At(15.0, 38.0);
	FVector Last = Start.GetLocation();
	double Largest = 0.0;
	const auto Advance = [&](bool bWanted)
	{
		const FTransform Out = Plant.Update(Late, bWanted, Release, Step);
		Largest = FMath::Max(Largest, FVector::Dist(Out.GetLocation(), Last));
		Last = Out.GetLocation();
	};
	for (int32 Frame = 0; Frame < 13; ++Frame)
	{
		Advance(false);
	}
	const FVector Halfway = Last;
	TestTrue(FString::Printf(TEXT("No meio da volta: %.2f"), Halfway.X), Halfway.X > 11.0 && Halfway.X < 14.0);
	Advance(true);
	TestTrue(TEXT("Preso de novo, sem salto"), FVector::Dist(Last, Halfway) < 0.001);
	for (int32 Frame = 0; Frame < 40; ++Frame)
	{
		Advance(false);
	}
	TestTrue(FString::Printf(TEXT("A volta termina na pose, com passo máximo de %.2f cm"), Largest), FVector::Dist(Last, Late.GetLocation()) < 0.001 && Largest < 0.4 && !Plant.IsActive());

	// Uma pose que vai embora leva o pé com ela, mesmo com o pedido de pé.
	Plant.Update(Start, true, Release, Step);
	FTransform Away;
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Away = Plant.Update(At(40.0, 20.0), true, Release, Step);
	}
	TestTrue(TEXT("Longe demais, o pé acompanha a pose"), FVector::Dist(Away.GetLocation(), At(40.0, 20.0).GetLocation()) < 0.001);

	// Solto num salto, o corpo parte a 500 cm/s. O pé leva a diferença que tinha, e não fica preso ao chão que deixou.
	FFootPlant Jump;
	Jump.Update(Start, true, Release, Step);
	Jump.Update(At(14.0, 20.0), true, Release, Step);
	double Behind = 0.0;
	double Previous = 4.0;
	bool bFades = true;
	for (int32 Frame = 1; Frame <= 30; ++Frame)
	{
		const FTransform Pose = At(14.0 + 500.0 * Step * Frame, 20.0);
		const double Distance = FVector::Dist(Jump.Update(Pose, false, Release, Step).GetLocation(), Pose.GetLocation());
		bFades &= Distance <= Previous + UE_KINDA_SMALL_NUMBER;
		Previous = Distance;
		Behind = FMath::Max(Behind, Distance);
	}
	TestTrue(FString::Printf(TEXT("Solto em movimento, o pé fica a no máximo %.2f cm da pose, e só se aproxima dela"), Behind), Behind <= 4.0 && bFades && !Jump.IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStrideCommitmentTest, "HumanMotion.Core.Locomotion.StrideCommitment", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreStrideCommitmentTest::RunTest(const FString& Parameters)
{
	using HumanMotion::Locomotion::GetStrideCommitment;

	TestEqual(TEXT("Quem mal saiu do lugar não tem passada a terminar"), GetStrideCommitment(10.0f), 0.0f);
	TestEqual(TEXT("Uma passada inteira vale por completo"), GetStrideCommitment(60.0f), 1.0f);
	TestTrue(TEXT("No meio dela, pela metade"), FMath::IsNearlyEqual(GetStrideCommitment(30.0f), 0.5f, 0.001f));
	bool bMonotonic = true;
	for (float Traveled = 0.0f; Traveled < 60.0f; Traveled += 1.0f)
	{
		const float Change = GetStrideCommitment(Traveled + 1.0f) - GetStrideCommitment(Traveled);
		bMonotonic &= Change >= 0.0f && Change < 0.06f;
	}
	TestTrue(TEXT("Cresce com o caminho, sem salto"), bMonotonic);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreRegionFreeTest, "HumanMotion.Core.BodyControl.RegionFree", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreRegionFreeTest::RunTest(const FString& Parameters)
{
	using EMode = EHMBodyControlMode;
	using ERegion = EHMBodyRegion;

	const auto Make = [](ERegion Region, EMode Mode, int32 Priority)
	{
		FHMBodyControlRequest Request;
		Request.Region = Region;
		Request.Mode = Mode;
		Request.Priority = Priority;
		Request.Requester = GetTransientPackage();
		Request.Label = TEXT("Teste");
		return Request;
	};
	// A resposta tem de ser a mesma que o pedido de verdade recebe, em toda combinação de dois.
	int32 NumCases = 0;
	int32 NumWrong = 0;
	const ERegion Regions[] = { ERegion::Root, ERegion::Pelvis, ERegion::Spine, ERegion::Chest, ERegion::Head, ERegion::LeftArm, ERegion::RightArm, ERegion::LeftHand, ERegion::RightHand };
	const EMode Modes[] = { EMode::Override, EMode::Additive, EMode::Exclusive };
	for (const ERegion HeldRegion : Regions)
	{
		for (const EMode HeldMode : Modes)
		{
			for (const int32 HeldPriority : { 10, 20, 30 })
			{
				for (const ERegion Region : Regions)
				{
					for (const EMode Mode : Modes)
					{
						FHMBodyControlArbiter Arbiter;
						FHMBodyControlHandle Held;
						Arbiter.Request(Make(HeldRegion, HeldMode, HeldPriority), Held);
						const bool bFree = Arbiter.IsFree(Region, Mode, 20);
						const bool bIgnored = Arbiter.IsFree(Region, Mode, 20, Held);
						FHMBodyControlHandle Handle;
						const bool bAccepted = Arbiter.Request(Make(Region, Mode, 20), Handle) == EHMBodyControlResult::Accepted;
						++NumCases;
						NumWrong += bFree != bAccepted || !bIgnored ? 1 : 0;
					}
				}
			}
		}
	}
	TestTrue(FString::Printf(TEXT("%d de %d combinações diferentes do pedido real"), NumWrong, NumCases), NumWrong == 0);

	// Quem está saindo já não disputa a região.
	FHMBodyControlArbiter Arbiter;
	FHMBodyControlHandle Held;
	Arbiter.Request(Make(ERegion::RightHand, EMode::Override, 30), Held);
	TestFalse(TEXT("Só a mão tomada também ocupa o braço"), Arbiter.IsFree(ERegion::RightArm, EMode::Override, 20));
	Arbiter.Tick(1.0f);
	Arbiter.Release(Held, 0.5f);
	TestTrue(TEXT("Livre enquanto o outro sai"), Arbiter.IsFree(ERegion::RightArm, EMode::Override, 20));

	// Quem espera pelo pedido ignorado chegou antes de quem pergunta.
	FHMBodyControlArbiter Shared;
	FHMBodyControlHandle Waiting;
	Shared.Request(Make(ERegion::RightArm, EMode::Override, 20), Held);
	Shared.Request(Make(ERegion::RightArm, EMode::Override, 20), Waiting);
	TestFalse(TEXT("O braço já é esperado por outro"), Shared.IsFree(ERegion::RightArm, EMode::Override, 20, Held));
	TestTrue(TEXT("Quem tem mais prioridade passa à frente de quem espera"), Shared.IsFree(ERegion::RightArm, EMode::Override, 30, Held));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMotionSetPivotStartTest, "HumanMotion.Core.MotionSet.PivotStart", HumanMotion::Phase21CoreTestsPrivate::TestFlags)
bool FHMCoreMotionSetPivotStartTest::RunTest(const FString& Parameters)
{
	UHMMotionSet* Set = NewObject<UHMMotionSet>(GetTransientPackage());
	UPoseSearchDatabase* Starts = NewObject<UPoseSearchDatabase>(GetTransientPackage());
	UPoseSearchDatabase* Pivots = NewObject<UPoseSearchDatabase>(GetTransientPackage());
	const auto Add = [Set](EHMMotionSituation Situation, UPoseSearchDatabase* Database)
	{
		FHMMotionSetEntry& Entry = Set->Entries.AddDefaulted_GetRef();
		Entry.Situation = Situation;
		Entry.GaitMask = 7;
		Entry.Databases.Add(Database);
	};
	Add(EHMMotionSituation::Start, Starts);
	Add(EHMMotionSituation::Pivot, Pivots);

	FHMMotionQuery Query;
	Query.bMoving = true;
	Query.Gait = 1;
	Query.bStarting = true;
	Query.bPivoting = true;
	TArray<UPoseSearchDatabase*> Selected;
	// O template declara partida e virada ao mesmo tempo quando a velocidade pedida é maior que a atual.
	Query.Speed = 250.0f;
	Set->Select(Query, Selected);
	TestTrue(TEXT("Invertendo em movimento, só a virada concorre"), Selected.Num() == 1 && Selected[0] == Pivots);
	Query.Speed = 40.0f;
	Set->Select(Query, Selected);
	TestTrue(TEXT("Quase parado, a partida também"), Selected.Num() == 2);
	Query.bPivoting = false;
	Query.Speed = 250.0f;
	Set->Select(Query, Selected);
	TestTrue(TEXT("Sem virada, a partida vale em qualquer velocidade"), Selected.Num() == 1 && Selected[0] == Starts);
	return true;
}

#endif
