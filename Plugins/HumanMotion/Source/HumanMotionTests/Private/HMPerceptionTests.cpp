// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Interaction/HMPerception.h"
#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Ritmo, rodízio e orçamento da percepção, sem mundo. Os valores esperados saem das definições dos cabeçalhos, nunca da saída do código.
 */
namespace HumanMotion::PerceptionTestsPrivate
{
	using namespace HumanMotion::Perception;

	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	/** Atualizações por segundo com um alvo por perto. */
	constexpr double UpdateTime = 1.0 / 12.0;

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

	/** Ponto solto no ar, que aceita qualquer orientação da mão. */
	FPoint MakePoint(int32 Index, const FVector& Location)
	{
		FPoint Point;
		Point.Ref.Point = FName(TEXT("Point"), Index + 1);
		Point.State.Point.Id = Point.Ref.Point;
		Point.State.Point.bUseNormal = false;
		Point.State.World = FTransform(Location);
		return Point;
	}

	/** Um personagem parado na origem, com a câmera atrás e acima dele, e um mundo que conta quantas vezes é consultado. */
	struct FBench
	{
		FBench()
		{
			Settings.Scoring = &Scoring;
			Settings.Limits = &Limits;
			Settings.Approach = &Approach;
			View.CameraLocation = FVector(-250.0, 0.0, 190.0);
			View.CameraDirection = FVector(350.0, 0.0, -70.0).GetSafeNormal();
			Core.SetBody(MakeRelaxedBody());
		}

		void Update(double DeltaTime = UpdateTime)
		{
			NumQueries = 0;
			Core.Update(Points, View, Settings, DeltaTime, [this](const FPoint& Point) -> TOptional<bool>
			{
				if (NumQueries >= Scoring.MaxQueries)
				{
					return {};
				}
				++NumQueries;
				Queried.Add(Point.Ref.Point);
				return !Hidden.Contains(Point.Ref.Point);
			});
		}

		const FHMInteractionCandidate* Find(int32 PointIndex) const
		{
			return Core.GetCandidates().FindByPredicate([this, PointIndex](const FHMInteractionCandidate& Entry) { return Entry.Ref == Points[PointIndex].Ref; });
		}

		FHMTargetScoring Scoring;
		FHMReachLimits Limits;
		FHMApproachSettings Approach;
		FSettings Settings;
		FView View;
		FPerception Core;
		TArray<FPoint> Points;
		TSet<FName> Hidden;
		TSet<FName> Queried;
		int32 NumQueries = 0;
	};

	FHMBodyReachSolution MakeDirectReach()
	{
		FHMBodyReachSolution Reach;
		Reach.Class = EHMReachClass::DirectReach;
		Reach.Reason = EHMReachReason::None;
		return Reach;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionClockTest, "HumanMotion.Core.Perception.UpdateClock", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionClockTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	double Elapsed = 0.0;
	for (const double Rate : { 3.0, 12.0, 20.0 })
	{
		for (const double FrameRate : { 24.0, 30.0, 60.0, 144.0 })
		{
			FUpdateClock Clock;
			Clock.Reset(0.25);
			int32 NumUpdates = 0;
			double Longest = 0.0;
			for (int32 Frame = 0; Frame < 10 * static_cast<int32>(FrameRate); ++Frame)
			{
				if (Clock.Advance(1.0 / FrameRate, Rate, Elapsed))
				{
					++NumUpdates;
					Longest = FMath::Max(Longest, Elapsed);
				}
			}
			const FString Case = FString::Printf(TEXT("%.0f Hz a %.0f fps"), Rate, FrameRate);
			TestNearlyEqual(Case + TEXT(": atualizações em 10 s"), static_cast<double>(NumUpdates), 10.0 * Rate, 1.0);
			TestTrue(Case + TEXT(": nenhuma espera maior que um intervalo e um quadro"), Longest <= 1.0 / Rate + 1.0 / FrameRate + 1.0e-6);
		}
	}

	FUpdateClock Clock;
	Clock.Reset(0.0);
	TestTrue(TEXT("Um quadro de 100 ms, com 20 Hz, atualiza"), Clock.Advance(0.1, 20.0, Elapsed));
	TestFalse(TEXT("E não deixa outra atualização acumulada"), Clock.Advance(0.01, 20.0, Elapsed));

	Clock.Reset(0.0);
	TestFalse(TEXT("Ainda não é hora"), Clock.Advance(0.02, 3.0, Elapsed));
	Clock.RequestNow();
	TestTrue(TEXT("O pedido atualiza no próximo quadro"), Clock.Advance(0.01, 3.0, Elapsed));
	TestNearlyEqual(TEXT("E o tempo é o que passou de fato"), Elapsed, 0.03, 1.0e-9);
	TestFalse(TEXT("O pedido vale uma vez"), Clock.Advance(0.01, 3.0, Elapsed));
	TestFalse(TEXT("NaN não avança"), Clock.Advance(NaN, 3.0, Elapsed) || Clock.Advance(0.01, NaN, Elapsed));
	TestTrue(TEXT("E não estraga o ritmo"), Clock.Advance(1.0, 3.0, Elapsed) && FMath::IsFinite(Elapsed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionHandRulesTest, "HumanMotion.Core.Perception.HandRules", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionHandRulesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	constexpr EHMHandRule Rules[] = { EHMHandRule::Any, EHMHandRule::PreferLeft, EHMHandRule::PreferRight, EHMHandRule::OnlyLeft, EHMHandRule::OnlyRight };
	const auto Accepts = [](EHMHandRule Rule, EHMHand Hand) { return Rule != (Hand == EHMHand::Left ? EHMHandRule::OnlyRight : EHMHandRule::OnlyLeft); };
	EHMHandRule Rule = EHMHandRule::Any;
	for (const EHMHandRule Point : Rules)
	{
		for (const EHMHandRule Requested : Rules)
		{
			const bool bCompatible = CombineHandRules(Point, Requested, Rule);
			for (const EHMHand Hand : { EHMHand::Left, EHMHand::Right })
			{
				const bool bBoth = Accepts(Point, Hand) && Accepts(Requested, Hand);
				TestEqual(FString::Printf(TEXT("Ponto %d, pedido %d, mão %d"), static_cast<int32>(Point), static_cast<int32>(Requested), static_cast<int32>(Hand)),
					bCompatible && Accepts(Rule, Hand), bBoth);
			}
		}
	}
	CombineHandRules(EHMHandRule::PreferLeft, EHMHandRule::PreferRight, Rule);
	TestTrue(TEXT("Entre duas preferências, a de quem pede"), Rule == EHMHandRule::PreferRight);
	CombineHandRules(EHMHandRule::OnlyLeft, EHMHandRule::PreferRight, Rule);
	TestTrue(TEXT("A obrigação do ponto vale sobre a preferência"), Rule == EHMHandRule::OnlyLeft);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionPointLimitsTest, "HumanMotion.Core.Perception.PointLimits", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionPointLimitsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	constexpr float StepDistance = 60.0f;
	const FVector Normal(-1.0, 0.0, 0.0);
	const FVector InFront(-60.0, 0.0, 0.0);
	FHMInteractionPoint Point;

	FHMBodyReachSolution Reach = MakeDirectReach();
	ApplyPointLimits(Point, InFront, Normal, StepDistance, Reach);
	TestTrue(TEXT("De frente, nada muda"), Reach.Class == EHMReachClass::DirectReach && Reach.Reason == EHMReachReason::None);

	ApplyPointLimits(Point, -InFront, Normal, StepDistance, Reach);
	TestTrue(TEXT("Por trás, o lado é o errado"), !Reach.IsReachable() && Reach.Reason == EHMReachReason::WrongSide);

	Reach = MakeDirectReach();
	ApplyPointLimits(Point, -InFront, FVector::UpVector, StepDistance, Reach);
	TestTrue(TEXT("Uma mesa pode ser tocada por qualquer lado"), Reach.Class == EHMReachClass::DirectReach);

	Point.MaxDistance = 40.0f;
	ApplyPointLimits(Point, InFront, Normal, StepDistance, Reach);
	TestTrue(TEXT("Além da distância do ponto, um passo"), Reach.Class == EHMReachClass::RequiresStep && Reach.Reason == EHMReachReason::TooFar);
	TestNearlyEqual(TEXT("Do tamanho do que falta"), Reach.StepNeeded, 20.0f, 1.0e-3f);

	Point.MaxDistance = 0.0f;
	Point.MinDistance = 140.0f;
	Reach = MakeDirectReach();
	ApplyPointLimits(Point, InFront, Normal, StepDistance, Reach);
	TestTrue(TEXT("Mais que um passo é uma aproximação"), Reach.Class == EHMReachClass::RequiresApproach && Reach.Reason == EHMReachReason::TooClose);
	TestNearlyEqual(TEXT("Recuo"), Reach.StepNeeded, 80.0f, 1.0e-3f);

	Reach = FHMBodyReachSolution();
	Reach.Class = EHMReachClass::OutOfReach;
	Reach.Reason = EHMReachReason::TooHigh;
	ApplyPointLimits(Point, InFront, Normal, StepDistance, Reach);
	TestTrue(TEXT("O que já não servia guarda o próprio motivo"), Reach.Class == EHMReachClass::OutOfReach && Reach.Reason == EHMReachReason::TooHigh);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionBudgetTest, "HumanMotion.Core.Perception.Budget", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionBudgetTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	FBench Bench;
	Bench.Scoring.MaxQueries = 2;
	constexpr int32 NumPoints = 12;
	for (int32 Index = 0; Index < NumPoints; ++Index)
	{
		Bench.Points.Add(MakePoint(Index, FVector(45.0, -33.0 + 6.0 * Index, 115.0)));
	}
	// Um desligado, um reservado e um que exige uma etiqueta: não podem ser escolhidos, e por isso não custam nada.
	Bench.Points[0].State.Point.bEnabled = false;
	Bench.Points[1].bReserved = true;
	Bench.Points[2].bAllowed = false;

	const TArray<FPoint> All = Bench.Points;
	Bench.Points.SetNum(3);
	Bench.Update();
	TestTrue(TEXT("Só com eles, nenhuma avaliação e nenhuma consulta"), Bench.Core.GetNumSolved() == 0 && Bench.NumQueries == 0);
	Bench.Points = All;

	int32 MaxQueries = 0;
	int32 MaxSolves = 0;
	for (int32 Index = 0; Index < 2 * NumPoints; ++Index)
	{
		Bench.Update();
		MaxQueries = FMath::Max(MaxQueries, Bench.NumQueries);
		MaxSolves = FMath::Max(MaxSolves, Bench.Core.GetNumSolved());
	}
	TestTrue(TEXT("Nunca mais consultas que o limite"), MaxQueries > 0 && MaxQueries <= Bench.Scoring.MaxQueries);
	TestTrue(TEXT("Nem mais avaliações"), MaxSolves > 0 && MaxSolves <= FPerception::MaxSolves);
	TestEqual(TEXT("Todos continuam na lista"), Bench.Core.GetCandidates().Num(), NumPoints);
	for (int32 Index = 0; Index < NumPoints; ++Index)
	{
		TestEqual(FString::Printf(TEXT("Ponto %d consultado"), Index), Bench.Queried.Contains(Bench.Points[Index].Ref.Point), Index > 2);
	}
	TestEqual(TEXT("Parado, nada é avaliado de novo"), Bench.Core.GetNumSolved(), 0);
	TestTrue(TEXT("Há um escolhido"), Bench.Core.GetSelected().IsSet());

	Bench.Scoring.MaxQueries = 0;
	Bench.Core.Reset();
	for (int32 Index = 0; Index < NumPoints; ++Index)
	{
		Bench.Update();
	}
	TestFalse(TEXT("Sem poder conferir a visão, ninguém é escolhido"), Bench.Core.GetSelected().IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionSelectionTest, "HumanMotion.Core.Perception.Selection", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionSelectionTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	const auto Run = [](FBench& Bench, double Seconds)
	{
		for (double Time = 0.0; Time < Seconds; Time += UpdateTime)
		{
			Bench.Update();
		}
	};

	FBench Bench;
	Bench.Points = { MakePoint(0, FVector(45.0, 0.0, 115.0)), MakePoint(1, FVector(45.0, 40.0, 115.0)) };
	Bench.Hidden.Add(Bench.Points[0].Ref.Point);
	Run(Bench, 1.0);
	TestTrue(TEXT("O escondido não é escolhido, mesmo mais bem colocado"), Bench.Core.GetSelected() == Bench.Points[1].Ref);
	const FHMInteractionCandidate* Covered = Bench.Find(0);
	if (TestNotNull(TEXT("O escondido continua na lista"), Covered))
	{
		TestTrue(TEXT("E diz por quê"), Covered->Rejection == EHMReachReason::Occluded);
	}

	Bench.Hidden = { Bench.Points[1].Ref.Point };
	Run(Bench, 2.0 * Bench.Scoring.VisibilityLifetime + 2.0 * Bench.Scoring.MinSelectionTime);
	TestTrue(TEXT("Quando a visão muda, a escolha muda"), Bench.Core.GetSelected() == Bench.Points[0].Ref);

	Bench.Core.ExpireSight();
	TestTrue(TEXT("Pedir outra conferência não solta o alvo"), Bench.Core.GetSelected() == Bench.Points[0].Ref);
	Bench.Update();
	TestTrue(TEXT("Que é conferido logo"), Bench.NumQueries > 0 && Bench.Core.GetSelected() == Bench.Points[0].Ref);

	Bench.Points.RemoveAt(0);
	Bench.Update();
	TestFalse(TEXT("Um alvo que sumiu é solto na mesma atualização"), Bench.Core.GetSelected() == MakePoint(0, FVector::ZeroVector).Ref);
	TestEqual(TEXT("E sai da lista"), Bench.Core.GetCandidates().Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionShoulderCameraTest, "HumanMotion.Core.Perception.ShoulderCamera", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionShoulderCameraTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	// Alvos em roda, a 50 cm do corpo, e a câmera sobre o ombro direito: o centro da tela passa à direita do corpo.
	FBench Bench;
	const float Bearings[] = { 0.0f, 45.0f, 90.0f, 180.0f, -90.0f, -45.0f };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Bearings); ++Index)
	{
		Bench.Points.Add(MakePoint(Index, FRotator(0.0, Bearings[Index], 0.0).RotateVector(FVector(50.0, 0.0, 98.0))));
	}
	for (const float Heading : { 0.0f, 45.0f, -45.0f })
	{
		const FRotator Look(-10.0, Heading, 0.0);
		Bench.View.CameraDirection = Look.Vector();
		Bench.View.CameraLocation = FVector(0.0, 0.0, 150.0) - Look.Vector() * 300.0 + Look.RotateVector(FVector(0.0, 45.0, 0.0));
		for (int32 Step = 0; Step < 20; ++Step)
		{
			Bench.Update();
		}
		const int32 Expected = MakeArrayView(Bearings).Find(Heading);
		TestTrue(FString::Printf(TEXT("Câmera a %.0f graus: o escolhido é o alvo daquele lado do corpo"), Heading), Bench.Core.GetSelected() == Bench.Points[Expected].Ref);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionEdgesTest, "HumanMotion.Core.Perception.Edges", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionEdgesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	// Um alvo que oscila 1 cm não pode entrar e sair da seleção, esteja ele em que limite estiver: o do raio, no chão e no alto, e o da
	// distância em que o alcance deixa de ser avaliado.
	const FHMReachLimits Limits;
	const FHMApproachSettings Approach;
	const double EstimateDistance = GetReachBounds(MakeRelaxedBody(), Limits).Distance + Approach.StepDistance;
	const double Radius = FHMTargetScoring().Radius;
	for (const double Edge : { Radius, Radius - 10.0, EstimateDistance, EstimateDistance + 10.0 })
	{
		for (const double Height : { 0.0, 100.0, 172.0, 195.0 })
		{
			for (double Distance = Edge - 14.0; Distance <= Edge + 14.0; Distance += 1.0)
			{
				FBench Bench;
				Bench.Settings.Mode = EHMApproachMode::Automatic;
				Bench.Points = { MakePoint(0, FVector::ZeroVector) };
				int32 NumChanges = 0;
				bool bWasSelected = false;
				for (int32 Index = 0; Index < 12; ++Index)
				{
					Bench.Points[0].State.World.SetLocation(FVector(Distance + (Index % 2 == 0 ? 1.0 : -1.0), 0.0, Height));
					Bench.Update();
					const bool bSelected = Bench.Core.GetSelected().IsSet();
					NumChanges += Index > 0 && bSelected != bWasSelected ? 1 : 0;
					bWasSelected = bSelected;
				}
				TestTrue(FString::Printf(TEXT("A %.0f cm, altura %.0f: %d trocas"), Distance, Height, NumChanges), NumChanges <= 1);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePerceptionBadDataTest, "HumanMotion.Core.Perception.BadData", HumanMotion::PerceptionTestsPrivate::TestFlags)
bool FHMCorePerceptionBadDataTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::PerceptionTestsPrivate;

	FBench Bench;
	Bench.Points = { MakePoint(0, FVector(45.0, 0.0, 115.0)), MakePoint(1, FVector(45.0, NaN, 115.0)) };
	Bench.Update();
	TestEqual(TEXT("O ponto que não é um número fica de fora"), Bench.Core.GetCandidates().Num(), 1);
	TestTrue(TEXT("O outro é escolhido"), Bench.Core.GetSelected() == Bench.Points[0].Ref);

	FHMBodyGeometry Body = MakeRelaxedBody();
	Body.Arms[1].Elbow.Z = NaN;
	Bench.Core.SetBody(Body);
	Bench.Update();
	TestTrue(TEXT("Sem um corpo válido não há candidatos nem escolha"), Bench.Core.GetCandidates().IsEmpty() && !Bench.Core.GetSelected().IsSet());

	Bench.Core.SetBody(MakeRelaxedBody());
	Bench.View.Body.SetTranslation(FVector(NaN, 0.0, 0.0));
	Bench.Update();
	TestTrue(TEXT("Nem com o personagem num lugar que não existe"), Bench.Core.GetCandidates().IsEmpty());

	Bench.View.Body = FTransform::Identity;
	Bench.Update(NaN);
	Bench.Update();
	const FHMInteractionCandidate* Candidate = Bench.Find(0);
	if (TestNotNull(TEXT("Com dados bons, tudo volta"), Candidate))
	{
		TestTrue(TEXT("Sem resto do que era inválido"), FMath::IsFinite(Candidate->Score) && !Candidate->Reach.Wrist.ContainsNaN() && Bench.Core.GetSelected().IsSet());
	}
	return true;
}

#endif
