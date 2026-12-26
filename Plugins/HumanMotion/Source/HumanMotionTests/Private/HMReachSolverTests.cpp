// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Animation/HMBodyMechanicsSolver.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMReachSolver.h"
#include "Interaction/HMReachTypes.h"
#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Testes do avaliador de alcance. Os valores esperados saem da definição escrita nos cabeçalhos ou da geometria do corpo, nunca da saída do
 * código: uma solução é conferida refazendo o corpo com PoseTrunk e medindo ossos, limites e contato.
 */
namespace HumanMotion::ReachSolverTestsPrivate
{
	using namespace HumanMotion::Reach;

	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Infinity = std::numeric_limits<double>::infinity();

	const FVector Table = FVector::UpVector;
	const FVector Wall(-1.0, 0.0, 0.0);
	const FVector Free = FVector::ZeroVector;

	// --- Corpo medido no esqueleto UEFN, no referencial do corpo ---

	/** Em pé e relaxado. */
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

	/** Pose de referência, simétrica. */
	FHMBodyGeometry MakeReferenceBody()
	{
		FHMBodyGeometry Body;
		Body.bValid = true;
		Body.Height = 172.0f;
		Body.Pelvis = FVector(-0.707, -0.000, 93.119);
		Body.Spine = { FVector(-1.104, -0.000, 99.887), FVector(-1.373, -0.000, 107.134), FVector(-1.851, -0.000, 113.125), FVector(-2.737, -0.000, 121.179), FVector(-3.569, 0.000, 131.159) };
		Body.Neck = FVector(-4.324, -0.000, 142.449);
		Body.Head = FVector(-1.687, -0.000, 152.034);
		Body.Arms[0].bValid = true;
		Body.Arms[0].Clavicle = FVector(-4.065, -2.322, 135.491);
		Body.Arms[0].Shoulder = FVector(-4.844, -17.779, 134.450);
		Body.Arms[0].Elbow = FVector(-5.793, -37.685, 116.754);
		Body.Arms[0].Wrist = FVector(4.088, -51.973, 102.694);
		Body.Arms[0].UpperLength = 26.65f;
		Body.Arms[0].LowerLength = 22.35f;
		Body.Arms[0].PalmOffset = FVector(7.5, 0.0, 2.3);
		Body.Arms[0].FingertipOffset = FVector(17.0, 0.0, 0.8);
		Body.Legs[0].Hip = FVector(-0.810, -7.750, 90.552);
		Body.Legs[0].Ankle = FVector(-4.418, -15.261, 9.443);
		Body.Legs[0].UpperLength = 39.05f;
		Body.Legs[0].LowerLength = 42.56f;
		Body.Arms[1].bValid = true;
		Body.Arms[1].Clavicle = FVector(-4.065, 2.322, 135.491);
		Body.Arms[1].Shoulder = FVector(-4.844, 17.779, 134.450);
		Body.Arms[1].Elbow = FVector(-5.793, 37.685, 116.754);
		Body.Arms[1].Wrist = FVector(4.088, 51.973, 102.693);
		Body.Arms[1].UpperLength = 26.65f;
		Body.Arms[1].LowerLength = 22.35f;
		Body.Arms[1].PalmOffset = FVector(7.5, 0.0, 2.3);
		Body.Arms[1].FingertipOffset = FVector(17.0, 0.0, 0.8);
		Body.Legs[1].Hip = FVector(-0.810, 7.750, 90.552);
		Body.Legs[1].Ankle = FVector(-4.418, 15.261, 9.443);
		Body.Legs[1].UpperLength = 39.05f;
		Body.Legs[1].LowerLength = 42.56f;
		return Body;
	}

	// --- Bancada ---

	FVector Mirror(const FVector& Vector)
	{
		return FVector(Vector.X, -Vector.Y, Vector.Z);
	}

	FHMReachGoal MakeGoal(const FVector& Location, const FVector& Normal = FVector::ZeroVector, EHMHandContact Contact = EHMHandContact::Palm)
	{
		FHMReachGoal Goal;
		Goal.Location = Location;
		Goal.Normal = Normal;
		Goal.Contact = Contact;
		return Goal;
	}

	struct FBench
	{
		FHMBodyGeometry Body = MakeRelaxedBody();
		FHMReachLimits Limits;

		FHMBodyReachSolution Reach(const FHMReachGoal& Goal, EHMHand Hand = EHMHand::Right, const FHMBodyReachSolution* Previous = nullptr) const
		{
			FQuery Query;
			Query.Limits = &Limits;
			Query.Previous = Previous;
			return Solve(Body, Goal, Hand, Query);
		}

		FHMBodyReachSolution Reach(const FVector& Location, const FVector& Normal = FVector::ZeroVector, EHMHand Hand = EHMHand::Right) const
		{
			return Reach(MakeGoal(Location, Normal), Hand);
		}
	};

	bool IsFinite(const FHMBodyReachSolution& Solution)
	{
		return !Solution.TrunkTurn.ContainsNaN() && !Solution.PelvisOffset.ContainsNaN() && !Solution.Shoulder.ContainsNaN() && !Solution.Elbow.ContainsNaN()
			&& !Solution.Wrist.ContainsNaN() && !Solution.ElbowDirection.ContainsNaN() && !Solution.HandRotation.ContainsNaN() && !Solution.CenterOfMass.ContainsNaN()
			&& FMath::IsFinite(Solution.WristError) && FMath::IsFinite(Solution.Extension) && FMath::IsFinite(Solution.Effort)
			&& FMath::IsFinite(Solution.BalanceMargin) && FMath::IsFinite(Solution.TurnNeeded) && FMath::IsFinite(Solution.StepNeeded);
	}

	/**
	 * Rotação do antebraço, medida pela dobradiça do punho: 0 = polegar para longe do cotovelo, 90 = palma para baixo com o cotovelo
	 * dobrado ao lado do corpo, negativo = palma para cima. Uma pessoa vai de uns -90 a uns 95, e um pouco mais forçando.
	 */
	double GetPronation(const FHMBodyReachSolution& Solution)
	{
		const FVector Forearm = (Solution.Wrist - Solution.Elbow).GetSafeNormal();
		const FVector Upper = FVector::VectorPlaneProject(Solution.Elbow - Solution.Shoulder, Forearm).GetSafeNormal();
		const FVector Hinge = FVector::VectorPlaneProject(Solution.HandRotation.GetAxisY(), Forearm).GetSafeNormal();
		const double Side = Solution.Hand == EHMHand::Left ? -1.0 : 1.0;
		return FMath::RadiansToDegrees(FMath::Atan2(Hinge | (Upper ^ Forearm), -Side * (Hinge | Upper)));
	}

	/** Refaz o corpo com o que a solução diz e devolve o primeiro limite desrespeitado, ou vazio. */
	FString FindFault(const FBench& Bench, const FHMReachGoal& Goal, const FHMBodyReachSolution& Solution)
	{
		const FHMReachLimits& Limits = Bench.Limits;
		const FHMArmGeometry& Arm = Bench.Body.GetArm(Solution.Hand);
		FHMBodyGeometry Posed = PoseTrunk(Bench.Body, Solution.TrunkTurn, Solution.PelvisOffset);
		FHMArmGeometry& PosedArm = Posed.Arms[Solution.Hand == EHMHand::Left ? 0 : 1];
		constexpr double Tolerance = 0.05;

		if (!FMath::IsNearlyEqual(FVector::Dist(Solution.Shoulder, Solution.Elbow), static_cast<double>(Arm.UpperLength), 0.01)
			|| !FMath::IsNearlyEqual(FVector::Dist(Solution.Elbow, Solution.Wrist), static_cast<double>(Arm.LowerLength), 0.01)
			|| !FMath::IsNearlyEqual(FVector::Dist(Solution.Shoulder, PosedArm.Clavicle), FVector::Dist(Arm.Shoulder, Arm.Clavicle), 0.01))
		{
			return TEXT("osso esticado");
		}
		const FVector Offset = Goal.Contact == EHMHandContact::Palm ? Arm.PalmOffset : Arm.FingertipOffset;
		if (FVector::Dist(Solution.Wrist + Solution.HandRotation.RotateVector(Offset), Goal.Location) > 0.1)
		{
			return TEXT("a mão não está no alvo");
		}
		const FVector Bone = (Solution.Shoulder - PosedArm.Clavicle).GetSafeNormal();
		const double Clavicle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Bone | (PosedArm.Shoulder - PosedArm.Clavicle).GetSafeNormal(), -1.0, 1.0)));
		if (Clavicle > Limits.MaxClavicle + Tolerance)
		{
			return TEXT("clavícula");
		}
		const double Extension = FVector::Dist(Solution.Shoulder, Solution.Wrist) / Arm.GetLength();
		if (Extension > Limits.MaxExtension + 0.001 || Extension < Limits.MinExtension - 0.001 || !FMath::IsNearlyEqual(Extension, static_cast<double>(Solution.Extension), 0.001))
		{
			return TEXT("extensão do braço");
		}
		const FVector& Turn = Solution.TrunkTurn;
		if (FMath::Abs(Turn.X) > Limits.MaxSideLean + Tolerance || Turn.Y > Limits.MaxForwardLean + Tolerance || Turn.Y < -Limits.MaxBackwardLean - Tolerance
			|| FMath::Abs(Turn.Z) > Limits.MaxTwist + Tolerance)
		{
			return TEXT("giro do tronco");
		}
		const double LegLength = 0.5 * (Bench.Body.Legs[0].GetLength() + Bench.Body.Legs[1].GetLength());
		if (Solution.PelvisOffset.Size2D() > Limits.MaxPelvisShift + Tolerance || Solution.PelvisOffset.Z < -Limits.MaxPelvisDrop * LegLength - Tolerance)
		{
			return TEXT("deslocamento da pelve");
		}
		for (int32 Leg = 0; Leg < 2; ++Leg)
		{
			// Quem já está em pé com o joelho mais reto que 98,5% não precisa dobrá-lo.
			const FHMLegGeometry& Rest = Bench.Body.Legs[Leg];
			const double MaxLength = FMath::Max(0.985 * Rest.GetLength(), FVector::Dist(Rest.Hip, Rest.Ankle));
			if (FVector::Dist(Posed.Legs[Leg].Hip, Rest.Ankle) > MaxLength + Tolerance)
			{
				return TEXT("perna esticada");
			}
		}
		const FVector Forearm = Solution.HandRotation.UnrotateVector((Solution.Wrist - Solution.Elbow).GetSafeNormal());
		const double Bend = FMath::RadiansToDegrees(FMath::Atan2(Forearm.Z, Forearm.X));
		const double Deviation = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Forearm.Y, -1.0, 1.0)));
		if (Bend > Limits.MaxWristExtension + Tolerance || Bend < -Limits.MaxWristFlexion - Tolerance || FMath::Abs(Deviation) > Limits.MaxWristDeviation + Tolerance)
		{
			return TEXT("punho");
		}
		if (Goal.Contact == EHMHandContact::Palm && !Goal.Normal.IsZero())
		{
			const double Tilt = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Solution.HandRotation.GetAxisZ() | -Goal.Normal, -1.0, 1.0)));
			if (Tilt > Solution.WristError + 0.1)
			{
				return TEXT("a palma não encara a superfície");
			}
		}
		PosedArm.Shoulder = Solution.Shoulder;
		PosedArm.Elbow = Solution.Elbow;
		PosedArm.Wrist = Solution.Wrist;
		const FVector Mass = EstimateCenterOfMass(Posed);
		if (FVector::Dist(Mass, Solution.CenterOfMass) > 0.01 || MakeSupport(Posed).GetMargin(FVector2D(Mass)) < Limits.MinBalanceMargin - 0.01)
		{
			return TEXT("equilíbrio");
		}
		const FVector Axis = (Solution.Wrist - Solution.Shoulder).GetSafeNormal();
		if (!FMath::IsNearlyEqual(Solution.ElbowDirection.Size(), 1.0, 0.001) || FMath::Abs(Solution.ElbowDirection | Axis) > 0.001)
		{
			return TEXT("direção do cotovelo");
		}
		return FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachLabelsTest, "HumanMotion.Core.Reach.Labels", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachLabelsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Reach;

	const auto TestLabels = [this](const TCHAR* What, int32 Count, TFunctionRef<FString(int32)> GetLabel)
	{
		TSet<FString> Labels;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FString Label = GetLabel(Index);
			TestFalse(FString::Printf(TEXT("%s %d tem nome"), What, Index), Label.IsEmpty());
			Labels.Add(Label);
		}
		TestEqual(FString::Printf(TEXT("%s: nomes distintos"), What), Labels.Num(), Count);
	};
	TestLabels(TEXT("Classe"), static_cast<int32>(EHMReachClass::InvalidTarget) + 1, [](int32 Index) { return ToString(static_cast<EHMReachClass>(Index)); });
	TestLabels(TEXT("Motivo"), static_cast<int32>(EHMReachReason::TimedOut) + 1, [](int32 Index) { return ToString(static_cast<EHMReachReason>(Index)); });

	TestEqual(TEXT("A outra mão da esquerda"), GetOtherHand(EHMHand::Left), EHMHand::Right);
	TestEqual(TEXT("A outra mão da direita"), GetOtherHand(EHMHand::Right), EHMHand::Left);
	TestEqual(TEXT("Nenhuma mão não tem outra"), GetOtherHand(EHMHand::None), EHMHand::None);
	for (const EHMHandRule Rule : { EHMHandRule::Any, EHMHandRule::PreferLeft, EHMHandRule::PreferRight })
	{
		TestTrue(TEXT("Preferência não proíbe a esquerda"), IsHandAllowed(Rule, EHMHand::Left));
		TestTrue(TEXT("Preferência não proíbe a direita"), IsHandAllowed(Rule, EHMHand::Right));
		TestFalse(TEXT("Nenhuma mão nunca é permitida"), IsHandAllowed(Rule, EHMHand::None));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachBodyTest, "HumanMotion.Core.Reach.Body", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachBodyTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	// Dois pés de 20 x 8 cm a 20 cm um do outro: a base vai de -5 a 15 em X e de -14 a 14 em Y.
	FHMBodyGeometry Body = MakeReferenceBody();
	Body.Legs[0].Ankle = FVector(0.0, -10.0, 9.0);
	Body.Legs[1].Ankle = FVector(0.0, 10.0, 9.0);
	Body.HeelLength = 5.0f;
	Body.ToeLength = 15.0f;
	Body.FootWidth = 8.0f;
	const FSupport Support = MakeSupport(Body);
	TestEqual(TEXT("Margem no meio da base"), Support.GetMargin(FVector2D(5.0, 0.0)), 10.0, 0.001);
	TestEqual(TEXT("Entre os pés também é base"), Support.GetMargin(FVector2D(-2.0, 0.0)), 3.0, 0.001);
	TestEqual(TEXT("Margem na borda"), Support.GetMargin(FVector2D(15.0, 3.0)), 0.0, 0.001);
	TestEqual(TEXT("Margem fora, pela frente"), Support.GetMargin(FVector2D(18.0, 0.0)), -3.0, 0.001);
	TestEqual(TEXT("Margem fora, pelo canto"), Support.GetMargin(FVector2D(18.0, 18.0)), -5.0, 0.001);
	Body.Legs[0].Yaw = -30.0f;
	Body.Legs[1].Yaw = 30.0f;
	// Pontas para fora: a base encurta de 15 para 15 cos 30 + 4 sen 30 à frente, no canto de fora de cada pé, e alarga.
	const FSupport Open = MakeSupport(Body);
	TestEqual(TEXT("Pés abertos: margem à frente"), Open.GetMargin(FVector2D(12.0, 0.0)), 15.0 * FMath::Cos(UE_DOUBLE_PI / 6.0) + 4.0 * 0.5 - 12.0, 0.001);
	TestTrue(TEXT("Pés abertos: base mais larga"), Open.GetMargin(FVector2D(8.0, 15.5)) > 0.0 && Support.GetMargin(FVector2D(8.0, 15.5)) < 0.0);
	TestEqual(TEXT("Girar o corpo gira os pés"), Transform(Body, FTransform(FRotator(0.0, 90.0, 0.0))).Legs[1].Yaw, 120.0f, 0.01f);
	TestEqual(TEXT("Sem base não há margem"), FSupport().GetMargin(FVector2D(1.0, 1.0)), 0.0);

	Body = MakeReferenceBody();
	const FHMBodyGeometry Same = PoseTrunk(Body, FVector::ZeroVector, FVector::ZeroVector);
	TestTrue(TEXT("Sem giro nada se move"), Same.Head.Equals(Body.Head, 1.0e-6) && Same.Arms[1].Wrist.Equals(Body.Arms[1].Wrist, 1.0e-6));
	const FVector Offset(3.0, -2.0, -8.0);
	const FHMBodyGeometry Shifted = PoseTrunk(Body, FVector::ZeroVector, Offset);
	TestTrue(TEXT("A pelve leva o corpo"), Shifted.Head.Equals(Body.Head + Offset, 1.0e-6) && Shifted.Legs[0].Hip.Equals(Body.Legs[0].Hip + Offset, 1.0e-6));
	TestTrue(TEXT("Os pés ficam"), Shifted.Legs[0].Ankle.Equals(Body.Legs[0].Ankle) && Shifted.Legs[1].Ankle.Equals(Body.Legs[1].Ankle));

	// Num eixo só, as partes da coluna somam o giro inteiro no tórax.
	const auto GetShoulderLine = [](const FHMBodyGeometry& Posed) { return (Posed.Arms[1].Shoulder - Posed.Arms[0].Shoulder).GetSafeNormal(); };
	const FHMBodyGeometry Twisted = PoseTrunk(Body, FVector(0.0, 0.0, 30.0), FVector::ZeroVector);
	TestTrue(TEXT("Giro para a direita: a linha dos ombros gira 30 graus"), GetShoulderLine(Twisted).Equals(FVector(-0.5, FMath::Sqrt(0.75), 0.0), 1.0e-4));
	const FHMBodyGeometry Bent = PoseTrunk(Body, FVector(0.0, 40.0, 0.0), FVector::ZeroVector);
	const FVector ToHead = Body.Head - Body.Neck;
	const FVector BentToHead = Bent.Head - Bent.Neck;
	const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(BentToHead.X, BentToHead.Z) - FMath::Atan2(ToHead.X, ToHead.Z));
	TestEqual(TEXT("Flexão: o pescoço inclina 40 graus"), Pitch, 40.0, 0.01);
	TestEqual(TEXT("Os ossos não mudam de tamanho"), FVector::Dist(Bent.Spine[2], Bent.Spine[1]), FVector::Dist(Body.Spine[2], Body.Spine[1]), 1.0e-6);
	TestTrue(TEXT("Inclinar para a direita leva a cabeça para a direita"), PoseTrunk(Body, FVector(12.0, 0.0, 0.0), FVector::ZeroVector).Head.Y > 5.0);

	const FVector Mass = EstimateCenterOfMass(Body);
	TestEqual(TEXT("Corpo simétrico: centro de massa no meio"), Mass.Y, 0.0, 0.01);
	// Em pé, a literatura põe o centro de massa entre 53% e 58% da estatura.
	TestTrue(TEXT("Altura do centro de massa"), Mass.Z > 0.53 * Body.Height && Mass.Z < 0.58 * Body.Height);
	const FVector Away(40.0, -25.0, 10.0);
	TestTrue(TEXT("As frações de massa somam 1"), EstimateCenterOfMass(Transform(Body, FTransform(Away))).Equals(Mass + Away, 0.001));
	TestTrue(TEXT("Dobrar para a frente leva a massa para a frente"), EstimateCenterOfMass(Bent).X > Mass.X + 5.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachClassesTest, "HumanMotion.Core.Reach.Classes", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachClassesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	const FBench Bench;
	const FHMBodyReachSolution Near = Bench.Reach(FVector(35.0, 17.0, 125.0));
	TestEqual(TEXT("À frente do peito: só o braço"), Near.Class, EHMReachClass::DirectReach);
	TestEqual(TEXT("Alcançável não tem motivo"), Near.Reason, EHMReachReason::None);
	TestTrue(TEXT("Só o braço: o tronco quase não se move"), Near.TrunkTurn.Size() <= 6.0 && Near.PelvisOffset.Size() <= 1.5);

	const FHMBodyReachSolution Far = Bench.Reach(FVector(65.0, 15.0, 130.0));
	TestEqual(TEXT("Longe à frente: braço e tronco"), Far.Class, EHMReachClass::UpperBodyReach);
	TestTrue(TEXT("Longe à frente: inclina para a frente"), Far.TrunkTurn.Y > 6.0);
	TestTrue(TEXT("Longe à frente: a pelve não avança"), Far.PelvisOffset.X <= 0.0);

	const FHMBodyReachSolution Low = Bench.Reach(FVector(40.0, 15.0, 45.0));
	TestEqual(TEXT("Baixo: corpo inteiro"), Low.Class, EHMReachClass::FullBodyReach);
	TestTrue(TEXT("Baixo: quadril e joelhos dobram juntos"), Low.TrunkTurn.Y > 20.0 && Low.PelvisOffset.Z < -5.0);
	TestTrue(TEXT("Quanto mais baixo, mais agacha"), Low.PelvisOffset.Z < Bench.Reach(FVector(40.0, 15.0, 65.0)).PelvisOffset.Z - 3.0);

	const FHMBodyReachSolution High = Bench.Reach(FVector(35.0, 17.0, 170.0));
	TestTrue(TEXT("Alto: alcança do lugar"), High.IsReachable());
	TestTrue(TEXT("Alto: o ombro sobe"), High.Shoulder.Z > PoseTrunk(Bench.Body, High.TrunkTurn, High.PelvisOffset).Arms[1].Shoulder.Z + 0.5);

	const FHMBodyReachSolution Side = Bench.Reach(FVector(0.0, 65.0, 120.0));
	TestTrue(TEXT("Lateral: alcança do lugar"), Side.IsReachable());
	TestTrue(TEXT("Lateral: gira mais do que inclina de lado"), Side.TrunkTurn.Z > 5.0 && Side.TrunkTurn.Z > 2.0 * FMath::Abs(Side.TrunkTurn.X));
	TestTrue(TEXT("Lateral: o peso vai para o lado do alvo"), Side.PelvisOffset.Y > 0.5);

	const FHMBodyReachSolution Behind = Bench.Reach(FVector(-60.0, 15.0, 110.0));
	TestTrue(TEXT("Atrás: só depois de se mover"), Behind.IsReachableAfterMoving());
	TestEqual(TEXT("Atrás: motivo"), Behind.Reason, EHMReachReason::BehindBody);
	TestTrue(TEXT("Atrás: precisa virar bastante"), FMath::Abs(Behind.TurnNeeded) > 45.0f);

	const FHMBodyReachSolution OneStep = Bench.Reach(FVector(115.0, 15.0, 130.0));
	TestEqual(TEXT("Um passo"), OneStep.Class, EHMReachClass::RequiresStep);
	TestTrue(TEXT("Um passo: tamanho"), OneStep.StepNeeded > 0.0f && OneStep.StepNeeded <= FQuery().StepDistance);

	const FHMBodyReachSolution Distant = Bench.Reach(FVector(300.0, 15.0, 120.0));
	TestEqual(TEXT("A 3 metros: aproximar"), Distant.Class, EHMReachClass::RequiresApproach);
	TestEqual(TEXT("A 3 metros: motivo"), Distant.Reason, EHMReachReason::TooFar);
	// O alvo precisa acabar entre o próprio corpo e o que tronco dobrado e braço somam à frente dos pés.
	TestTrue(TEXT("A 3 metros: quanto andar"), Distant.StepNeeded > 180.0f && Distant.StepNeeded < 280.0f);

	const FHMBodyReachSolution TooHigh = Bench.Reach(FVector(40.0, 15.0, 260.0));
	TestEqual(TEXT("Alto demais: classe"), TooHigh.Class, EHMReachClass::OutOfReach);
	TestEqual(TEXT("Alto demais: motivo"), TooHigh.Reason, EHMReachReason::TooHigh);
	const FHMBodyReachSolution TooLow = Bench.Reach(FVector(40.0, 15.0, 0.0));
	TestEqual(TEXT("Baixo demais: classe"), TooLow.Class, EHMReachClass::OutOfReach);
	TestEqual(TEXT("Baixo demais: motivo"), TooLow.Reason, EHMReachReason::TooLow);
	TestEqual(TEXT("Encostado na barriga: perto demais"), Bench.Reach(FVector(6.0, 5.0, 112.0)).Reason, EHMReachReason::TooClose);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachInvalidDataTest, "HumanMotion.Core.Reach.InvalidData", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachInvalidDataTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	const FVector Good(40.0, 15.0, 120.0);
	const auto TestInvalid = [this](const TCHAR* What, const FHMBodyReachSolution& Solution)
	{
		TestEqual(FString::Printf(TEXT("%s: classe"), What), Solution.Class, EHMReachClass::InvalidTarget);
		TestEqual(FString::Printf(TEXT("%s: motivo"), What), Solution.Reason, EHMReachReason::InvalidData);
		TestTrue(FString::Printf(TEXT("%s: nada contaminado"), What), IsFinite(Solution));
	};
	FBench Bench;
	TestInvalid(TEXT("Posição NaN"), Bench.Reach(FVector(NaN, 0.0, 120.0)));
	TestInvalid(TEXT("Posição infinita"), Bench.Reach(FVector(Infinity, 0.0, 120.0)));
	TestInvalid(TEXT("Normal NaN"), Bench.Reach(Good, FVector(0.0, NaN, 0.0)));
	TestInvalid(TEXT("Nenhuma mão"), Bench.Reach(Good, Free, EHMHand::None));

	// Uma solução anterior estragada só deixa de servir como ponto de partida.
	FHMBodyReachSolution Broken = Bench.Reach(Good);
	Broken.TrunkTurn.Y = NaN;
	const FHMBodyReachSolution Recovered = Bench.Reach(MakeGoal(Good), EHMHand::Right, &Broken);
	TestTrue(TEXT("Anterior NaN é ignorada"), Recovered.IsReachable() && IsFinite(Recovered));

	Bench.Body.Arms[1].bValid = false;
	TestInvalid(TEXT("Braço não medido"), Bench.Reach(Good));
	TestTrue(TEXT("O outro braço continua servindo"), Bench.Reach(Mirror(Good), Free, EHMHand::Left).IsReachable());
	Bench = FBench();
	Bench.Body.Spine[2].Z = NaN;
	TestInvalid(TEXT("Coluna NaN"), Bench.Reach(Good));
	Bench = FBench();
	Bench.Body.bValid = false;
	TestInvalid(TEXT("Corpo não medido"), Bench.Reach(Good));

	// O que não é do braço usado também entra na conta: a massa do outro braço, os pés, os limites.
	Bench = FBench();
	Bench.Body.Arms[0].Elbow.X = NaN;
	TestInvalid(TEXT("Cotovelo do outro braço NaN"), Bench.Reach(Good));
	Bench = FBench();
	Bench.Body.ToeLength = static_cast<float>(Infinity);
	TestInvalid(TEXT("Pé infinito"), Bench.Reach(Good));
	Bench = FBench();
	Bench.Body.Legs[1].LowerLength = static_cast<float>(Infinity);
	TestInvalid(TEXT("Perna infinita"), Bench.Reach(Good));
	Bench = FBench();
	Bench.Body.Legs[0].Yaw = static_cast<float>(NaN);
	TestInvalid(TEXT("Orientação do pé NaN"), Bench.Reach(Good));
	Bench = FBench();
	Bench.Limits.MaxTwist = static_cast<float>(NaN);
	TestInvalid(TEXT("Limite NaN"), Bench.Reach(Good));
	Bench = FBench();
	Bench.Body.Spine.Reset();
	TestTrue(TEXT("Sem coluna, o resto ainda serve"), IsFinite(Bench.Reach(Good)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachConsistencyTest, "HumanMotion.Core.Reach.Consistency", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachConsistencyTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	int32 NumReached = 0;
	int32 NumFaults = 0;
	for (const FHMBodyGeometry& Body : { MakeRelaxedBody(), MakeReferenceBody() })
	{
		FBench Bench;
		Bench.Body = Body;
		for (const FVector& Normal : { Free, Table, Wall })
		{
			for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
			{
				for (double X = -50.0; X <= 100.0; X += 25.0)
				{
					for (double Y = -100.0; Y <= 100.0; Y += 25.0)
					{
						for (double Z = 5.0; Z <= 205.0; Z += 25.0)
						{
							const FHMReachGoal Goal = MakeGoal(FVector(X, Y, Z), Normal);
							const FHMBodyReachSolution Solution = Bench.Reach(Goal, Hand);
							FString Fault;
							if (!IsFinite(Solution))
							{
								Fault = TEXT("valor não finito");
							}
							else if (Solution.IsReachable() != (Solution.Reason == EHMReachReason::None))
							{
								Fault = TEXT("motivo não corresponde à classe");
							}
							else if (Solution.IsReachable())
							{
								++NumReached;
								Fault = FindFault(Bench, Goal, Solution);
							}
							// Uma falha de regra se repetiria centenas de vezes; as primeiras bastam para achá-la.
							if (!Fault.IsEmpty() && ++NumFaults <= 10)
							{
								AddError(FString::Printf(TEXT("%s em %s, normal %s, mão %s"), *Fault, *Goal.Location.ToString(), *Normal.ToString(), *ToString(Hand)));
							}
						}
					}
				}
			}
		}
	}
	TestEqual(TEXT("Soluções com defeito"), NumFaults, 0);
	TestTrue(TEXT("A varredura encontrou alvos alcançáveis"), NumReached > 500);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachContinuityTest, "HumanMotion.Core.Reach.Continuity", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachContinuityTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	struct FLine
	{
		const TCHAR* Name;
		FVector From;
		FVector To;
		FVector Normal;
	};
	const FLine Lines[] = {
		{ TEXT("subir à frente"), FVector(35.0, 17.0, 60.0), FVector(35.0, 17.0, 175.0), Free },
		{ TEXT("afastar à frente"), FVector(25.0, 15.0, 130.0), FVector(75.0, 15.0, 130.0), Free },
		{ TEXT("afastar sobre a mesa"), FVector(30.0, 15.0, 75.0), FVector(70.0, 15.0, 75.0), Table },
		{ TEXT("ir para o lado"), FVector(35.0, -20.0, 120.0), FVector(35.0, 55.0, 120.0), Free },
		{ TEXT("correr a mesa"), FVector(45.0, -15.0, 85.0), FVector(45.0, 50.0, 85.0), Table },
		{ TEXT("subir a parede"), FVector(35.0, 17.0, 120.0), FVector(35.0, 17.0, 165.0), Wall } };
	const FBench Bench;
	// Onde a palma já esteve de costas para o que o antebraço permite, ou o punho recusava sem motivo.
	TestTrue(TEXT("Banco baixo, perto"), Bench.Reach(FVector(15.0, 40.0, 50.0), Table).IsReachable());
	TestTrue(TEXT("Parede à altura da cintura"), Bench.Reach(FVector(35.0, 25.0, 95.0), Wall).IsReachable());
	TestTrue(TEXT("Parede ao lado"), Bench.Reach(FVector(24.5, 45.8, 113.0), Wall).IsReachable());
	for (const FLine& Line : Lines)
	{
		const int32 NumSteps = FMath::CeilToInt32(FVector::Dist(Line.From, Line.To) / 0.5);
		FHMBodyReachSolution Last;
		double Trunk = 0.0;
		double Pelvis = 0.0;
		double Elbow = 0.0;
		bool bReached = true;
		for (int32 Step = 0; Step <= NumSteps; ++Step)
		{
			const FHMBodyReachSolution Solution = Bench.Reach(FMath::Lerp(Line.From, Line.To, static_cast<double>(Step) / NumSteps), Line.Normal);
			bReached &= Solution.IsReachable();
			if (Step > 0)
			{
				Trunk = FMath::Max(Trunk, (Solution.TrunkTurn - Last.TrunkTurn).GetAbsMax());
				Pelvis = FMath::Max(Pelvis, FVector::Dist(Solution.PelvisOffset, Last.PelvisOffset));
				Elbow = FMath::Max(Elbow, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Solution.ElbowDirection | Last.ElbowDirection, -1.0, 1.0))));
			}
			Last = Solution;
		}
		TestTrue(FString::Printf(TEXT("%s: alcança em todo o caminho"), Line.Name), bReached);
		TestTrue(FString::Printf(TEXT("%s: o tronco não salta (%.2f graus)"), Line.Name, Trunk), Trunk <= 2.0);
		TestTrue(FString::Printf(TEXT("%s: a pelve não salta (%.2f cm)"), Line.Name, Pelvis), Pelvis <= 1.5);
		TestTrue(FString::Printf(TEXT("%s: o cotovelo não inverte (%.1f graus)"), Line.Name, Elbow), Elbow <= 15.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachHeldTest, "HumanMotion.Core.Reach.Held", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachHeldTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	// Diante de uma parede ou sob um teto há lugares em que tanto faz apontar os dedos para um lado ou para o outro, e um corte entre os
	// dois é inevitável. Quem já escolheu um lado fica nele enquanto o corpo balança.
	const FBench Bench;
	constexpr double MaxTurn = 0.87;
	int32 NumFrames = 0;
	int32 NumFlips = 0;
	int32 NumForgetful = 0;
	for (const FVector& Normal : { Wall, FVector(0.0, 0.0, -1.0) })
	{
		for (int32 Place = 0; Place < 140; ++Place)
		{
			const FVector Center = Normal.X < 0.0 ? FVector(30.0, -5.0 + 2.0 * (Place % 14), 106.0 + 1.5 * (Place / 14)) : FVector(28.0 + 0.7 * (Place / 14), -10.0 + 2.0 * (Place % 14), 155.0);
			FHMBodyReachSolution Last = Bench.Reach(Center, Normal);
			FHMBodyReachSolution LastForgetful = Last;
			for (int32 Frame = 1; Frame <= 40 && Last.IsReachable() && LastForgetful.IsReachable(); ++Frame)
			{
				const FVector Sway(0.5 * FMath::Sin(0.31 * Frame), 0.8 * FMath::Sin(0.23 * Frame), 0.3 * FMath::Sin(0.41 * Frame));
				const FHMBodyReachSolution Next = Bench.Reach(MakeGoal(Center + Sway, Normal), EHMHand::Right, &Last);
				const FHMBodyReachSolution Forgetful = Bench.Reach(Center + Sway, Normal);
				if (Next.IsReachable() && Forgetful.IsReachable())
				{
					++NumFrames;
					NumFlips += (Next.HandRotation.GetAxisX() | Last.HandRotation.GetAxisX()) < MaxTurn ? 1 : 0;
					NumForgetful += (Forgetful.HandRotation.GetAxisX() | LastForgetful.HandRotation.GetAxisX()) < MaxTurn ? 1 : 0;
				}
				Last = Next;
				LastForgetful = Forgetful;
			}
		}
	}
	TestTrue(TEXT("Há o que medir"), NumFrames > 10000);
	TestTrue(FString::Printf(TEXT("A mão vira %d vezes em %d quadros; sem lembrar da solução anterior, %d"), NumFlips, NumFrames, NumForgetful), NumFlips * 10 <= NumForgetful && NumFlips * 1000 < NumFrames);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachForearmTest, "HumanMotion.Core.Reach.Forearm", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachForearmTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	// O punho só dobra: é o antebraço que vira a palma, e ele tem fim de curso.
	const FBench Bench;
	int32 NumReached = 0;
	int32 NumForced = 0;
	double Lowest = 0.0;
	double Highest = 0.0;
	for (const FVector& Normal : { Table, Wall, FVector(0.0, 0.0, -1.0), FVector(0.0, 1.0, 0.0), FVector(0.0, -1.0, 0.0) })
	{
		for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
		{
			for (int32 Index = 0; Index < 6 * 8 * 7; ++Index)
			{
				const FVector Location(20.0 + 12.0 * (Index % 6), -40.0 + 15.0 * (Index / 6 % 8), 40.0 + 22.0 * (Index / 48));
				const FHMBodyReachSolution Solution = Bench.Reach(Location, Normal, Hand);
				if (Solution.IsReachable())
				{
					const double Pronation = GetPronation(Solution);
					Lowest = FMath::Min(Lowest, Pronation);
					Highest = FMath::Max(Highest, Pronation);
					++NumReached;
					NumForced += FMath::Abs(Pronation) > 105.0 ? 1 : 0;
				}
			}
		}
	}
	TestTrue(TEXT("Há o que medir"), NumReached > 1000);
	TestTrue(FString::Printf(TEXT("Rotação do antebraço de %.0f a %.0f graus"), Lowest, Highest), Lowest > -130.0 && Highest < 130.0);
	TestTrue(FString::Printf(TEXT("Quase nunca além do confortável: %d de %d"), NumForced, NumReached), NumForced * 50 < NumReached);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachSymmetryTest, "HumanMotion.Core.Reach.Symmetry", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachSymmetryTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	FBench Bench;
	Bench.Body = MakeReferenceBody();
	double Trunk = 0.0;
	double Pelvis = 0.0;
	double Elbow = 0.0;
	double Warm = 0.0;
	int32 NumReached = 0;
	int32 NumDifferent = 0;
	for (const FVector& Normal : { Free, Table })
	{
		for (double X = 25.0; X <= 65.0; X += 10.0)
		{
			for (double Y = 0.0; Y <= 45.0; Y += 9.0)
			{
				for (double Z = 65.0; Z <= 155.0; Z += 15.0)
				{
					const FHMReachGoal Goal = MakeGoal(FVector(X, Y, Z), Normal);
					const FHMBodyReachSolution Right = Bench.Reach(Goal, EHMHand::Right);
					const FHMBodyReachSolution Left = Bench.Reach(MakeGoal(Mirror(Goal.Location), Normal), EHMHand::Left);
					NumDifferent += Right.Class != Left.Class ? 1 : 0;
					if (!Right.IsReachable() || !Left.IsReachable())
					{
						continue;
					}
					++NumReached;
					Trunk = FMath::Max(Trunk, (Right.TrunkTurn - FVector(-Left.TrunkTurn.X, Left.TrunkTurn.Y, -Left.TrunkTurn.Z)).GetAbsMax());
					Pelvis = FMath::Max(Pelvis, FVector::Dist(Right.PelvisOffset, Mirror(Left.PelvisOffset)));
					Elbow = FMath::Max(Elbow, FVector::Dist(Right.Elbow, Mirror(Left.Elbow)));

					// A solução de um alvo vizinho muda só o ponto de partida.
					const FHMBodyReachSolution Neighbor = Bench.Reach(Goal.Location + FVector(4.0, -3.0, 5.0), Normal);
					const FHMBodyReachSolution Again = Bench.Reach(Goal, EHMHand::Right, &Neighbor);
					Warm = FMath::Max3(Warm, (Again.TrunkTurn - Right.TrunkTurn).GetAbsMax(), FVector::Dist(Again.PelvisOffset, Right.PelvisOffset));
				}
			}
		}
	}
	TestTrue(TEXT("Há alvos alcançáveis dos dois lados"), NumReached > 200);
	TestEqual(TEXT("Mesma classe dos dois lados"), NumDifferent, 0);
	TestTrue(FString::Printf(TEXT("Tronco espelhado (%.3f graus)"), Trunk), Trunk <= 0.2);
	TestTrue(FString::Printf(TEXT("Pelve espelhada (%.3f cm)"), Pelvis), Pelvis <= 0.2);
	TestTrue(FString::Printf(TEXT("Cotovelo espelhado (%.3f cm)"), Elbow), Elbow <= 0.2);
	TestTrue(FString::Printf(TEXT("A partida quente não muda o resultado (%.3f)"), Warm), Warm <= 0.2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachEffortTest, "HumanMotion.Core.Reach.Effort", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachEffortTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	FBench Bench;
	for (const double Height : { 85.0, 110.0, 130.0, 150.0 })
	{
		float Last = 0.0f;
		float First = -1.0f;
		bool bGrows = true;
		for (double X = 35.0; X <= 100.0; X += 2.5)
		{
			const FHMBodyReachSolution Solution = Bench.Reach(FVector(X, 15.0, Height));
			if (!Solution.IsReachable())
			{
				break;
			}
			First = First < 0.0f ? Solution.Effort : First;
			bGrows &= Solution.Effort >= Last - 0.005f && Solution.Effort <= 1.0f;
			Last = Solution.Effort;
		}
		TestTrue(FString::Printf(TEXT("A %.0f cm: o esforço cresce com a distância"), Height), bGrows);
		TestTrue(FString::Printf(TEXT("A %.0f cm: no fim do alcance o esforço é grande (%.2f -> %.2f)"), Height, First, Last), Last > 0.8f && First < Last - 0.3f);
	}

	// Cada influência regula a parte que o nome diz.
	const FVector Front(60.0, 15.0, 130.0);
	const FVector Desk(45.0, 15.0, 75.0);
	const FVector Lateral(15.0, 60.0, 120.0);
	const FHMBodyReachSolution FrontFull = Bench.Reach(Front);
	const FHMBodyReachSolution DeskFull = Bench.Reach(Desk, Table);
	const FHMBodyReachSolution LateralFull = Bench.Reach(Lateral);
	Bench.Limits.TrunkInfluence = 0.0f;
	TestTrue(TEXT("Sem participação extra o tronco inclina menos"), Bench.Reach(Front).TrunkTurn.Y < FrontFull.TrunkTurn.Y - 1.0);
	Bench.Limits = FHMReachLimits();
	Bench.Limits.PelvisInfluence = 0.0f;
	TestTrue(TEXT("Sem participação extra a pelve se move menos"), Bench.Reach(Desk, Table).PelvisOffset.Size() < DeskFull.PelvisOffset.Size() - 1.0);
	Bench.Limits = FHMReachLimits();
	Bench.Limits.WeightShift = 0.0f;
	TestTrue(TEXT("Sem transferência de peso a pelve vai menos para o lado"), Bench.Reach(Lateral).PelvisOffset.Y < LateralFull.PelvisOffset.Y - 0.3);
	Bench.Limits = FHMReachLimits();
	Bench.Limits.MaxClavicle = 0.0f;
	const FHMBodyReachSolution Stiff = Bench.Reach(Front);
	const FVector Carried = PoseTrunk(Bench.Body, Stiff.TrunkTurn, Stiff.PelvisOffset).Arms[1].Shoulder;
	TestTrue(TEXT("Clavícula travada: o ombro só acompanha o tórax"), Stiff.Shoulder.Equals(Carried, 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachHandTest, "HumanMotion.Core.Reach.Hand", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachHandTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	const FBench Bench;
	const auto TestReach = [this, &Bench](const TCHAR* What, const FHMReachGoal& Goal)
	{
		const FHMBodyReachSolution Solution = Bench.Reach(Goal);
		TestTrue(FString::Printf(TEXT("%s: alcança"), What), Solution.IsReachable());
		const FString Fault = FindFault(Bench, Goal, Solution);
		TestTrue(FString::Printf(TEXT("%s: sem defeito %s"), What, *Fault), Fault.IsEmpty());
		return Solution;
	};

	const FHMBodyReachSolution OnTable = TestReach(TEXT("Mesa"), MakeGoal(FVector(45.0, 15.0, 80.0), Table));
	TestTrue(TEXT("Mesa: dedos para a frente"), OnTable.HandRotation.GetAxisX().X > 0.5);
	const FHMBodyReachSolution OnWall = TestReach(TEXT("Parede"), MakeGoal(FVector(35.0, 17.0, 140.0), Wall));
	TestTrue(TEXT("Parede: dedos para cima"), OnWall.HandRotation.GetAxisX().Z > 0.5);
	const FHMBodyReachSolution InAir = TestReach(TEXT("Sem superfície"), MakeGoal(FVector(40.0, 17.0, 120.0)));
	TestTrue(TEXT("Sem superfície: mão em linha com o antebraço"), InAir.HandRotation.GetAxisX().Equals((InAir.Wrist - InAir.Elbow).GetSafeNormal(), 0.01));

	FHMReachGoal Aligned = MakeGoal(FVector(45.0, 15.0, 90.0), Table);
	Aligned.Fingers = FVector::XAxisVector;
	const FHMBodyReachSolution Pointed = TestReach(TEXT("Dedos pedidos"), Aligned);
	const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Pointed.HandRotation.GetAxisX().X, -1.0, 1.0)));
	TestTrue(TEXT("Dedos pedidos: a mão aponta para onde se pediu"), Off <= Pointed.WristError + 0.1);

	// Deitada na superfície a palma a atravessaria: a mão que aperta um botão chega inclinada, com os dedos à frente.
	const FHMBodyReachSolution Button = TestReach(TEXT("Botão"), MakeGoal(FVector(45.0, 15.0, 120.0), Wall, EHMHandContact::Fingertips));
	TestTrue(TEXT("Botão: os dedos entram na direção da parede"), (Button.HandRotation.GetAxisX() | -Wall) > 0.2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachHandChoiceTest, "HumanMotion.Core.Reach.HandChoice", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachHandChoiceTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	const FHMBodyGeometry Body = MakeReferenceBody();
	const FHMReachLimits Limits;
	FQuery Query;
	Query.Limits = &Limits;
	const auto Choose = [&](const FVector& Location, const FHandChoice& Choice, FHMBodyReachSolution* OutOther = nullptr)
	{
		return SolveHands(Body, MakeGoal(Location), Choice, Query, OutOther);
	};
	const FVector Right(40.0, 35.0, 115.0);
	const FVector Center(40.0, 0.0, 115.0);

	FHandChoice Choice;
	FHMBodyReachSolution Other;
	const FHMBodyReachSolution Best = Choose(Right, Choice, &Other);
	TestEqual(TEXT("Alvo à direita: mão direita"), Best.Hand, EHMHand::Right);
	TestEqual(TEXT("A outra solução é da outra mão"), Other.Hand, EHMHand::Left);
	TestEqual(TEXT("Alvo à esquerda: mão esquerda, mesmo não sendo a dominante"), Choose(Mirror(Right), Choice).Hand, EHMHand::Left);
	TestEqual(TEXT("No meio: a dominante"), Choose(Center, Choice).Hand, EHMHand::Right);
	Choice.Dominant = EHMHand::Left;
	TestEqual(TEXT("No meio: a dominante, canhoto"), Choose(Center, Choice).Hand, EHMHand::Left);
	Choice.Rule = EHMHandRule::PreferRight;
	TestEqual(TEXT("No meio: a preferida pelo alvo vale mais que a dominante"), Choose(Center, Choice).Hand, EHMHand::Right);

	Choice = FHandChoice();
	Choice.Rule = EHMHandRule::OnlyLeft;
	TestEqual(TEXT("Só a esquerda, mesmo à direita"), Choose(Right, Choice).Hand, EHMHand::Left);
	Choice.bLeftBusy = true;
	const FHMBodyReachSolution Busy = Choose(Right, Choice, &Other);
	TestEqual(TEXT("A única permitida está ocupada: motivo"), Busy.Reason, EHMReachReason::HandBusy);
	TestFalse(TEXT("A única permitida está ocupada: não alcança"), Busy.IsReachable() || Busy.IsReachableAfterMoving());
	TestEqual(TEXT("Nenhuma outra foi avaliada"), Other.Hand, EHMHand::None);
	Choice = FHandChoice();
	Choice.bRightBusy = true;
	TestEqual(TEXT("Direita ocupada: usa a esquerda"), Choose(Center, Choice).Hand, EHMHand::Left);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachRepositionTest, "HumanMotion.Core.Reach.Reposition", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachRepositionTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	const FBench Bench;
	const FVector Goals[] = {
		FVector(-60.0, 15.0, 110.0), FVector(-50.0, -50.0, 100.0), FVector(-50.0, 60.0, 120.0), FVector(110.0, 10.0, 120.0), FVector(160.0, -40.0, 90.0),
		FVector(300.0, 60.0, 150.0), FVector(80.0, 90.0, 60.0), FVector(20.0, -110.0, 120.0) };
	for (const FVector& Location : Goals)
	{
		const FHMBodyReachSolution Solution = Bench.Reach(Location);
		const FString Where = Location.ToCompactString();
		TestTrue(FString::Printf(TEXT("%s: alcança depois de se mover"), *Where), Solution.IsReachableAfterMoving());
		TestTrue(FString::Printf(TEXT("%s: diz o que mover"), *Where), Solution.TurnNeeded != 0.0f || Solution.StepNeeded > 0.0f);
		// O corpo anda na direção do alvo e vira; no referencial dele, é o alvo que faz o caminho inverso.
		const FVector Shift = FVector(Location.X, Location.Y, 0.0).GetSafeNormal() * Solution.StepNeeded;
		const FVector Seen = FRotator(0.0, -Solution.TurnNeeded, 0.0).RotateVector(Location - Shift);
		TestTrue(FString::Printf(TEXT("%s: virar %.0f graus e andar %.0f cm resolve"), *Where, Solution.TurnNeeded, Solution.StepNeeded), Bench.Reach(Seen).IsReachable());
	}
	TestTrue(TEXT("À direita e atrás, vira para a direita"), Bench.Reach(FVector(-50.0, 60.0, 120.0)).TurnNeeded > 0.0f);
	TestTrue(TEXT("À esquerda e atrás, vira para a esquerda"), Bench.Reach(FVector(-50.0, -60.0, 120.0), Free, EHMHand::Left).TurnNeeded < 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMReachTransformTest, "HumanMotion.Core.Reach.Transform", HumanMotion::ReachSolverTestsPrivate::TestFlags)

bool FHMReachTransformTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::ReachSolverTestsPrivate;

	const FHMBodyGeometry Body = MakeRelaxedBody();
	const FTransform ToWorld(FRotator(0.0, 90.0, 0.0), FVector(100.0, 200.0, 30.0), FVector(1.1));
	const FHMBodyGeometry Moved = Transform(Body, ToWorld);
	// X=frente do corpo vira Y do mundo, Y=direita vira -X, e tudo cresce 10%.
	const FVector Shoulder = Body.Arms[1].Shoulder;
	TestTrue(TEXT("Articulação"), Moved.Arms[1].Shoulder.Equals(FVector(100.0 - 1.1 * Shoulder.Y, 200.0 + 1.1 * Shoulder.X, 30.0 + 1.1 * Shoulder.Z), 0.001));
	TestEqual(TEXT("Comprimento do braço"), Moved.Arms[1].GetLength(), 1.1f * Body.Arms[1].GetLength(), 0.001f);
	TestTrue(TEXT("A palma é relativa à mão: só cresce"), Moved.Arms[1].PalmOffset.Equals(1.1 * Body.Arms[1].PalmOffset, 0.001));
	TestEqual(TEXT("Pés"), Moved.FootWidth, 1.1f * Body.FootWidth, 0.001f);
	const FHMBodyGeometry Back = Transform(Moved, ToWorld.Inverse());
	TestTrue(TEXT("Ida e volta"), Back.Head.Equals(Body.Head, 0.001) && Back.Legs[1].Ankle.Equals(Body.Legs[1].Ankle, 0.001) && Back.Spine[3].Equals(Body.Spine[3], 0.001));

	FHMReachGoal Goal = MakeGoal(FVector(40.0, 10.0, 90.0), Wall);
	Goal.Fingers = FVector::UpVector;
	const FHMReachGoal World = Transform(Goal, ToWorld);
	TestTrue(TEXT("Alvo"), World.Location.Equals(FVector(89.0, 244.0, 129.0), 0.001));
	TestTrue(TEXT("Normal continua unitária"), World.Normal.Equals(FVector(0.0, -1.0, 0.0), 0.001));
	TestTrue(TEXT("Dedos"), World.Fingers.Equals(FVector::UpVector, 0.001));
	return true;
}

#endif
