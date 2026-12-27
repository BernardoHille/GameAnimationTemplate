// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Animation/HMBodyMechanicsSolver.h"
#include "Animation/HMMotionMatchingLibrary.h"
#include "Animation/HMMotionSet.h"
#include "Animation/TrajectoryTypes.h"
#include "BodyControl/HMBodyControlArbiter.h"
#include "BodyControl/HMBodyControlComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"
#include "Locomotion/HMLocomotionMath.h"
#include "Misc/AutomationTest.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchLibrary.h"
#include "Tests/AutomationCommon.h"
#include "UObject/Package.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Testes de unidade da fase 2. Os valores esperados saem da definição escrita nos cabeçalhos, nunca da saída do código.
 */
namespace HumanMotion::LocomotionCoreTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	// --- Controle corporal --------------------------------------------------------------------------------------

	constexpr float BlendIn = 0.2f;
	constexpr float BlendOut = 0.4f;

	/** 3a² - 2a³: a curva sem velocidade nas pontas. */
	constexpr float QuarterWeight = 0.15625f;
	constexpr float ThreeQuarterWeight = 0.84375f;

	/** Qualquer UObject serve de solicitante. */
	UObject* MakeRequester()
	{
		return NewObject<UHMMotionSet>(GetTransientPackage());
	}

	struct FControlBench
	{
		FHMBodyControlRequest MakeRequest(EHMBodyRegion Region, int32 Priority, EHMBodyControlMode Mode = EHMBodyControlMode::Override) const
		{
			FHMBodyControlRequest Request;
			Request.Region = Region;
			Request.Mode = Mode;
			Request.Priority = Priority;
			Request.BlendInTime = BlendIn;
			Request.BlendOutTime = BlendOut;
			Request.Requester = Requester;
			return Request;
		}

		FHMBodyControlHandle Add(const FHMBodyControlRequest& Request)
		{
			FHMBodyControlHandle Handle;
			LastResult = Arbiter.Request(Request, Handle);
			return Handle;
		}

		FHMBodyControlHandle Add(EHMBodyRegion Region, int32 Priority, EHMBodyControlMode Mode = EHMBodyControlMode::Override)
		{
			return Add(MakeRequest(Region, Priority, Mode));
		}

		void Run(double Seconds, int32 FrameRate = 120)
		{
			const int32 NumFrames = FMath::RoundToInt32(Seconds * FrameRate);
			for (int32 Index = 0; Index < NumFrames; ++Index)
			{
				Arbiter.Tick(1.0f / static_cast<float>(FrameRate));
			}
		}

		float GetWeight(FHMBodyControlHandle Handle) const
		{
			FHMBodyControlStatus Status;
			Arbiter.GetStatus(Handle, Status);
			return Status.AppliedWeight;
		}

		EHMBodyControlPhase GetPhase(FHMBodyControlHandle Handle) const
		{
			FHMBodyControlStatus Status;
			Arbiter.GetStatus(Handle, Status);
			return Status.Phase;
		}

		UObject* Requester = MakeRequester();
		FHMBodyControlArbiter Arbiter;
		EHMBodyControlResult LastResult = EHMBodyControlResult::Accepted;
	};

	void TestResult(FAutomationTestBase& Test, const TCHAR* What, EHMBodyControlResult Actual, EHMBodyControlResult Expected)
	{
		Test.TestEqual(What, HumanMotion::BodyControl::ToString(Actual), HumanMotion::BodyControl::ToString(Expected));
	}

	/** Avança conferindo a cada quadro que nenhum peso muda mais depressa do que a curva permite na transição mais curta em jogo. */
	void RunWithoutJumps(FAutomationTestBase& Test, const TCHAR* What, FControlBench& Bench, TConstArrayView<FHMBodyControlHandle> Handles,
		double Seconds, float ShortestBlend)
	{
		constexpr int32 FrameRate = 240;
		// O smoothstep é mais íngreme no meio: 1,5 vez a inclinação média.
		const float MaxStep = 1.5f / (ShortestBlend * static_cast<float>(FrameRate)) + 1.0e-4f;
		TArray<float> Previous;
		for (const FHMBodyControlHandle Handle : Handles)
		{
			Previous.Add(Bench.GetWeight(Handle));
		}
		float LargestStep = 0.0f;
		const int32 NumFrames = FMath::RoundToInt32(Seconds * FrameRate);
		for (int32 Frame = 0; Frame < NumFrames; ++Frame)
		{
			Bench.Arbiter.Tick(1.0f / static_cast<float>(FrameRate));
			for (int32 Index = 0; Index < Handles.Num(); ++Index)
			{
				const float Weight = Bench.GetWeight(Handles[Index]);
				LargestStep = FMath::Max(LargestStep, FMath::Abs(Weight - Previous[Index]));
				Previous[Index] = Weight;
			}
		}
		Test.TestTrue(FString::Printf(TEXT("%s: maior variação em um quadro %.5f, limite %.5f"), What, LargestStep, MaxStep), LargestStep <= MaxStep);
	}

	// --- Locomoção ----------------------------------------------------------------------------------------------

	FHMAnalogSettings MakeAnalog()
	{
		FHMAnalogSettings Settings;
		Settings.bEnabled = true;
		Settings.DeadZone = 0.05f;
		Settings.Saturation = 0.95f;
		Settings.Exponent = 1.4f;
		Settings.RunEnter = 0.7f;
		Settings.RunExit = 0.55f;
		Settings.DownshiftDelay = 0.15f;
		return Settings;
	}

	FHMGaitSettings MakeGait(float MinSpeed, float Speed, float Braking)
	{
		FHMGaitSettings Gait;
		Gait.MinSpeed = MinSpeed;
		Gait.Speed = Speed;
		Gait.BrakingDeceleration = Braking;
		return Gait;
	}

	UHMCharacterLocomotionProfile* MakeProfile()
	{
		UHMCharacterLocomotionProfile* Profile = NewObject<UHMCharacterLocomotionProfile>(GetTransientPackage());
		Profile->bPassthrough = false;
		Profile->Walk = MakeGait(120.0f, 200.0f, 600.0f);
		Profile->Run = MakeGait(400.0f, 500.0f, 1800.0f);
		Profile->Sprint = MakeGait(600.0f, 700.0f, 2400.0f);
		return Profile;
	}

	/** Solução exata da mola crítica com velocidade inicial zero, para alvo 1. */
	double CriticalResponse(double Frequency, double Time)
	{
		return 1.0 - (1.0 + Frequency * Time) * FMath::Exp(-Frequency * Time);
	}

	// --- Bancos -------------------------------------------------------------------------------------------------

	/** Conjunto com um banco por linha, identificado por nome para que uma falha diga qual entrou ou faltou. */
	struct FMotionSetBench
	{
		FHMMotionSetEntry& Add(const TCHAR* Name, EHMMotionSituation Situation, uint8 GaitMask = 15)
		{
			UPoseSearchDatabase* Database = NewObject<UPoseSearchDatabase>(GetTransientPackage());
			Databases.Add(Name, Database);
			FHMMotionSetEntry& Entry = Set->Entries.AddDefaulted_GetRef();
			Entry.Situation = Situation;
			Entry.GaitMask = GaitMask;
			Entry.Databases.Add(Database);
			return Entry;
		}

		/** Nomes em ordem alfabética, separados por espaço: a ordem dos bancos na busca não importa. */
		FString Select(const FHMMotionQuery& Query) const
		{
			// Lixo na saída denuncia quem acrescenta em vez de substituir.
			TArray<UPoseSearchDatabase*> Selected = { nullptr };
			Set->Select(Query, Selected);
			TArray<FString> Names;
			for (UPoseSearchDatabase* Database : Selected)
			{
				const FString* Name = Databases.FindKey(Database);
				Names.Add(Name ? *Name : FString(TEXT("<desconhecido>")));
			}
			Names.Sort();
			return FString::Join(Names, TEXT(" "));
		}

		UHMMotionSet* Set = NewObject<UHMMotionSet>(GetTransientPackage());
		TMap<FString, UPoseSearchDatabase*> Databases;
	};

	FHMMotionQuery MakeMovingQuery(uint8 Gait, float Speed)
	{
		FHMMotionQuery Query;
		Query.bMoving = true;
		Query.Gait = Gait;
		Query.Speed = Speed;
		return Query;
	}

	// --- Trajetória ---------------------------------------------------------------------------------------------

	constexpr float TrajectorySpeed = 500.0f;

	/** Linha reta em +X a 500 cm/s, de -0,5 s a FutureSeconds, a cada 0,05 s. */
	FTransformTrajectory MakeStraightTrajectory(double FutureSeconds)
	{
		FTransformTrajectory Trajectory;
		const int32 Last = FMath::RoundToInt32(FutureSeconds * 20.0);
		for (int32 Index = -10; Index <= Last; ++Index)
		{
			FTransformTrajectorySample& Sample = Trajectory.Samples.AddDefaulted_GetRef();
			Sample.TimeInSeconds = static_cast<float>(Index) * 0.05f;
			Sample.Position = FVector(TrajectorySpeed * Sample.TimeInSeconds, 0.0, 10.0);
		}
		return Trajectory;
	}

	double GetFacingYaw(const FTransformTrajectorySample& Sample)
	{
		const FVector Forward = Sample.Facing.GetForwardVector();
		return FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X));
	}

	/** Direção do trecho que termina na amostra. */
	double GetTravelYaw(const FTransformTrajectory& Trajectory, int32 Index)
	{
		const FVector Step = Trajectory.Samples[Index].Position - Trajectory.Samples[Index - 1].Position;
		return FMath::RadiansToDegrees(FMath::Atan2(Step.Y, Step.X));
	}
}

// ===================================================================================================================
// Controle corporal: árbitro
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlHierarchyTest, "HumanMotion.Core.BodyControl.Hierarchy", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlHierarchyTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::BodyControl;

	for (int32 Index = 0; Index < static_cast<int32>(EHMBodyRegion::Count); ++Index)
	{
		const EHMBodyRegion Region = static_cast<EHMBodyRegion>(Index);
		TestTrue(FString::Printf(TEXT("Root contém %s"), *ToString(Region)), Contains(EHMBodyRegion::Root, Region));
		TestTrue(FString::Printf(TEXT("%s contém a si mesma"), *ToString(Region)), Contains(Region, Region));
		TestTrue(FString::Printf(TEXT("Só Root contém Root: %s"), *ToString(Region)), Contains(Region, EHMBodyRegion::Root) == (Region == EHMBodyRegion::Root));
	}
	TestTrue(TEXT("Root é a raiz"), GetParent(EHMBodyRegion::Root) == EHMBodyRegion::Root);
	TestTrue(TEXT("Pelvis é filha de Root"), GetParent(EHMBodyRegion::Pelvis) == EHMBodyRegion::Root);
	TestTrue(TEXT("RightHand é filha de RightArm"), GetParent(EHMBodyRegion::RightHand) == EHMBodyRegion::RightArm);
	TestTrue(TEXT("LeftFoot é filho de LeftLeg"), GetParent(EHMBodyRegion::LeftFoot) == EHMBodyRegion::LeftLeg);

	TestTrue(TEXT("Spine contém a mão, três níveis abaixo"), Contains(EHMBodyRegion::Spine, EHMBodyRegion::RightHand));
	TestTrue(TEXT("Chest contém a cabeça"), Contains(EHMBodyRegion::Chest, EHMBodyRegion::Head));
	TestTrue(TEXT("LowerBody contém o pé"), Contains(EHMBodyRegion::LowerBody, EHMBodyRegion::RightFoot));
	TestFalse(TEXT("A mão não contém o braço"), Contains(EHMBodyRegion::RightHand, EHMBodyRegion::RightArm));
	TestTrue(TEXT("Mas os dois se sobrepõem"), Overlaps(EHMBodyRegion::RightHand, EHMBodyRegion::RightArm));

	TestFalse(TEXT("A pelve não interfere no braço"), Overlaps(EHMBodyRegion::Pelvis, EHMBodyRegion::RightArm));
	TestFalse(TEXT("Nem nas pernas"), Overlaps(EHMBodyRegion::Pelvis, EHMBodyRegion::LowerBody));
	TestFalse(TEXT("Pernas e coluna são independentes"), Overlaps(EHMBodyRegion::LowerBody, EHMBodyRegion::Spine));
	TestFalse(TEXT("Os braços são independentes"), Overlaps(EHMBodyRegion::LeftArm, EHMBodyRegion::RightArm));
	TestFalse(TEXT("Lados trocados não se contêm"), Contains(EHMBodyRegion::LeftArm, EHMBodyRegion::RightHand));
	TestFalse(TEXT("Região inválida não é contida nem por Root"), Contains(EHMBodyRegion::Root, EHMBodyRegion::Count));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlBlendTest, "HumanMotion.Core.BodyControl.BlendCurve", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlBlendTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const FHMBodyControlHandle Handle = Bench.Add(EHMBodyRegion::RightArm, 0);
	TestResult(*this, TEXT("Aceito"), Bench.LastResult, EHMBodyControlResult::Accepted);
	TestTrue(TEXT("Handle válido"), Handle.IsValid());
	TestNearlyEqual(TEXT("Parte de zero"), Bench.GetWeight(Handle), 0.0f, 1.0e-6f);
	TestTrue(TEXT("Entrando"), Bench.GetPhase(Handle) == EHMBodyControlPhase::BlendingIn);

	Bench.Arbiter.Tick(0.25f * BlendIn);
	TestNearlyEqual(TEXT("A um quarto da entrada"), Bench.GetWeight(Handle), QuarterWeight, 1.0e-4f);
	Bench.Arbiter.Tick(0.25f * BlendIn);
	TestNearlyEqual(TEXT("Na metade da entrada"), Bench.GetWeight(Handle), 0.5f, 1.0e-4f);
	Bench.Arbiter.Tick(0.5f * BlendIn);
	TestNearlyEqual(TEXT("Entrada completa"), Bench.GetWeight(Handle), 1.0f, 1.0e-6f);
	TestTrue(TEXT("Ativo"), Bench.GetPhase(Handle) == EHMBodyControlPhase::Active);

	TestTrue(TEXT("Liberado"), Bench.Arbiter.Release(Handle));
	TestNearlyEqual(TEXT("Liberar não muda o peso na hora"), Bench.GetWeight(Handle), 1.0f, 1.0e-6f);
	TestTrue(TEXT("Saindo"), Bench.GetPhase(Handle) == EHMBodyControlPhase::BlendingOut);
	Bench.Arbiter.Tick(0.25f * BlendOut);
	TestNearlyEqual(TEXT("A um quarto da saída"), Bench.GetWeight(Handle), ThreeQuarterWeight, 1.0e-4f);
	TestTrue(TEXT("Existe até o peso chegar a zero"), Bench.Arbiter.IsAlive(Handle));
	Bench.Arbiter.Tick(0.75f * BlendOut);
	TestFalse(TEXT("Terminado"), Bench.Arbiter.IsAlive(Handle));
	TestTrue(TEXT("Estado de quem terminou"), Bench.GetPhase(Handle) == EHMBodyControlPhase::Finished);
	TestTrue(TEXT("Nada sobra"), Bench.Arbiter.IsEmpty());

	// Uma entrada tão lenta que cada quadro avança menos que qualquer tolerância razoável ainda precisa chegar.
	FHMBodyControlRequest Slow = Bench.MakeRequest(EHMBodyRegion::LeftArm, 0);
	Slow.BlendInTime = 100.0f;
	const FHMBodyControlHandle SlowHandle = Bench.Add(Slow);
	Bench.Run(50.0);
	TestNearlyEqual(TEXT("Metade de uma entrada de 100 s"), Bench.GetWeight(SlowHandle), 0.5f, 1.0e-3f);

	// Peso parcial: a transição leva ao peso pedido, não a 1.
	FHMBodyControlRequest Partial = Bench.MakeRequest(EHMBodyRegion::Head, 0);
	Partial.Weight = 0.6f;
	const FHMBodyControlHandle PartialHandle = Bench.Add(Partial);
	Bench.Arbiter.Tick(0.5f * BlendIn);
	TestNearlyEqual(TEXT("Metade de 0,6"), Bench.GetWeight(PartialHandle), 0.3f, 1.0e-4f);
	Bench.Arbiter.Tick(BlendIn);
	TestNearlyEqual(TEXT("Peso pedido"), Bench.GetWeight(PartialHandle), 0.6f, 1.0e-6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlImmediateTest, "HumanMotion.Core.BodyControl.ImmediateSwitch", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlImmediateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 0);
	Request.BlendInTime = 0.0f;
	Request.BlendOutTime = 0.0f;
	const FHMBodyControlHandle First = Bench.Add(Request);
	TestNearlyEqual(TEXT("Entrada zero: peso total sem esperar o quadro"), Bench.GetWeight(First), 1.0f, 1.0e-6f);
	TestTrue(TEXT("Já ativo"), Bench.GetPhase(First) == EHMBodyControlPhase::Active);

	Request.Priority = 1;
	const FHMBodyControlHandle Second = Bench.Add(Request);
	TestNearlyEqual(TEXT("O novo assume na hora"), Bench.GetWeight(Second), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("E o anterior sai na hora"), Bench.GetWeight(First), 0.0f, 1.0e-6f);
	TestTrue(TEXT("Mas continua à espera"), Bench.GetPhase(First) == EHMBodyControlPhase::Waiting);

	TestTrue(TEXT("Liberar"), Bench.Arbiter.Release(Second));
	TestFalse(TEXT("Saída zero: termina na própria chamada"), Bench.Arbiter.IsAlive(Second));
	TestNearlyEqual(TEXT("E a região volta ao anterior"), Bench.GetWeight(First), 1.0f, 1.0e-6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlPriorityTest, "HumanMotion.Core.BodyControl.PriorityAndQueue", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlPriorityTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const FHMBodyControlHandle Low = Bench.Add(EHMBodyRegion::RightArm, 0);
	Bench.Run(BlendIn);
	TestNearlyEqual(TEXT("Sozinho, o de prioridade 0 vale por inteiro"), Bench.GetWeight(Low), 1.0f, 1.0e-6f);

	const FHMBodyControlHandle High = Bench.Add(EHMBodyRegion::RightArm, 5);
	TestResult(*this, TEXT("Prioridade maior assume"), Bench.LastResult, EHMBodyControlResult::Accepted);
	TestTrue(TEXT("Dono da região"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightArm) == High);
	Bench.Run(0.1);
	TestNearlyEqual(TEXT("O vencedor entra em BlendInTime"), Bench.GetWeight(High), 0.5f, 1.0e-4f);
	TestNearlyEqual(TEXT("O perdedor sai no BlendOutTime dele"), Bench.GetWeight(Low), ThreeQuarterWeight, 1.0e-4f);
	TestTrue(TEXT("Perdedor saindo"), Bench.GetPhase(Low) == EHMBodyControlPhase::BlendingOut);
	Bench.Run(0.3);
	TestNearlyEqual(TEXT("Vencedor inteiro"), Bench.GetWeight(High), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Perdedor sem efeito"), Bench.GetWeight(Low), 0.0f, 1.0e-6f);
	TestTrue(TEXT("Mas vivo, à espera"), Bench.GetPhase(Low) == EHMBodyControlPhase::Waiting);

	const FHMBodyControlHandle Middle = Bench.Add(EHMBodyRegion::RightArm, 2);
	TestResult(*this, TEXT("Prioridade menor que a do dono espera"), Bench.LastResult, EHMBodyControlResult::Queued);
	TestTrue(TEXT("Um pedido na fila tem handle"), Middle.IsValid());
	Bench.Run(1.0);
	TestNearlyEqual(TEXT("E não age enquanto espera"), Bench.GetWeight(Middle), 0.0f, 1.0e-6f);

	Bench.Arbiter.Release(High);
	TestTrue(TEXT("Assume o maior da fila, não o mais antigo"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightArm) == Middle);
	RunWithoutJumps(*this, TEXT("Troca de dono"), Bench, { Low, Middle, High }, 0.5, BlendIn);
	TestNearlyEqual(TEXT("O do meio vale por inteiro"), Bench.GetWeight(Middle), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("O mais fraco ainda espera"), Bench.GetWeight(Low), 0.0f, 1.0e-6f);

	Bench.Arbiter.Release(Middle);
	Bench.Run(0.5);
	TestNearlyEqual(TEXT("O primeiro volta quando os outros saem"), Bench.GetWeight(Low), 1.0f, 1.0e-6f);
	TestTrue(TEXT("De novo ativo"), Bench.GetPhase(Low) == EHMBodyControlPhase::Active);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlTieTest, "HumanMotion.Core.BodyControl.TieGoesToOldest", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlTieTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	const auto RunSequence = [this]()
	{
		FControlBench Bench;
		const FHMBodyControlHandle First = Bench.Add(EHMBodyRegion::LeftArm, 3);
		const FHMBodyControlHandle Second = Bench.Add(EHMBodyRegion::LeftArm, 3);
		TestResult(*this, TEXT("Empate: o segundo espera"), Bench.LastResult, EHMBodyControlResult::Queued);
		TestTrue(TEXT("Empate: o mais antigo é o dono"), Bench.Arbiter.GetOwner(EHMBodyRegion::LeftArm) == First);
		Bench.Run(1.0);
		TestTrue(TEXT("E continua sendo"), Bench.Arbiter.GetOwner(EHMBodyRegion::LeftArm) == First);

		Bench.Arbiter.Release(First);
		const FHMBodyControlHandle Third = Bench.Add(EHMBodyRegion::LeftArm, 3);
		TestResult(*this, TEXT("Quem volta entra atrás de quem já esperava"), Bench.LastResult, EHMBodyControlResult::Queued);
		TestTrue(TEXT("O segundo assumiu"), Bench.Arbiter.GetOwner(EHMBodyRegion::LeftArm) == Second);
		TestFalse(TEXT("Um handle nunca é reutilizado"), Third == First);
		Bench.Run(1.0);
		TestNearlyEqual(TEXT("Segundo inteiro"), Bench.GetWeight(Second), 1.0f, 1.0e-6f);
		TestNearlyEqual(TEXT("Terceiro sem efeito"), Bench.GetWeight(Third), 0.0f, 1.0e-6f);
		return FString::Join(Bench.Arbiter.TakeLog(), TEXT("\n"));
	};
	const FString Decisions = RunSequence();
	TestTrue(TEXT("As decisões são registradas"), Decisions.Contains(TEXT("espera")) && Decisions.Contains(TEXT("assumiu")));
	TestEqual(TEXT("A mesma sequência toma as mesmas decisões"), RunSequence(), Decisions);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlOverlapTest, "HumanMotion.Core.BodyControl.HierarchicalOverlap", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlOverlapTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const FHMBodyControlHandle Spine = Bench.Add(EHMBodyRegion::Spine, 5);
	const FHMBodyControlHandle Arm = Bench.Add(EHMBodyRegion::LeftArm, 1);
	TestResult(*this, TEXT("A coluna contém o braço: ele espera"), Bench.LastResult, EHMBodyControlResult::Queued);
	Bench.Add(EHMBodyRegion::LeftLeg, 1);
	TestResult(*this, TEXT("A perna não disputa com a coluna"), Bench.LastResult, EHMBodyControlResult::Accepted);
	Bench.Add(EHMBodyRegion::Pelvis, 1);
	TestResult(*this, TEXT("A pelve não disputa com ninguém abaixo de Root"), Bench.LastResult, EHMBodyControlResult::Accepted);
	Bench.Run(1.0);

	TestTrue(TEXT("Quem controla a mão é a coluna"), Bench.Arbiter.GetOwner(EHMBodyRegion::LeftHand) == Spine);
	TestFalse(TEXT("O pé direito não tem dono"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightFoot).IsValid());
	TestFalse(TEXT("Controlar uma perna não é controlar a metade inferior"), Bench.Arbiter.GetOwner(EHMBodyRegion::LowerBody).IsValid());
	TestNearlyEqual(TEXT("O peso da coluna vale para a mão"), Bench.Arbiter.GetRegionWeight(EHMBodyRegion::LeftHand), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Perna direita livre"), Bench.Arbiter.GetRegionWeight(EHMBodyRegion::RightLeg), 0.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Perna esquerda substituída"), Bench.Arbiter.GetRegionWeight(EHMBodyRegion::LeftFoot), 1.0f, 1.0e-6f);

	Bench.Arbiter.Release(Spine);
	Bench.Run(1.0);
	TestNearlyEqual(TEXT("O braço assume quando a coluna sai"), Bench.GetWeight(Arm), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("O outro braço volta à locomoção"), Bench.Arbiter.GetRegionWeight(EHMBodyRegion::RightArm), 0.0f, 1.0e-6f);

	// Quem perdeu não segura a vez dos outros: a coluna espera pelo braço direito, e o esquerdo continua livre.
	FControlBench Chain;
	Chain.Add(EHMBodyRegion::RightArm, 10);
	const FHMBodyControlHandle Waiting = Chain.Add(EHMBodyRegion::Spine, 5);
	TestResult(*this, TEXT("A coluna espera pelo braço de prioridade maior"), Chain.LastResult, EHMBodyControlResult::Queued);
	const FHMBodyControlHandle Free = Chain.Add(EHMBodyRegion::LeftArm, 1);
	TestResult(*this, TEXT("Um perdedor não bloqueia"), Chain.LastResult, EHMBodyControlResult::Accepted);
	Chain.Run(1.0);
	TestNearlyEqual(TEXT("Braço esquerdo ativo"), Chain.GetWeight(Free), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Coluna sem efeito"), Chain.GetWeight(Waiting), 0.0f, 1.0e-6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlExclusiveTest, "HumanMotion.Core.BodyControl.Exclusive", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlExclusiveTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const FHMBodyControlHandle Displaced = Bench.Add(EHMBodyRegion::RightHand, 1);
	const FHMBodyControlHandle Tremor = Bench.Add(EHMBodyRegion::Chest, 9, EHMBodyControlMode::Additive);
	Bench.Run(BlendIn);

	const FHMBodyControlHandle Exclusive = Bench.Add(EHMBodyRegion::Spine, 5, EHMBodyControlMode::Exclusive);
	TestResult(*this, TEXT("Exclusive de prioridade maior toma a região"), Bench.LastResult, EHMBodyControlResult::Accepted);
	RunWithoutJumps(*this, TEXT("Tomada pelo Exclusive"), Bench, { Displaced, Tremor, Exclusive }, 0.5, BlendIn);
	TestNearlyEqual(TEXT("Exclusive inteiro"), Bench.GetWeight(Exclusive), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("O que se sobrepõe sai"), Bench.GetWeight(Displaced), 0.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("O aditivo é silenciado, qualquer que seja a prioridade"), Bench.GetWeight(Tremor), 0.0f, 1.0e-6f);

	Bench.Arbiter.TakeLog();
	const FHMBodyControlHandle Refused = Bench.Add(EHMBodyRegion::RightArm, 5);
	TestResult(*this, TEXT("Prioridade igual é recusada na região contida"), Bench.LastResult, EHMBodyControlResult::BlockedByExclusive);
	TestFalse(TEXT("Recusa não dá handle"), Refused.IsValid());
	const TArray<FString> Lines = Bench.Arbiter.TakeLog();
	TestTrue(TEXT("A recusa é registrada com o motivo"), Lines.Num() == 1 && Lines[0].Contains(TEXT("BlockedByExclusive")));
	TestTrue(TEXT("O registro é entregue uma vez só"), Bench.Arbiter.TakeLog().IsEmpty());

	Bench.Add(EHMBodyRegion::Root, 4);
	TestResult(*this, TEXT("Recusa também quem contém a região"), Bench.LastResult, EHMBodyControlResult::BlockedByExclusive);
	Bench.Add(EHMBodyRegion::Head, 0, EHMBodyControlMode::Additive);
	TestResult(*this, TEXT("Recusa aditivo"), Bench.LastResult, EHMBodyControlResult::BlockedByExclusive);
	Bench.Add(EHMBodyRegion::LeftLeg, 0);
	TestResult(*this, TEXT("Não recusa quem não se sobrepõe"), Bench.LastResult, EHMBodyControlResult::Accepted);

	const FHMBodyControlHandle Stronger = Bench.Add(EHMBodyRegion::RightArm, 6);
	TestResult(*this, TEXT("Prioridade maior vence o Exclusive"), Bench.LastResult, EHMBodyControlResult::Accepted);
	Bench.Run(0.5);
	TestNearlyEqual(TEXT("E o tira"), Bench.GetWeight(Exclusive), 0.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Sem Exclusive vencedor o aditivo volta"), Bench.GetWeight(Tremor), 1.0f, 1.0e-6f);
	Bench.Add(EHMBodyRegion::LeftArm, 2);
	TestResult(*this, TEXT("Um Exclusive à espera ainda recusa os mais fracos"), Bench.LastResult, EHMBodyControlResult::BlockedByExclusive);

	Bench.Arbiter.Release(Stronger);
	Bench.Run(0.5);
	Bench.Arbiter.Release(Exclusive);
	Bench.Add(EHMBodyRegion::LeftArm, 0);
	TestResult(*this, TEXT("Saindo, o Exclusive já não recusa"), Bench.LastResult, EHMBodyControlResult::Accepted);
	Bench.Run(0.5);
	TestNearlyEqual(TEXT("Quem foi tirado volta"), Bench.GetWeight(Displaced), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("E o aditivo também"), Bench.GetWeight(Tremor), 1.0f, 1.0e-6f);

	FControlBench Pelvis;
	Pelvis.Add(EHMBodyRegion::Pelvis, 100, EHMBodyControlMode::Exclusive);
	Pelvis.Add(EHMBodyRegion::RightArm, 0);
	TestResult(*this, TEXT("A pelve exclusiva não impede o braço"), Pelvis.LastResult, EHMBodyControlResult::Accepted);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlAdditiveTest, "HumanMotion.Core.BodyControl.AdditiveCoexists", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlAdditiveTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const FHMBodyControlHandle Breath = Bench.Add(EHMBodyRegion::Chest, 0, EHMBodyControlMode::Additive);
	const FHMBodyControlHandle Recoil = Bench.Add(EHMBodyRegion::RightArm, 50, EHMBodyControlMode::Additive);
	Bench.Run(BlendIn);
	TestFalse(TEXT("Aditivos não são donos"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightArm).IsValid());
	TestNearlyEqual(TEXT("Nem substituem a locomoção"), Bench.Arbiter.GetRegionWeight(EHMBodyRegion::RightArm), 0.0f, 1.0e-6f);

	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 0);
	Request.Weight = 0.5f;
	const FHMBodyControlHandle Pose = Bench.Add(Request);
	TestResult(*this, TEXT("Um aditivo de prioridade maior não faz o Override esperar"), Bench.LastResult, EHMBodyControlResult::Accepted);
	Bench.Run(BlendIn);
	TestNearlyEqual(TEXT("Respiração"), Bench.GetWeight(Breath), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Recuo"), Bench.GetWeight(Recoil), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Pose"), Bench.GetWeight(Pose), 0.5f, 1.0e-6f);
	TestTrue(TEXT("O dono é o Override"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightHand) == Pose);
	TestNearlyEqual(TEXT("Só ele conta como substituição"), Bench.Arbiter.GetRegionWeight(EHMBodyRegion::RightHand), 0.5f, 1.0e-6f);

	TArray<FHMBodyControlStatus> Status;
	Bench.Arbiter.GetAllStatus(Status);
	TestEqual(TEXT("Os três aparecem no estado"), Status.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlExpirationTest, "HumanMotion.Core.BodyControl.Expiration", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlExpirationTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 5);
	Request.Duration = 0.5f;
	const FHMBodyControlHandle Timed = Bench.Add(Request);
	const FHMBodyControlHandle Next = Bench.Add(EHMBodyRegion::RightArm, 0);
	Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 1);
	Request.Duration = 0.3f;
	const FHMBodyControlHandle Impatient = Bench.Add(Request);

	Bench.Run(0.4);
	TestNearlyEqual(TEXT("Dentro do prazo"), Bench.GetWeight(Timed), 1.0f, 1.0e-6f);
	TestFalse(TEXT("O prazo conta da aceitação, mesmo à espera"), Bench.Arbiter.IsAlive(Impatient));

	// Um único quadro atravessa o vencimento, em 0,5 s: os 0,1 s seguintes já são de saída, e de entrada de quem esperava.
	Bench.Arbiter.Tick(0.2f);
	TestNearlyEqual(TEXT("A saída começa no instante do vencimento"), Bench.GetWeight(Timed), ThreeQuarterWeight, 1.0e-3f);
	TestNearlyEqual(TEXT("E a entrada do próximo também"), Bench.GetWeight(Next), 0.5f, 1.0e-3f);
	TestFalse(TEXT("Um pedido vencido não pode ser liberado"), Bench.Arbiter.Release(Timed));
	Bench.Run(0.35);
	TestFalse(TEXT("Vencido e devolvido"), Bench.Arbiter.IsAlive(Timed));
	TestNearlyEqual(TEXT("O próximo vale por inteiro"), Bench.GetWeight(Next), 1.0f, 1.0e-6f);
	Bench.Run(60.0);
	TestTrue(TEXT("Duração zero não vence"), Bench.GetPhase(Next) == EHMBodyControlPhase::Active);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlRequesterTest, "HumanMotion.Core.BodyControl.RequesterDestroyed", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlRequesterTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	UObject* Mortal = MakeRequester();
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 5, EHMBodyControlMode::Exclusive);
	Request.Requester = Mortal;
	const FHMBodyControlHandle Orphan = Bench.Add(Request);
	Request.Region = EHMBodyRegion::LeftArm;
	const FHMBodyControlHandle ActiveOrphan = Bench.Add(Request);
	Bench.Run(0.5 * BlendIn);
	TestNearlyEqual(TEXT("Na metade da entrada"), Bench.GetWeight(Orphan), 0.5f, 1.0e-4f);

	Mortal->MarkAsGarbage();
	// Antes mesmo do próximo quadro: um Exclusive sem dono não pode recusar ninguém.
	const FHMBodyControlHandle Heir = Bench.Add(EHMBodyRegion::RightArm, 0);
	TestResult(*this, TEXT("A região já está disponível"), Bench.LastResult, EHMBodyControlResult::Accepted);
	TestNearlyEqual(TEXT("O peso parte de onde estava"), Bench.GetWeight(Orphan), 0.5f, 1.0e-4f);
	TestTrue(TEXT("Saindo"), Bench.GetPhase(Orphan) == EHMBodyControlPhase::BlendingOut);
	Bench.Run(0.25 * BlendOut);
	TestNearlyEqual(TEXT("Sai no BlendOutTime do pedido"), Bench.GetWeight(Orphan), QuarterWeight, 1.0e-4f);
	TestNearlyEqual(TEXT("O outro pedido do mesmo solicitante também"), Bench.GetWeight(ActiveOrphan), QuarterWeight, 1.0e-4f);
	Bench.Run(0.5 * BlendOut);
	TestFalse(TEXT("Terminou sozinho"), Bench.Arbiter.IsAlive(Orphan));
	TestNearlyEqual(TEXT("O herdeiro não é afetado"), Bench.GetWeight(Heir), 1.0f, 1.0e-6f);

	Bench.Add(Request);
	TestResult(*this, TEXT("Solicitante destruído não pede"), Bench.LastResult, EHMBodyControlResult::InvalidRequester);

	// Sem outro pedido para apressar a descoberta, quem encerra é o tick. Com o pedido já ativo.
	UObject* Second = MakeRequester();
	Request = Bench.MakeRequest(EHMBodyRegion::Head, 0);
	Request.Requester = Second;
	const FHMBodyControlHandle Settled = Bench.Add(Request);
	Bench.Run(1.0);
	TestNearlyEqual(TEXT("Ativo"), Bench.GetWeight(Settled), 1.0f, 1.0e-6f);
	Second->MarkAsGarbage();
	RunWithoutJumps(*this, TEXT("Saída do pedido ativo"), Bench, { Settled }, 0.5 * BlendOut, BlendOut);
	TestNearlyEqual(TEXT("Metade da saída"), Bench.GetWeight(Settled), 0.5f, 1.0e-3f);
	Bench.Run(0.6 * BlendOut);
	TestFalse(TEXT("Devolvido"), Bench.Arbiter.IsAlive(Settled));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlCancelTest, "HumanMotion.Core.BodyControl.CancelWithoutJump", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlCancelTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	constexpr float CancelTime = FHMBodyControlArbiter::CancelBlendTime;

	FControlBench Bench;
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 0);
	Request.BlendOutTime = 5.0f;
	const FHMBodyControlHandle Entering = Bench.Add(Request);
	Bench.Arbiter.Tick(0.5f * BlendIn);
	TestTrue(TEXT("Cancelar durante a entrada"), Bench.Arbiter.Cancel(Entering));
	TestNearlyEqual(TEXT("O peso não muda na chamada"), Bench.GetWeight(Entering), 0.5f, 1.0e-4f);
	float Previous = Bench.GetWeight(Entering);
	bool bDecreasing = true;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Bench.Arbiter.Tick(0.05f * CancelTime);
		bDecreasing &= Bench.GetWeight(Entering) < Previous && Previous - Bench.GetWeight(Entering) < 0.08f;
		Previous = Bench.GetWeight(Entering);
	}
	TestTrue(TEXT("Desce sem saltar a partir do peso em vigor"), bDecreasing);
	TestNearlyEqual(TEXT("De meia entrada, um quarto do tempo leva a um quarto"), Previous, QuarterWeight, 1.0e-3f);
	Bench.Arbiter.Tick(0.3f * CancelTime);
	TestFalse(TEXT("Ignora os 5 s de saída do pedido"), Bench.Arbiter.IsAlive(Entering));

	Request.BlendInTime = 0.0f;
	Request.BlendOutTime = 0.0f;
	const FHMBodyControlHandle Abrupt = Bench.Add(Request);
	TestTrue(TEXT("Cancelar"), Bench.Arbiter.Cancel(Abrupt));
	TestNearlyEqual(TEXT("Nem com saída zero o cancelamento salta"), Bench.GetWeight(Abrupt), 1.0f, 1.0e-6f);
	Bench.Arbiter.Tick(0.25f * CancelTime);
	TestNearlyEqual(TEXT("Usa a transição mínima"), Bench.GetWeight(Abrupt), ThreeQuarterWeight, 1.0e-3f);
	TestFalse(TEXT("Cancelar de novo não tem efeito"), Bench.Arbiter.Cancel(Abrupt));
	Bench.Arbiter.Tick(CancelTime);
	TestFalse(TEXT("Nem depois de terminado"), Bench.Arbiter.Cancel(Abrupt));

	const FHMBodyControlHandle Leaving = Bench.Add(Request);
	TestTrue(TEXT("Saída lenta"), Bench.Arbiter.Release(Leaving, 10.0f));
	Bench.Arbiter.Tick(1.0f);
	TestTrue(TEXT("Cancelar apressa quem já saía"), Bench.Arbiter.Cancel(Leaving));
	Bench.Arbiter.Tick(CancelTime);
	TestFalse(TEXT("E termina em seguida"), Bench.Arbiter.IsAlive(Leaving));

	const FHMBodyControlHandle Arm = Bench.Add(EHMBodyRegion::RightArm, 0);
	const FHMBodyControlHandle Queued = Bench.Add(EHMBodyRegion::RightHand, 0);
	const FHMBodyControlHandle Leg = Bench.Add(EHMBodyRegion::LeftLeg, 0);
	Bench.Run(BlendIn);
	Bench.Arbiter.CancelAll();
	TestFalse(TEXT("Quem só esperava termina na hora"), Bench.Arbiter.IsAlive(Queued));
	RunWithoutJumps(*this, TEXT("CancelAll"), Bench, { Arm, Leg }, 0.05, CancelTime);
	TestTrue(TEXT("Os visíveis ainda descem"), Bench.GetWeight(Arm) > 0.1f && Bench.GetWeight(Leg) > 0.1f);
	Bench.Run(0.1);
	TestTrue(TEXT("Nada sobra"), Bench.Arbiter.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlReleaseTest, "HumanMotion.Core.BodyControl.Release", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlReleaseTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const FHMBodyControlHandle Handle = Bench.Add(EHMBodyRegion::RightArm, 0);
	Bench.Run(BlendIn);
	TestTrue(TEXT("Liberar com tempo próprio"), Bench.Arbiter.Release(Handle, 1.0f));
	TestFalse(TEXT("Liberar duas vezes"), Bench.Arbiter.Release(Handle));
	Bench.Run(0.5);
	TestNearlyEqual(TEXT("Metade de uma saída de 1 s"), Bench.GetWeight(Handle), 0.5f, 1.0e-3f);
	TestFalse(TEXT("Handle inválido"), Bench.Arbiter.Release(FHMBodyControlHandle()));
	Bench.Run(0.6);
	TestFalse(TEXT("Handle de quem já terminou"), Bench.Arbiter.Release(Handle));

	const FHMBodyControlHandle Interrupted = Bench.Add(EHMBodyRegion::RightArm, 0);
	Bench.Run(0.5 * BlendIn);
	Bench.Arbiter.Release(Interrupted);
	RunWithoutJumps(*this, TEXT("Liberado no meio da entrada"), Bench, { Interrupted }, 0.25 * BlendOut, BlendOut);
	TestNearlyEqual(TEXT("Tempo negativo usa o do pedido"), Bench.GetWeight(Interrupted), QuarterWeight, 1.0e-3f);

	UObject* Other = MakeRequester();
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::LeftArm, 0);
	Request.Requester = Other;
	const FHMBodyControlHandle Foreign = Bench.Add(Request);
	const FHMBodyControlHandle Leg = Bench.Add(EHMBodyRegion::LeftLeg, 0);
	const FHMBodyControlHandle Head = Bench.Add(EHMBodyRegion::Head, 0);
	TestEqual(TEXT("Só os dois vivos deste solicitante: o interrompido já saía"), Bench.Arbiter.ReleaseAll(Bench.Requester), 2);
	TestEqual(TEXT("Nada mais a liberar"), Bench.Arbiter.ReleaseAll(Bench.Requester), 0);
	TestEqual(TEXT("Solicitante nulo não libera ninguém"), Bench.Arbiter.ReleaseAll(nullptr), 0);
	Bench.Run(1.0);
	TestFalse(TEXT("Perna devolvida"), Bench.Arbiter.IsAlive(Leg));
	TestFalse(TEXT("Cabeça devolvida"), Bench.Arbiter.IsAlive(Head));
	TestNearlyEqual(TEXT("O pedido do outro continua"), Bench.GetWeight(Foreign), 1.0f, 1.0e-6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlRepriorityTest, "HumanMotion.Core.BodyControl.PriorityChange", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlRepriorityTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const FHMBodyControlHandle First = Bench.Add(EHMBodyRegion::RightArm, 1);
	const FHMBodyControlHandle Second = Bench.Add(EHMBodyRegion::RightArm, 0);
	Bench.Run(1.0);
	TestTrue(TEXT("Antes"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightArm) == First);

	TestTrue(TEXT("Subir a prioridade de quem espera"), Bench.Arbiter.SetPriority(Second, 2));
	TestTrue(TEXT("Troca o dono"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightArm) == Second);
	RunWithoutJumps(*this, TEXT("Troca por prioridade"), Bench, { First, Second }, 0.1, BlendIn);
	TestNearlyEqual(TEXT("O novo dono entra"), Bench.GetWeight(Second), 0.5f, 1.0e-3f);

	// Voltar atrás no meio da transição: os dois invertem de onde estão.
	TestTrue(TEXT("Baixar de novo"), Bench.Arbiter.SetPriority(Second, 0));
	TestNearlyEqual(TEXT("Sem salto na chamada, quem entrava"), Bench.GetWeight(Second), 0.5f, 1.0e-3f);
	TestNearlyEqual(TEXT("Sem salto na chamada, quem saía"), Bench.GetWeight(First), ThreeQuarterWeight, 1.0e-3f);
	RunWithoutJumps(*this, TEXT("Inversão no meio"), Bench, { First, Second }, 0.5, BlendIn);
	TestNearlyEqual(TEXT("O primeiro recupera a região"), Bench.GetWeight(First), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("O segundo volta a esperar"), Bench.GetWeight(Second), 0.0f, 1.0e-6f);

	TestTrue(TEXT("Rebaixar o dono"), Bench.Arbiter.SetPriority(First, -1));
	TestTrue(TEXT("Entrega a região"), Bench.Arbiter.GetOwner(EHMBodyRegion::RightArm) == Second);
	FHMBodyControlStatus Status;
	TestTrue(TEXT("Estado"), Bench.Arbiter.GetStatus(First, Status));
	TestEqual(TEXT("A nova prioridade aparece no estado"), Status.Priority, -1);

	Bench.Arbiter.Release(Second);
	TestFalse(TEXT("Quem está saindo não volta à disputa"), Bench.Arbiter.SetPriority(Second, 100));
	Bench.Run(1.0);
	TestFalse(TEXT("Handle morto"), Bench.Arbiter.SetPriority(Second, 100));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlUpdateTest, "HumanMotion.Core.BodyControl.TargetAndWeightChange", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlUpdateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	const auto GetHandLocation = [](const FControlBench& Bench)
	{
		FHMBodyControlSnapshot Snapshot;
		Bench.Arbiter.BuildSnapshot(FTransform::Identity, FTransform::Identity, Snapshot);
		return Snapshot.IsEmpty() ? FVector(-1.0, -1.0, -1.0) : Snapshot[0].EffectorLocation;
	};

	FControlBench Bench;
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 0);
	Request.Target.bUseEffector = true;
	Request.Target.EffectorLocation = FVector(10.0, 0.0, 100.0);
	const FHMBodyControlHandle Handle = Bench.Add(Request);
	Bench.Run(0.5 * BlendIn);
	TestNearlyEqual(TEXT("Alvo do pedido"), GetHandLocation(Bench), FVector(10.0, 0.0, 100.0), 1.0e-3f);

	FHMBodyControlTarget Target = Request.Target;
	Target.EffectorLocation = FVector(40.0, 5.0, 120.0);
	TestTrue(TEXT("Trocar o alvo"), Bench.Arbiter.SetTarget(Handle, Target));
	TestNearlyEqual(TEXT("Alvo novo"), GetHandLocation(Bench), FVector(40.0, 5.0, 120.0), 1.0e-3f);
	TestNearlyEqual(TEXT("A transição não recomeça"), Bench.GetWeight(Handle), 0.5f, 1.0e-4f);
	Target.EffectorLocation.Y = NaN;
	TestFalse(TEXT("Alvo inválido"), Bench.Arbiter.SetTarget(Handle, Target));
	TestNearlyEqual(TEXT("Conserva o anterior"), GetHandLocation(Bench), FVector(40.0, 5.0, 120.0), 1.0e-3f);

	Bench.Run(BlendIn);
	TestTrue(TEXT("Baixar o peso"), Bench.Arbiter.SetWeight(Handle, 0.25f));
	TestNearlyEqual(TEXT("O peso não salta na chamada"), Bench.GetWeight(Handle), 1.0f, 1.0e-6f);
	RunWithoutJumps(*this, TEXT("Peso menor"), Bench, { Handle }, 0.5 * BlendOut, BlendOut);
	TestNearlyEqual(TEXT("Metade do caminho em meio BlendOutTime"), Bench.GetWeight(Handle), 0.625f, 1.0e-3f);
	Bench.Run(0.5 * BlendOut);
	TestNearlyEqual(TEXT("Peso novo"), Bench.GetWeight(Handle), 0.25f, 1.0e-4f);

	// Quem pede o mesmo valor todo quadro ainda precisa chegar lá.
	for (int32 Index = 0; Index < 30; ++Index)
	{
		Bench.Arbiter.SetWeight(Handle, 0.9f);
		Bench.Arbiter.Tick(1.0f / 120.0f);
	}
	TestNearlyEqual(TEXT("Pedido repetido"), Bench.GetWeight(Handle), 0.9f, 1.0e-4f);

	// Mudança de ideia no meio: o peso parte de onde está e nunca passa dos limites.
	Bench.Arbiter.SetWeight(Handle, 0.0f);
	Bench.Run(0.5 * BlendOut);
	Bench.Arbiter.SetWeight(Handle, 1.0f);
	RunWithoutJumps(*this, TEXT("Inversão do peso"), Bench, { Handle }, BlendIn, BlendIn);
	TestNearlyEqual(TEXT("Peso total"), Bench.GetWeight(Handle), 1.0f, 1.0e-4f);

	TestFalse(TEXT("Peso acima de 1"), Bench.Arbiter.SetWeight(Handle, 1.01f));
	TestFalse(TEXT("Peso negativo"), Bench.Arbiter.SetWeight(Handle, -0.01f));
	TestFalse(TEXT("Peso não numérico"), Bench.Arbiter.SetWeight(Handle, NaN));
	TestNearlyEqual(TEXT("Recusas não mudam o peso"), Bench.GetWeight(Handle), 1.0f, 1.0e-4f);

	Bench.Arbiter.Release(Handle);
	TestTrue(TEXT("A mão ainda pode seguir um alvo enquanto é devolvida"), Bench.Arbiter.SetTarget(Handle, Request.Target));
	Bench.Run(1.0);
	TestFalse(TEXT("Alvo em handle morto"), Bench.Arbiter.SetTarget(Handle, Request.Target));
	TestFalse(TEXT("Peso em handle morto"), Bench.Arbiter.SetWeight(Handle, 0.5f));

	// Subir em 0,1 s e, no meio, receber a ordem de descer em 2 s: o embalo da subida não pode aparecer como peso a mais.
	FControlBench Uneven;
	Request = Uneven.MakeRequest(EHMBodyRegion::LeftArm, 0);
	Request.Weight = 0.0f;
	Request.BlendInTime = 0.1f;
	Request.BlendOutTime = 2.0f;
	const FHMBodyControlHandle Swayed = Uneven.Add(Request);
	Uneven.Run(0.1);
	Uneven.Arbiter.SetWeight(Swayed, 1.0f);
	Uneven.Run(0.05);
	TestNearlyEqual(TEXT("No meio da subida"), Uneven.GetWeight(Swayed), 0.5f, 1.0e-3f);
	Uneven.Arbiter.SetWeight(Swayed, 0.0f);
	float Previous = Uneven.GetWeight(Swayed);
	bool bOnlyFalls = true;
	for (int32 Index = 0; Index < 120; ++Index)
	{
		Uneven.Arbiter.Tick(1.0f / 120.0f);
		bOnlyFalls &= Uneven.GetWeight(Swayed) <= Previous + 1.0e-6f;
		Previous = Uneven.GetWeight(Swayed);
	}
	TestTrue(TEXT("Mandado descer, só desce"), bOnlyFalls);
	TestNearlyEqual(TEXT("Metade do caminho em meio BlendOutTime"), Previous, 0.25f, 1.0e-3f);
	Uneven.Run(1.0);
	TestNearlyEqual(TEXT("E chega a zero"), Uneven.GetWeight(Swayed), 0.0f, 1.0e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlInvalidTest, "HumanMotion.Core.BodyControl.InvalidRequests", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlInvalidTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	const auto TestRefused = [this, &Bench](const TCHAR* What, EHMBodyControlResult Expected, TFunctionRef<void(FHMBodyControlRequest&)> Break)
	{
		FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 0);
		Break(Request);
		// Um handle velho não pode sobreviver a uma recusa.
		FHMBodyControlHandle Handle;
		Handle.Id = 77;
		TestResult(*this, What, Bench.Arbiter.Request(Request, Handle), Expected);
		TestFalse(FString::Printf(TEXT("%s: sem handle"), What), Handle.IsValid());
	};
	constexpr EHMBodyControlResult Invalid = EHMBodyControlResult::InvalidParameters;
	TestRefused(TEXT("Sem solicitante"), EHMBodyControlResult::InvalidRequester, [](FHMBodyControlRequest& Request) { Request.Requester.Reset(); });
	TestRefused(TEXT("Região inexistente"), EHMBodyControlResult::InvalidRegion, [](FHMBodyControlRequest& Request) { Request.Region = EHMBodyRegion::Count; });
	TestRefused(TEXT("Peso não numérico"), Invalid, [](FHMBodyControlRequest& Request) { Request.Weight = NaN; });
	TestRefused(TEXT("Peso negativo"), Invalid, [](FHMBodyControlRequest& Request) { Request.Weight = -0.1f; });
	TestRefused(TEXT("Peso acima de 1"), Invalid, [](FHMBodyControlRequest& Request) { Request.Weight = 1.1f; });
	TestRefused(TEXT("Entrada infinita"), Invalid, [](FHMBodyControlRequest& Request) { Request.BlendInTime = Infinity; });
	TestRefused(TEXT("Entrada negativa"), Invalid, [](FHMBodyControlRequest& Request) { Request.BlendInTime = -1.0f; });
	TestRefused(TEXT("Saída não numérica"), Invalid, [](FHMBodyControlRequest& Request) { Request.BlendOutTime = NaN; });
	TestRefused(TEXT("Saída negativa"), Invalid, [](FHMBodyControlRequest& Request) { Request.BlendOutTime = -1.0f; });
	TestRefused(TEXT("Duração negativa"), Invalid, [](FHMBodyControlRequest& Request) { Request.Duration = -1.0f; });
	TestRefused(TEXT("Posição não numérica"), Invalid, [](FHMBodyControlRequest& Request) { Request.Target.EffectorLocation.X = NaN; });
	TestRefused(TEXT("Orientação infinita"), Invalid, [](FHMBodyControlRequest& Request) { Request.Target.EffectorRotation.Yaw = Infinity; });
	TestRefused(TEXT("Cotovelo não numérico"), Invalid, [](FHMBodyControlRequest& Request) { Request.Target.ElbowDirection.Z = NaN; });
	TestRefused(TEXT("Giro não numérico"), Invalid, [](FHMBodyControlRequest& Request) { Request.Target.BoneRotations.AddDefaulted_GetRef().Rotation.Pitch = NaN; });
	TestTrue(TEXT("Nenhuma recusa deixa rastro"), Bench.Arbiter.IsEmpty());

	// Os extremos da faixa são válidos.
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 0);
	Request.Weight = 0.0f;
	Bench.Add(Request);
	TestResult(*this, TEXT("Peso zero é permitido"), Bench.LastResult, EHMBodyControlResult::Accepted);

	// Um passo de tempo inválido não pode contaminar os pesos.
	const FHMBodyControlHandle Handle = Bench.Add(EHMBodyRegion::LeftArm, 0);
	Bench.Arbiter.Tick(0.5f * BlendIn);
	for (const float DeltaSeconds : { NaN, Infinity, -1.0f, 0.0f })
	{
		Bench.Arbiter.Tick(DeltaSeconds);
		TestNearlyEqual(TEXT("Passo inválido é ignorado"), Bench.GetWeight(Handle), 0.5f, 1.0e-4f);
	}
	Bench.Arbiter.Tick(0.5f * BlendIn);
	TestNearlyEqual(TEXT("E a transição continua"), Bench.GetWeight(Handle), 1.0f, 1.0e-6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlLimitTest, "HumanMotion.Core.BodyControl.RequestLimit", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlLimitTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FControlBench Bench;
	TArray<FHMBodyControlHandle> Handles;
	TSet<int64> Ids;
	for (int32 Index = 0; Index < FHMBodyControlArbiter::MaxRequests; ++Index)
	{
		Handles.Add(Bench.Add(EHMBodyRegion::Head, Index, EHMBodyControlMode::Additive));
		Ids.Add(Handles.Last().Id);
		TestResult(*this, TEXT("Dentro do limite"), Bench.LastResult, EHMBodyControlResult::Accepted);
	}
	TestEqual(TEXT("Handles únicos"), Ids.Num(), FHMBodyControlArbiter::MaxRequests);

	const FHMBodyControlHandle Excess = Bench.Add(EHMBodyRegion::LeftFoot, 100);
	TestResult(*this, TEXT("Um a mais"), Bench.LastResult, EHMBodyControlResult::TooManyRequests);
	TestFalse(TEXT("Sem handle"), Excess.IsValid());
	Bench.Run(BlendIn);
	TestNearlyEqual(TEXT("O primeiro não é afetado"), Bench.GetWeight(Handles[0]), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Nem o último"), Bench.GetWeight(Handles.Last()), 1.0f, 1.0e-6f);

	Bench.Arbiter.Release(Handles[0], 0.0f);
	const FHMBodyControlHandle Late = Bench.Add(EHMBodyRegion::LeftFoot, 100);
	TestResult(*this, TEXT("Terminar um abre a vaga"), Bench.LastResult, EHMBodyControlResult::Accepted);
	TestFalse(TEXT("Com um identificador novo"), Ids.Contains(Late.Id));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlFrameRateTest, "HumanMotion.Core.BodyControl.FrameRateIndependence", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlFrameRateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	/** Dois segundos com disputa, vencimento fora da grade de quadros, mudança de peso e cancelamento. Uma leitura a cada 1/30 s. */
	const auto Simulate = [](int32 FrameRate)
	{
		FControlBench Bench;
		FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 1);
		Request.BlendInTime = 0.35f;
		Request.BlendOutTime = 0.5f;
		const FHMBodyControlHandle Arm = Bench.Add(Request);

		Request = Bench.MakeRequest(EHMBodyRegion::Spine, 5);
		Request.BlendInTime = 0.22f;
		Request.BlendOutTime = 0.31f;
		Request.Duration = 0.517f;
		const FHMBodyControlHandle Spine = Bench.Add(Request);

		Request = Bench.MakeRequest(EHMBodyRegion::Chest, 0, EHMBodyControlMode::Additive);
		Request.Weight = 0.8f;
		const FHMBodyControlHandle Chest = Bench.Add(Request);

		TArray<float> Weights;
		for (int32 Index = 0; Index < 60; ++Index)
		{
			if (Index == 12)
			{
				Bench.Arbiter.SetWeight(Chest, 0.3f);
			}
			else if (Index == 30)
			{
				Bench.Arbiter.Release(Arm);
			}
			else if (Index == 36)
			{
				Bench.Arbiter.Cancel(Chest);
			}
			Bench.Run(1.0 / 30.0, FrameRate);
			Weights.Append({ Bench.GetWeight(Arm), Bench.GetWeight(Spine), Bench.GetWeight(Chest), Bench.Arbiter.GetRegionWeight(EHMBodyRegion::RightHand) });
		}
		return Weights;
	};

	const TArray<float> Reference = Simulate(30);
	// Em 0,6 s o braço está há 0,083 s em uma entrada de 0,35 s: a = 0,23714, 3a² - 2a³ = 0,14204.
	TestNearlyEqual(TEXT("O sucessor começa no instante do vencimento, dentro do quadro"), Reference[4 * 17], 0.14204f, 1.0e-3f);
	for (const int32 FrameRate : { 60, 120, 240 })
	{
		const TArray<float> Weights = Simulate(FrameRate);
		float LargestError = 0.0f;
		for (int32 Index = 0; Index < Reference.Num(); ++Index)
		{
			LargestError = FMath::Max(LargestError, FMath::Abs(Weights[Index] - Reference[Index]));
		}
		TestTrue(FString::Printf(TEXT("%d fps = 30 fps: maior diferença %.6f"), FrameRate, LargestError), LargestError < 1.0e-4f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlSnapshotTest, "HumanMotion.Core.BodyControl.SnapshotSpace", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlSnapshotTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	// Ator girado, com a malha a -90°, como nos personagens da Epic. No componente: frente = +Y, direita = -X, cima = +Z.
	constexpr double ActorYaw = 30.0;
	const FTransform Feet(FRotator(0.0, ActorYaw, 0.0), FVector(100.0, 200.0, 50.0));
	const FTransform Mesh(FRotator(0.0, ActorYaw - 90.0, 0.0), FVector(100.0, 200.0, 50.0));
	const FVector Front = FVector::YAxisVector;
	const FVector Right = -FVector::XAxisVector;
	const FVector Up = FVector::ZAxisVector;
	const double Sin = FMath::Sin(FMath::DegreesToRadians(30.0));
	const double Cos = FMath::Cos(FMath::DegreesToRadians(30.0));

	FControlBench Bench;
	FHMBodyControlRequest Request = Bench.MakeRequest(EHMBodyRegion::RightArm, 0);
	Request.BlendInTime = 0.0f;
	Request.Weight = 0.75f;
	Request.Target.bUseEffector = true;
	Request.Target.EffectorLocation = FVector(38.0, 18.0, 122.0);
	Request.Target.bUseEffectorRotation = true;
	Request.Target.ElbowDirection = FVector(0.0, 5.0, 0.0);
	Request.Target.BoneRotations.SetNum(3);
	Request.Target.BoneRotations[0].Bone = TEXT("pitch");
	Request.Target.BoneRotations[0].Rotation = FRotator(30.0, 0.0, 0.0);
	Request.Target.BoneRotations[1].Bone = TEXT("yaw");
	Request.Target.BoneRotations[1].Rotation = FRotator(0.0, 30.0, 0.0);
	Request.Target.BoneRotations[2].Bone = TEXT("roll");
	Request.Target.BoneRotations[2].Rotation = FRotator(0.0, 0.0, 30.0);
	const FHMBodyControlHandle Handle = Bench.Add(Request);

	FHMBodyControlSnapshot Snapshot;
	Bench.Arbiter.BuildSnapshot(Feet, Mesh, Snapshot);
	if (!TestEqual(TEXT("Um controle"), Snapshot.Num(), 1))
	{
		return false;
	}
	const FHMResolvedBodyControl& Local = Snapshot[0];
	TestTrue(TEXT("Região e modo"), Local.Region == EHMBodyRegion::RightArm && Local.Mode == EHMBodyControlMode::Override);
	TestNearlyEqual(TEXT("Peso aplicado"), Local.Weight, 0.75f, 1.0e-6f);
	TestTrue(TEXT("Usa o efetor"), Local.bUseEffector && Local.bUseEffectorRotation);
	TestNearlyEqual(TEXT("38 à frente, 18 à direita, 122 acima dos pés"), Local.EffectorLocation, 38.0 * Front + 18.0 * Right + 122.0 * Up, 1.0e-3f);
	TestNearlyEqual(TEXT("Rotação nula alinha o X do osso à frente do ator"), Local.EffectorRotation.RotateVector(FVector::XAxisVector), Front, 1.0e-4f);
	TestNearlyEqual(TEXT("E o Y à direita dele"), Local.EffectorRotation.RotateVector(FVector::YAxisVector), Right, 1.0e-4f);
	TestNearlyEqual(TEXT("Cotovelo para a direita, normalizado"), Local.ElbowDirection, Right, 1.0e-4f);
	if (TestEqual(TEXT("Giros"), Local.BoneRotations.Num(), 3))
	{
		TestTrue(TEXT("Ossos na ordem do pedido"), Local.BoneRotations[0].Key == FName(TEXT("pitch")) && Local.BoneRotations[2].Key == FName(TEXT("roll")));
		TestNearlyEqual(TEXT("Pitch leva a frente para cima"), Local.BoneRotations[0].Value.RotateVector(Front), Cos * Front + Sin * Up, 1.0e-4f);
		TestNearlyEqual(TEXT("Pitch não mexe no eixo lateral"), Local.BoneRotations[0].Value.RotateVector(Right), Right, 1.0e-4f);
		TestNearlyEqual(TEXT("Yaw leva a frente para a direita"), Local.BoneRotations[1].Value.RotateVector(Front), Cos * Front + Sin * Right, 1.0e-4f);
		TestNearlyEqual(TEXT("Roll gira em torno da frente"), Local.BoneRotations[2].Value.RotateVector(Front), Front, 1.0e-4f);
		TestNearlyEqual(TEXT("Roll tomba o topo para a direita"), Local.BoneRotations[2].Value.RotateVector(Up), Cos * Up + Sin * Right, 1.0e-4f);
	}

	// O mesmo ponto e a mesma orientação, dados no mundo.
	FHMBodyControlTarget Target = Request.Target;
	Target.bWorldSpace = true;
	Target.EffectorLocation = Feet.TransformPosition(FVector(38.0, 18.0, 122.0));
	Target.EffectorRotation = FRotator(0.0, ActorYaw, 0.0);
	TestTrue(TEXT("Alvo no mundo"), Bench.Arbiter.SetTarget(Handle, Target));
	Bench.Arbiter.BuildSnapshot(Feet, Mesh, Snapshot);
	if (TestEqual(TEXT("Substitui o retrato anterior"), Snapshot.Num(), 1))
	{
		const FHMResolvedBodyControl& World = Snapshot[0];
		TestNearlyEqual(TEXT("Mesma posição"), World.EffectorLocation, 38.0 * Front + 18.0 * Right + 122.0 * Up, 1.0e-3f);
		TestNearlyEqual(TEXT("Mesma orientação"), World.EffectorRotation.RotateVector(FVector::XAxisVector), Front, 1.0e-4f);
		TestNearlyEqual(TEXT("O cotovelo continua no referencial do ator"), World.ElbowDirection, Right, 1.0e-4f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlSnapshotOrderTest, "HumanMotion.Core.BodyControl.SnapshotOrder", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlSnapshotOrderTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	const auto Describe = [](const FControlBench& Bench)
	{
		FHMBodyControlSnapshot Snapshot;
		Bench.Arbiter.BuildSnapshot(FTransform::Identity, FTransform::Identity, Snapshot);
		TArray<FString> Regions;
		for (const FHMResolvedBodyControl& Control : Snapshot)
		{
			Regions.Add(HumanMotion::BodyControl::ToString(Control.Region) + (Control.Mode == EHMBodyControlMode::Additive ? TEXT("+") : TEXT("")));
		}
		return FString::Join(Regions, TEXT(" "));
	};

	FControlBench Bench;
	Bench.Add(EHMBodyRegion::RightHand, 1);
	Bench.Add(EHMBodyRegion::Head, 9);
	Bench.Add(EHMBodyRegion::LeftLeg, 0);
	Bench.Add(EHMBodyRegion::Chest, 0, EHMBodyControlMode::Additive);
	Bench.Add(EHMBodyRegion::Head, 0, EHMBodyControlMode::Additive);
	Bench.Add(EHMBodyRegion::RightArm, 0);
	Bench.Add(EHMBodyRegion::Pelvis, 0);
	TestEqual(TEXT("Sem peso, nada é aplicado"), Describe(Bench), FString());
	Bench.Run(BlendIn);
	// O braço espera pela mão e não aparece.
	TestEqual(TEXT("Do tronco para as extremidades, o aditivo depois do que substitui"), Describe(Bench), FString(TEXT("Pelvis Chest+ LeftLeg Head Head+ RightHand")));

	// Na troca entre dois donos os dois têm peso; a ordem não pode depender de quem está vencendo, ou a pose saltaria.
	FControlBench Swap;
	FHMBodyControlRequest Request = Swap.MakeRequest(EHMBodyRegion::RightArm, 0);
	Request.Target.EffectorLocation = FVector(1.0, 0.0, 0.0);
	const FHMBodyControlHandle First = Swap.Add(Request);
	Swap.Run(BlendIn);
	Request.Priority = 1;
	Request.Target.EffectorLocation = FVector(2.0, 0.0, 0.0);
	Swap.Add(Request);
	Swap.Run(0.5 * BlendIn);
	for (const int32 Priority : { 0, 2 })
	{
		Swap.Arbiter.SetPriority(First, Priority);
		FHMBodyControlSnapshot Snapshot;
		Swap.Arbiter.BuildSnapshot(FTransform::Identity, FTransform::Identity, Snapshot);
		if (TestEqual(TEXT("Os dois em transição"), Snapshot.Num(), 2))
		{
			TestNearlyEqual(TEXT("O mais antigo primeiro"), Snapshot[0].EffectorLocation, FVector(1.0, 0.0, 0.0), 1.0e-6f);
			TestNearlyEqual(TEXT("O mais novo por cima"), Snapshot[1].EffectorLocation, FVector(2.0, 0.0, 0.0), 1.0e-6f);
		}
	}
	return true;
}

// ===================================================================================================================
// Controle corporal: componente
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreBodyControlDemoTest, "HumanMotion.Core.BodyControl.RightArmDemo", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreBodyControlDemoTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FTestWorldWrapper World;
	if (!TestTrue(TEXT("Mundo de teste"), World.CreateTestWorld(EWorldType::EditorPreview)))
	{
		return false;
	}
	AActor* Actor = World.GetTestWorld()->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Ator"), Actor))
	{
		return false;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Actor);
	Mesh->SetupAttachment(Root);
	Mesh->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -88.0), FRotator(0.0, -90.0, 0.0));
	Mesh->RegisterComponent();
	UHMBodyControlComponent* Control = NewObject<UHMBodyControlComponent>(Actor);
	Control->RegisterComponent();
	Actor->SetActorLocationAndRotation(FVector(500.0, -300.0, 88.0), FRotator(0.0, 37.0, 0.0));

	const auto Run = [Control](int32 NumFrames)
	{
		for (int32 Index = 0; Index < NumFrames; ++Index)
		{
			Control->TickComponent(1.0f / 60.0f, LEVELTICK_All, &Control->PrimaryComponentTick);
		}
	};

	TestTrue(TEXT("Atualiza antes da física"), Control->PrimaryComponentTick.TickGroup == TG_PrePhysics);
	TestFalse(TEXT("Sem pedido, não gasta tick"), Control->IsComponentTickEnabled());
	Control->ToggleRightArmDemo();
	TestTrue(TEXT("Demonstração ativa"), Control->IsRightArmDemoActive());
	TestTrue(TEXT("Com pedido, atualiza"), Control->IsComponentTickEnabled());
	Run(60);
	TestNearlyEqual(TEXT("O braço direito inteiro"), Control->GetRegionWeight(EHMBodyRegion::RightArm), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("O esquerdo é da locomoção"), Control->GetRegionWeight(EHMBodyRegion::LeftArm), 0.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("E as pernas também"), Control->GetRegionWeight(EHMBodyRegion::LowerBody), 0.0f, 1.0e-6f);

	FHMBodyControlSnapshot Snapshot;
	Control->BuildSnapshot(*Mesh, Snapshot);
	if (TestEqual(TEXT("Um controle"), Snapshot.Num(), 1))
	{
		// No componente da malha: frente = +Y, esquerda = +X. Na mão direita do UE Mannequin: dedos = -X, palma = +Y, polegar = +Z.
		TestNearlyEqual(TEXT("Mão à frente e à direita, na altura do peito"), Snapshot[0].EffectorLocation, FVector(-18.0, 38.0, 122.0), 0.01f);
		const FQuat& Hand = Snapshot[0].EffectorRotation;
		TestTrue(TEXT("Dedos para a frente"), Hand.RotateVector(-FVector::XAxisVector).Y > 0.95);
		TestTrue(TEXT("Palma para dentro"), Hand.RotateVector(FVector::YAxisVector).X > 0.9);
		TestTrue(TEXT("Polegar para cima"), Hand.RotateVector(FVector::ZAxisVector).Z > 0.9);
		TestTrue(TEXT("Cotovelo para baixo e para fora"), Snapshot[0].ElbowDirection.Z < -0.8 && Snapshot[0].ElbowDirection.X < -0.3);
	}

	Control->ToggleRightArmDemo();
	TestFalse(TEXT("Chamar de novo devolve o braço"), Control->IsRightArmDemoActive());
	TestNearlyEqual(TEXT("Sem salto"), Control->GetRegionWeight(EHMBodyRegion::RightArm), 1.0f, 1.0e-6f);
	Run(10);
	const float Leaving = Control->GetRegionWeight(EHMBodyRegion::RightArm);
	TestTrue(TEXT("Desce aos poucos"), Leaving > 0.05f && Leaving < 0.95f);
	Run(60);
	TestNearlyEqual(TEXT("Braço devolvido"), Control->GetRegionWeight(EHMBodyRegion::RightArm), 0.0f, 1.0e-6f);
	TestEqual(TEXT("Nenhum pedido"), Control->GetAllControls().Num(), 0);
	TestFalse(TEXT("O tick volta a ficar desligado"), Control->IsComponentTickEnabled());
	Control->BuildSnapshot(*Mesh, Snapshot);
	TestTrue(TEXT("Retrato vazio"), Snapshot.IsEmpty());
	return true;
}

// ===================================================================================================================
// Contas da locomoção
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionSpringTest, "HumanMotion.Core.Locomotion.CriticalSpring", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionSpringTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;
	namespace Locomotion = HumanMotion::Locomotion;

	constexpr double Frequency = 10.0;
	constexpr double Duration = 0.5;
	for (const int32 FrameRate : { 2, 30, 60, 120 })
	{
		Locomotion::FCriticalSpring Spring;
		double LargestError = 0.0;
		double Previous = 0.0;
		bool bMonotonic = true;
		const int32 NumFrames = FMath::RoundToInt32(Duration * FrameRate);
		for (int32 Index = 1; Index <= NumFrames; ++Index)
		{
			const double Value = Spring.Update(1.0, Frequency, 1.0 / FrameRate);
			LargestError = FMath::Max(LargestError, FMath::Abs(Value - CriticalResponse(Frequency, static_cast<double>(Index) / FrameRate)));
			bMonotonic &= Value > Previous && Value < 1.0;
			Previous = Value;
		}
		TestTrue(FString::Printf(TEXT("%d fps: solução exata a cada quadro (erro %.2e)"), FrameRate, LargestError), LargestError < 1.0e-9);
		TestTrue(FString::Printf(TEXT("%d fps: não ultrapassa o alvo"), FrameRate), bMonotonic);
		TestNearlyEqual(TEXT("O valor devolvido é o guardado"), Spring.Value, Previous, 1.0e-12);
		// Derivada da solução: w² t e^(-wt).
		TestNearlyEqual(TEXT("Velocidade exata"), Spring.Velocity, FMath::Square(Frequency) * Duration * FMath::Exp(-Frequency * Duration), 1.0e-9);
	}

	// Passos irregulares e alvo que muda: o caminho só depende dos instantes, não de como foram divididos.
	Locomotion::FCriticalSpring Coarse;
	Locomotion::FCriticalSpring Fine;
	Coarse.Reset(3.0);
	Fine.Reset(3.0);
	for (const double Target : { -2.0, 5.0, 5.5 })
	{
		Coarse.Update(Target, 6.0, 0.13);
		for (const double Step : { 0.05, 0.01, 0.07 })
		{
			Fine.Update(Target, 6.0, Step);
		}
	}
	TestNearlyEqual(TEXT("Passos irregulares: valor"), Fine.Value, Coarse.Value, 1.0e-9);
	TestNearlyEqual(TEXT("Passos irregulares: velocidade"), Fine.Velocity, Coarse.Velocity, 1.0e-9);

	Fine.Reset(1.5);
	TestNearlyEqual(TEXT("Reset: valor"), Fine.Value, 1.5, 1.0e-12);
	TestNearlyEqual(TEXT("Reset: velocidade"), Fine.Velocity, 0.0, 1.0e-12);
	TestNearlyEqual(TEXT("No alvo e parada, não se move"), Fine.Update(1.5, 20.0, 0.1), 1.5, 1.0e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionSmoothTest, "HumanMotion.Core.Locomotion.ExponentialSmooth", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionSmoothTest::RunTest(const FString& Parameters)
{
	namespace Locomotion = HumanMotion::Locomotion;

	const double OneConstant = 1.0 - FMath::Exp(-1.0);
	TestNearlyEqual(TEXT("Após uma constante de tempo"), Locomotion::Smooth(0.0, 1.0, 0.2, 0.2), OneConstant, 1.0e-9);
	TestNearlyEqual(TEXT("De 10 para 4"), Locomotion::Smooth(10.0, 4.0, 0.5, 0.5), 10.0 - 6.0 * OneConstant, 1.0e-9);
	for (const int32 FrameRate : { 30, 120 })
	{
		double Value = 0.0;
		for (int32 Index = 0; Index < FrameRate; ++Index)
		{
			Value = Locomotion::Smooth(Value, 1.0, 0.4, 1.0 / FrameRate);
		}
		TestNearlyEqual(FString::Printf(TEXT("Um segundo a %d fps"), FrameRate), Value, 1.0 - FMath::Exp(-2.5), 1.0e-9);
	}
	TestNearlyEqual(TEXT("Passo zero não move"), Locomotion::Smooth(0.3, 1.0, 0.4, 0.0), 0.3, 1.0e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionInputTest, "HumanMotion.Core.Locomotion.ShapeInput", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionInputTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;
	using HumanMotion::Locomotion::ShapeInput;

	const FHMAnalogSettings Settings = MakeAnalog();
	TestNearlyEqual(TEXT("Solta"), ShapeInput(0.0f, Settings), 0.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Dentro da zona morta"), ShapeInput(0.04f, Settings), 0.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("No limite da zona morta, sem degrau"), ShapeInput(0.051f, Settings), 0.0f, 1.0e-3f);
	TestNearlyEqual(TEXT("Saturação"), ShapeInput(0.95f, Settings), 1.0f, 1.0e-5f);
	TestNearlyEqual(TEXT("Teclado"), ShapeInput(1.0f, Settings), 1.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Acima de 1"), ShapeInput(1.4f, Settings), 1.0f, 1.0e-6f);
	// (0,5 - 0,05) / (0,95 - 0,05) = 0,5; 0,5^1,4 = 0,378929.
	TestNearlyEqual(TEXT("Metade do curso"), ShapeInput(0.5f, Settings), 0.378929f, 1.0e-4f);

	float Previous = 0.0f;
	bool bMonotonic = true;
	for (int32 Index = 6; Index <= 95; ++Index)
	{
		const float Response = ShapeInput(static_cast<float>(Index) * 0.01f, Settings);
		bMonotonic &= Response > Previous;
		Previous = Response;
	}
	TestTrue(TEXT("Crescente em todo o curso"), bMonotonic);
	for (const float Invalid : { NaN, Infinity, -Infinity })
	{
		TestTrue(TEXT("Entrada não finita vale zero"), ShapeInput(Invalid, Settings) == 0.0f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionGaitTest, "HumanMotion.Core.Locomotion.GaitHysteresis", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionGaitTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	const FHMAnalogSettings Settings = MakeAnalog();
	for (const int32 FrameRate : { 30, 120 })
	{
		const float DeltaSeconds = 1.0f / static_cast<float>(FrameRate);
		HumanMotion::Locomotion::FGaitSelector Selector;
		const auto Hold = [&Selector, &Settings, DeltaSeconds, FrameRate](float Response, double Seconds, EHMGait Requested = EHMGait::Run)
		{
			EHMGait Gait = Requested;
			const int32 NumFrames = FMath::Max(FMath::RoundToInt32(Seconds * FrameRate), 1);
			for (int32 Index = 0; Index < NumFrames; ++Index)
			{
				Gait = Selector.Update(Requested, Response, Settings, DeltaSeconds);
			}
			return Gait;
		};
		const auto What = [FrameRate](const TCHAR* Text) { return FString::Printf(TEXT("%d fps: %s"), FrameRate, Text); };

		TestTrue(What(TEXT("abaixo de RunEnter, caminha")), Hold(0.6f, 1.0) == EHMGait::Walk);
		TestTrue(What(TEXT("acima de RunEnter, corre no mesmo quadro")), Hold(0.75f, 0.0) == EHMGait::Run);
		TestTrue(What(TEXT("entre os limiares, continua correndo")), Hold(0.6f, 1.0) == EHMGait::Run);
		TestTrue(What(TEXT("abaixo de RunExit por 0,1 s, ainda corre")), Hold(0.5f, 0.1) == EHMGait::Run);
		Hold(0.6f, 0.1);
		TestTrue(What(TEXT("voltar acima de RunExit zera a contagem")), Hold(0.5f, 0.1) == EHMGait::Run);
		TestTrue(What(TEXT("abaixo por mais que DownshiftDelay, caminha")), Hold(0.5f, 0.1) == EHMGait::Walk);
		TestTrue(What(TEXT("e só volta a correr em RunEnter")), Hold(0.6f, 1.0) == EHMGait::Walk);

		Hold(1.0f, 0.1);
		Hold(0.0f, 0.0);
		TestTrue(What(TEXT("parar é imediato: não sobra corrida")), Hold(0.6f, 0.0) == EHMGait::Walk);

		TestTrue(What(TEXT("Walk é o teto")), Hold(1.0f, 0.5, EHMGait::Walk) == EHMGait::Walk);
		Selector.Reset();
		TestTrue(What(TEXT("Sprint com deflexão total")), Hold(1.0f, 0.0, EHMGait::Sprint) == EHMGait::Sprint);
		Selector.Reset();
		TestTrue(What(TEXT("Sprint exige resposta de corrida")), Hold(0.3f, 0.5, EHMGait::Sprint) != EHMGait::Sprint);
		Selector.Reset();
		TestTrue(What(TEXT("Reset volta a caminhar")), Hold(0.6f, 0.0) == EHMGait::Walk);
		TestTrue(What(TEXT("Teclado corre desde o primeiro quadro")), Hold(1.0f, 0.0) == EHMGait::Run);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionSpeedTest, "HumanMotion.Core.Locomotion.GaitSpeed", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionSpeedTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;
	using HumanMotion::Locomotion::GetGaitSpeed;

	const FHMAnalogSettings Settings = MakeAnalog();
	const FHMGaitSettings Walk = MakeGait(120.0f, 200.0f, 600.0f);
	const FHMGaitSettings Run = MakeGait(400.0f, 500.0f, 1800.0f);
	const FHMGaitSettings Sprint = MakeGait(600.0f, 700.0f, 2400.0f);
	TestNearlyEqual(TEXT("Andar, entrada total"), GetGaitSpeed(Walk, EHMGait::Walk, 1.0f, Settings), 200.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Correr, entrada total"), GetGaitSpeed(Run, EHMGait::Run, 1.0f, Settings), 500.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Sprint, entrada total"), GetGaitSpeed(Sprint, EHMGait::Sprint, 1.0f, Settings), 700.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Andar, menor entrada"), GetGaitSpeed(Walk, EHMGait::Walk, 0.001f, Settings), 120.0f, 1.0f);
	TestNearlyEqual(TEXT("Correr, menor resposta que ainda é corrida"), GetGaitSpeed(Run, EHMGait::Run, Settings.RunExit, Settings), 400.0f, 1.0f);

	struct FCase
	{
		const TCHAR* Name;
		EHMGait Type;
		const FHMGaitSettings& Gait;
	};
	for (const FCase& Case : { FCase{ TEXT("Andar"), EHMGait::Walk, Walk }, FCase{ TEXT("Correr"), EHMGait::Run, Run } })
	{
		constexpr int32 NumSteps = 400;
		float Previous = GetGaitSpeed(Case.Gait, Case.Type, 1.0f / NumSteps, Settings);
		float LargestStep = 0.0f;
		bool bMonotonic = true;
		bool bInRange = true;
		for (int32 Index = 2; Index <= NumSteps; ++Index)
		{
			const float Speed = GetGaitSpeed(Case.Gait, Case.Type, static_cast<float>(Index) / NumSteps, Settings);
			LargestStep = FMath::Max(LargestStep, FMath::Abs(Speed - Previous));
			bMonotonic &= Speed >= Previous - 1.0e-3f;
			bInRange &= Speed >= Case.Gait.MinSpeed - 1.0e-2f && Speed <= Case.Gait.Speed + 1.0e-2f;
			Previous = Speed;
		}
		// Um degrau apareceria como uma fração grande da faixa em um só passo de 1/400.
		const float Range = Case.Gait.Speed - Case.Gait.MinSpeed;
		TestTrue(FString::Printf(TEXT("%s: contínua (maior passo %.2f cm/s)"), Case.Name, LargestStep), LargestStep < 0.03f * Range);
		TestTrue(FString::Printf(TEXT("%s: nunca diminui com mais entrada"), Case.Name), bMonotonic);
		TestTrue(FString::Printf(TEXT("%s: entre MinSpeed e Speed"), Case.Name), bInRange);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionAccelerationTest, "HumanMotion.Core.Locomotion.Acceleration", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionAccelerationTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;
	using HumanMotion::Locomotion::GetAcceleration;

	FHMGaitSettings Gait = MakeGait(400.0f, 500.0f, 1800.0f);
	Gait.Acceleration = 900.0f;
	Gait.AccelerationAtSpeed = 300.0f;
	TestNearlyEqual(TEXT("Parado"), GetAcceleration(Gait, 0.0f), 900.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Na velocidade da marcha"), GetAcceleration(Gait, 500.0f), 300.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Acima dela não extrapola"), GetAcceleration(Gait, 900.0f), 300.0f, 1.0e-2f);
	float Previous = 900.0f;
	bool bDecreasing = true;
	for (int32 Index = 1; Index <= 20; ++Index)
	{
		const float Value = GetAcceleration(Gait, static_cast<float>(Index) * 25.0f);
		bDecreasing &= Value < Previous;
		Previous = Value;
	}
	TestTrue(TEXT("Diminui ao longo de toda a faixa"), bDecreasing);

	using HumanMotion::Locomotion::GetDirectionalScale;
	Gait.LateralSpeedScale = 0.9f;
	Gait.BackwardSpeedScale = 0.6f;
	TestNearlyEqual(TEXT("Para a frente, velocidade inteira"), GetDirectionalScale(Gait, 0.0f), 1.0f, 1.0e-5f);
	TestNearlyEqual(TEXT("Na diagonal da frente também"), GetDirectionalScale(Gait, -45.0f), 1.0f, 1.0e-5f);
	TestNearlyEqual(TEXT("De lado"), GetDirectionalScale(Gait, 90.0f), 0.9f, 1.0e-5f);
	TestNearlyEqual(TEXT("De lado, para a esquerda"), GetDirectionalScale(Gait, -90.0f), 0.9f, 1.0e-5f);
	TestNearlyEqual(TEXT("De costas"), GetDirectionalScale(Gait, 180.0f), 0.6f, 1.0e-5f);
	TestNearlyEqual(TEXT("270 graus é o mesmo lado que -90"), GetDirectionalScale(Gait, 270.0f), 0.9f, 1.0e-5f);

	UHMCharacterLocomotionProfile* Profile = MakeProfile();
	using HumanMotion::Locomotion::GetBrakingDeceleration;
	TestNearlyEqual(TEXT("Frenagem na velocidade de andar"), GetBrakingDeceleration(*Profile, 200.0f), 600.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("Frenagem na velocidade de correr"), GetBrakingDeceleration(*Profile, 500.0f), 1800.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("Frenagem no sprint"), GetBrakingDeceleration(*Profile, 700.0f), 2400.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("Acima do sprint não extrapola"), GetBrakingDeceleration(*Profile, 1200.0f), 2400.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("Abaixo de andar também não"), GetBrakingDeceleration(*Profile, 50.0f), 600.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("No meio do caminho entre andar e correr"), GetBrakingDeceleration(*Profile, 350.0f), 1200.0f, 1.0f);

	using HumanMotion::Locomotion::GetPivotDeceleration;
	TestEqual(TEXT("Sem fase própria na marcha pedida, a virada não freia"), GetPivotDeceleration(*Profile, EHMGait::Walk, 500.0f), 0.0f);
	Profile->Walk.PivotDeceleration = 700.0f;
	Profile->Run.PivotDeceleration = 1300.0f;
	Profile->Sprint.PivotDeceleration = 1100.0f;
	TestNearlyEqual(TEXT("Virada andando"), GetPivotDeceleration(*Profile, EHMGait::Walk, 200.0f), 700.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("Virada para caminhada, vindo da corrida"), GetPivotDeceleration(*Profile, EHMGait::Walk, 500.0f), 1300.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("Virada para caminhada, entre as duas"), GetPivotDeceleration(*Profile, EHMGait::Walk, 350.0f), 1000.0f, 1.0f);
	TestNearlyEqual(TEXT("Acelerando para a corrida, vale a da corrida"), GetPivotDeceleration(*Profile, EHMGait::Run, 250.0f), 1300.0f, 1.0e-1f);
	TestNearlyEqual(TEXT("Vindo do sprint, nunca menos que a da marcha pedida"), GetPivotDeceleration(*Profile, EHMGait::Run, 700.0f), 1300.0f, 1.0e-1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionTurnTest, "HumanMotion.Core.Locomotion.Turning", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionTurnTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;
	using HumanMotion::Locomotion::GetTurnFriction;

	FHMGaitSettings Gait = MakeGait(400.0f, 500.0f, 1800.0f);
	Gait.GroundFriction = 5.0f;
	Gait.TurnAcceleration = 0.0f;
	TestNearlyEqual(TEXT("Sem limite, só o atrito"), GetTurnFriction(Gait, 500.0f, 90.0f), 5.0f, 1.0e-5f);

	Gait.TurnAcceleration = 1500.0f;
	// 1500 / (2 * 500 * sen 45°) = 2,12132.
	TestNearlyEqual(TEXT("Limitado a 500 cm/s e 90°"), GetTurnFriction(Gait, 500.0f, 90.0f), 2.12132f, 1.0e-3f);
	TestNearlyEqual(TEXT("O lado da curva não importa"), GetTurnFriction(Gait, 500.0f, -90.0f), 2.12132f, 1.0e-3f);
	TestNearlyEqual(TEXT("Curva suave não chega ao limite"), GetTurnFriction(Gait, 500.0f, 5.0f), 5.0f, 1.0e-5f);
	TestNearlyEqual(TEXT("Parado"), GetTurnFriction(Gait, 0.0f, 90.0f), 5.0f, 1.0e-5f);
	TestNearlyEqual(TEXT("Em linha reta"), GetTurnFriction(Gait, 500.0f, 0.0f), 5.0f, 1.0e-5f);
	for (float Speed = 50.0f; Speed <= 700.0f; Speed += 50.0f)
	{
		for (float Angle = 10.0f; Angle <= 180.0f; Angle += 10.0f)
		{
			const float Friction = GetTurnFriction(Gait, Speed, Angle);
			const float Lateral = 2.0f * Friction * Speed * FMath::Sin(FMath::DegreesToRadians(0.5f * Angle));
			if (Friction <= 0.0f || Friction > 5.0f + 1.0e-4f || Lateral > 1500.0f + 0.5f)
			{
				AddError(FString::Printf(TEXT("Atrito %.3f a %.0f cm/s e %.0f°: aceleração lateral %.1f, limite 1500"), Friction, Speed, Angle, Lateral));
			}
		}
	}

	using HumanMotion::Locomotion::StepPivot;
	struct FResult
	{
		double Slowest = 0.0;
		double Time = 0.0;
		FVector2D Traveled = FVector2D::ZeroVector;
	};
	const auto Run = [](const FVector2D& From, const FVector2D& To, double Rate)
	{
		FResult Out;
		FVector2D Velocity = From;
		Out.Slowest = From.Size();
		const float DeltaSeconds = static_cast<float>(1.0 / Rate);
		while (!Velocity.Equals(To, 0.01) && Out.Time < 5.0)
		{
			const FVector2D Next = StepPivot(Velocity, To, 1300.0f, 750.0f, DeltaSeconds);
			Out.Traveled += 0.5 * (Velocity + Next) * DeltaSeconds;
			Velocity = Next;
			Out.Slowest = FMath::Min(Out.Slowest, Velocity.Size());
			Out.Time += DeltaSeconds;
		}
		return Out;
	};
	for (const double Rate : { 30.0, 60.0, 120.0 })
	{
		const auto What = [Rate](const TCHAR* Text) { return FString::Printf(TEXT("%.0f quadros por segundo: %s"), Rate, Text); };
		// 90°: a reta entre (375, 0) e (0, 375) passa a 375/√2 = 265,2 da origem, com 265,2 de cada lado.
		const FResult Quarter = Run(FVector2D(375.0, 0.0), FVector2D(0.0, 375.0), Rate);
		TestNearlyEqual(What(TEXT("velocidade mínima em 90 graus")), Quarter.Slowest, 265.2, 6.0);
		TestNearlyEqual(What(TEXT("duração em 90 graus")), Quarter.Time, 265.2 / 1300.0 + 265.2 / 750.0, 1.0 / Rate + 1.0e-3);
		// 180°: freia 375 e retoma 375. Avança v²/2a e volta v²/2b.
		const FResult Half = Run(FVector2D(375.0, 0.0), FVector2D(-375.0, 0.0), Rate);
		TestNearlyEqual(What(TEXT("duração em 180 graus")), Half.Time, 375.0 / 1300.0 + 375.0 / 750.0, 1.0 / Rate + 1.0e-3);
		// O último quadro anda na velocidade pedida, e quando ele termina depende da taxa.
		TestNearlyEqual(What(TEXT("percurso em 180 graus")), Half.Traveled.X, 375.0 * 375.0 / 2600.0 - 375.0 * 375.0 / 1500.0, 375.0 / Rate + 1.0);
		TestTrue(What(TEXT("em 180 graus passa perto de zero")), Half.Slowest <= 1300.0 / Rate);
	}
	TestTrue(TEXT("Já na velocidade pedida, nada muda"), StepPivot(FVector2D(100.0, 50.0), FVector2D(100.0, 50.0), 1300.0f, 750.0f, 0.1f).Equals(FVector2D(100.0, 50.0)));
	TestTrue(TEXT("Um passo longo não passa do alvo"), StepPivot(FVector2D(375.0, 0.0), FVector2D(-375.0, 0.0), 1300.0f, 750.0f, 10.0f).Equals(FVector2D(-375.0, 0.0), 1.0e-6));
	// O tempo previsto é o que a simulação leva: é com ele que a animação da virada é sincronizada.
	for (const double Angle : { 60.0, 90.0, 135.0, 180.0 })
	{
		const FVector2D To = FVector2D(375.0, 0.0).GetRotated(Angle);
		const float Expected = HumanMotion::Locomotion::GetPivotTime(FVector2D(375.0, 0.0), To, 1300.0f, 750.0f);
		FVector2D Velocity(375.0, 0.0);
		float Elapsed = 0.0f;
		while (!Velocity.Equals(To, 1.0e-3) && Elapsed < 5.0f)
		{
			Velocity = StepPivot(Velocity, To, 1300.0f, 750.0f, 0.005f);
			Elapsed += 0.005f;
		}
		TestNearlyEqual(FString::Printf(TEXT("Duração da virada de %.0f graus"), Angle), Elapsed, Expected, 0.0051f);
	}
	TestEqual(TEXT("Já no rumo, não falta nada"), HumanMotion::Locomotion::GetPivotTime(FVector2D(375.0, 0.0), FVector2D(375.0, 0.0), 1300.0f, 750.0f), 0.0f);
	// Virada aprofundada: mesma conta em dois trechos.
	using HumanMotion::Locomotion::GetPivotTurnPoint;
	using HumanMotion::Locomotion::StepPivotThrough;
	const FVector2D From(500.0, 0.0);
	const FVector2D Sharp = From.GetRotated(135.0);
	const double Straight = 500.0 * FMath::Cos(FMath::DegreesToRadians(67.5));
	TestNearlyEqual(TEXT("Profundidade zero: a linha reta"), GetPivotTurnPoint(From, Sharp, 0.0f).Size(), Straight, 0.01);
	TestNearlyEqual(TEXT("135° com profundidade 0,75"), GetPivotTurnPoint(From, Sharp, 0.75f).Size(), 0.25 * Straight, 0.01);
	TestNearlyEqual(TEXT("Até 80° a profundidade não age"), GetPivotTurnPoint(From, From.GetRotated(80.0), 1.0f).Size(), 500.0 * FMath::Cos(FMath::DegreesToRadians(40.0)), 0.01);
	TestTrue(TEXT("Profundidade não numérica"), GetPivotTurnPoint(From, Sharp, NaN).Equals(GetPivotTurnPoint(From, Sharp, 0.0f), 1.0e-6));
	const FVector2D TurnPoint = GetPivotTurnPoint(From, Sharp, 0.75f);
	const double Duration = FVector2D::Distance(From, TurnPoint) / 2450.0 + FVector2D::Distance(TurnPoint, Sharp) / 800.0;
	FVector2D Reference = FVector2D::ZeroVector;
	for (const double Rate : { 240.0, 120.0, 60.0, 30.0 })
	{
		const float DeltaSeconds = static_cast<float>(1.0 / Rate);
		FVector2D Velocity = From;
		FVector2D Traveled = FVector2D::ZeroVector;
		float SlowingTime = static_cast<float>(FVector2D::Distance(From, TurnPoint)) / 2450.0f;
		double Time = 0.0;
		while (!Velocity.Equals(Sharp, 0.01) && Time < 5.0)
		{
			const FVector2D Next = StepPivotThrough(Velocity, TurnPoint, Sharp, 2450.0f, 800.0f, DeltaSeconds, SlowingTime);
			Traveled += 0.5 * (Velocity + Next) * DeltaSeconds;
			Velocity = Next;
			Time += DeltaSeconds;
		}
		TestNearlyEqual(FString::Printf(TEXT("%.0f quadros por segundo: duração da virada aprofundada"), Rate), Time, Duration, 1.0 / Rate + 1.0e-3);
		// Até o mesmo instante, para o último quadro não contar.
		Traveled -= Sharp * (Time - Duration);
		if (Reference.IsZero())
		{
			Reference = Traveled;
		}
		TestTrue(FString::Printf(TEXT("%.0f quadros por segundo: percurso da virada aprofundada"), Rate), Traveled.Equals(Reference, 10.0));

		// Uma parede devolve a zero, a cada quadro, a componente contra ela. O ponto mais lento fica fora de alcance, e a virada tem de
		// terminar assim mesmo.
		Velocity = From;
		SlowingTime = static_cast<float>(FVector2D::Distance(From, TurnPoint)) / 2450.0f;
		for (double Elapsed = 0.0; Elapsed < 3.0; Elapsed += DeltaSeconds)
		{
			Velocity = StepPivotThrough(Velocity, TurnPoint, Sharp, 2450.0f, 800.0f, DeltaSeconds, SlowingTime);
			Velocity.Y = 0.0;
		}
		TestNearlyEqual(FString::Printf(TEXT("%.0f quadros por segundo: rente a uma parede, sai na velocidade pedida"), Rate), Velocity.X, Sharp.X, 1.0);
	}
	TestTrue(TEXT("Sem tempo, nada muda"), StepPivot(FVector2D(375.0, 0.0), FVector2D(0.0, 375.0), 1300.0f, 750.0f, 0.0f).Equals(FVector2D(375.0, 0.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionStopTest, "HumanMotion.Core.Locomotion.StopDistance", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionStopTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;
	using HumanMotion::Locomotion::GetStopDistance;
	using HumanMotion::Locomotion::MatchBraking;

	TestNearlyEqual(TEXT("500² / (2 * 2000)"), GetStopDistance(500.0f, 2000.0f), 62.5f, 1.0e-3f);
	TestNearlyEqual(TEXT("O dobro da velocidade, o quádruplo da distância"), GetStopDistance(1000.0f, 2000.0f), 250.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Parado"), GetStopDistance(0.0f, 2000.0f), 0.0f, 1.0e-6f);
	TestTrue(TEXT("Sem frenagem"), GetStopDistance(500.0f, 0.0f) == 0.0f);
	TestTrue(TEXT("Frenagem negativa"), GetStopDistance(500.0f, -10.0f) == 0.0f);
	TestTrue(TEXT("Velocidade não numérica"), GetStopDistance(NaN, 2000.0f) == 0.0f);
	TestTrue(TEXT("Frenagem não numérica"), GetStopDistance(500.0f, NaN) == 0.0f);

	FHMBrakingSettings Settings;
	Settings.bMatchStopAnimation = true;
	Settings.MinMatchScale = 0.65f;
	Settings.MaxMatchScale = 1.6f;
	const float Matched = MatchBraking(500.0f, 50.0f, 2000.0f, Settings);
	TestNearlyEqual(TEXT("500² / (2 * 50)"), Matched, 2500.0f, 0.1f);
	TestNearlyEqual(TEXT("Para onde a animação para"), GetStopDistance(500.0f, Matched), 50.0f, 1.0e-2f);
	TestNearlyEqual(TEXT("Distância curta demais: limite superior"), MatchBraking(500.0f, 10.0f, 2000.0f, Settings), 3200.0f, 0.1f);
	// 500² / (2 * 1300) = 96,2 cm: a maior distância que o limite inferior alcança.
	TestNearlyEqual(TEXT("No alcance do limite inferior"), MatchBraking(500.0f, 96.2f, 2000.0f, Settings), 1300.0f, 1.0f);
	TestNearlyEqual(TEXT("Um pouco além, ainda perto dele"), MatchBraking(500.0f, 100.0f, 2000.0f, Settings), 1353.0f, 5.0f);
	TestNearlyEqual(TEXT("Fora de alcance: a frenagem do perfil"), MatchBraking(500.0f, 500.0f, 2000.0f, Settings), 2000.0f, 0.1f);
	float Previous = MatchBraking(500.0f, 20.0f, 2000.0f, Settings);
	float LargestJump = 0.0f;
	for (float Distance = 20.5f; Distance <= 400.0f; Distance += 0.5f)
	{
		const float Current = MatchBraking(500.0f, Distance, 2000.0f, Settings);
		LargestJump = FMath::Max(LargestJump, FMath::Abs(Current - Previous));
		Previous = Current;
	}
	TestTrue(TEXT("Nenhum salto entre distâncias vizinhas"), LargestJump < 80.0f);
	for (const float Distance : { 0.0f, -5.0f, NaN })
	{
		const float Braking = MatchBraking(500.0f, Distance, 2000.0f, Settings);
		TestTrue(TEXT("Distância inútil ainda dá uma frenagem dentro dos limites"), Braking >= 1300.0f - 0.1f && Braking <= 3200.0f + 0.1f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootAdjustmentTest, "HumanMotion.Core.BodyMechanics.FootAdjustment", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreFootAdjustmentTest::RunTest(const FString& Parameters)
{
	using HumanMotion::BodyMechanics::FFootAdjustment;
	using HumanMotion::BodyMechanics::FSolePoints;
	using HumanMotion::BodyMechanics::GetFootAdjustment;
	using HumanMotion::BodyMechanics::GetYieldedLift;

	FHMFootContactSettings Settings;
	Settings.bObstacleClearance = true;
	Settings.SwingClearance = 4.0f;
	Settings.MaxLift = 28.0f;
	Settings.MaxReach = 10.0f;
	FSolePoints Sole;
	Sole.Ball = FVector(17.0, 0.0, 0.0);
	Sole.Toe = FVector(24.0, 0.0, 0.0);

	FHMFootGround Flat;
	Flat.bValid = true;
	const FFootAdjustment OnFlat = GetFootAdjustment(Sole, Flat, 1.0, 100.0, Settings);
	TestNearlyEqual(TEXT("Piso plano: nada a erguer"), OnFlat.Lift, 0.0, 1.0e-6);
	TestNearlyEqual(TEXT("Piso plano: nada a deslocar"), OnFlat.Slide, 0.0, 1.0e-6);

	// Degrau de 18 cm com só a ponta sobre ele. Apoiado, o pé recua até a quina e continua no chão.
	FHMFootGround ToeOnStep = Flat;
	ToeOnStep.ToeHeight = ToeOnStep.AheadHeight = 18.0f;
	ToeOnStep.EdgeHeight = 18.0f;
	ToeOnStep.ToeOverlap = 4.0f;
	const FFootAdjustment PlantedToe = GetFootAdjustment(Sole, ToeOnStep, 1.0, 0.0, Settings);
	TestNearlyEqual(TEXT("Ponta no degrau, apoiado: recua"), PlantedToe.Slide, -4.0, 1.0e-4);
	TestNearlyEqual(TEXT("Ponta no degrau, apoiado: não sai do chão"), PlantedToe.Lift, 0.0, 1.0e-4);
	TestNearlyEqual(TEXT("Ponta no degrau, apoiado: não inclina"), PlantedToe.Tilt, 0.0, 1.0e-4);

	const FFootAdjustment SwingingToe = GetFootAdjustment(Sole, ToeOnStep, 0.0, 100.0, Settings);
	TestNearlyEqual(TEXT("Ponta no degrau, em balanço: não recua"), SwingingToe.Slide, 0.0, 1.0e-6);
	TestTrue(TEXT("Ponta no degrau, em balanço: passa da quina"), SwingingToe.Lift + 24.0 * FMath::Sin(FMath::DegreesToRadians(SwingingToe.Tilt)) >= 18.0);

	FHMFootGround HeelOnStep = Flat;
	HeelOnStep.HeelHeight = 18.0f;
	HeelOnStep.EdgeHeight = 18.0f;
	HeelOnStep.HeelOverlap = 5.0f;
	const FFootAdjustment PlantedHeel = GetFootAdjustment(Sole, HeelOnStep, 1.0, 0.0, Settings);
	TestNearlyEqual(TEXT("Calcanhar no degrau, apoiado: avança"), PlantedHeel.Slide, 5.0, 1.0e-4);
	TestNearlyEqual(TEXT("Calcanhar no degrau, apoiado: não sai do chão"), PlantedHeel.Lift, 0.0, 1.0e-4);

	// Quase o pé inteiro sobre o degrau: ele está mesmo em cima.
	HeelOnStep.HeelOverlap = 14.0f;
	const FFootAdjustment OnUpper = GetFootAdjustment(Sole, HeelOnStep, 1.0, 0.0, Settings);
	TestNearlyEqual(TEXT("Muito calcanhar no degrau: não desloca"), OnUpper.Slide, 0.0, 1.0e-6);
	TestNearlyEqual(TEXT("Muito calcanhar no degrau: sobe a altura dele"), OnUpper.Lift, 18.0, 1.0e-4);

	// Entre uma coisa e outra ele não para a meia altura: ou sai da quina, no chão, ou sobe. E quem já está saindo não muda de ideia.
	for (int32 Index = 0; Index <= 24; ++Index)
	{
		HeelOnStep.HeelOverlap = 8.0f + 0.25f * Index;
		for (const double Slid : { 0.0, 8.0 })
		{
			const FFootAdjustment Either = GetFootAdjustment(Sole, HeelOnStep, 1.0, 0.0, Settings, Slid);
			const bool bAside = FMath::IsNearlyEqual(Either.Slide, static_cast<double>(HeelOnStep.HeelOverlap), 1.0e-4) && FMath::IsNearlyZero(Either.Lift, 1.0e-4);
			const bool bUpper = FMath::IsNearlyZero(Either.Slide, 1.0e-4) && FMath::IsNearlyEqual(Either.Lift, 18.0, 1.0e-4);
			TestTrue(FString::Printf(TEXT("Calcanhar %.2f cm sobre o degrau: nem no ar, nem dentro dele"), HeelOnStep.HeelOverlap), bAside || bUpper);
		}
	}
	HeelOnStep.HeelOverlap = 12.0f;
	TestTrue(TEXT("Já saindo da quina, continua"), GetFootAdjustment(Sole, HeelOnStep, 1.0, 0.0, Settings, 8.0).Slide > 11.0 && GetFootAdjustment(Sole, HeelOnStep, 1.0, 0.0, Settings).Slide == 0.0);

	FFootAdjustment Previous = GetFootAdjustment(Sole, ToeOnStep, 0.0, 100.0, Settings);
	double LargestJump = 0.0;
	for (int32 Index = 1; Index <= 100; ++Index)
	{
		const FFootAdjustment Current = GetFootAdjustment(Sole, ToeOnStep, 0.01 * Index, 100.0, Settings);
		LargestJump = FMath::Max3(LargestJump, FMath::Abs(Current.Lift - Previous.Lift), FMath::Abs(Current.Slide - Previous.Slide));
		Previous = Current;
	}
	TestTrue(FString::Printf(TEXT("Do balanço ao apoio sem salto: %.2f cm por centésimo de contato"), LargestJump), LargestJump < 1.5);

	// Diante de uma parede o pé recua na medida do que entraria, em balanço ou apoiado, mesmo sem nada a acompanhar no piso.
	FHMFootGround Wall;
	Wall.WallOverlap = 12.0f;
	for (const double Contact : { 0.0, 1.0 })
	{
		const FFootAdjustment AtWall = GetFootAdjustment(Sole, Wall, Contact, 100.0, Settings);
		TestNearlyEqual(TEXT("Parede: recua o que entraria"), FFootAdjustment::GetTotalSlide(AtWall.Slide, AtWall.Wall), -12.0, 1.0e-4);
		TestNearlyEqual(TEXT("Parede: não sai do chão"), AtWall.Lift, 0.0, 1.0e-6);
	}
	TestNearlyEqual(TEXT("Quina e parede: vale o maior recuo"), FFootAdjustment::GetTotalSlide(-4.0, 12.0), -12.0, 1.0e-6);
	TestNearlyEqual(TEXT("Quina atrás e parede à frente: um desconta do outro"), FFootAdjustment::GetTotalSlide(5.0, 12.0), -7.0, 1.0e-6);
	FHMFootContactSettings NoClearance = Settings;
	NoClearance.bObstacleClearance = false;
	TestNearlyEqual(TEXT("Desligado: a parede não mexe no pé"), GetFootAdjustment(Sole, Wall, 0.0, 100.0, NoClearance).Wall, 0.0, 1.0e-6);

	// Diante de um degrau: andando, o pé em balanço passa da quina; parado, um passo de ajuste não tem o que cruzar.
	FHMFootGround StepAhead = Flat;
	StepAhead.AheadHeight = StepAhead.EdgeHeight = 18.0f;
	TestTrue(TEXT("Degrau à frente, andando: ergue"), GetFootAdjustment(Sole, StepAhead, 0.0, 100.0, Settings).Lift > 10.0);
	TestNearlyEqual(TEXT("Degrau à frente, parado: não ergue"), GetFootAdjustment(Sole, StepAhead, 0.0, 0.0, Settings).Lift, 0.0, 1.0e-6);

	// Rampa lisa de 15 graus com a sola paralela a ela: a altura muda ao longo do pé, mas não há quina que peça folga.
	const double Slope = FMath::Tan(FMath::DegreesToRadians(15.0));
	FSolePoints OnRamp = Sole;
	OnRamp.Ball.Z = 17.0 * Slope;
	OnRamp.Toe.Z = 24.0 * Slope;
	FHMFootGround Ramp = Flat;
	Ramp.BallHeight = static_cast<float>(OnRamp.Ball.Z);
	Ramp.ToeHeight = Ramp.AheadHeight = static_cast<float>(OnRamp.Toe.Z);
	const FFootAdjustment SwingingOnRamp = GetFootAdjustment(OnRamp, Ramp, 0.0, 100.0, Settings);
	TestNearlyEqual(TEXT("Rampa lisa, em balanço: sem folga"), SwingingOnRamp.Lift, 0.0, 1.0e-3);

	// A pose sobe 14 cm sozinha com 18 de elevação ainda somados: apoiado, a elevação cede os 14, e a sola fica onde estava.
	TestNearlyEqual(TEXT("Apoiado: a elevação cede o que a pose subiu"), GetYieldedLift(18.0, 0.0, 14.0, 1.0), 14.0, 1.0e-6);
	TestNearlyEqual(TEXT("Mas não o que o piso exige"), GetYieldedLift(18.0, 10.0, 14.0, 1.0), 8.0, 1.0e-6);
	TestNearlyEqual(TEXT("Em balanço, nada cede"), GetYieldedLift(18.0, 0.0, 14.0, 0.0), 0.0, 1.0e-6);
	TestNearlyEqual(TEXT("A pose que desce não mexe na elevação"), GetYieldedLift(18.0, 0.0, -5.0, 1.0), 0.0, 1.0e-6);

	// No degrau abaixo do corpo a trava dos pés, que vem antes, volta a prender o pé na altura do corpo: a sola não pode ir junto.
	TestNearlyEqual(TEXT("Degrau abaixo: a sola fica no piso"), GetYieldedLift(0.0, -17.0, 14.0, 1.0), 14.0, 1.0e-6);
	TestNearlyEqual(TEXT("Degrau abaixo: e não passa dele"), GetYieldedLift(-4.0, -6.0, 3.0, 1.0), 2.0, 1.0e-6);
	TestNearlyEqual(TEXT("Degrau abaixo: o pé que já está nele não desce mais"), GetYieldedLift(-6.0, -6.0, 3.0, 1.0), 0.0, 1.0e-6);
	TestNearlyEqual(TEXT("Degrau abaixo: em balanço, nada cede"), GetYieldedLift(0.0, -17.0, 14.0, 0.0), 0.0, 1.0e-6);

	Settings.bObstacleClearance = false;
	const FFootAdjustment Off = GetFootAdjustment(Sole, ToeOnStep, 1.0, 0.0, Settings);
	TestTrue(TEXT("Desligado"), Off.Lift == 0.0 && Off.Tilt == 0.0 && Off.Slide == 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionStopFollowTest, "HumanMotion.Core.Locomotion.StopFollow", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionStopFollowTest::RunTest(const FString& Parameters)
{
	using HumanMotion::Locomotion::FStopFollower;

	FHMBrakingSettings Settings;
	Settings.bMatchStopAnimation = true;
	Settings.MinMatchScale = 0.65f;
	Settings.MaxMatchScale = 1.6f;

	// Uma parada com a forma das animações: solta a 400 cm/s, freia em cosseno por 0,6 s e assenta. Anda 120 cm.
	constexpr double Cruise = 400.0;
	constexpr double Duration = 0.6;
	const auto Position = [](double Time)
	{
		const double Safe = FMath::Clamp(Time, 0.0, Duration);
		return 0.5 * Cruise * (Safe + Duration / UE_DOUBLE_PI * FMath::Sin(UE_DOUBLE_PI * Safe / Duration));
	};
	const double Total = Position(Duration);

	for (const double Rate : { 30.0, 60.0, 120.0 })
	{
		const float DeltaSeconds = static_cast<float>(1.0 / Rate);
		const auto What = [Rate](const TCHAR* Text) { return FString::Printf(TEXT("%.0f quadros por segundo: %s"), Rate, Text); };
		FStopFollower Follower;
		float Speed = 380.0f;
		double Traveled = 0.0;
		TestTrue(What(TEXT("aceita uma animação próxima")), Follower.Begin(Speed, static_cast<float>(Total), static_cast<float>(Position(DeltaSeconds)), 700.0f, Settings, DeltaSeconds));
		const double Scale = Speed * DeltaSeconds / Position(DeltaSeconds);
		double LargestGap = 0.0;
		bool bNeverFaster = true;
		bool bContinuous = true;
		for (int32 Index = 0; Index * DeltaSeconds < Duration + 0.2; ++Index)
		{
			const double Time = Index * DeltaSeconds;
			const float Remaining = static_cast<float>(Total - Position(Time));
			bContinuous &= Follower.IsContinuous(Remaining);
			const float Next = Follower.Update(Speed, Remaining, static_cast<float>(Position(Time + DeltaSeconds) - Position(Time)), static_cast<float>(Traveled), DeltaSeconds);
			bNeverFaster &= Next <= Speed;
			Speed = Next;
			Traveled += Speed * DeltaSeconds;
			LargestGap = FMath::Max(LargestGap, FMath::Abs(Scale * Position(Time + DeltaSeconds) - Traveled));
		}
		TestTrue(What(TEXT("nunca acelera")), bNeverFaster);
		TestTrue(What(TEXT("sem salto da animação")), bContinuous);
		TestTrue(FString::Printf(TEXT("%.0f quadros por segundo: afasta-se até %.2f cm da animação"), Rate, LargestGap), LargestGap < 1.0);
		TestNearlyEqual(What(TEXT("para onde a animação para")), Traveled, Scale * Total, 1.0);
	}

	FStopFollower Follower;
	const float Step = 400.0f / 60.0f;
	constexpr float Frame = 1.0f / 60.0f;
	TestFalse(TEXT("Recusa a animação muito mais rápida"), Follower.Begin(200.0f, 120.0f, Step, 700.0f, Settings, Frame));
	TestFalse(TEXT("Recusa a que para longe demais"), Follower.Begin(400.0f, 400.0f, Step, 700.0f, Settings, Frame));
	TestFalse(TEXT("Recusa a que para perto demais"), Follower.Begin(400.0f, 20.0f, Step, 700.0f, Settings, Frame));
	TestFalse(TEXT("Recusa a animação já parada"), Follower.Begin(400.0f, 0.0f, 0.0f, 700.0f, Settings, Frame));
	TestFalse(TEXT("Recusa valor não numérico"), Follower.Begin(HumanMotion::LocomotionCoreTestsPrivate::NaN, 120.0f, Step, 700.0f, Settings, Frame));
	TestTrue(TEXT("Aceita de novo"), Follower.Begin(400.0f, 120.0f, Step, 700.0f, Settings, Frame));
	TestFalse(TEXT("Percebe quando a animação salta"), Follower.IsContinuous(60.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionLeanTest, "HumanMotion.Core.Locomotion.LeanAngle", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionLeanTest::RunTest(const FString& Parameters)
{
	using HumanMotion::Locomotion::GetLeanAngle;

	// Com aceleração igual à da gravidade, o ângulo físico é 45°.
	TestNearlyEqual(TEXT("Um quinto do ângulo físico"), GetLeanAngle(980.0f, 0.2f, 20.0f, 20.0f), 9.0f, 0.02f);
	// atan(400 / 980) = 22,20°.
	TestNearlyEqual(TEXT("400 cm/s², escala 0,3"), GetLeanAngle(400.0f, 0.3f, 20.0f, 20.0f), 6.66f, 0.02f);
	TestNearlyEqual(TEXT("O sinal acompanha a aceleração"), GetLeanAngle(-400.0f, 0.3f, 20.0f, 20.0f), -6.66f, 0.02f);
	TestNearlyEqual(TEXT("Sem aceleração"), GetLeanAngle(0.0f, 0.5f, 5.0f, 4.0f), 0.0f, 1.0e-6f);
	TestNearlyEqual(TEXT("Limite positivo"), GetLeanAngle(3000.0f, 1.0f, 5.0f, 4.0f), 4.0f, 1.0e-4f);
	TestNearlyEqual(TEXT("Limite negativo, diferente do positivo"), GetLeanAngle(-3000.0f, 1.0f, 5.0f, 4.0f), -5.0f, 1.0e-4f);
	TestNearlyEqual(TEXT("Escala zero"), GetLeanAngle(3000.0f, 0.0f, 5.0f, 4.0f), 0.0f, 1.0e-6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLocomotionBreathTest, "HumanMotion.Core.Locomotion.Breathing", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreLocomotionBreathTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;
	using HumanMotion::Locomotion::GetBreathVolume;
	using HumanMotion::Locomotion::GetEffortTarget;

	constexpr int32 NumSteps = 1000;
	/** Fração do ciclo com o pulmão praticamente vazio. */
	float EmptyShare[2] = {};
	for (const float Effort : { 0.0f, 0.5f, 1.0f })
	{
		float Lowest = 1.0f;
		float Highest = 0.0f;
		float LargestStep = 0.0f;
		int32 NumRising = 0;
		int32 NumFalling = 0;
		int32 NumEmpty = 0;
		bool bInRange = true;
		float Previous = GetBreathVolume(0.0f, Effort);
		for (int32 Index = 1; Index <= NumSteps; ++Index)
		{
			const float Volume = GetBreathVolume(static_cast<float>(Index) / NumSteps, Effort);
			const float Step = Volume - Previous;
			bInRange &= Volume >= -1.0e-6f && Volume <= 1.0f + 1.0e-6f;
			Lowest = FMath::Min(Lowest, Volume);
			Highest = FMath::Max(Highest, Volume);
			LargestStep = FMath::Max(LargestStep, FMath::Abs(Step));
			NumRising += Step > 1.0e-6f ? 1 : 0;
			NumFalling += Step < -1.0e-6f ? 1 : 0;
			NumEmpty += Volume < 0.02f ? 1 : 0;
			Previous = Volume;
		}
		const auto What = [Effort](const TCHAR* Text) { return FString::Printf(TEXT("Esforço %.1f: %s"), Effort, Text); };
		TestTrue(What(TEXT("sempre entre 0 e 1")), bInRange);
		TestTrue(What(TEXT("enche e esvazia por completo")), Lowest < 0.05f && Highest > 0.95f);
		// Mesmo inspirando em um quinto do ciclo, a curva suave não passa de 1% por milésimo.
		TestTrue(What(TEXT("contínua")), LargestStep < 0.01f);
		TestNearlyEqual(What(TEXT("periódica")), GetBreathVolume(1.0f, Effort), GetBreathVolume(0.0f, Effort), 1.0e-3f);
		TestTrue(What(TEXT("inspira pelo menos tão depressa quanto expira")), NumRising > 0 && (Effort < 1.0f ? NumRising < NumFalling : NumRising <= NumFalling + 1));
		if (Effort != 0.5f)
		{
			EmptyShare[Effort > 0.5f ? 1 : 0] = static_cast<float>(NumEmpty) / NumSteps;
		}
	}
	TestTrue(FString::Printf(TEXT("Em repouso há uma pausa: vazio %.0f%% do ciclo, contra %.0f%% no esforço"), 100.0f * EmptyShare[0], 100.0f * EmptyShare[1]),
		EmptyShare[0] > EmptyShare[1] + 0.02f);

	const UHMCharacterLocomotionProfile* Profile = MakeProfile();
	TestNearlyEqual(TEXT("Esforço parado"), GetEffortTarget(*Profile, 0.0f), 0.0f, 0.02f);
	TestTrue(TEXT("Quase nenhum andando"), GetEffortTarget(*Profile, 200.0f) < 0.2f);
	TestNearlyEqual(TEXT("Máximo na velocidade máxima"), GetEffortTarget(*Profile, 700.0f), 1.0f, 1.0e-3f);
	TestNearlyEqual(TEXT("Nunca passa de 1"), GetEffortTarget(*Profile, 2000.0f), 1.0f, 1.0e-3f);
	const float Running = GetEffortTarget(*Profile, 500.0f);
	TestTrue(TEXT("Correr fica entre os dois"), Running > GetEffortTarget(*Profile, 200.0f) && Running < 1.0f);
	return true;
}

// ===================================================================================================================
// Escolha de bancos e trajetória
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMotionSetSelectTest, "HumanMotion.Core.MotionSet.Select", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreMotionSetSelectTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	constexpr uint8 WalkBit = 1;
	constexpr uint8 RunBit = 2;
	constexpr uint8 SprintBit = 4;

	FMotionSetBench Bench;
	Bench.Add(TEXT("Idle"), EHMMotionSituation::Idle).MaxSpeed = 50.0f;
	Bench.Add(TEXT("Turn"), EHMMotionSituation::TurnInPlace).MaxSpeed = 50.0f;
	Bench.Add(TEXT("StartRun"), EHMMotionSituation::Start, RunBit);
	Bench.Add(TEXT("LoopWalk"), EHMMotionSituation::Loop, WalkBit);
	Bench.Add(TEXT("LoopRun"), EHMMotionSituation::Loop, RunBit);
	Bench.Add(TEXT("LoopSprint"), EHMMotionSituation::Loop, SprintBit);
	Bench.Add(TEXT("PivotRun"), EHMMotionSituation::Pivot, RunBit);
	const auto AddStop = [&Bench](const TCHAR* Name, float MinSpeed, float MaxSpeed)
	{
		// A marcha da linha não deve importar: parado, o personagem já não declara a marcha de onde vinha.
		FHMMotionSetEntry& Entry = Bench.Add(Name, EHMMotionSituation::Stop, SprintBit);
		Entry.MinSpeed = MinSpeed;
		Entry.MaxSpeed = MaxSpeed;
	};
	AddStop(TEXT("StopWalk"), 50.0f, 250.0f);
	AddStop(TEXT("StopRun"), 250.0f, 550.0f);
	AddStop(TEXT("StopSprint"), 550.0f, 100000.0f);
	Bench.Add(TEXT("LandLight"), EHMMotionSituation::LandLight);
	Bench.Add(TEXT("LandHeavy"), EHMMotionSituation::LandHeavy);
	Bench.Add(TEXT("Air"), EHMMotionSituation::InAir);
	Bench.Add(TEXT("CrouchIdle"), EHMMotionSituation::Idle).bCrouching = true;
	Bench.Add(TEXT("CrouchLoop"), EHMMotionSituation::Loop).bCrouching = true;

	FHMMotionQuery Still;
	TestEqual(TEXT("Parado"), Bench.Select(Still), FString(TEXT("Idle")));
	Still.bTurningInPlace = true;
	TestEqual(TEXT("Girando no lugar"), Bench.Select(Still), FString(TEXT("Turn")));

	TestEqual(TEXT("Ciclo de caminhada"), Bench.Select(MakeMovingQuery(0, 180.0f)), FString(TEXT("LoopWalk")));
	TestEqual(TEXT("Ciclo de corrida"), Bench.Select(MakeMovingQuery(1, 480.0f)), FString(TEXT("LoopRun")));
	TestEqual(TEXT("Ciclo de sprint"), Bench.Select(MakeMovingQuery(2, 690.0f)), FString(TEXT("LoopSprint")));

	FHMMotionQuery Start = MakeMovingQuery(1, 60.0f);
	Start.bStarting = true;
	TestTrue(TEXT("Partida"), Bench.Select(Start).Contains(TEXT("StartRun")));
	Start.Gait = 0;
	TestFalse(TEXT("Partida de outra marcha"), Bench.Select(Start).Contains(TEXT("StartRun")));
	FHMMotionQuery Pivot = MakeMovingQuery(1, 300.0f);
	Pivot.bPivoting = true;
	TestTrue(TEXT("Meia-volta"), Bench.Select(Pivot).Contains(TEXT("PivotRun")));

	FHMMotionQuery Stopping;
	Stopping.Gait = 1;
	Stopping.Speed = 180.0f;
	TestEqual(TEXT("Parada da caminhada"), Bench.Select(Stopping), FString(TEXT("StopWalk")));
	Stopping.Speed = 249.9f;
	TestEqual(TEXT("O máximo da faixa é excluído"), Bench.Select(Stopping), FString(TEXT("StopWalk")));
	Stopping.Speed = 250.0f;
	TestEqual(TEXT("O mínimo é incluído"), Bench.Select(Stopping), FString(TEXT("StopRun")));
	Stopping.Speed = 650.0f;
	TestEqual(TEXT("Parada do sprint"), Bench.Select(Stopping), FString(TEXT("StopSprint")));

	FHMMotionQuery Strafe = MakeMovingQuery(1, 480.0f);
	Strafe.bStrafing = true;
	TestEqual(TEXT("Seguindo a câmera, o conjunto não responde"), Bench.Select(Strafe), FString());

	FHMMotionQuery Landing;
	Landing.bLandedLight = true;
	TestEqual(TEXT("Aterrissagem leve, parado"), Bench.Select(Landing), FString(TEXT("LandLight")));
	Landing.bMoving = true;
	Landing.Gait = 1;
	Landing.Speed = 480.0f;
	TestEqual(TEXT("Em movimento, vence o ciclo"), Bench.Select(Landing), FString(TEXT("LandLight")));
	Landing.bLandedLight = false;
	Landing.bLandedHeavy = true;
	TestEqual(TEXT("Aterrissagem pesada"), Bench.Select(Landing), FString(TEXT("LandHeavy")));

	FHMMotionQuery Air = MakeMovingQuery(1, 480.0f);
	Air.bInAir = true;
	TestEqual(TEXT("No ar"), Bench.Select(Air), FString(TEXT("Air")));
	Air.bCrouching = true;
	TestEqual(TEXT("No ar, agachar não muda nada"), Bench.Select(Air), FString(TEXT("Air")));

	FHMMotionQuery Crouch;
	Crouch.bCrouching = true;
	TestEqual(TEXT("Agachado e parado"), Bench.Select(Crouch), FString(TEXT("CrouchIdle")));
	Crouch.bMoving = true;
	Crouch.Speed = 150.0f;
	TestEqual(TEXT("Agachado e andando"), Bench.Select(Crouch), FString(TEXT("CrouchLoop")));

	// O mesmo banco em duas linhas entra uma vez; uma linha vazia não acrescenta nada.
	FHMMotionSetEntry Repeated = Bench.Set->Entries[4];
	Repeated.Databases.Add(nullptr);
	Bench.Set->Entries.Add(Repeated);
	TestEqual(TEXT("Sem repetição nem nulo"), Bench.Select(MakeMovingQuery(1, 480.0f)), FString(TEXT("LoopRun")));

	// Sem entrada não há marcha: o bit 8 separa quem aterrissa e fica de quem aterrissa e segue.
	FMotionSetBench Masks;
	Masks.Add(TEXT("LandStill"), EHMMotionSituation::LandLight, 8);
	Masks.Add(TEXT("LandRun"), EHMMotionSituation::LandLight, RunBit);
	FHMMotionQuery Touchdown;
	Touchdown.bLandedLight = true;
	Touchdown.Gait = 1;
	TestEqual(TEXT("Aterrissar sem entrada"), Masks.Select(Touchdown), FString(TEXT("LandStill")));
	Touchdown.bMoving = true;
	TestEqual(TEXT("Aterrissar correndo"), Masks.Select(Touchdown), FString(TEXT("LandRun")));

	// Fora do quadro da troca, a transição de marcha disputaria as partidas e as curvas.
	FMotionSetBench Transitions;
	Transitions.Add(TEXT("Loop"), EHMMotionSituation::Loop, RunBit);
	Transitions.Add(TEXT("WalkToRun"), EHMMotionSituation::Loop, RunBit).bOnGaitChange = true;
	FHMMotionQuery Shift = MakeMovingQuery(1, 200.0f);
	TestEqual(TEXT("Marcha estável"), Transitions.Select(Shift), FString(TEXT("Loop")));
	Shift.bGaitChanged = true;
	TestEqual(TEXT("Quadro da troca"), Transitions.Select(Shift), FString(TEXT("Loop WalkToRun")));

	using ELibraryMode = EPoseSearchInterruptMode;
	TestTrue(TEXT("Sem troca de estilo, vale o modo do dono"), UHMMotionMatchingLibrary::GetInterruptMode(false, ELibraryMode::DoNotInterrupt) == ELibraryMode::DoNotInterrupt);
	TestTrue(TEXT("Trocar de estilo reinicia a busca"), UHMMotionMatchingLibrary::GetInterruptMode(true, ELibraryMode::DoNotInterrupt) == ELibraryMode::InterruptOnDatabaseChange);
	TestTrue(TEXT("Um modo mais forte do dono é mantido"), UHMMotionMatchingLibrary::GetInterruptMode(true, ELibraryMode::ForceInterrupt) == ELibraryMode::ForceInterrupt);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMotionSetClassifyTest, "HumanMotion.Core.MotionSet.Classify", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreMotionSetClassifyTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	FMotionSetBench Bench;
	Bench.Add(TEXT("LoopRun"), EHMMotionSituation::Loop);
	Bench.Add(TEXT("StopRun"), EHMMotionSituation::Stop);
	UPoseSearchDatabase* Loop = Bench.Databases[TEXT("LoopRun")];
	UPoseSearchDatabase* Foreign = NewObject<UPoseSearchDatabase>(GetTransientPackage());
	TestTrue(TEXT("Banco do conjunto"), Bench.Set->FindSituation(Bench.Databases[TEXT("StopRun")]) == EHMMotionSituation::Stop);
	TestTrue(TEXT("Banco de fora"), Bench.Set->FindSituation(Foreign) == EHMMotionSituation::Unknown);
	TestTrue(TEXT("Banco nulo"), Bench.Set->FindSituation(nullptr) == EHMMotionSituation::Unknown);

	Foreign->Tags = TArray<FName>{ TEXT("Pivots") };
	TestTrue(TEXT("Fora do conjunto, vale a etiqueta"), UHMMotionMatchingLibrary::ClassifyDatabase(Foreign, Bench.Set) == EHMMotionSituation::Pivot);
	Foreign->Tags = TArray<FName>{ TEXT("Stops") };
	TestTrue(TEXT("Também sem conjunto"), UHMMotionMatchingLibrary::ClassifyDatabase(Foreign, nullptr) == EHMMotionSituation::Stop);
	Loop->Tags = TArray<FName>{ TEXT("Stops") };
	TestTrue(TEXT("No conjunto, a linha vence a etiqueta"), UHMMotionMatchingLibrary::ClassifyDatabase(Loop, Bench.Set) == EHMMotionSituation::Loop);

	TArray<UPoseSearchDatabase*> Selected = { Foreign };
	bool bFound = true;
	UHMMotionMatchingLibrary::SelectDatabases(nullptr, MakeMovingQuery(1, 480.0f), Selected, bFound);
	TestTrue(TEXT("Sem conjunto, vale a seleção original"), !bFound && Selected.IsEmpty());
	UHMMotionMatchingLibrary::SelectDatabases(Bench.Set, MakeMovingQuery(1, 480.0f), Selected, bFound);
	TestTrue(TEXT("Com conjunto"), bFound && Selected.Num() == 1 && Selected[0] == Loop);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTrajectoryBendTest, "HumanMotion.Core.Trajectory.Bend", HumanMotion::LocomotionCoreTestsPrivate::TestFlags)
bool FHMCoreTrajectoryBendTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::LocomotionCoreTestsPrivate;

	const FTransformTrajectory Straight = MakeStraightTrajectory(1.0);
	for (const float TurnRate : { 90.0f, -90.0f })
	{
		const FTransformTrajectory Bent = UHMMotionMatchingLibrary::BendTrajectory(Straight, TurnRate, 180.0f);
		if (!TestEqual(TEXT("Mesmo número de amostras"), Bent.Samples.Num(), Straight.Samples.Num()))
		{
			return false;
		}
		// Raio da curva: velocidade / giro.
		const double Rate = FMath::DegreesToRadians(static_cast<double>(TurnRate));
		const double Radius = TrajectorySpeed / Rate;
		double FacingError = 0.0;
		double TravelError = 0.0;
		double PositionError = 0.0;
		bool bPastIntact = true;
		bool bTimesIntact = true;
		for (int32 Index = 0; Index < Straight.Samples.Num(); ++Index)
		{
			const FTransformTrajectorySample& Source = Straight.Samples[Index];
			const FTransformTrajectorySample& Sample = Bent.Samples[Index];
			// Como na engine, a posição atual é a primeira amostra positiva; a do instante 0 é a do quadro anterior.
			const double Time = Source.TimeInSeconds - 0.05;
			bTimesIntact &= Sample.TimeInSeconds == Source.TimeInSeconds;
			if (Time <= UE_KINDA_SMALL_NUMBER)
			{
				bPastIntact &= Sample.Position == Source.Position && Sample.Facing == Source.Facing;
				continue;
			}
			FacingError = FMath::Max(FacingError, FMath::Abs(GetFacingYaw(Sample) - TurnRate * Time));
			// O trecho liga dois pontos do arco: aponta para o ângulo do instante médio, 0,025 s antes da amostra.
			TravelError = FMath::Max(TravelError, FMath::Abs(GetTravelYaw(Bent, Index) - TurnRate * (Time - 0.025)));
			const FVector Arc(TrajectorySpeed * 0.05 + Radius * FMath::Sin(Rate * Time), Radius * (1.0 - FMath::Cos(Rate * Time)), 10.0);
			PositionError = FMath::Max(PositionError, FVector::Dist(Sample.Position, Arc));
		}
		const auto What = [TurnRate](const TCHAR* Text, double Error) { return FString::Printf(TEXT("%.0f°/s: %s (erro %.4f)"), TurnRate, Text, Error); };
		TestTrue(What(TEXT("em t segundos o corpo girou 90·t"), FacingError), FacingError < 0.01);
		TestTrue(What(TEXT("e o deslocamento também"), TravelError), TravelError < 0.01);
		TestTrue(What(TEXT("as posições ficam sobre o arco"), PositionError), PositionError < 0.5);
		TestTrue(TEXT("O passado e o presente não mudam"), bPastIntact);
		TestTrue(TEXT("Nem os tempos"), bTimesIntact);
	}

	// Limite: o giro para em 30°, para os dois lados, e dali em diante o caminho segue reto.
	for (const float TurnRate : { 90.0f, -90.0f })
	{
		const double Limit = TurnRate > 0.0f ? 30.0 : -30.0;
		const FTransformTrajectory Limited = UHMMotionMatchingLibrary::BendTrajectory(Straight, TurnRate, 30.0f);
		const int32 Last = Limited.Samples.Num() - 1;
		TestNearlyEqual(TEXT("Corpo limitado"), GetFacingYaw(Limited.Samples[Last]), Limit, 0.01);
		TestNearlyEqual(TEXT("Deslocamento limitado"), GetTravelYaw(Limited, Last), Limit, 0.01);
		TestNearlyEqual(TEXT("Antes do limite, o arco não muda"), GetFacingYaw(Limited.Samples[14]), 0.15 * TurnRate, 0.01);
	}
	const FTransformTrajectory Default = UHMMotionMatchingLibrary::BendTrajectory(MakeStraightTrajectory(2.0), 90.0f);
	TestNearlyEqual(TEXT("O limite padrão é 90°"), GetFacingYaw(Default.Samples.Last()), 90.0, 0.01);

	for (const float Ignored : { 0.0f, NaN, Infinity })
	{
		const FTransformTrajectory Same = UHMMotionMatchingLibrary::BendTrajectory(Straight, Ignored);
		TestNearlyEqual(TEXT("Sem giro utilizável, a trajetória é a mesma"), Same.Samples.Last().Position, Straight.Samples.Last().Position, 1.0e-6f);
	}
	TestTrue(TEXT("Trajetória vazia"), UHMMotionMatchingLibrary::BendTrajectory(FTransformTrajectory(), 90.0f).Samples.IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
