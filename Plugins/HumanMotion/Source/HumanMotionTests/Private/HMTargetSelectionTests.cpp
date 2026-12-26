// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Interaction/HMStancePlanner.h"
#include "Interaction/HMTargetSelection.h"
#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Escolha do alvo e do lugar de onde tocá-lo. As expectativas saem dos cabeçalhos e da geometria das cenas, nunca da saída do código.
 */
namespace HumanMotion::TargetSelectionTestsPrivate
{
	using namespace HumanMotion::Reach;

	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	/** Atualizações por segundo da percepção com um alvo por perto. */
	constexpr float UpdateTime = 1.0f / 12.0f;

	void TestReason(FAutomationTestBase& Test, const TCHAR* What, EHMReachReason Actual, EHMReachReason Expected)
	{
		Test.TestEqual(What, HumanMotion::Reach::ToString(Actual), HumanMotion::Reach::ToString(Expected));
	}

	// --- Seleção ------------------------------------------------------------------------------------------------

	/** Medidas de um alvo comum: à frente, perto e ao alcance do braço. */
	FHMInteractionCandidate MakeCandidate(FName Name, float Distance = 60.0f, float CameraAngle = 0.0f, float BodyAngle = 0.0f)
	{
		FHMInteractionCandidate Candidate;
		Candidate.Ref.Point = Name;
		Candidate.Location = FVector(Distance, 0.0, 110.0);
		Candidate.Distance = Distance;
		Candidate.CameraAngle = CameraAngle;
		Candidate.BodyAngle = BodyAngle;
		Candidate.bVisibilityKnown = true;
		Candidate.bVisible = true;
		Candidate.Reach.Class = EHMReachClass::DirectReach;
		Candidate.Reach.Reason = EHMReachReason::None;
		Candidate.Reach.Effort = 0.2f;
		return Candidate;
	}

	void MakeUnreachable(FHMInteractionCandidate& Candidate, EHMReachClass Class, EHMReachReason Reason, float Step = 0.0f, float Turn = 0.0f)
	{
		Candidate.Reach.Class = Class;
		Candidate.Reach.Reason = Reason;
		Candidate.Reach.Effort = 1.0f;
		Candidate.Reach.StepNeeded = Step;
		Candidate.Reach.TurnNeeded = Turn;
	}

	/** Um candidato já pontuado, para testar só a memória da escolha. */
	FHMInteractionCandidate MakeScored(FName Name, float Score, float Distance = 60.0f)
	{
		FHMInteractionCandidate Candidate = MakeCandidate(Name, Distance);
		Candidate.Score = Score;
		return Candidate;
	}

	// --- Posicionamento -----------------------------------------------------------------------------------------

	/** Corpo medido no esqueleto do template, em repouso, no referencial do corpo. */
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
		Body.Legs[0].Hip = FVector(1.457, -8.483, 89.875);
		Body.Legs[0].Ankle = FVector(1.313, -15.443, 9.375);
		Body.Arms[1].bValid = true;
		Body.Arms[1].Clavicle = FVector(-1.595, 1.747, 134.259);
		Body.Arms[1].Shoulder = FVector(-2.969, 16.963, 131.581);
		Body.Arms[1].Elbow = FVector(-5.503, 23.103, 105.771);
		Body.Arms[1].Wrist = FVector(0.461, 26.932, 84.575);
		Body.Legs[1].Hip = FVector(-0.441, 6.885, 89.196);
		Body.Legs[1].Ankle = FVector(-8.880, 14.775, 9.483);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Body.Arms[Side].UpperLength = 26.65f;
			Body.Arms[Side].LowerLength = 22.35f;
			Body.Arms[Side].PalmOffset = FVector(7.5, 0.0, 2.3);
			Body.Arms[Side].FingertipOffset = FVector(17.0, 0.0, 0.8);
			Body.Legs[Side].UpperLength = 39.0f;
			Body.Legs[Side].LowerLength = 42.56f;
		}
		return Body;
	}

	/** Chão plano com caixas. A cápsula é um círculo que não pode encostar nelas nem parado nem andando em linha reta. */
	struct FStanceBench
	{
		static constexpr double BodyRadius = 30.0;

		FHMBodyGeometry Body = MakeRelaxedBody();
		FHMReachLimits Limits;
		FHMApproachSettings Settings;
		TArray<FBox2D> Boxes;
		int32 NumCalls = 0;

		double GetClearance(const FVector& Location) const
		{
			double Clearance = TNumericLimits<double>::Max();
			for (const FBox2D& Box : Boxes)
			{
				Clearance = FMath::Min(Clearance, FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(FVector2D(Location))));
			}
			return Clearance;
		}

		bool IsPathClear(const FVector& From, const FVector& To) const
		{
			const int32 NumSteps = FMath::CeilToInt32(FVector::Dist2D(From, To) / 3.0) + 1;
			for (int32 Step = 0; Step <= NumSteps; ++Step)
			{
				if (GetClearance(FMath::Lerp(From, To, static_cast<double>(Step) / NumSteps)) < BodyRadius)
				{
					return false;
				}
			}
			return true;
		}

		bool Validate(FStance& Stance, const FVector& From)
		{
			++NumCalls;
			if (Stance.Distance > 0.0 && (GetClearance(Stance.Location) < BodyRadius + Settings.BodyClearance || !IsPathClear(From, Stance.Location)))
			{
				Stance.Rejection = EHMReachReason::PathObstructed;
				return false;
			}
			return true;
		}

		FStanceRequest MakeRequest(const FVector& Goal, const FVector& Normal, const FVector& Location, double Yaw) const
		{
			FStanceRequest Request;
			Request.Body = &Body;
			Request.Limits = &Limits;
			Request.Settings = &Settings;
			Request.Goal.Location = Goal;
			Request.Goal.Normal = Normal;
			Request.Location = Location;
			Request.Yaw = Yaw;
			Request.MaxTravel = Settings.AutomaticDistance;
			return Request;
		}

		FStancePlan Plan(const FStanceRequest& Request, TArray<FStance>* OutCandidates = nullptr)
		{
			NumCalls = 0;
			return PlanStance(Request, [this, &Request](FStance& Stance) { return Validate(Stance, Request.Location); }, OutCandidates);
		}
	};

	/** O que toda posição aceita tem de cumprir, conferido sem usar o que o planejador guardou. */
	void TestStance(FAutomationTestBase& Test, const FString& What, const FStanceBench& Bench, const FStanceRequest& Request, const FStance& Stance)
	{
		const FTransform ToWorld(FRotator(0.0, Stance.Yaw, 0.0), Stance.Location);
		FQuery Query;
		Query.Limits = &Bench.Limits;
		const FHMBodyReachSolution Again = Solve(Bench.Body, HumanMotion::Reach::Transform(Request.Goal, ToWorld.Inverse()), Stance.Reach.Hand, Query);
		Test.TestTrue(What + TEXT(": o alvo é alcançável de lá"), Again.IsReachable());
		Test.TestTrue(What + TEXT(": dentro do deslocamento permitido"), FVector::Dist2D(Stance.Location, Request.Location) <= Request.MaxTravel + 0.01);
		Test.TestTrue(What + TEXT(": dentro do giro permitido"), FMath::Abs(FMath::FindDeltaAngleDegrees(Request.Yaw, Stance.Yaw)) <= Request.MaxTurn + 0.01);
		if (Stance.Distance > 0.0)
		{
			Test.TestTrue(What + TEXT(": o corpo cabe"), Bench.GetClearance(Stance.Location) >= FStanceBench::BodyRadius + Bench.Settings.BodyClearance);
			Test.TestTrue(What + TEXT(": o caminho está livre"), Bench.IsPathClear(Request.Location, Stance.Location));
		}
	}
}

// --- Seleção ----------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTargetScoresTest, "HumanMotion.Core.TargetSelection.Scores", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreTargetScoresTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	const FHMTargetScoring Scoring;
	const FSelectionFacts Facts;
	const auto GetScore = [&](FHMInteractionCandidate Candidate, float Priority = 0.5f)
	{
		FSelectionFacts Own = Facts;
		Own.Priority = Priority;
		ScoreCandidate(Candidate, Own, Scoring);
		return Candidate;
	};

	FHMInteractionCandidate Perfect = MakeCandidate(TEXT("Perfect"), 0.0f);
	Perfect.Reach.Effort = 0.0f;
	Perfect = GetScore(Perfect, 1.0f);
	TestNearlyEqual(TEXT("Tudo no melhor valor dá a nota máxima"), Perfect.Score, 1.0f, 1.0e-4f);

	const FHMInteractionCandidate Base = GetScore(MakeCandidate(TEXT("Base"), 120.0f, 10.0f, 30.0f));
	TestReason(*this, TEXT("Um alvo comum pode ser escolhido"), Base.Rejection, EHMReachReason::None);
	TestTrue(TEXT("Olhar para o alvo vale mais"), GetScore(MakeCandidate(TEXT("A"), 120.0f, 0.0f, 30.0f)).Score > Base.Score);
	TestTrue(TEXT("Estar de frente para ele vale mais"), GetScore(MakeCandidate(TEXT("A"), 120.0f, 10.0f, 0.0f)).Score > Base.Score);
	TestTrue(TEXT("Estar mais perto vale mais"), GetScore(MakeCandidate(TEXT("A"), 60.0f, 10.0f, 30.0f)).Score > Base.Score);
	TestTrue(TEXT("A prioridade do ponto conta"), GetScore(MakeCandidate(TEXT("A"), 120.0f, 10.0f, 30.0f), 0.9f).Score > Base.Score);
	FHMInteractionCandidate Harder = MakeCandidate(TEXT("A"), 120.0f, 10.0f, 30.0f);
	Harder.Reach.Effort = 0.9f;
	TestTrue(TEXT("Mais esforço vale menos"), GetScore(Harder).Score < Base.Score);
	TestTrue(TEXT("O sinal do ângulo não importa"), GetScore(MakeCandidate(TEXT("A"), 120.0f, -10.0f, -30.0f)).Score == Base.Score);

	// Contínuas e em 0..1 em toda a faixa, inclusive na passagem do que se alcança parado para o que pede passos.
	float Largest = 0.0f;
	bool bInRange = true;
	const auto Sweep = [&](TFunctionRef<FHMInteractionCandidate(float)> Make)
	{
		constexpr int32 NumSteps = 2000;
		float Previous = 0.0f;
		for (int32 Index = 0; Index <= NumSteps; ++Index)
		{
			const FHMInteractionCandidate Candidate = GetScore(Make(static_cast<float>(Index) / NumSteps));
			for (const float Note : { Candidate.CameraScore, Candidate.BodyScore, Candidate.DistanceScore, Candidate.ReachScore, Candidate.PriorityScore, Candidate.Score })
			{
				bInRange &= Note >= 0.0f && Note <= 1.0f;
			}
			const float Sum = Candidate.CameraScore + Candidate.BodyScore + Candidate.DistanceScore + Candidate.ReachScore;
			Largest = Index > 0 ? FMath::Max(Largest, FMath::Abs(Sum - Previous)) : Largest;
			Previous = Sum;
		}
	};
	Sweep([](float Alpha) { return MakeCandidate(TEXT("A"), 60.0f, 180.0f * Alpha); });
	Sweep([](float Alpha) { return MakeCandidate(TEXT("A"), 60.0f, 0.0f, -180.0f * Alpha); });
	Sweep([](float Alpha) { return MakeCandidate(TEXT("A"), 500.0f * Alpha); });
	Sweep([](float Alpha)
	{
		FHMInteractionCandidate Candidate = MakeCandidate(TEXT("A"));
		Candidate.Reach.Effort = FMath::Min(2.0f * Alpha, 1.0f);
		if (Alpha > 0.5f)
		{
			MakeUnreachable(Candidate, EHMReachClass::RequiresStep, EHMReachReason::TooFar, 200.0f * (Alpha - 0.5f));
		}
		return Candidate;
	});
	TestTrue(TEXT("Todas as notas em 0..1"), bInRange);
	TestTrue(FString::Printf(TEXT("Sem saltos: maior variação %.4f em um passo da varredura"), Largest), Largest < 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTargetRejectionTest, "HumanMotion.Core.TargetSelection.Rejection", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreTargetRejectionTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	const FHMTargetScoring Scoring;
	const auto Check = [&](const TCHAR* What, FHMInteractionCandidate Candidate, const FSelectionFacts& Facts, EHMReachReason Expected)
	{
		Candidate.Score = 0.7f;
		ScoreCandidate(Candidate, Facts, Scoring);
		TestReason(*this, What, Candidate.Rejection, Expected);
		TestTrue(FString::Printf(TEXT("%s: só o aceito tem nota"), What), (Candidate.Score > 0.0f) == (Expected == EHMReachReason::None));
		TestTrue(FString::Printf(TEXT("%s: nota finita"), What), FMath::IsFinite(Candidate.Score));
	};
	const FHMInteractionCandidate Good = MakeCandidate(TEXT("A"));
	const FSelectionFacts Facts;

	Check(TEXT("Comum"), Good, Facts, EHMReachReason::None);
	FSelectionFacts Disabled;
	Disabled.bEnabled = false;
	Check(TEXT("Desligado"), Good, Disabled, EHMReachReason::TargetDisabled);
	FSelectionFacts Untagged;
	Untagged.bAllowed = false;
	Check(TEXT("Sem a etiqueta exigida"), Good, Untagged, EHMReachReason::MissingRequirement);
	FSelectionFacts Reserved;
	Reserved.bReserved = true;
	Check(TEXT("Reservado"), Good, Reserved, EHMReachReason::TargetReserved);
	Check(TEXT("Fora do raio"), MakeCandidate(TEXT("A"), Scoring.Radius + 1.0f), Facts, EHMReachReason::TooFar);

	FHMInteractionCandidate Hidden = Good;
	Hidden.bVisible = false;
	Check(TEXT("Atrás de uma parede"), Hidden, Facts, EHMReachReason::Occluded);
	Hidden.bVisibilityKnown = false;
	Check(TEXT("Ainda não conferido não é oculto"), Hidden, Facts, EHMReachReason::None);

	Check(TEXT("Fora da câmera, à frente do corpo"), MakeCandidate(TEXT("A"), 60.0f, 90.0f, 0.0f), Facts, EHMReachReason::None);
	Check(TEXT("Atrás do corpo, na mira da câmera"), MakeCandidate(TEXT("A"), 60.0f, 0.0f, 170.0f), Facts, EHMReachReason::None);
	Check(TEXT("Fora dos dois"), MakeCandidate(TEXT("A"), 60.0f, 90.0f, 170.0f), Facts, EHMReachReason::OutOfView);

	FHMInteractionCandidate Step = Good;
	MakeUnreachable(Step, EHMReachClass::RequiresStep, EHMReachReason::TooFar, 30.0f);
	FHMInteractionCandidate Approach = Good;
	MakeUnreachable(Approach, EHMReachClass::RequiresApproach, EHMReachReason::TooFar, 150.0f);
	FHMInteractionCandidate Turn = Good;
	MakeUnreachable(Turn, EHMReachClass::RequiresTurn, EHMReachReason::BehindBody, 0.0f, 100.0f);
	FHMInteractionCandidate High = Good;
	MakeUnreachable(High, EHMReachClass::OutOfReach, EHMReachReason::TooHigh);
	FHMInteractionCandidate WrongHand = Good;
	MakeUnreachable(WrongHand, EHMReachClass::InvalidTarget, EHMReachReason::HandNotAllowed);

	FSelectionFacts Manual;
	Manual.Mode = EHMApproachMode::Manual;
	FSelectionFacts Automatic;
	Automatic.Mode = EHMApproachMode::Automatic;
	FSelectionFacts Fixed = Automatic;
	Fixed.bAllowApproach = false;
	Check(TEXT("Um passo, assistido"), Step, Facts, EHMReachReason::None);
	Check(TEXT("Um passo, manual"), Step, Manual, EHMReachReason::TooFar);
	Check(TEXT("Um passo, ponto que não deixa aproximar"), Step, Fixed, EHMReachReason::TooFar);
	Check(TEXT("Aproximação, assistido"), Approach, Facts, EHMReachReason::TooFar);
	Check(TEXT("Aproximação, automático"), Approach, Automatic, EHMReachReason::None);
	Check(TEXT("Giro, assistido"), Turn, Facts, EHMReachReason::None);
	Check(TEXT("Giro, manual"), Turn, Manual, EHMReachReason::BehindBody);
	Check(TEXT("Alto demais"), High, Automatic, EHMReachReason::TooHigh);
	Check(TEXT("Mão não permitida"), WrongHand, Automatic, EHMReachReason::HandNotAllowed);

	FSelectionFacts Limited = Automatic;
	Limited.MaxTravel = 100.0f;
	Limited.MaxTurn = 75.0f;
	Check(TEXT("Mais longe do que o modo anda"), Approach, Limited, EHMReachReason::TooFar);
	Check(TEXT("Mais giro do que o modo faz"), Turn, Limited, EHMReachReason::BehindBody);
	Check(TEXT("Dentro do que o modo anda"), Step, Limited, EHMReachReason::None);

	Check(TEXT("Distância que não é número"), MakeCandidate(TEXT("A"), NaN), Facts, EHMReachReason::InvalidData);
	Check(TEXT("Câmera que não é número"), MakeCandidate(TEXT("A"), 60.0f, NaN), Facts, EHMReachReason::InvalidData);
	FHMInteractionCandidate BadEffort = Good;
	BadEffort.Reach.Effort = NaN;
	Check(TEXT("Esforço que não é número"), BadEffort, Facts, EHMReachReason::InvalidData);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTargetHysteresisTest, "HumanMotion.Core.TargetSelection.Hysteresis", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreTargetHysteresisTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	const FHMTargetScoring Scoring;
	const FName A = TEXT("A");
	const FName B = TEXT("B");
	const FName C = TEXT("C");
	/** Quanto tempo Other leva para tomar o lugar de um alvo com nota 0,5. Negativo = não tomou em 5 s. */
	const auto GetSwitchTime = [&](float OtherScore, float DeltaTime)
	{
		FTargetSelector Selector;
		Selector.Update({ MakeScored(A, 0.5f) }, Scoring, DeltaTime);
		for (int32 Index = 0; Index * DeltaTime < 5.0f; ++Index)
		{
			if (Selector.Update({ MakeScored(A, 0.5f), MakeScored(B, OtherScore) }, Scoring, DeltaTime) == 1)
			{
				return Index * DeltaTime;
			}
		}
		return -1.0f;
	};
	for (const float DeltaTime : { 1.0f / 144.0f, 1.0f / 24.0f, UpdateTime, 0.1f })
	{
		TestTrue(TEXT("Melhor por menos que a margem nunca toma o lugar"), GetSwitchTime(0.5f + 0.9f * Scoring.SwitchMargin, DeltaTime) < 0.0f);
		const float Slow = GetSwitchTime(0.5f + 1.01f * Scoring.SwitchMargin, DeltaTime);
		TestTrue(FString::Printf(TEXT("Por pouco mais que a margem, espera o tempo mínimo: %.3f s a %.0f Hz"), Slow, 1.0f / DeltaTime),
			Slow > 0.9f * Scoring.MinSelectionTime && Slow <= Scoring.MinSelectionTime + DeltaTime);
		TestEqual(TEXT("Claramente melhor, não espera"), GetSwitchTime(0.9f, DeltaTime), 0.0f);
	}

	FTargetSelector Selector;
	TestEqual(TEXT("Sem candidatos"), Selector.Update({}, Scoring, UpdateTime), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("O primeiro válido entra na hora"), Selector.Update({ MakeScored(A, 0.3f), MakeScored(B, 0.5f) }, Scoring, UpdateTime), 1);
	TestEqual(TEXT("Tempo de seleção novo"), Selector.GetSelectionTime(), 0.0);
	Selector.Update({ MakeScored(A, 0.3f), MakeScored(B, 0.5f) }, Scoring, UpdateTime);
	TestNearlyEqual(TEXT("O tempo de seleção corre"), Selector.GetSelectionTime(), static_cast<double>(UpdateTime), 1.0e-6);

	FHMInteractionCandidate Rejected = MakeScored(B, 0.0f);
	Rejected.Rejection = EHMReachReason::Occluded;
	TestEqual(TEXT("O atual rejeitado sai na hora, mesmo para um pior"), Selector.Update({ MakeScored(A, 0.1f), Rejected }, Scoring, UpdateTime), 0);
	TestEqual(TEXT("O atual que some sai na hora"), Selector.Update({ MakeScored(C, 0.1f) }, Scoring, UpdateTime), 0);
	TestEqual(TEXT("Sem ninguém válido"), Selector.Update({ Rejected }, Scoring, UpdateTime), static_cast<int32>(INDEX_NONE));
	TestFalse(TEXT("E nada fica escolhido"), Selector.GetSelected().IsSet());

	FHMInteractionCandidate Marginal = MakeScored(A, 0.9f);
	Marginal.bMarginal = true;
	FHMInteractionCandidate Unseen = MakeScored(B, 0.9f);
	Unseen.bVisibilityKnown = false;
	TestEqual(TEXT("No limite ou sem conferir, ninguém entra"), Selector.Update({ Marginal, Unseen }, Scoring, UpdateTime), static_cast<int32>(INDEX_NONE));
	Selector.Update({ MakeScored(A, 0.5f) }, Scoring, UpdateTime);
	TestEqual(TEXT("Quem já estava continua no limite"), Selector.Update({ Marginal, Unseen }, Scoring, UpdateTime), 0);

	// B e C, quase iguais, alternam-se na frente a cada atualização. Isso não pode segurar o alvo antigo.
	Selector.Reset();
	Selector.Update({ MakeScored(A, 0.5f) }, Scoring, UpdateTime);
	int32 Chosen = 0;
	for (int32 Index = 0; Index < 8 && Chosen == 0; ++Index)
	{
		const float Swing = Index % 2 == 0 ? 0.01f : -0.01f;
		Chosen = Selector.Update({ MakeScored(A, 0.5f), MakeScored(B, 0.62f + Swing), MakeScored(C, 0.62f - Swing) }, Scoring, UpdateTime);
	}
	TestTrue(TEXT("Dois melhores que se alternam ainda tomam o lugar"), Chosen > 0);

	Selector.Update({ MakeScored(A, 0.5f), MakeScored(B, 0.9f) }, Scoring, NaN);
	TestTrue(TEXT("Tempo que não é número não contamina"), FMath::IsFinite(Selector.GetSelectionTime()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTargetNoiseTest, "HumanMotion.Core.TargetSelection.Noise", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreTargetNoiseTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	const FHMTargetScoring Scoring;
	FSelectionFacts Facts;
	Facts.Mode = EHMApproachMode::Automatic;
	FRandomStream Random(7919);
	const auto RandomIn = [&Random](float Min, float Max) { return FMath::Lerp(Min, Max, Random.GetFraction()); };
	int32 NumReturns = 0;
	int32 NumLosses = 0;
	int32 LargestSwitches = 0;
	constexpr int32 NumScenes = 150;
	constexpr int32 NumUpdates = 60 * 12;
	for (int32 Scene = 0; Scene < NumScenes; ++Scene)
	{
		// Metade das cenas tem vizinhos a poucos graus uns dos outros; na outra metade eles se espalham até além dos limites.
		const bool bDense = Scene % 2 == 0;
		struct FPlace
		{
			float Distance = 0.0f;
			float Yaw = 0.0f;
			float Pitch = 0.0f;
		};
		TArray<FPlace> Places;
		for (int32 Index = Random.RandRange(1, 8); Index > 0; --Index)
		{
			FPlace& Place = Places.AddDefaulted_GetRef();
			Place.Distance = bDense ? RandomIn(60.0f, 110.0f) : RandomIn(20.0f, 360.0f);
			Place.Yaw = bDense ? RandomIn(-8.0f, 8.0f) : RandomIn(-180.0f, 180.0f);
			Place.Pitch = RandomIn(-8.0f, 8.0f);
		}

		FTargetSelector Selector;
		TSet<FName> Left;
		FName Previous;
		int32 NumSwitches = 0;
		TArray<FHMInteractionCandidate> Candidates;
		for (int32 Update = 0; Update < NumUpdates; ++Update)
		{
			const FVector Camera = FRotator(RandomIn(-2.0f, 2.0f), RandomIn(-2.0f, 2.0f), 0.0).Vector();
			Candidates.Reset();
			for (int32 Index = 0; Index < Places.Num(); ++Index)
			{
				const FPlace& Place = Places[Index];
				const FVector Direction = FRotator(Place.Pitch, Place.Yaw, 0.0).Vector();
				FHMInteractionCandidate Candidate = MakeCandidate(FName(TEXT("Point"), Index + 1), Place.Distance + RandomIn(-1.0f, 1.0f),
					static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Camera | Direction, -1.0, 1.0)))), Place.Yaw);
				ScoreCandidate(Candidate, Facts, Scoring);
				Candidates.Add(Candidate);
			}
			const int32 Chosen = Selector.Update(Candidates, Scoring, UpdateTime);
			const FName Now = Chosen != INDEX_NONE ? Candidates[Chosen].Ref.Point : FName();
			if (Update > 0 && Now != Previous)
			{
				++NumSwitches;
				NumLosses += Now.IsNone() ? 1 : 0;
				Left.Add(Previous);
				NumReturns += Left.Contains(Now) ? 1 : 0;
			}
			Previous = Now;
		}
		LargestSwitches = FMath::Max(LargestSwitches, NumSwitches);
	}
	AddInfo(FString::Printf(TEXT("%d cenas de 60 s a 12 Hz: no máximo %d troca(s) por cena"), NumScenes, LargestSwitches));
	TestEqual(TEXT("Com a cena parada, nenhum alvo deixado volta a ser escolhido"), NumReturns, 0);
	TestEqual(TEXT("E nenhum alvo no limite se perde"), NumLosses, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreTargetOrderTest, "HumanMotion.Core.TargetSelection.Order", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreTargetOrderTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	const FHMTargetScoring Scoring;
	const auto Choose = [&](const FHMInteractionCandidate& First, const FHMInteractionCandidate& Second)
	{
		const FHMInteractionCandidate Forward[] = { First, Second };
		const FHMInteractionCandidate Backward[] = { Second, First };
		TestTrue(TEXT("A ordem da lista não muda a escolha"),
			Forward[FTargetSelector().Update(Forward, Scoring, UpdateTime)].Location == Backward[FTargetSelector().Update(Backward, Scoring, UpdateTime)].Location);
		return FTargetSelector().Update(Forward, Scoring, UpdateTime);
	};
	TestEqual(TEXT("Nota"), Choose(MakeScored(TEXT("B"), 0.6f, 90.0f), MakeScored(TEXT("A"), 0.5f, 60.0f)), 0);
	TestEqual(TEXT("No empate, distância"), Choose(MakeScored(TEXT("A"), 0.5f, 90.0f), MakeScored(TEXT("B"), 0.5f, 60.0f)), 1);
	FHMInteractionCandidate Named = MakeScored(TEXT("B"), 0.5f);
	Named.Location.Y = -40.0;
	TestEqual(TEXT("Depois, nome"), Choose(Named, MakeScored(TEXT("A"), 0.5f)), 1);
	FHMInteractionCandidate Same = MakeScored(TEXT("A"), 0.5f);
	Same.Location.Y = 25.0;
	TestEqual(TEXT("Pontos de mesmo nome em objetos diferentes, lugar"), Choose(Same, MakeScored(TEXT("A"), 0.5f)), 1);
	return true;
}

// --- Posicionamento ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceTableTest, "HumanMotion.Core.StancePlanner.Table", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceTableTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// Mesa de 120 x 60 cm, tampo a 75 cm, com o alvo a 8 cm da beira longa do lado +Y.
	FStanceBench Bench;
	Bench.Boxes.Add(FBox2D(FVector2D(-60.0, -30.0), FVector2D(60.0, 30.0)));
	const FVector Goal(0.0, 22.0, 75.0);
	int32 NumFound = 0;
	int32 NumStarts = 0;
	for (int32 Index = 0; Index < 40; ++Index)
	{
		// Do lado em que há caminho reto até a beira.
		const double Angle = 30.0 + 120.0 * Index / 39.0;
		const FVector Start = FVector(Goal.X, Goal.Y, 0.0) + FRotator(0.0, Angle, 0.0).Vector() * (90.0 + 210.0 * ((Index * 17) % 40) / 39.0);
		if (Bench.GetClearance(Start) < FStanceBench::BodyRadius + Bench.Settings.BodyClearance)
		{
			continue;
		}
		++NumStarts;
		const FStanceRequest Request = Bench.MakeRequest(Goal, FVector::UpVector, Start, (Index * 53) % 360 - 180.0);
		const FStancePlan Plan = Bench.Plan(Request);
		if (Plan.bFound)
		{
			++NumFound;
			TestStance(*this, FString::Printf(TEXT("Partida %d"), Index), Bench, Request, Plan.Best);
			TestTrue(TEXT("Fica do lado em que já estava"), Plan.Best.Location.Y > 30.0);
		}
		TestTrue(TEXT("Dentro dos orçamentos"), Plan.NumEvaluated <= Bench.Settings.MaxCandidates && Plan.NumValidated <= Bench.Settings.MaxValidated && Plan.NumValidated == Bench.NumCalls);
	}
	TestEqual(TEXT("Todas as partidas chegam à mesa"), NumFound, NumStarts);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceWallTest, "HumanMotion.Core.StancePlanner.Wall", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceWallTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// Parede no plano X = 0, com a normal para +X.
	FStanceBench Bench;
	Bench.Boxes.Add(FBox2D(FVector2D(-20.0, -300.0), FVector2D(0.0, 300.0)));
	const FVector Goal(0.0, 0.0, 120.0);
	for (int32 Index = 0; Index < 25; ++Index)
	{
		const double Angle = -72.0 + 6.0 * Index;
		const FVector Start = FRotator(0.0, Angle, 0.0).Vector() * (130.0 + 6.0 * ((Index * 7) % 25));
		FStanceRequest Request = Bench.MakeRequest(Goal, FVector::ForwardVector, Start, (Index * 53) % 360 - 180.0);
		Request.MaxAngle = 50.0f;
		const FStancePlan Plan = Bench.Plan(Request);
		const FString What = FString::Printf(TEXT("Partida a %.0f graus"), Angle);
		if (!TestTrue(What + TEXT(": achou lugar"), Plan.bFound))
		{
			continue;
		}
		TestStance(*this, What, Bench, Request, Plan.Best);
		const double Side = FMath::RadiansToDegrees(FMath::Atan2(Plan.Best.Location.Y, Plan.Best.Location.X));
		TestTrue(What + TEXT(": dentro do ângulo do ponto"), FMath::Abs(Side) <= 50.01);

		// O ombro, e não o nariz, fica de frente para o alvo.
		const FVector InBody = FRotator(0.0, Plan.Best.Yaw, 0.0).UnrotateVector(Goal - Plan.Best.Location);
		TestNearlyEqual(What + TEXT(": alvo à frente do ombro"), InBody.Y, Bench.Body.GetArm(Plan.Best.Reach.Hand).Shoulder.Y, 0.5);

		// Quem chegou não volta a andar, nem com o erro de chegada que a aproximação deixa.
		FStanceRequest Arrived = Request;
		Arrived.Location = Plan.Best.Location + FVector(1.5, -1.5, 0.0);
		Arrived.Yaw = Plan.Best.Yaw + 3.0;
		const FStancePlan Again = Bench.Plan(Arrived);
		TestTrue(What + TEXT(": quem chegou fica"), Again.bFound && Again.Best.Distance == 0.0 && Again.Best.Turn == 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceArrivedTest, "HumanMotion.Core.StancePlanner.Arrived", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceArrivedTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// Diante de um móvel a primeira posição que cabe raramente é a melhor. Se a segunda conta, feita de onde se chegou, achasse outra, o
	// personagem andaria de novo, e de novo.
	FStanceBench Bench;
	const auto Plan = [&Bench](const FStanceRequest& Request)
	{
		return PlanStance(Request, [&Bench, &Request](FStance& Stance)
		{
			if (Bench.Validate(Stance, Request.Location))
			{
				return true;
			}
			// Como o componente responde: não caber é diferente de não chegar.
			Stance.Rejection = Bench.GetClearance(Stance.Location) < FStanceBench::BodyRadius + Bench.Settings.BodyClearance ? EHMReachReason::NoStance : EHMReachReason::PathObstructed;
			return false;
		});
	};
	int32 NumFound = 0;
	int32 NumLeft = 0;
	for (int32 Index = 0; Index < 72; ++Index)
	{
		const double Depth = 6.0 + 6.0 * (Index % 5);
		const FVector Goal(0.0, 0.0, 45.0 + 11.0 * (Index % 7));
		Bench.Boxes = { FBox2D(FVector2D(-60.0, -70.0), FVector2D(Depth, 70.0)) };
		const FVector Start = FRotator(0.0, -60.0 + 24.0 * (Index % 6), 0.0).RotateVector(FVector(100.0 + 12.0 * (Index % 11), 0.0, 0.0));
		const FStanceRequest Request = Bench.MakeRequest(Goal, FVector::UpVector, Start, Index * 50.0);
		const FStancePlan First = Plan(Request);
		if (!First.bFound)
		{
			continue;
		}
		++NumFound;
		FStanceRequest Arrived = Request;
		Arrived.Location = First.Best.Location + FVector(Index % 2 == 0 ? 1.0 : -1.0, Index % 3 == 0 ? 1.0 : -1.0, 0.0);
		Arrived.Yaw = First.Best.Yaw + (Index % 4 < 2 ? 3.0 : -3.0);
		const FStancePlan Again = Plan(Arrived);
		NumLeft += Again.bFound && Again.Best.Distance == 0.0 && Again.Best.Turn == 0.0 ? 0 : 1;
	}
	TestEqual(TEXT("Há sempre lugar"), NumFound, 72);
	// No fim do alcance, o centímetro do erro de chegada pode bastar para perder o alvo.
	TestTrue(FString::Printf(TEXT("Quem chegou fica: %d de %d saíram"), NumLeft, NumFound), NumLeft <= 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceFingersTest, "HumanMotion.Core.StancePlanner.Fingers", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceFingersTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// Com a direção dos dedos pedida, só serve o lado de onde o punho a alcança: o personagem dá a volta em vez de recusar.
	FStanceBench Bench;
	for (const FVector& Normal : { FVector::UpVector, -FVector::UpVector })
	{
		for (int32 Index = 0; Index < 24; ++Index)
		{
			const FVector Goal(0.0, 0.0, Normal.Z > 0.0 ? 95.0 : 160.0);
			const FVector Start = FRotator(0.0, 110.0 * (Index / 12), 0.0).RotateVector(FVector(140.0, 0.0, 0.0));
			FStanceRequest Request = Bench.MakeRequest(Goal, Normal, Start, 180.0);
			Request.Goal.Fingers = FRotator(0.0, 30.0 * (Index % 12), 0.0).Vector();
			const FStancePlan Plan = Bench.Plan(Request);
			const FString What = FString::Printf(TEXT("%s, dedos a %d graus, partida %d"), Normal.Z > 0.0 ? TEXT("Tampo") : TEXT("Teto"), 30 * (Index % 12), Index / 12);
			if (TestTrue(What + TEXT(": achou lugar"), Plan.bFound))
			{
				TestStance(*this, What, Bench, Request, Plan.Best);
				const FVector Fingers = FRotator(0.0, Plan.Best.Yaw, 0.0).RotateVector(Plan.Best.Reach.HandRotation.GetAxisX());
				TestTrue(What + TEXT(": os dedos apontam para onde se pediu"), (Fingers | Request.Goal.Fingers) > 0.85);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceLimitsTest, "HumanMotion.Core.StancePlanner.Limits", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceLimitsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	FStanceBench Bench;
	const FVector Goal(0.0, 0.0, 115.0);
	const auto MakeFrom = [&](double Distance, double Turn = 0.0) { return Bench.MakeRequest(Goal, FVector::ZeroVector, FVector(-Distance, 0.0, 0.0), Turn); };

	FStanceRequest Far = MakeFrom(200.0);
	FStancePlan Plan = Bench.Plan(Far);
	TestTrue(TEXT("Livre para andar, acha"), Plan.bFound);
	TestStance(*this, TEXT("Livre"), Bench, Far, Plan.Best);
	TestTrue(TEXT("E para perto do esforço preferido"), FMath::Abs(Plan.Best.Reach.Effort - Bench.Settings.PreferredEffort) < 0.15f);

	Far.MaxTravel = 60.0;
	Plan = Bench.Plan(Far);
	TestFalse(TEXT("A 2 m, 60 cm não bastam"), Plan.bFound);
	TestReason(*this, TEXT("E o motivo é a distância"), Plan.Reason, EHMReachReason::TooFar);
	TestEqual(TEXT("Descoberto sem avaliar nem conferir nada"), Plan.NumEvaluated + Plan.NumValidated, 0);

	FStanceRequest Near = MakeFrom(110.0);
	Near.MaxTravel = 60.0;
	Plan = Bench.Plan(Near);
	TestTrue(TEXT("A 1,1 m, bastam"), Plan.bFound);
	TestStance(*this, TEXT("Assistido"), Bench, Near, Plan.Best);

	FStanceRequest Manual = MakeFrom(110.0);
	Manual.MaxTravel = 0.0;
	Manual.MaxTurn = 0.0;
	TestFalse(TEXT("Sem poder sair do lugar, não há posição"), Bench.Plan(Manual).bFound);

	FStanceRequest Behind = MakeFrom(45.0, 180.0);
	Behind.MaxTravel = 0.0;
	Plan = Bench.Plan(Behind);
	TestTrue(TEXT("Atrás do corpo, vira no lugar"), Plan.bFound && Plan.Best.Distance == 0.0 && FMath::Abs(Plan.Best.Turn) > 90.0);
	Behind.MaxTurn = 30.0;
	TestFalse(TEXT("Com pouco giro permitido, não"), Bench.Plan(Behind).bFound);

	FStanceRequest Ranged = MakeFrom(200.0);
	Ranged.MinDistance = 60.0f;
	Ranged.MaxDistance = 70.0f;
	Plan = Bench.Plan(Ranged);
	const double Radius = FVector::Dist2D(Plan.Best.Location, Goal);
	TestTrue(FString::Printf(TEXT("Respeita as distâncias do ponto: %.1f cm"), Radius), Plan.bFound && Radius > 59.9 && Radius < 70.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceRefusalTest, "HumanMotion.Core.StancePlanner.Refusal", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceRefusalTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	FStanceBench Bench;
	FStanceRequest Request = Bench.MakeRequest(FVector(0.0, 0.0, 115.0), FVector::ZeroVector, FVector(-200.0, 0.0, 0.0), 0.0);

	FVector First = FVector::ZeroVector;
	FStancePlan Plan = PlanStance(Request, [&First](FStance& Stance)
	{
		if (First.IsZero())
		{
			First = Stance.Location;
			Stance.Rejection = EHMReachReason::PathObstructed;
			return false;
		}
		return true;
	});
	TestTrue(TEXT("A melhor reprovada, tenta a seguinte"), Plan.bFound && !First.IsZero() && FVector::Dist2D(First, Plan.Best.Location) > 1.0);
	TestReason(*this, TEXT("Quem achou não tem motivo"), Plan.Reason, EHMReachReason::None);

	int32 NumCalls = 0;
	Plan = PlanStance(Request, [&NumCalls](FStance& Stance)
	{
		Stance.Rejection = ++NumCalls % 3 == 0 ? EHMReachReason::PathObstructed : EHMReachReason::NoStance;
		return false;
	});
	TestFalse(TEXT("Todas reprovadas"), Plan.bFound);
	TestReason(*this, TEXT("O motivo mais frequente"), Plan.Reason, EHMReachReason::NoStance);
	TestEqual(TEXT("Para no limite de conferências"), NumCalls, Bench.Settings.MaxValidated);

	// O piso do destino está 12 cm acima: a solução devolvida tem de ser a de lá.
	Plan = PlanStance(Request, [](FStance& Stance)
	{
		Stance.Location.Z = 12.0;
		return true;
	});
	TestTrue(TEXT("Piso mais alto"), Plan.bFound && Plan.Best.Location.Z == 12.0);
	TestStance(*this, TEXT("Piso mais alto"), Bench, Request, Plan.Best);
	TestNearlyEqual(TEXT("O punho previsto está na altura do alvo de lá"), Plan.Best.Reach.Wrist.Z, 115.0 - 12.0, 12.0);

	Request.Hands.Rule = EHMHandRule::OnlyLeft;
	Plan = Bench.Plan(Request);
	TestTrue(TEXT("Só a esquerda"), Plan.bFound && Plan.Best.Reach.Hand == EHMHand::Left);
	Request.Hands.bLeftBusy = true;
	TestReason(*this, TEXT("Esquerda ocupada"), Bench.Plan(Request).Reason, EHMReachReason::HandBusy);
	Request.Hands = FHandChoice();
	Request.Hands.bRightBusy = true;
	Plan = Bench.Plan(Request);
	TestTrue(TEXT("Direita ocupada, usa a outra"), Plan.bFound && Plan.Best.Reach.Hand == EHMHand::Left);
	Request.Hands = FHandChoice();
	Request.Hands.Rule = EHMHandRule::PreferLeft;
	Plan = Bench.Plan(Request);
	TestTrue(TEXT("Alvo que prefere a esquerda"), Plan.bFound && Plan.Best.Reach.Hand == EHMHand::Left);
	Request.Hands = FHandChoice();

	Request.Goal.Location.Z = 400.0;
	TestFalse(TEXT("Alto demais para qualquer posição"), Bench.Plan(Request).bFound);
	Request.Goal.Location.Z = std::numeric_limits<double>::quiet_NaN();
	TestReason(*this, TEXT("Alvo que não é número"), Bench.Plan(Request).Reason, EHMReachReason::InvalidData);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceLowTest, "HumanMotion.Core.StancePlanner.Low", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceLowTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// Ponto baixo a 43 cm: agachado aqui o corpo bate nele. Existe lugar mais longe, e parar na primeira distância ruim o perderia.
	for (const double Height : { 20.0, 25.0, 30.0, 40.0 })
	{
		FStanceBench Bench;
		const FStanceRequest Request = Bench.MakeRequest(FVector(0.0, 0.0, Height), FVector::UpVector, FVector(-43.0, 0.0, 0.0), 0.0);
		const FStancePlan Plan = PlanStance(Request, [](FStance& Stance)
		{
			Stance.Rejection = EHMReachReason::BodyObstructed;
			return Stance.Distance > 1.0;
		});
		const FString What = FString::Printf(TEXT("Alvo a %.0f cm do chão"), Height);
		if (TestTrue(What + TEXT(": achou lugar"), Plan.bFound))
		{
			TestStance(*this, What, Bench, Request, Plan.Best);
		}
	}

	FStanceBench Bench;
	const FStanceRequest Floor = Bench.MakeRequest(FVector(0.0, 0.0, 2.0), FVector::UpVector, FVector(-43.0, 0.0, 0.0), 0.0);
	const FStancePlan Plan = Bench.Plan(Floor);
	TestFalse(TEXT("O chão continua fora de alcance"), Plan.bFound);
	TestReason(*this, TEXT("E o motivo é a altura, não a distância"), Plan.Reason, EHMReachReason::TooLow);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceSmallTurnTest, "HumanMotion.Core.StancePlanner.SmallTurn", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceSmallTurnTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// Parado, o corpo só acompanha a cápsula com passos a partir de MinBodyTurn: um giro menor seria prometido e não cumprido.
	FStanceBench Bench;
	int32 NumStill = 0;
	int32 NumTurned = 0;
	for (int32 Yaw = -180; Yaw < 180; Yaw += 5)
	{
		FStanceRequest Request = Bench.MakeRequest(FVector(0.0, 0.0, 115.0), FVector::ZeroVector, FVector(-45.0, 0.0, 0.0), Yaw);
		Request.MaxTravel = 0.0;
		const FStancePlan Plan = Bench.Plan(Request);
		if (!TestTrue(FString::Printf(TEXT("De frente para %d graus: achou"), Yaw), Plan.bFound))
		{
			continue;
		}
		TestStance(*this, FString::Printf(TEXT("De frente para %d graus"), Yaw), Bench, Request, Plan.Best);
		const double Turn = FMath::Abs(Plan.Best.Turn);
		TestTrue(FString::Printf(TEXT("De frente para %d graus: gira %.1f"), Yaw, Turn), Turn == 0.0 || Turn >= Bench.Settings.MinBodyTurn);
		NumStill += Turn == 0.0 ? 1 : 0;
		NumTurned += Turn > 0.0 ? 1 : 0;
	}
	TestTrue(TEXT("Os dois casos aconteceram"), NumStill > 0 && NumTurned > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceShortStepTest, "HumanMotion.Core.StancePlanner.ShortStep", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceShortStepTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// Um passo menor que PosturalDistance não é dado: a aproximação terminaria onde começou, e o mesmo plano voltaria sem fim.
	FStanceBench Bench;
	Bench.Boxes.Add(FBox2D(FVector2D(-60.0, -30.0), FVector2D(60.0, 30.0)));
	int32 NumFound = 0;
	for (int32 Index = 0; Index < 240; ++Index)
	{
		const FVector Goal(-40.0 + 11.0 * (Index % 8), -26.0 + 3.0 * (Index % 5), 40.0 + 10.0 * (Index % 7));
		const FVector Start = FRotator(0.0, Index * 47.0, 0.0).RotateVector(FVector(78.0 + Index % 25, 0.0, 0.0));
		const FStanceRequest Request = Bench.MakeRequest(Goal, FVector::UpVector, Start, (Goal - Start).Rotation().Yaw + (Index * 31) % 90 - 45.0);
		const FStancePlan Plan = Bench.Plan(Request);
		NumFound += Plan.bFound ? 1 : 0;
		if (Plan.bFound && Plan.Best.Distance > 0.0 && Plan.Best.Distance <= Bench.Settings.PosturalDistance)
		{
			AddError(FString::Printf(TEXT("Caso %d: pede um passo de %.1f cm"), Index, Plan.Best.Distance));
		}
	}
	TestTrue(FString::Printf(TEXT("A maioria tem lugar: %d de 240"), NumFound), NumFound > 120);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceGapTest, "HumanMotion.Core.StancePlanner.Gap", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceGapTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	// O alvo fica no fundo de um corredor de 76 cm, em cima de um pedestal. Dos dois lados do meio o corpo não cabe: é onde se tenta primeiro.
	for (const double Lateral : { 0.0, 2.0, -2.0 })
	{
		FStanceBench Bench;
		Bench.Boxes.Add(FBox2D(FVector2D(120.0, -58.0), FVector2D(280.0, -38.0)));
		Bench.Boxes.Add(FBox2D(FVector2D(120.0, 38.0), FVector2D(280.0, 58.0)));
		Bench.Boxes.Add(FBox2D(FVector2D(247.0, -13.0), FVector2D(273.0, 13.0)));
		const FStanceRequest Request = Bench.MakeRequest(FVector(260.0, 0.0, 100.0), FVector::UpVector, FVector(0.0, Lateral, 0.0), 0.0);
		Bench.NumCalls = 0;
		const FStancePlan Plan = PlanStance(Request, [&Bench, &Request](FStance& Stance)
		{
			if (Bench.Validate(Stance, Request.Location))
			{
				return true;
			}
			// Como o componente responde: não caber é diferente de não chegar.
			Stance.Rejection = Bench.GetClearance(Stance.Location) < FStanceBench::BodyRadius + Bench.Settings.BodyClearance ? EHMReachReason::NoStance : EHMReachReason::PathObstructed;
			return false;
		});
		if (TestTrue(FString::Printf(TEXT("Partindo %.0f cm ao lado do eixo: achou"), Lateral), Plan.bFound))
		{
			TestStance(*this, FString::Printf(TEXT("Partindo %.0f cm ao lado"), Lateral), Bench, Request, Plan.Best);
			TestTrue(TEXT("Dentro do corredor"), Plan.Best.Location.X > 120.0 && FMath::Abs(Plan.Best.Location.Y) < 4.0);
			TestTrue(FString::Printf(TEXT("Sem gastar todas as conferências: %d"), Bench.NumCalls), Bench.NumCalls <= Bench.Settings.MaxValidated);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStanceRepeatTest, "HumanMotion.Core.StancePlanner.Repeatable", HumanMotion::TargetSelectionTestsPrivate::TestFlags)
bool FHMCoreStanceRepeatTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::TargetSelectionTestsPrivate;

	FStanceBench Bench;
	Bench.Boxes.Add(FBox2D(FVector2D(-60.0, -30.0), FVector2D(60.0, 30.0)));
	const FStanceRequest Request = Bench.MakeRequest(FVector(10.0, 22.0, 75.0), FVector::UpVector, FVector(80.0, 180.0, 0.0), -40.0);
	TArray<FStance> Considered;
	const FStancePlan First = Bench.Plan(Request, &Considered);
	const FStancePlan Second = Bench.Plan(Request);
	TestTrue(TEXT("O mesmo pedido dá a mesma posição, com ou sem o debug"), First.bFound && Second.bFound && First.Best.Location == Second.Best.Location
		&& First.Best.Yaw == Second.Best.Yaw && First.NumEvaluated == Second.NumEvaluated && First.NumValidated == Second.NumValidated);
	TestTrue(TEXT("O debug recebe a escolhida"), Considered.ContainsByPredicate([&First](const FStance& Stance) { return Stance.Location == First.Best.Location && Stance.Yaw == First.Best.Yaw; }));

	// O mundo inteiro girado e deslocado: nada no planejamento pode depender dos eixos do mundo.
	const FTransform Move(FRotator(0.0, 137.0, 0.0), FVector(5400.0, -2300.0, 60.0));
	FStanceRequest Moved = Request;
	Moved.Goal = HumanMotion::Reach::Transform(Request.Goal, Move);
	Moved.Location = Move.TransformPosition(Request.Location);
	Moved.Yaw = Request.Yaw + 137.0;
	const FStancePlan Elsewhere = PlanStance(Moved, [&](FStance& Stance)
	{
		FStance Local = Stance;
		Local.Location = Move.InverseTransformPosition(Stance.Location);
		const bool bFree = Bench.Validate(Local, Request.Location);
		Stance.Rejection = Local.Rejection;
		return bFree;
	});
	TestTrue(TEXT("Mesma posição num mundo girado"), Elsewhere.bFound && Move.TransformPosition(First.Best.Location).Equals(Elsewhere.Best.Location, 0.1));
	return true;
}

#endif
