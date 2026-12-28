// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "HMTestLibrary.h"
#include "HMTestTypes.h"
#include "Input/HMInputProfile.h"
#include "Misc/AutomationTest.h"
#include "Telemetry/HMTelemetryTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * As definições da fase 2.1 e as verificações delas, sobre movimentos fabricados: um personagem ideal, que tem de passar em tudo, e o mesmo
 * personagem com um defeito de cada vez, que tem de ser acusado pela verificação certa e só por ela.
 */
namespace HumanMotion::Phase21LibraryTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstTest = 51;
	constexpr int32 LastTest = 86;
	/** Daqui em diante o percurso depende das escadas e rampas do mapa, que o personagem ideal não conhece. */
	constexpr int32 FirstMapTest = 76;

	const UHMInputProfile& OriginalSpeeds()
	{
		UHMInputProfile* Input = NewObject<UHMInputProfile>();
		Input->WalkSpeed = 200.0f;
		Input->RunSpeed = 500.0f;
		Input->SprintSpeed = 700.0f;
		return *Input;
	}

	const FHMTestDefinition* FindTest(int32 Number)
	{
		return FHMTestLibrary::Find(*FString::Printf(TEXT("HM_%03d"), Number));
	}

	/** Um defeito aplicado ao personagem ideal. */
	struct FFault
	{
		/** Tempo que a entrada leva para chegar ao personagem. s. */
		double InputDelay = 0.0;
		/** Arrasto de cada apoio. cm. */
		double StanceDrag = 0.5;
		/** Alcance dos deslocamentos precisos, em relação ao pedido. cm. */
		double PreciseExcess = 0.0;
		/** Passa do ponto isto e volta. cm. */
		double PreciseOvershoot = 0.0;
		/** Deslocamentos precisos até este tamanho não saem do lugar. cm. */
		double PosturalDistance = 0.0;
		/** Mexe na amostra pronta. Recebe o rótulo do passo e o tempo dentro dele. */
		TFunction<void(FHMFrameSample&, const FString&, double)> Disturb;
	};

	/** O que o personagem ideal fez, no formato que a telemetria entrega. */
	struct FRecording
	{
		TArray<FHMFrameSample> Samples;
		TArray<FHMTelemetryEvent> Events;
	};

	FRecording Perform(const FHMTestDefinition& Test, const FFault& Fault)
	{
		constexpr double Delta = 1.0 / 60.0;
		constexpr double Acceleration = 2000.0;
		constexpr double PreciseSpeed = 60.0;
		constexpr double PreciseYawRate = 90.0;
		constexpr double StanceSeconds = 0.3;

		const UHMInputProfile& Input = OriginalSpeeds();
		FRecording Out;
		FVector Location = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		double Control = 0.0;
		double Body = 0.0;
		TArray<FVector> Asked;
		const auto Record = [&](const FHMTestStep& Step, double TimeInStep)
		{
			FHMFrameSample& Sample = Out.Samples.AddDefaulted_GetRef();
			Sample.FrameNumber = Out.Samples.Num();
			Sample.Time = Out.Samples.Num() * Delta;
			Sample.DeltaTime = Sample.RealDeltaTime = Delta;
			Sample.bValid = Sample.bOnGround = true;
			Sample.ActorLocation = Sample.Pelvis = Sample.Root = Location;
			Sample.ActorRotation = FRotator(0.0, Body, 0.0);
			Sample.RootYaw = Body;
			Sample.Velocity = Velocity;
			Sample.HorizontalSpeed = Velocity.Size2D();
			Sample.CollisionHalfHeight = 88.0;
			Sample.Available = EHMDataField::Root | EHMDataField::Pelvis;
			// Os pés se revezam: um apoia enquanto o outro está no ar.
			const int32 Stance = FMath::FloorToInt32(Sample.Time / StanceSeconds);
			FHMFootSlideSample& Slide = (Stance % 2 == 0 ? Sample.FootLeft : Sample.FootRight).Slide;
			Slide.bInContact = Slide.bHasStance = true;
			Slide.StanceTime = Sample.Time - Stance * StanceSeconds;
			Slide.StancePath = Fault.StanceDrag * Slide.StanceTime / StanceSeconds;
			if (Fault.Disturb)
			{
				Fault.Disturb(Sample, Step.Label.ToString(), TimeInStep);
			}
		};

		Record(Test.Steps[0], 0.0);
		for (const FHMTestStep& Step : Test.Steps)
		{
			FHMTelemetryEvent& Event = Out.Events.AddDefaulted_GetRef();
			Event.Time = Out.Samples.Last().Time;
			Event.Name = TEXT("Step");
			Event.Detail = Step.Label.ToString();

			if (Step.bMoveTo)
			{
				const FVector Start = Location;
				const double StartYaw = Body;
				const FVector Direction = FRotator(0.0, StartYaw, 0.0).RotateVector(FVector(Step.MoveOffset, 0.0)).GetSafeNormal2D();
				const double Distance = Step.MoveOffset.Size() > Fault.PosturalDistance ? Step.MoveOffset.Size() + Fault.PreciseExcess : 0.0;
				const double Farthest = Distance > 0.0 ? Distance + Fault.PreciseOvershoot : 0.0;
				// Mesmo atendido na hora, o passo dura um quadro: um passo sem amostra é falha de coleta.
				const double Seconds = FMath::Max3((2.0 * Farthest - Distance) / PreciseSpeed, FMath::Abs(Step.MoveYaw) / PreciseYawRate, 0.5 * Delta);
				for (double Time = 0.0; Time < Seconds; Time += Delta)
				{
					const double Path = FMath::Min((Time + Delta) * PreciseSpeed, 2.0 * Farthest - Distance);
					const FVector Next = Start + Direction * (Path <= Farthest ? Path : 2.0 * Farthest - Path);
					Velocity = (Next - Location) / Delta;
					Location = Next;
					Body = FRotator::NormalizeAxis(StartYaw + FMath::Sign(Step.MoveYaw) * FMath::Min((Time + Delta) * PreciseYawRate, FMath::Abs(static_cast<double>(Step.MoveYaw))));
					Record(Step, Time);
				}
				Velocity = FVector::ZeroVector;
				continue;
			}

			const double Speed = Step.bWalk ? Input.WalkSpeed : Step.bSprint ? Input.SprintSpeed : Input.RunSpeed;
			const int32 NumFrames = FMath::RoundToInt32(Step.Duration / Delta);
			for (int32 Frame = 0; Frame < NumFrames; ++Frame)
			{
				const double Alpha = (Frame + 0.5) / NumFrames;
				const double Yaw = Control + Step.ControlYawRate * Alpha * Step.Duration;
				const double Scale = FMath::Lerp(Step.InputScale.X, Step.InputScale.Y, Alpha);
				Asked.Add(FRotator(0.0, Yaw, 0.0).RotateVector(FVector(Step.Move.Y, Step.Move.X, 0.0)) * Speed * Scale);
				const int32 Late = Asked.Num() - 1 - FMath::RoundToInt32(Fault.InputDelay / Delta);
				const FVector Target = Asked.IsValidIndex(Late) ? Asked[Late] : FVector::ZeroVector;
				Velocity += (Target - Velocity).GetClampedToMaxSize(Acceleration * Delta);
				Location += Velocity * Delta;
				// Durante um deslocamento preciso ninguém gira a câmera: com a entrada solta, o corpo fica como estava.
				Body = Test.bStrafe ? Yaw : Velocity.Size2D() > 1.0 ? Velocity.Rotation().Yaw : Body;
				Record(Step, Frame * Delta);
			}
			Control += static_cast<double>(Step.ControlYawRate) * Step.Duration;
		}
		return Out;
	}

	TArray<FHMCheckResult> Judge(const FHMTestDefinition& Test, const FFault& Fault)
	{
		const FRecording Recording = Perform(Test, Fault);
		const FHMSessionSummary Summary;
		const FHMTestObservation Observation{ Summary, Recording.Samples, Recording.Events, OriginalSpeeds() };
		TArray<FHMCheckResult> Out;
		for (const FHMTestDefinition::FCheck& Check : Test.Checks)
		{
			Out.Add(Check(Observation));
		}
		return Out;
	}

	/** O personagem com o defeito reprova exatamente nestas verificações, identificadas pelo começo do nome. */
	void ExpectFailures(FAutomationTestBase& Test, const TCHAR* What, int32 Number, const FFault& Fault, const TArray<FString>& Expected)
	{
		const FHMTestDefinition* Definition = FindTest(Number);
		if (!Test.TestNotNull(FString::Printf(TEXT("%s: HM_%03d"), What, Number), Definition))
		{
			return;
		}
		TSet<FString> Missing(Expected);
		for (const FHMCheckResult& Result : Judge(*Definition, Fault))
		{
			const FString* Match = Expected.FindByPredicate([&Result](const FString& Name) { return Result.Name.StartsWith(Name); });
			const bool bFailed = !Result.bPassed && !Result.bSkipped;
			if (Match && bFailed)
			{
				Missing.Remove(*Match);
			}
			Test.TestTrue(FString::Printf(TEXT("%s, HM_%03d, %s: %s"), What, Number, *Result.Name, *Result.Observed), !bFailed || Match);
		}
		for (const FString& Name : Missing)
		{
			Test.AddError(FString::Printf(TEXT("%s, HM_%03d: %s não acusou o defeito"), What, Number, *Name));
		}
	}

	/** Direção pedida no começo de um passo. graus, relativa ao marcador. */
	double HeadingOf(const FHMTestDefinition& Test, const FString& Label)
	{
		double Control = 0.0;
		for (const FHMTestStep& Step : Test.Steps)
		{
			if (Step.Label.ToString() == Label)
			{
				return Control + FMath::RadiansToDegrees(FMath::Atan2(Step.Move.X, Step.Move.Y));
			}
			Control += static_cast<double>(Step.ControlYawRate) * Step.Duration;
		}
		return TNumericLimits<double>::Max();
	}

	const TArray<FString> DragChecks = { TEXT("Arrasto por apoio nas mudanças, média"), TEXT("Arrasto por apoio nas mudanças, p95"), TEXT("Arrasto por apoio nas mudanças, pior caso") };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePhase21DefinitionsTest, "HumanMotion.Core.TestLibrary.Phase21Definitions", HumanMotion::Phase21LibraryTestsPrivate::TestFlags)
bool FHMCorePhase21DefinitionsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21LibraryTestsPrivate;
	for (int32 Number = FirstTest; Number <= LastTest; ++Number)
	{
		const FHMTestDefinition* Test = FindTest(Number);
		if (!TestNotNull(FString::Printf(TEXT("HM_%03d definido"), Number), Test))
		{
			continue;
		}
		TSet<FName> Labels;
		for (const FHMTestStep& Step : Test->Steps)
		{
			Labels.Add(Step.Label);
		}
		TestEqual(FString::Printf(TEXT("HM_%03d: rótulos únicos, para cada janela ser achada pelo nome"), Number), Labels.Num(), Test->Steps.Num());
		TestTrue(FString::Printf(TEXT("HM_%03d: até um minuto e pouco (%.1f s)"), Number, Test->GetDuration()), Test->GetDuration() <= 62.0);
		TestEqual(FString::Printf(TEXT("HM_%03d: percurso do mapa vale para todos os perfis"), Number), Test->bFixedRoute && Test->bRouteForAll, Number >= FirstMapTest);
	}

	// Os rótulos são lidos por hm_pivots.py: o ângulo e o lado escritos têm de ser os pedidos.
	constexpr int32 Angles[] = { 15, 30, 45, 60, 90, 120, 135, 150, 180 };
	for (int32 Number = 51; Number <= 60; ++Number)
	{
		const FHMTestDefinition* Test = FindTest(Number);
		if (!Test)
		{
			continue;
		}
		// Do repouso, a direção anterior é a da última saída. Entrada desfeita: a virada está em Flick, e Out volta atrás.
		double Heading = 0.0;
		TSet<FString> Seen;
		for (const FHMTestStep& Step : Test->Steps)
		{
			FString Prefix;
			FString Phase;
			if (!Step.Label.ToString().Split(TEXT("_"), &Prefix, &Phase))
			{
				continue;
			}
			const FString Turned = Number == 57 ? TEXT("Cut") : Number == 59 ? TEXT("Flick") : TEXT("Out");
			if (Phase == TEXT("In") && !Step.Move.IsNearlyZero())
			{
				Heading = HeadingOf(*Test, Step.Label.ToString());
			}
			else if (Phase == Turned)
			{
				const double Now = HeadingOf(*Test, Step.Label.ToString());
				const double Labelled = (Prefix[0] == TEXT('R') ? 1.0 : -1.0) * FCString::Atod(*Prefix.Mid(1, 3));
				TestTrue(FString::Printf(TEXT("HM_%03d %s: vira %.1f graus"), Number, *Prefix, FRotator::NormalizeAxis(Now - Heading)),
					FMath::Abs(FRotator::NormalizeAxis(Now - Heading) - Labelled) <= 1.01);
				Heading = Now;
				Seen.Add(Prefix);
			}
		}
		for (const int32 Angle : Angles)
		{
			TestTrue(FString::Printf(TEXT("HM_%03d: %d graus para os dois lados"), Number, Angle),
				Seen.Contains(FString::Printf(TEXT("R%03d"), Angle)) && Seen.Contains(FString::Printf(TEXT("L%03d"), Angle)));
		}
		TestEqual(FString::Printf(TEXT("HM_%03d: cada virada uma vez"), Number), Seen.Num(), 2 * static_cast<int32>(UE_ARRAY_COUNT(Angles)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePhase21IdealTest, "HumanMotion.Core.TestLibrary.Phase21IdealMotion", HumanMotion::Phase21LibraryTestsPrivate::TestFlags)
bool FHMCorePhase21IdealTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21LibraryTestsPrivate;
	for (int32 Number = FirstTest; Number < FirstMapTest; ++Number)
	{
		const FHMTestDefinition* Test = FindTest(Number);
		if (!Test)
		{
			AddError(FString::Printf(TEXT("HM_%03d ausente"), Number));
			continue;
		}
		for (const FHMCheckResult& Result : Judge(*Test, FFault()))
		{
			// As medidas de sessão inteira vêm do resumo da telemetria, que aqui não existe: essas são puladas, e só essas.
			TestTrue(FString::Printf(TEXT("HM_%03d, %s: %s"), Number, *Result.Name, *Result.Observed), Result.bSkipped ? !Result.bFunctional : Result.bPassed);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePhase21TurnFaultsTest, "HumanMotion.Core.TestLibrary.Phase21TurnFaults", HumanMotion::Phase21LibraryTestsPrivate::TestFlags)
bool FHMCorePhase21TurnFaultsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21LibraryTestsPrivate;

	// 0,2 s de atraso: passa do limite de resposta, de 0,15 s, mas ainda chega a cada direção a tempo.
	FFault Late;
	Late.InputDelay = 0.2;
	ExpectFailures(*this, TEXT("Entrada atrasada"), 55, Late, { TEXT("Resposta a cada virada") });

	// Empaca por 0,4 s, a contar de um décimo depois da mudança: a resposta existiu, a direção se perde e o tempo parado passa do limite.
	FFault Stuck;
	Stuck.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step == TEXT("R090_Out") && Time > 0.1 && Time < 0.5)
		{
			Sample.Velocity = FVector::ZeroVector;
			Sample.HorizontalSpeed = 0.0;
		}
	};
	ExpectFailures(*this, TEXT("Empaca numa virada"), 55, Stuck, { TEXT("Não trava ao virar") });

	// Uma virada pequena não tem motivo para parar nem por um instante.
	FFault Hesitates;
	Hesitates.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step == TEXT("L030_Out") && Time > 0.1 && Time < 0.16)
		{
			Sample.Velocity *= 0.01;
			Sample.HorizontalSpeed *= 0.01;
		}
	};
	ExpectFailures(*this, TEXT("Hesita numa virada pequena"), 55, Hesitates, { TEXT("Não trava ao virar") });

	// Segue 20 graus fora da direção pedida até o fim de um trecho.
	FFault Astray;
	Astray.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step == TEXT("R045_Out"))
		{
			Sample.Velocity = Sample.Velocity.RotateAngleAxis(20.0, FVector::UpVector);
		}
	};
	ExpectFailures(*this, TEXT("Direção errada"), 55, Astray, { TEXT("Chega à direção pedida em cada virada") });

	// Entrar numa virada mais devagar que a marcha invalida a comparação daquela transição.
	FFault Slow;
	Slow.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step == TEXT("R120_In"))
		{
			Sample.HorizontalSpeed *= 0.8;
			Sample.Velocity *= 0.8;
		}
	};
	ExpectFailures(*this, TEXT("Entra devagar"), 55, Slow, { TEXT("Velocidade ao começar cada virada") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePhase21DragTest, "HumanMotion.Core.TestLibrary.Phase21Drag", HumanMotion::Phase21LibraryTestsPrivate::TestFlags)
bool FHMCorePhase21DragTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21LibraryTestsPrivate;
	const FHMTestDefinition* Test = FindTest(55);
	if (!TestNotNull(TEXT("HM_055"), Test))
	{
		return false;
	}
	const auto DragOf = [this, Test](const FFault& Fault, const FString& Name)
	{
		const TArray<FHMCheckResult> Results = Judge(*Test, Fault);
		const FHMCheckResult* Found = Results.FindByPredicate([&Name](const FHMCheckResult& Result) { return Result.Name == Name; });
		return TestNotNull(*Name, Found) ? *Found : FHMCheckResult();
	};

	// Todos os apoios arrastam 4 cm: a média e o pior caso são 4, menos o que os apoios cortados pelas janelas deixam de fora.
	FFault Even;
	Even.StanceDrag = 4.0;
	const FHMCheckResult Mean = DragOf(Even, DragChecks[0]);
	TestTrue(FString::Printf(TEXT("Média um pouco abaixo de 4 cm (%.2f)"), Mean.Value), Mean.Value > 3.0 && Mean.Value < 4.0 && !Mean.bPassed);
	const FHMCheckResult Worst = DragOf(Even, DragChecks[2]);
	TestTrue(FString::Printf(TEXT("Pior caso de 4 cm (%.2f)"), Worst.Value), Worst.Value > 3.7 && Worst.Value <= 4.0 && Worst.bPassed);

	// O que se arrastou antes da virada não é dela, mesmo quando o apoio continua aberto e o acumulador entra na janela já com 50 cm.
	FFault Earlier;
	Earlier.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		for (FHMFootFrame* Foot : { &Sample.FootLeft, &Sample.FootRight })
		{
			const bool bBegunBefore = Step.EndsWith(TEXT("_In")) || Step == TEXT("Start") || Foot->Slide.StanceTime > Time + 0.02;
			Foot->Slide.StancePath += Foot->Slide.bHasStance && bBegunBefore ? 50.0 : 0.0;
		}
	};
	ExpectFailures(*this, TEXT("Arrasto só antes das viradas"), 55, Earlier, {});

	// Uma virada ruim entre 18: a média não a mostra, o pior caso sim.
	FFault Single;
	Single.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step == TEXT("L135_Out") && Time > 0.7 && Time < 1.2)
		{
			Sample.FootLeft.Slide.StancePath *= 24.0;
		}
	};
	const FHMCheckResult Peak = DragOf(Single, DragChecks[2]);
	TestTrue(FString::Printf(TEXT("Pior caso acusado, e onde: %s"), *Peak.Observed), !Peak.bPassed && Peak.Value > 10.0 && Peak.Observed.Contains(TEXT("L135_Out")));
	TestTrue(TEXT("A média continua dentro da meta"), DragOf(Single, DragChecks[0]).bPassed);

	// Todos os apoios andam 20 cm, a segunda metade de cada um com a sola a 3 cm: o total acusa 20, e rente ao chão ficam 10.
	const FString Scraped = TEXT("Arrasto por apoio nas mudanças, p95 com a sola no chão");
	FFault Step;
	Step.StanceDrag = 20.0;
	TestTrue(TEXT("Sem altura da sola, tudo é arrasto"), FMath::IsNearlyEqual(DragOf(Step, Scraped).Value, DragOf(Step, DragChecks[1]).Value));
	Step.Disturb = [](FHMFrameSample& Sample, const FString&, double)
	{
		for (FHMFootFrame* Foot : { &Sample.FootLeft, &Sample.FootRight })
		{
			Foot->Slide.bHasSoleHeight = Foot->Slide.bHasStance;
			Foot->Slide.SoleHeight = Foot->Slide.StanceTime > 0.15 ? 3.0 : 0.0;
		}
	};
	const FHMCheckResult OnFloor = DragOf(Step, Scraped);
	TestTrue(FString::Printf(TEXT("Metade rente ao chão (%.2f cm)"), OnFloor.Value), OnFloor.Value > 8.5 && OnFloor.Value < 11.5 && !OnFloor.bPassed);
	TestTrue(TEXT("O total não muda"), DragOf(Step, DragChecks[1]).Value > 18.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePhase21PreciseTest, "HumanMotion.Core.TestLibrary.Phase21PreciseFaults", HumanMotion::Phase21LibraryTestsPrivate::TestFlags)
bool FHMCorePhase21PreciseTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21LibraryTestsPrivate;

	// 5 cm resolvidos com a postura, sem andar: aceito, e fora da medida de precisão.
	FFault Postural;
	Postural.PosturalDistance = 7.0;
	ExpectFailures(*this, TEXT("Postura absorve 5 cm"), 63, Postural, {});

	// Para 3 cm antes: chega, mas sem a precisão pedida.
	FFault Imprecise;
	Imprecise.PreciseExcess = -3.0;
	ExpectFailures(*this, TEXT("Para 3 cm antes"), 63, Imprecise, { TEXT("Precisão da posição") });

	FFault Misses;
	Misses.PreciseExcess = -9.0;
	Misses.PosturalDistance = 7.0;
	ExpectFailures(*this, TEXT("Para 9 cm antes"), 64, Misses, { TEXT("Chega a cada ponto"), TEXT("Precisão da posição") });

	// Passa 3,5 cm e volta: termina no ponto, e os 7 cm a mais de caminho ainda seriam aceitos. Oscilou mesmo assim.
	FFault Overshoots;
	Overshoots.PreciseOvershoot = 3.5;
	ExpectFailures(*this, TEXT("Passa e volta"), 63, Overshoots, { TEXT("Sem oscilar em volta do ponto") });

	FFault Misaligned;
	Misaligned.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		// O último: a orientação errada de um seria o ponto de partida do seguinte.
		if (Step == TEXT("FarBehind_Rest"))
		{
			Sample.ActorRotation.Yaw += 8.0;
		}
	};
	ExpectFailures(*this, TEXT("Orientação final errada"), 65, Misaligned, { TEXT("Chega a cada ponto") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCorePhase21RestTest, "HumanMotion.Core.TestLibrary.Phase21RestFaults", HumanMotion::Phase21LibraryTestsPrivate::TestFlags)
bool FHMCorePhase21RestTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Phase21LibraryTestsPrivate;

	FFault Deaf;
	Deaf.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step.StartsWith(TEXT("Run050")))
		{
			Sample.Velocity = FVector::ZeroVector;
			Sample.HorizontalSpeed = 0.0;
		}
	};
	ExpectFailures(*this, TEXT("Ignora o toque mais curto"), 66, Deaf, { TEXT("Resposta a cada toque curto") });

	// Um passo a mais depois de já ter parado.
	FFault ExtraStep;
	ExtraStep.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step == TEXT("Stop4") && Time > 1.1 && Time < 1.2)
		{
			Sample.HorizontalSpeed = 40.0;
		}
	};
	ExpectFailures(*this, TEXT("Passo a mais"), 74, ExtraStep, { TEXT("Cada parada") });

	FFault Twisted;
	Twisted.Disturb = [](FHMFrameSample& Sample, const FString& Step, double Time)
	{
		if (Step == TEXT("Rest3"))
		{
			Sample.RootYaw = FRotator::NormalizeAxis(Sample.RootYaw - 40.0);
		}
	};
	ExpectFailures(*this, TEXT("Corpo não acompanha a câmera"), 72, Twisted, { TEXT("Corpo alinhado à câmera depois de parar") });
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
