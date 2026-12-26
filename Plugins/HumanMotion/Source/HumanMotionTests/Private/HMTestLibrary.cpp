// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMTestLibrary.h"

#include "Algo/BinarySearch.h"
#include "HMTestSettings.h"
#include "Input/HMInputProfile.h"
#include "Telemetry/HMStatistics.h"
#include "Telemetry/HMTelemetryTypes.h"

namespace HumanMotion::TestLibraryPrivate
{
	/**
	 * Limites de qualidade EXPERIMENTAIS. São pontos de partida escolhidos a partir da auditoria do template, não valores
	 * validados por revisão artística nem por captura de movimento. Excedê-los nunca reprova um teste: o resultado passa a
	 * QualityConcern ou, se não passar do que foi medido no personagem original (FHMOriginalReference), a KnownLimitation.
	 */
	constexpr double MaxSlideP95 = 30.0;        // cm/s, por pé
	constexpr double MaxStancePathMedian = 3.0; // cm por fase de apoio
	constexpr double MaxPenetrationP95 = 3.0;   // cm abaixo do piso

	/** Frames inválidos logo após o início da sessão são esperados: os analisadores ainda não têm um par de amostras. */
	constexpr double WarmupSeconds = 0.25;
	/** Janela usada para julgar o estado final. */
	constexpr double EndWindowSeconds = 0.25;
	/** Fora do chão por menos tempo que isto é transição de piso, não pulo nem queda. */
	constexpr double MinAirborneSeconds = 0.1;
	/** Bem acima de qualquer velocidade do personagem; um deslocamento mais rápido é salto de posição. */
	constexpr double MaxPlausibleActorSpeed = 3000.0;
	constexpr double BlockedSpeed = 20.0;

	// --- Resultados ---

	FHMCheckResult MakeCheck(const FString& Name, bool bFunctional, const FString& Expected)
	{
		FHMCheckResult Out;
		Out.Name = Name;
		Out.bFunctional = bFunctional;
		Out.Expected = Expected;
		return Out;
	}

	/** Metric é o nome da propriedade em FHMOriginalReference. */
	FHMCheckResult MakeQualityCheck(const FString& Name, FName Metric, const FString& Expected)
	{
		FHMCheckResult Out = MakeCheck(Name, false, Expected);
		Out.Metric = Metric;
		return Out;
	}

	FHMCheckResult Decide(FHMCheckResult Out, bool bPassed, const FString& Observed)
	{
		Out.bPassed = bPassed;
		Out.Observed = Observed;
		return Out;
	}

	FHMCheckResult Skip(FHMCheckResult Out, const FString& Reason)
	{
		Out.bSkipped = true;
		Out.Observed = Reason;
		return Out;
	}

	FHMCheckResult SkipStep(const FHMCheckResult& Out, FName Step)
	{
		return Skip(Out, FString::Printf(TEXT("sem amostras válidas em %s"), *Step.ToString()));
	}

	// --- Leitura das amostras ---

	FSampleList ValidSamples(const FHMTestObservation& Observation)
	{
		FSampleList Out;
		Out.Reserve(Observation.Samples.Num());
		for (const FHMFrameSample& Sample : Observation.Samples)
		{
			if (Sample.bValid)
			{
				Out.Add(&Sample);
			}
		}
		return Out;
	}

	FSampleList SamplesSince(const FSampleList& Samples, double Time)
	{
		return Samples.FilterByPredicate([Time](const FHMFrameSample* Sample) { return Sample->Time >= Time; });
	}

	FSampleList TailFraction(const FSampleList& Samples, double Fraction)
	{
		if (Samples.IsEmpty())
		{
			return FSampleList();
		}
		const double Last = Samples.Last()->Time;
		return SamplesSince(Samples, Last - Fraction * (Last - Samples[0]->Time));
	}

	FSampleList FinalSamples(const FHMTestObservation& Observation)
	{
		const FSampleList Valid = ValidSamples(Observation);
		return Valid.IsEmpty() ? FSampleList() : SamplesSince(Valid, Valid.Last()->Time - EndWindowSeconds);
	}

	double MedianOf(const FSampleList& Samples, TFunctionRef<double(const FHMFrameSample&)> Read)
	{
		TArray<double> Values;
		Values.Reserve(Samples.Num());
		for (const FHMFrameSample* Sample : Samples)
		{
			Values.Add(Read(*Sample));
		}
		return HumanMotion::Statistics::Summarize(Values).Median;
	}

	double AirborneSeconds(const FSampleList& Samples)
	{
		double Total = 0.0;
		for (const FHMFrameSample* Sample : Samples)
		{
			Total += Sample->bOnGround ? 0.0 : Sample->DeltaTime;
		}
		return Total;
	}

	double MarkerYaw(const FSampleList& Valid)
	{
		return Valid[0]->ActorRotation.Yaw;
	}

	/** Deslocamento na direção da frente do marcador, desde o início do teste. */
	double ForwardDistance(const FSampleList& Valid, const FHMFrameSample& Sample)
	{
		const FVector Forward = FRotator(0.0, MarkerYaw(Valid), 0.0).Vector();
		return FVector::DotProduct(Sample.ActorLocation - Valid[0]->ActorLocation, Forward);
	}

	FString DescribeMontages(const TArray<FName>& Montages)
	{
		return Montages.IsEmpty() ? FString(TEXT("nenhum montage"))
			: FString::JoinBy(Montages, TEXT(", "), [](FName Name) { return Name.ToString(); });
	}

	bool HasOnlyFiniteValues(const FHMFrameSample& Sample)
	{
		const auto IsFootFinite = [](const FHMFootFrame& Foot)
		{
			return !Foot.Position.ContainsNaN() && !Foot.Rotation.ContainsNaN() && !Foot.Ball.ContainsNaN()
				&& FMath::IsFinite(Foot.Slide.SlideSpeed) && FMath::IsFinite(Foot.Slide.StancePath) && FMath::IsFinite(Foot.Slide.SoleHeight);
		};
		return FMath::IsFinite(Sample.Time) && FMath::IsFinite(Sample.DeltaTime)
			&& !Sample.ActorLocation.ContainsNaN() && !Sample.ActorRotation.ContainsNaN() && !Sample.Velocity.ContainsNaN()
			&& !Sample.HorizontalAcceleration.ContainsNaN() && FMath::IsFinite(Sample.YawRate)
			&& !Sample.Root.ContainsNaN() && !Sample.Pelvis.ContainsNaN()
			&& IsFootFinite(Sample.FootLeft) && IsFootFinite(Sample.FootRight);
	}

	/** Julga o pior dos pés que tiverem dado. Um pé sem dado é relatado, nunca tratado como zero. */
	FHMCheckResult JudgeFeet(const FHMCheckResult& Out, const FHMDistribution& Left, const FHMDistribution& Right,
		double FHMDistribution::* Field, double Maximum, const TCHAR* Unit)
	{
		if (!Left.IsValid() && !Right.IsValid())
		{
			return Skip(Out, TEXT("nenhum apoio medido"));
		}
		const auto Describe = [Field](const FHMDistribution& Foot)
		{
			return Foot.IsValid() ? FString::Printf(TEXT("%.1f (n=%d)"), Foot.*Field, Foot.NumSamples) : FString(TEXT("indisponível"));
		};
		const bool bPassed = (!Left.IsValid() || Left.*Field <= Maximum) && (!Right.IsValid() || Right.*Field <= Maximum);
		FHMCheckResult Judged = Out;
		Judged.Value = FMath::Max(Left.IsValid() ? Left.*Field : 0.0, Right.IsValid() ? Right.*Field : 0.0);
		return Decide(Judged, bPassed, FString::Printf(TEXT("esquerdo %s, direito %s %s"), *Describe(Left), *Describe(Right), Unit));
	}

	// --- Verificações usadas só por estas definições ---

	FCheck BodyYaw(FName Step, double ExpectedDegrees, double ToleranceDegrees)
	{
		return [Step, ExpectedDegrees, ToleranceDegrees](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Orientação do corpo em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%.0f ± %.0f graus em relação ao marcador"), ExpectedDegrees, ToleranceDegrees));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 1.0 / 3.0);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Reference = MarkerYaw(ValidSamples(Observation)) + ExpectedDegrees;
			const double Error = MedianOf(Samples, [Reference](const FHMFrameSample& Sample)
			{
				return FRotator::NormalizeAxis(Sample.ActorRotation.Yaw - Reference);
			});
			return Decide(Out, FMath::Abs(Error) <= ToleranceDegrees,
				FString::Printf(TEXT("%.1f graus"), FRotator::NormalizeAxis(ExpectedDegrees + Error)));
		};
	}

	FCheck StopsWithin(double MaxSeconds)
	{
		return [MaxSeconds](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Tempo de parada"), true, FString::Printf(TEXT("até %.1f s após soltar a entrada"), MaxSeconds));
			const FHMOptionalMetric& Time = Observation.Summary.Motion.ReleaseToStopTime;
			const FHMOptionalMetric& Distance = Observation.Summary.Motion.BrakingDistance;
			if (!Time.bAvailable)
			{
				return Skip(Out, TEXT("instante da parada indisponível"));
			}
			const FString Braking = Distance.bAvailable ? FString::Printf(TEXT("%.0f cm"), Distance.Value) : FString(TEXT("distância indisponível"));
			return Decide(Out, Time.Value <= MaxSeconds, FString::Printf(TEXT("%.2f s, frenagem de %s"), Time.Value, *Braking));
		};
	}

	FCheck PlaysNoMontage()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			return Decide(MakeCheck(TEXT("Sem transposição"), true, TEXT("nenhum montage")),
				Observation.Summary.Montages.IsEmpty(), DescribeMontages(Observation.Summary.Montages));
		};
	}

	FCheck AdvancesAtLeast(double Distance)
	{
		return [Distance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Passa para o outro lado"), true, FString::Printf(TEXT("ao menos %.0f cm à frente do início"), Distance));
			const FSampleList Valid = ValidSamples(Observation);
			if (Valid.IsEmpty())
			{
				return Skip(Out, TEXT("sem amostras válidas"));
			}
			const double Forward = ForwardDistance(Valid, *Valid.Last());
			return Decide(Out, Forward >= Distance, FString::Printf(TEXT("%.0f cm"), Forward));
		};
	}

	FCheck NeverAdvancesBeyond(double Distance)
	{
		return [Distance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(TEXT("Não atravessa o obstáculo"), true, FString::Printf(TEXT("no máximo %.0f cm à frente do início"), Distance));
			const FSampleList Valid = ValidSamples(Observation);
			if (Valid.IsEmpty())
			{
				return Skip(Out, TEXT("sem amostras válidas"));
			}
			double Farthest = 0.0;
			for (const FHMFrameSample* Sample : Valid)
			{
				Farthest = FMath::Max(Farthest, ForwardDistance(Valid, *Sample));
			}
			return Decide(Out, Farthest <= Distance, FString::Printf(TEXT("%.0f cm"), Farthest));
		};
	}

	FCheck TurnsThrough(FName Step, double ExpectedDegrees, double ToleranceDegrees)
	{
		return [Step, ExpectedDegrees, ToleranceDegrees](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Giro acumulado em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%.0f ± %.0f graus"), ExpectedDegrees, ToleranceDegrees));
			const FSampleList Samples = Observation.SamplesInStep(Step);
			if (Samples.Num() < 2)
			{
				return SkipStep(Out, Step);
			}
			double Total = 0.0;
			double Path = 0.0;
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				const FHMFrameSample& Before = *Samples[Index - 1];
				const FHMFrameSample& After = *Samples[Index];
				Path += FVector::Dist2D(After.ActorLocation, Before.ActorLocation);
				// Parado, a direção da velocidade não tem significado.
				if (Before.HorizontalSpeed > 50.0 && After.HorizontalSpeed > 50.0)
				{
					Total += FRotator::NormalizeAxis(After.Velocity.Rotation().Yaw - Before.Velocity.Rotation().Yaw);
				}
			}
			const double Radians = FMath::DegreesToRadians(FMath::Abs(Total));
			const FString Radius = Radians > UE_DOUBLE_KINDA_SMALL_NUMBER
				? FString::Printf(TEXT("raio médio de %.0f cm"), Path / Radians) : FString(TEXT("trajetória reta"));
			return Decide(Out, FMath::Abs(Total - ExpectedDegrees) <= ToleranceDegrees, FString::Printf(TEXT("%.0f graus, %s"), Total, *Radius));
		};
	}

	// --- Construção das definições ---

	TFunction<float(const UHMInputProfile&)> ForwardSpeed(EGait Gait)
	{
		return [Gait](const UHMInputProfile& Input) -> float
		{
			switch (Gait)
			{
			case EGait::Walk:
				return Input.WalkSpeed;
			case EGait::Sprint:
				return Input.SprintSpeed;
			case EGait::Crouch:
				return Input.CrouchSpeed;
			case EGait::Run:
			default:
				return Input.RunSpeed;
			}
		};
	}

	float SidewaysSpeed(const UHMInputProfile& Input)
	{
		return Input.StrafeRunSpeed;
	}

	float BackwardSpeed(const UHMInputProfile& Input)
	{
		return Input.BackwardRunSpeed;
	}

	EHMTestCapability CapabilityOf(EGait Gait)
	{
		switch (Gait)
		{
		case EGait::Walk:
			return EHMTestCapability::Walk;
		case EGait::Sprint:
			return EHMTestCapability::Sprint;
		case EGait::Crouch:
			return EHMTestCapability::Crouch;
		case EGait::Run:
		default:
			return EHMTestCapability::None;
		}
	}

	FHMTestStep Wait(const TCHAR* Label, float Duration, bool bCrouch)
	{
		FHMTestStep Out;
		Out.Label = Label;
		Out.Duration = Duration;
		Out.bCrouch = bCrouch;
		return Out;
	}

	FHMTestStep StopFrom(const TCHAR* Label, float Duration, EGait Gait)
	{
		FHMTestStep Out = Wait(Label, Duration);
		Out.bWalk = Gait == EGait::Walk;
		return Out;
	}

	FHMTestStep Move(const TCHAR* Label, float Duration, double Heading, EGait Gait)
	{
		FHMTestStep Out = Wait(Label, Duration, Gait == EGait::Crouch);
		const double Radians = FMath::DegreesToRadians(Heading);
		// O arredondamento só evita resíduos como 6e-17 no relatório.
		Out.Move = FVector2D(FMath::GridSnap(FMath::Sin(Radians), 1.0e-6), FMath::GridSnap(FMath::Cos(Radians), 1.0e-6));
		Out.bWalk = Gait == EGait::Walk;
		Out.bSprint = Gait == EGait::Sprint;
		return Out;
	}

	FHMTestStep MoveTurning(const TCHAR* Label, float Duration, float ControlYawRate)
	{
		FHMTestStep Out = Move(Label, Duration);
		Out.ControlYawRate = ControlYawRate;
		return Out;
	}

	FHMTestStep WithJump(FHMTestStep Out)
	{
		Out.bJump = true;
		return Out;
	}

	FHMTestStep WithTraverse(FHMTestStep Out)
	{
		Out.bTraverse = true;
		return Out;
	}

	FHMTestDefinition Define(const TCHAR* Id, const TCHAR* Title, const TCHAR* Marker, bool bStrafe, const TCHAR* Description, const TCHAR* Expected)
	{
		FHMTestDefinition Out;
		Out.Id = Id;
		Out.Title = Title;
		Out.Description = Description;
		Out.InitialConditions = FString::Printf(TEXT("Parado e de pé no marcador %s, voltado para a frente dele, sem entrada. Corpo orientado %s."),
			Marker, bStrafe ? TEXT("pela câmera") : TEXT("pelo movimento"));
		Out.Expected = Expected;
		Out.StartMarker = Marker;
		Out.bStrafe = bStrafe;
		return Out;
	}

	void AddCommonChecks(FHMTestDefinition& Test, bool bHasSteps)
	{
		Test.Checks.Insert(HumanMotion::Checks::DataIntegrity(), 0);
		Test.Checks.Add(HumanMotion::Checks::FootSlideP95(MaxSlideP95));
		if (bHasSteps)
		{
			Test.Checks.Add(HumanMotion::Checks::StancePathMedian(MaxStancePathMedian));
		}
		Test.Checks.Add(HumanMotion::Checks::FootPenetrationP95(MaxPenetrationP95));
	}

	/** 6 s em linha reta. Alcance máximo, em sprint: cerca de 40 m dos 60 m livres. */
	FHMTestDefinition StraightLine(const TCHAR* Id, const TCHAR* Title, EGait Gait, double MinDistance)
	{
		using namespace HumanMotion::Checks;
		FHMTestDefinition Test = Define(Id, Title, TEXT("Track.Start"), false,
			TEXT("Seis segundos em linha reta, seguidos da parada."),
			TEXT("Atinge e mantém a velocidade de referência, sem desviar, e para ao soltar a entrada."));
		Test.Requires = CapabilityOf(Gait);
		Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Move"), 6.0f, 0.0, Gait), StopFrom(TEXT("Stop"), 1.5f, Gait) };
		Test.Checks = { SteadySpeed(TEXT("Move"), ForwardSpeed(Gait)), TravelHeading(TEXT("Move"), 0.0), BodyYaw(TEXT("Move"), 0.0),
			DistanceAtLeast(MinDistance, ForwardSpeed(Gait)), BecomesAirborne(false), StopsAtEnd() };
		AddCommonChecks(Test);
		return Test;
	}

	/** Duas paradas após tempos diferentes, para que os pés estejam em fases diferentes da passada ao soltar a entrada. */
	FHMTestDefinition MoveAndStop(const TCHAR* Id, const TCHAR* Title, EGait Gait, float FirstMove, float SecondMove)
	{
		using namespace HumanMotion::Checks;
		FHMTestDefinition Test = Define(Id, Title, TEXT("Track.Start"), false,
			TEXT("Duas arrancadas com paradas completas, soltando a entrada em fases diferentes da passada."),
			TEXT("Para por completo depois de cada trecho, sem continuar deslizando."));
		Test.Requires = CapabilityOf(Gait);
		Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Move1"), FirstMove, 0.0, Gait), StopFrom(TEXT("Stop1"), 1.5f, Gait),
			Move(TEXT("Move2"), SecondMove, 0.0, Gait), StopFrom(TEXT("Stop2"), 2.0f, Gait) };
		Test.Checks = { SteadySpeed(TEXT("Move1"), ForwardSpeed(Gait)), SteadySpeed(TEXT("Move2"), ForwardSpeed(Gait)),
			StopsWithin(1.5), StopsAtEnd(), StandsAtEnd() };
		AddCommonChecks(Test);
		return Test;
	}

	/**
	 * Corre para a frente, muda para a direita e volta à direção inicial: duas mudanças, uma para cada lado. A primeira
	 * corrida é longa o bastante para que as mudanças acima de 90 graus nunca voltem para trás do marcador.
	 */
	FHMTestDefinition DirectionChange(const TCHAR* Id, const TCHAR* Title, double Degrees, float FirstRun)
	{
		using namespace HumanMotion::Checks;
		FHMTestDefinition Test = Define(Id, Title, TEXT("Pivot.Start"), false,
			TEXT("Correndo, a entrada muda de direção sem pausa e depois volta à direção inicial. A câmera não gira."),
			TEXT("O personagem assume cada nova direção e recupera a velocidade de corrida."));
		Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Ahead"), FirstRun), Move(TEXT("Turn"), 1.6f, Degrees),
			Move(TEXT("Return"), 1.6f), Wait(TEXT("Stop"), 1.5f) };
		Test.Checks = { SteadySpeed(TEXT("Ahead"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("Turn"), Degrees), BodyYaw(TEXT("Turn"), Degrees),
			SteadySpeed(TEXT("Turn"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("Return"), 0.0),
			SteadySpeed(TEXT("Return"), ForwardSpeed(EGait::Run)), BecomesAirborne(false), StopsAtEnd() };
		AddCommonChecks(Test);
		return Test;
	}

	/*
	 * Distâncias: calculadas com a aceleração de 800 cm/s² e a frenagem de 2000 cm/s² do personagem de referência (sprint:
	 * 800 a 300 cm/s²). Os comentários dão a posição final em relação ao marcador e o espaço disponível.
	 */

	void AddStraightTests(TArray<FHMTestDefinition>& Tests)
	{
		using namespace HumanMotion::Checks;
		{
			FHMTestDefinition Test = Define(TEXT("HM_001"), TEXT("Parado 10 s"), TEXT("Track.Start"), false,
				TEXT("Dez segundos sem nenhuma entrada."),
				TEXT("O personagem não sai do lugar, permanece de pé e os pés não deslizam."));
			Test.Steps = { Wait(TEXT("Idle"), 10.0f) };
			Test.Checks = { StaysStill(), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test, false);
			Tests.Add(MoveTemp(Test));
		}

		Tests.Add(StraightLine(TEXT("HM_002"), TEXT("Andar em linha reta"), EGait::Walk, 900.0));
		Tests.Add(StraightLine(TEXT("HM_003"), TEXT("Correr em linha reta"), EGait::Run, 2200.0));
		Tests.Add(StraightLine(TEXT("HM_004"), TEXT("Sprint em linha reta"), EGait::Sprint, 3000.0));

		// Alcance máximo, em sprint: cerca de 30 m dos 60 m livres.
		Tests.Add(MoveAndStop(TEXT("HM_005"), TEXT("Andar e parar"), EGait::Walk, 2.0f, 2.35f));
		Tests.Add(MoveAndStop(TEXT("HM_006"), TEXT("Correr e parar"), EGait::Run, 2.0f, 2.35f));
		Tests.Add(MoveAndStop(TEXT("HM_007"), TEXT("Sprint e parar"), EGait::Sprint, 2.2f, 2.6f));
	}

	void AddDirectionTests(TArray<FHMTestDefinition>& Tests)
	{
		using namespace HumanMotion::Checks;

		// Extremos: 21 m à frente (45 graus) e 8,3 m à direita (90 graus); nunca à esquerda ou atrás do marcador.
		Tests.Add(DirectionChange(TEXT("HM_008"), TEXT("Mudança de direção de 45 graus"), 45.0, 1.6f));
		Tests.Add(DirectionChange(TEXT("HM_009"), TEXT("Mudança de direção de 90 graus"), 90.0, 1.6f));
		Tests.Add(DirectionChange(TEXT("HM_010"), TEXT("Mudança de direção de 135 graus"), 135.0, 2.0f));
		Tests.Add(DirectionChange(TEXT("HM_011"), TEXT("Reversão de 180 graus"), 180.0, 2.0f));

		{
			// Vai a 9,9 m à direita e volta; termina 1,1 m à direita do marcador.
			FHMTestDefinition Test = Define(TEXT("HM_012"), TEXT("Deslocamento lateral"), TEXT("Pivot.Start"), true,
				TEXT("Corrida lateral para a direita e, sem pausa, para a esquerda, com o corpo voltado para a frente."),
				TEXT("Desloca-se de lado na velocidade lateral de referência sem girar o corpo."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Right"), 3.0f, 90.0), Move(TEXT("Left"), 2.8f, -90.0), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Right"), &SidewaysSpeed), TravelHeading(TEXT("Right"), 90.0), BodyYaw(TEXT("Right"), 0.0),
				SteadySpeed(TEXT("Left"), &SidewaysSpeed), TravelHeading(TEXT("Left"), -90.0), BodyYaw(TEXT("Left"), 0.0),
				BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Primeiro avança 11 m: não há garantia de espaço atrás do marcador. Termina 2,4 m à frente dele.
			FHMTestDefinition Test = Define(TEXT("HM_013"), TEXT("Deslocamento para trás"), TEXT("Pivot.Start"), true,
				TEXT("Corre para a frente, para, e então corre de costas com o corpo voltado para a frente."),
				TEXT("Desloca-se para trás na velocidade de referência sem girar o corpo."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Forward"), 2.4f), Wait(TEXT("Pause"), 1.0f), Move(TEXT("Backward"), 3.0f, 180.0), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Backward"), &BackwardSpeed), TravelHeading(TEXT("Backward"), 180.0), BodyYaw(TEXT("Backward"), 0.0),
				BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Extremos: 14,9 m à frente, 6,9 m à direita e 0,2 m à esquerda.
			FHMTestDefinition Test = Define(TEXT("HM_014"), TEXT("Deslocamento diagonal"), TEXT("Pivot.Start"), true,
				TEXT("Três diagonais seguidas (frente-direita, frente-esquerda, trás-direita) com o corpo voltado para a frente."),
				TEXT("Segue cada diagonal sem girar o corpo; para trás usa a velocidade de costas."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("ForwardRight"), 2.2f, 45.0), Move(TEXT("ForwardLeft"), 2.2f, -45.0),
				Move(TEXT("BackRight"), 1.8f, 135.0), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("ForwardRight"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("ForwardRight"), 45.0),
				BodyYaw(TEXT("ForwardRight"), 0.0), TravelHeading(TEXT("ForwardLeft"), -45.0), BodyYaw(TEXT("ForwardLeft"), 0.0),
				SteadySpeed(TEXT("BackRight"), &BackwardSpeed), TravelHeading(TEXT("BackRight"), 135.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddCrouchAndJumpTests(TArray<FHMTestDefinition>& Tests)
	{
		using namespace HumanMotion::Checks;
		{
			FHMTestDefinition Test = Define(TEXT("HM_015"), TEXT("Agachar e levantar"), TEXT("Track.Start"), false,
				TEXT("Agacha e levanta duas vezes, sem se deslocar."),
				TEXT("A cápsula agacha e volta a ficar de pé; o personagem não sai do lugar."));
			Test.Requires = EHMTestCapability::Crouch;
			Test.Steps = { Wait(TEXT("Idle"), 1.0f), Wait(TEXT("Crouch1"), 2.0f, true), Wait(TEXT("Stand1"), 1.5f), Wait(TEXT("Crouch2"), 1.5f, true), Wait(TEXT("Stand2"), 2.0f) };
			Test.Checks = { CrouchesDuring(TEXT("Crouch1")), CrouchesDuring(TEXT("Crouch2")), StandsAtEnd(), StaysStill(), BecomesAirborne(false) };
			AddCommonChecks(Test, false);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança cerca de 11 m.
			FHMTestDefinition Test = Define(TEXT("HM_016"), TEXT("Movimento agachado"), TEXT("Track.Start"), false,
				TEXT("Agacha, anda agachado por cinco segundos, para e levanta."),
				TEXT("Mantém a velocidade agachada de referência e termina de pé."));
			Test.Requires = EHMTestCapability::Crouch;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Wait(TEXT("Crouch"), 1.0f, true), Move(TEXT("CrouchMove"), 5.0f, 0.0, EGait::Crouch),
				Wait(TEXT("CrouchStop"), 1.0f, true), Wait(TEXT("Stand"), 1.5f) };
			Test.Checks = { CrouchesDuring(TEXT("Crouch")), CrouchesDuring(TEXT("CrouchMove")), SteadySpeed(TEXT("CrouchMove"), ForwardSpeed(EGait::Crouch)),
				TravelHeading(TEXT("CrouchMove"), 0.0), BecomesAirborne(false), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			FHMTestDefinition Test = Define(TEXT("HM_017"), TEXT("Pulo parado"), TEXT("Track.Start"), false,
				TEXT("Um pulo sem entrada de movimento."),
				TEXT("Sai do chão, aterrissa no mesmo lugar e na mesma altura."));
			Test.Requires = EHMTestCapability::Jump;
			Test.Steps = { Wait(TEXT("Idle"), 0.8f), WithJump(Wait(TEXT("Jump"), 2.0f)), Wait(TEXT("Land"), 1.2f) };
			Test.Checks = { BecomesAirborne(), LandsAgain(), HeightChange(0.0, 3.0), StaysStill(15.0), StopsAtEnd() };
			AddCommonChecks(Test, false);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança cerca de 22 m dos 60 m livres.
			FHMTestDefinition Test = Define(TEXT("HM_018"), TEXT("Pulo em movimento"), TEXT("Track.Start"), false,
				TEXT("Um pulo durante a corrida, mantendo a entrada para a frente."),
				TEXT("Sai do chão, aterrissa e segue correndo na velocidade de referência."));
			Test.Requires = EHMTestCapability::Jump;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Run"), 1.5f), WithJump(Move(TEXT("Jump"), 1.5f)), Move(TEXT("RunOut"), 1.5f), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Run"), ForwardSpeed(EGait::Run)), BecomesAirborne(), LandsAgain(), HeightChange(0.0, 3.0),
				SteadySpeed(TEXT("RunOut"), ForwardSpeed(EGait::Run)), TravelHeading(TEXT("RunOut"), 0.0), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddSlopeAndStairTests(TArray<FHMTestDefinition>& Tests)
	{
		using namespace HumanMotion::Checks;

		// 8 m a 15 graus sobem 207 cm se medidos sobre a rampa e 214 cm se medidos na horizontal; a tolerância cobre os dois.
		constexpr double RampHeight = 210.0;
		constexpr double RampTolerance = 12.0;
		constexpr double StairHeight = 12.0 * 18.0;
		// Subir degraus consome parte do deslocamento de cada frame.
		constexpr double StairSpeedTolerance = 0.20;
		{
			// Termina a 12,1 m do marcador: a plataforma vai de 11,0 a 14,0 m. Um erro de 5% na velocidade ainda para nela.
			FHMTestDefinition Test = Define(TEXT("HM_019"), TEXT("Subir rampa de 15 graus"), TEXT("Ramp15.Bottom"), false,
				TEXT("Sobe a rampa andando, passa a correr no meio dela e para na plataforma do topo."),
				TEXT("Permanece no chão e chega ao topo sem perder velocidade."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("WalkUp"), 3.0f, 0.0, EGait::Walk), Move(TEXT("RunUp"), 1.25f), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SlopeDuring(TEXT("WalkUp"), 15.0), SlopeDuring(TEXT("RunUp"), 15.0), HeightChange(RampHeight, RampTolerance),
				SteadySpeed(TEXT("WalkUp"), ForwardSpeed(EGait::Walk)), SteadySpeed(TEXT("RunUp"), ForwardSpeed(EGait::Run)),
				TravelHeading(TEXT("WalkUp"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Termina a 11,1 m do marcador: a rampa acaba perto de 9,5 m e há ao menos 3 m de piso plano depois dela.
			FHMTestDefinition Test = Define(TEXT("HM_020"), TEXT("Descer rampa de 15 graus"), TEXT("Ramp15.Top"), false,
				TEXT("Desce a rampa andando, passa a correr no meio dela e para no piso plano."),
				TEXT("Acompanha o piso sem perder contato com o chão."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("WalkDown"), 2.5f, 0.0, EGait::Walk), Move(TEXT("RunDown"), 1.25f), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SlopeDuring(TEXT("WalkDown"), 15.0), SlopeDuring(TEXT("RunDown"), 15.0), HeightChange(-RampHeight, RampTolerance),
				SteadySpeed(TEXT("WalkDown"), ForwardSpeed(EGait::Walk)), SteadySpeed(TEXT("RunDown"), ForwardSpeed(EGait::Run)),
				TravelHeading(TEXT("WalkDown"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Vai a 6,4 m à direita, com 8 m de rampa disponíveis, e volta a 1,1 m.
			FHMTestDefinition Test = Define(TEXT("HM_021"), TEXT("Lateral na rampa"), TEXT("Ramp15.Side"), true,
				TEXT("Corrida lateral de ida e volta atravessando a rampa, com o corpo voltado para cima dela."),
				TEXT("Atravessa em curva de nível, sem escorregar rampa abaixo."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Right"), 2.0f, 90.0), Move(TEXT("Left"), 1.8f, -90.0), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SlopeDuring(TEXT("Right"), 15.0), SlopeDuring(TEXT("Left"), 15.0), HeightChange(0.0, 10.0),
				SteadySpeed(TEXT("Right"), &SidewaysSpeed), TravelHeading(TEXT("Right"), 90.0), TravelHeading(TEXT("Left"), -90.0),
				BodyYaw(TEXT("Right"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Termina a 9,3 m do marcador: a plataforma vai de cerca de 7,8 a 10,3 m. 10% mais lento ainda chega a ela.
			FHMTestDefinition Test = Define(TEXT("HM_022"), TEXT("Subir escada"), TEXT("Stairs18.Bottom"), false,
				TEXT("Sobe andando 8 degraus, um patamar e mais 4 degraus de 18 cm."),
				TEXT("Chega à plataforma do topo sem parar nem sair do chão."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Climb"), 4.7f, 0.0, EGait::Walk), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { HeightChange(StairHeight, 10.0), SteadySpeed(TEXT("Climb"), ForwardSpeed(EGait::Walk), StairSpeedTolerance),
				TravelHeading(TEXT("Climb"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança 7,7 m. A escada ocupa 4,8 m; sobra para qualquer posição do marcador na plataforma de 2,5 m.
			FHMTestDefinition Test = Define(TEXT("HM_023"), TEXT("Descer escada"), TEXT("Stairs18.Top"), false,
				TEXT("Desce andando 4 degraus, um patamar e mais 8 degraus de 18 cm."),
				TEXT("Chega ao piso acompanhando os degraus, sem cair de um para o outro."));
			Test.Requires = EHMTestCapability::Walk;
			Test.bFixedRoute = true;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Descend"), 3.9f, 0.0, EGait::Walk), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { HeightChange(-StairHeight, 10.0), SteadySpeed(TEXT("Descend"), ForwardSpeed(EGait::Walk), StairSpeedTolerance),
				TravelHeading(TEXT("Descend"), 0.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddObstacleTests(TArray<FHMTestDefinition>& Tests)
	{
		using namespace HumanMotion::Checks;
		{
			// O contato acontece por volta de 1,25 s de corrida, antes do fim de Approach.
			FHMTestDefinition Test = Define(TEXT("HM_024"), TEXT("Correr contra a parede"), TEXT("Wall.Front"), false,
				TEXT("Corre de frente até uma parede plana e continua empurrando por dois segundos."),
				TEXT("O movimento é bloqueado: o personagem fica encostado, sem atravessar nem escalar."));
			Test.bFixedRoute = true;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Approach"), 1.5f), Move(TEXT("Push"), 2.0f), Wait(TEXT("Stop"), 1.0f) };
			Test.Checks = { DistanceAtLeast(350.0), BlockedByWall(TEXT("Push"), 25.0), NeverAdvancesBeyond(500.0), PlaysNoMontage(), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			FHMTestDefinition Test = Define(TEXT("HM_025"), TEXT("Aproximação de obstáculo comum"), TEXT("Obstacle.Generic75"), false,
				TEXT("Corre de encontro a uma caixa de 75 cm sem suporte a transposição, sem apertar nenhum botão."),
				TEXT("A colisão comum para o personagem ou o faz deslizar rente à caixa. Nenhuma transposição é acionada."));
			Test.bFixedRoute = true;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Approach"), 1.5f), Move(TEXT("Push"), 1.5f), Wait(TEXT("Stop"), 1.0f) };
			// O limite é a face da caixa, a 4 m: deslizar para o lado é aceitável, entrar nela não.
			Test.Checks = { DistanceAtLeast(250.0), NeverAdvancesBeyond(400.0), PlaysNoMontage(), HeightChange(0.0, 3.0), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			/*
			 * A ação é acionada a cerca de 1,8 m da face, já em velocidade de corrida. Manter a entrada leva o personagem a
			 * passar por cima do bloco (4 a 5 m) e descer do outro lado; termina cerca de 5 m depois dele.
			 */
			FHMTestDefinition Test = Define(TEXT("HM_026"), TEXT("Transposição de bloco preparado"), TEXT("Obstacle.Traverse100"), false,
				TEXT("Corre até um bloco de 1 m compatível com transposição, aciona a ação e segue em frente."),
				TEXT("Um montage de transposição leva o personagem por cima do bloco, e ele termina no piso do outro lado."));
			Test.Requires = EHMTestCapability::Traverse;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Approach"), 0.75f), WithTraverse(Move(TEXT("Traverse"), 1.5f)), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { PlaysMontage(), AdvancesAtLeast(530.0), HeightChange(0.0, 10.0), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	void AddCompositeTests(TArray<FHMTestDefinition>& Tests)
	{
		using namespace HumanMotion::Checks;
		{
			// Avança cerca de 23 m dos 60 m livres.
			FHMTestDefinition Test = Define(TEXT("HM_027"), TEXT("Transição andar e correr"), TEXT("Track.Start"), false,
				TEXT("Anda, passa a correr e volta a andar, sem parar."),
				TEXT("Estabiliza na velocidade de cada marcha."));
			Test.Requires = EHMTestCapability::Walk;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Walk1"), 2.5f, 0.0, EGait::Walk), Move(TEXT("Run"), 2.5f), Move(TEXT("Walk2"), 2.5f, 0.0, EGait::Walk), StopFrom(TEXT("Stop"), 1.5f, EGait::Walk) };
			Test.Checks = { SteadySpeed(TEXT("Walk1"), ForwardSpeed(EGait::Walk)), SteadySpeed(TEXT("Run"), ForwardSpeed(EGait::Run)),
				SteadySpeed(TEXT("Walk2"), ForwardSpeed(EGait::Walk)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Avança cerca de 39 m dos 60 m livres.
			FHMTestDefinition Test = Define(TEXT("HM_028"), TEXT("Transição correr e sprint"), TEXT("Track.Start"), false,
				TEXT("Corre, passa ao sprint e volta a correr, sem parar."),
				TEXT("Estabiliza na velocidade de cada marcha."));
			Test.Requires = EHMTestCapability::Sprint;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Run1"), 2.0f), Move(TEXT("Sprint"), 2.5f, 0.0, EGait::Sprint), Move(TEXT("Run2"), 2.5f), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Run1"), ForwardSpeed(EGait::Run)), SteadySpeed(TEXT("Sprint"), ForwardSpeed(EGait::Sprint)),
				SteadySpeed(TEXT("Run2"), ForwardSpeed(EGait::Run)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			/*
			 * 500 cm/s a 100 graus/s dão um raio de 2,9 m. Durante a aceleração o controle gira a 75 graus/s para que o
			 * círculo fique centrado à direita do marcador: ocupa 3,1 m para trás, 2,7 m à frente e 5,9 m à direita.
			 */
			FHMTestDefinition Test = Define(TEXT("HM_029"), TEXT("Movimento circular contínuo"), TEXT("Circle.Start"), false,
				TEXT("Duas voltas completas correndo, com a câmera girando para a direita a velocidade constante."),
				TEXT("Mantém a velocidade de corrida e uma trajetória circular regular."));
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), MoveTurning(TEXT("Enter"), 0.65f, 75.0f), MoveTurning(TEXT("Circle"), 7.2f, 100.0f), Wait(TEXT("Stop"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Circle"), ForwardSpeed(EGait::Run)), TurnsThrough(TEXT("Circle"), 720.0, 36.0), DistanceAtLeast(3000.0, ForwardSpeed(EGait::Run)), BecomesAirborne(false), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
		{
			// Extremos: 9,2 m à frente e 15,1 m à direita; termina 3,8 m à direita do marcador.
			FHMTestDefinition Test = Define(TEXT("HM_030"), TEXT("Sequência combinada"), TEXT("Pivot.Start"), false,
				TEXT("Anda, corre, vira à direita, acelera em sprint, reverte, pula, agacha e levanta, sem pausas."),
				TEXT("Cada comando é atendido no tempo e o personagem termina parado e de pé."));
			Test.Requires = EHMTestCapability::Walk | EHMTestCapability::Sprint | EHMTestCapability::Crouch | EHMTestCapability::Jump;
			Test.Steps = { Wait(TEXT("Idle"), 0.5f), Move(TEXT("Walk"), 1.3f, 0.0, EGait::Walk), Move(TEXT("Run"), 1.3f), Move(TEXT("TurnRight"), 1.3f, 90.0),
				Move(TEXT("Sprint"), 1.2f, 90.0, EGait::Sprint), Move(TEXT("Reverse"), 1.4f, -90.0), WithJump(Move(TEXT("Jump"), 1.4f, -90.0)),
				Wait(TEXT("Crouch"), 1.0f, true), Wait(TEXT("Stand"), 1.5f) };
			Test.Checks = { SteadySpeed(TEXT("Walk"), ForwardSpeed(EGait::Walk)), SteadySpeed(TEXT("Run"), ForwardSpeed(EGait::Run)),
				TravelHeading(TEXT("TurnRight"), 90.0), SteadySpeed(TEXT("Sprint"), ForwardSpeed(EGait::Sprint)), TravelHeading(TEXT("Reverse"), -90.0),
				BecomesAirborne(), LandsAgain(), CrouchesDuring(TEXT("Crouch")), HeightChange(0.0, 3.0), StandsAtEnd(), StopsAtEnd() };
			AddCommonChecks(Test);
			Tests.Add(MoveTemp(Test));
		}
	}

	TArray<FHMTestDefinition> BuildAll()
	{
		TArray<FHMTestDefinition> Tests;
		Tests.Reserve(119);
		AddStraightTests(Tests);
		AddDirectionTests(Tests);
		AddCrouchAndJumpTests(Tests);
		AddSlopeAndStairTests(Tests);
		AddObstacleTests(Tests);
		AddCompositeTests(Tests);
		AddLocomotionPhase2Tests(Tests);
		AddBodyControlTests(Tests);
		AddLocomotionPhase21Tests(Tests);
		AddInteractionTests(Tests);
		return Tests;
	}
}

const TArray<FHMTestDefinition>& FHMTestLibrary::GetAll()
{
	static const TArray<FHMTestDefinition> Tests = HumanMotion::TestLibraryPrivate::BuildAll();
	return Tests;
}

const FHMTestDefinition* FHMTestLibrary::Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FHMTestDefinition& Test) { return Test.Id == Id; });
}

namespace HumanMotion::Checks
{
	FCheck SteadySpeed(FName Step, TFunction<float(const UHMInputProfile&)> Reference, double Tolerance)
	{
		return [Step, Reference = MoveTemp(Reference), Tolerance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const double Target = Reference(Observation.Input);
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Velocidade estável em %s"), *Step.ToString()), true,
				Target > 0.0 ? FString::Printf(TEXT("%.0f a %.0f cm/s"), Target * (1.0 - Tolerance), Target * (1.0 + Tolerance)) : FString(TEXT("sem referência")));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 1.0 / 3.0);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			const double Speed = MedianOf(Samples, [](const FHMFrameSample& Sample) { return Sample.HorizontalSpeed; });
			const FString Observed = FString::Printf(TEXT("%.1f cm/s"), Speed);
			if (Target <= 0.0)
			{
				return Skip(Out, FString::Printf(TEXT("%s; o perfil de entrada não declara a velocidade"), *Observed));
			}
			return Decide(Out, FMath::Abs(Speed - Target) <= Target * Tolerance, Observed);
		};
	}

	FCheck StopsAtEnd(double MaxSpeed)
	{
		return [MaxSpeed](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(TEXT("Parado ao final"), true, FString::Printf(TEXT("até %.0f cm/s"), MaxSpeed));
			const FSampleList Samples = FinalSamples(Observation);
			if (Samples.IsEmpty())
			{
				return Skip(Out, TEXT("sem amostras válidas"));
			}
			double Fastest = 0.0;
			for (const FHMFrameSample* Sample : Samples)
			{
				Fastest = FMath::Max(Fastest, Sample->HorizontalSpeed);
			}
			return Decide(Out, Fastest <= MaxSpeed, FString::Printf(TEXT("%.1f cm/s"), Fastest));
		};
	}

	FCheck StaysStill(double MaxDistance)
	{
		return [MaxDistance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(TEXT("Não sai do lugar"), true, FString::Printf(TEXT("até %.0f cm do ponto inicial"), MaxDistance));
			const FSampleList Valid = ValidSamples(Observation);
			if (Valid.IsEmpty())
			{
				return Skip(Out, TEXT("sem amostras válidas"));
			}
			double Farthest = 0.0;
			for (const FHMFrameSample* Sample : Valid)
			{
				Farthest = FMath::Max(Farthest, FVector::Dist2D(Sample->ActorLocation, Valid[0]->ActorLocation));
			}
			return Decide(Out, Farthest <= MaxDistance, FString::Printf(TEXT("%.1f cm"), Farthest));
		};
	}

	FCheck DistanceAtLeast(double Distance, TFunction<float(const UHMInputProfile&)> Reference)
	{
		return [Distance, Reference = MoveTemp(Reference)](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			double Required = Distance;
			const double OriginalSpeed = Reference && Observation.Original ? Reference(*Observation.Original) : 0.0;
			const double Speed = OriginalSpeed > 0.0 ? Reference(Observation.Input) : 0.0;
			if (Speed > 0.0)
			{
				Required *= Speed / OriginalSpeed;
			}
			const double Travelled = Observation.Summary.Motion.DistanceTravelled;
			return Decide(MakeCheck(TEXT("Distância percorrida"), true, FString::Printf(TEXT("ao menos %.0f cm"), Required)),
				Travelled >= Required, FString::Printf(TEXT("%.0f cm"), Travelled));
		};
	}

	FCheck TravelHeading(FName Step, double ExpectedDegrees, double ToleranceDegrees)
	{
		return [Step, ExpectedDegrees, ToleranceDegrees](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Direção do deslocamento em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%.0f ± %.0f graus em relação ao marcador"), ExpectedDegrees, ToleranceDegrees));
			const FSampleList Samples = TailFraction(Observation.SamplesInStep(Step), 2.0 / 3.0);
			if (Samples.Num() < 2)
			{
				return SkipStep(Out, Step);
			}
			const FVector Travel = Samples.Last()->ActorLocation - Samples[0]->ActorLocation;
			if (Travel.Size2D() < 20.0)
			{
				return Decide(Out, false, FString::Printf(TEXT("deslocou-se só %.1f cm"), Travel.Size2D()));
			}
			const double Heading = FRotator::NormalizeAxis(Travel.Rotation().Yaw - MarkerYaw(ValidSamples(Observation)));
			return Decide(Out, FMath::Abs(FRotator::NormalizeAxis(Heading - ExpectedDegrees)) <= ToleranceDegrees,
				FString::Printf(TEXT("%.1f graus"), Heading));
		};
	}

	FCheck BecomesAirborne(bool bExpected)
	{
		return [bExpected](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(bExpected ? TEXT("Sai do chão") : TEXT("Permanece no chão"), true,
				bExpected ? FString::Printf(TEXT("ao menos %.2f s no ar"), MinAirborneSeconds) : FString::Printf(TEXT("menos de %.2f s no ar"), MinAirborneSeconds));
			const FSampleList Valid = ValidSamples(Observation);
			if (Valid.IsEmpty())
			{
				return Skip(Out, TEXT("sem amostras válidas"));
			}
			const double Airborne = AirborneSeconds(Valid);
			double Highest = 0.0;
			for (const FHMFrameSample* Sample : Valid)
			{
				Highest = FMath::Max(Highest, Sample->ActorLocation.Z - Valid[0]->ActorLocation.Z);
			}
			return Decide(Out, (Airborne >= MinAirborneSeconds) == bExpected,
				FString::Printf(TEXT("%.2f s no ar, altura máxima de %.0f cm acima do início"), Airborne, Highest));
		};
	}

	FCheck LandsAgain()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(TEXT("Volta ao chão"), true, TEXT("no chão ao final"));
			const FSampleList Samples = FinalSamples(Observation);
			if (Samples.IsEmpty() || AirborneSeconds(ValidSamples(Observation)) < MinAirborneSeconds)
			{
				return Skip(Out, TEXT("não saiu do chão"));
			}
			const bool bGrounded = !Samples.ContainsByPredicate([](const FHMFrameSample* Sample) { return !Sample->bOnGround; });
			return Decide(Out, bGrounded, bGrounded ? TEXT("no chão") : TEXT("ainda no ar"));
		};
	}

	FCheck CrouchesDuring(FName Step)
	{
		return [Step](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			// O início do passo inclui a reação ao comando.
			constexpr double ReactionSeconds = 0.3;
			constexpr double MinFraction = 0.9;

			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Agachado em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("ao menos %.0f%% do passo após %.1f s"), MinFraction * 100.0, ReactionSeconds));
			const FSampleList InStep = Observation.SamplesInStep(Step);
			const FSampleList Samples = InStep.IsEmpty() ? FSampleList() : SamplesSince(InStep, InStep[0]->Time + ReactionSeconds);
			if (Samples.IsEmpty())
			{
				return SkipStep(Out, Step);
			}
			int32 NumCrouched = 0;
			for (const FHMFrameSample* Sample : Samples)
			{
				NumCrouched += Sample->bCrouched ? 1 : 0;
			}
			const double Fraction = static_cast<double>(NumCrouched) / Samples.Num();
			return Decide(Out, Fraction >= MinFraction, FString::Printf(TEXT("%.0f%%"), Fraction * 100.0));
		};
	}

	FCheck StandsAtEnd()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(TEXT("De pé ao final"), true, TEXT("de pé"));
			const FSampleList Samples = FinalSamples(Observation);
			if (Samples.IsEmpty())
			{
				return Skip(Out, TEXT("sem amostras válidas"));
			}
			const bool bCrouched = Samples.ContainsByPredicate([](const FHMFrameSample* Sample) { return Sample->bCrouched; });
			return Decide(Out, !bCrouched, bCrouched ? TEXT("agachado") : TEXT("de pé"));
		};
	}

	FCheck HeightChange(double Expected, double Tolerance)
	{
		return [Expected, Tolerance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(TEXT("Variação de altura"), true, FString::Printf(TEXT("%.0f ± %.0f cm"), Expected, Tolerance));
			const FSampleList Valid = ValidSamples(Observation);
			if (Valid.IsEmpty())
			{
				return Skip(Out, TEXT("sem amostras válidas"));
			}
			const double Change = Valid.Last()->ActorLocation.Z - Valid[0]->ActorLocation.Z;
			return Decide(Out, FMath::Abs(Change - Expected) <= Tolerance, FString::Printf(TEXT("%.1f cm"), Change));
		};
	}

	FCheck SlopeDuring(FName Step, double ExpectedDegrees, double Tolerance)
	{
		return [Step, ExpectedDegrees, Tolerance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			// Os passos começam ou terminam em piso plano; abaixo disto o personagem não está na rampa.
			static constexpr double MinSlope = 1.0;
			static constexpr double MinSeconds = 0.3;

			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Inclinação do piso em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("%.1f ± %.1f graus por ao menos %.1f s"), ExpectedDegrees, Tolerance, MinSeconds));
			const FSampleList Known = Observation.SamplesInStep(Step).FilterByPredicate([](const FHMFrameSample* Sample)
			{
				return Sample->Has(EHMDataField::FloorNormal) && Sample->bOnGround;
			});
			if (Known.IsEmpty())
			{
				return Skip(Out, TEXT("normal do piso indisponível"));
			}
			const FSampleList Sloped = Known.FilterByPredicate([](const FHMFrameSample* Sample) { return Sample->FloorSlope >= MinSlope; });
			double Seconds = 0.0;
			for (const FHMFrameSample* Sample : Sloped)
			{
				Seconds += Sample->DeltaTime;
			}
			if (Seconds < MinSeconds)
			{
				return Decide(Out, false, FString::Printf(TEXT("só %.2f s em piso inclinado"), Seconds));
			}
			const double Slope = MedianOf(Sloped, [](const FHMFrameSample& Sample) { return Sample.FloorSlope; });
			return Decide(Out, FMath::Abs(Slope - ExpectedDegrees) <= Tolerance, FString::Printf(TEXT("%.1f graus por %.2f s"), Slope, Seconds));
		};
	}

	FCheck PlaysMontage()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			return Decide(MakeCheck(TEXT("Transposição acionada"), true, TEXT("ao menos um montage")),
				!Observation.Summary.Montages.IsEmpty(), DescribeMontages(Observation.Summary.Montages));
		};
	}

	FCheck BlockedByWall(FName Step, double MaxDistance)
	{
		return [Step, MaxDistance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(FString::Printf(TEXT("Bloqueado em %s"), *Step.ToString()), true,
				FString::Printf(TEXT("até %.0f cm percorridos e até %.0f cm/s ao final"), MaxDistance, BlockedSpeed));
			const FSampleList Samples = Observation.SamplesInStep(Step);
			if (Samples.Num() < 2)
			{
				return SkipStep(Out, Step);
			}
			double Path = 0.0;
			for (int32 Index = 1; Index < Samples.Num(); ++Index)
			{
				Path += FVector::Dist2D(Samples[Index]->ActorLocation, Samples[Index - 1]->ActorLocation);
			}
			const double Speed = MedianOf(TailFraction(Samples, 0.25), [](const FHMFrameSample& Sample) { return Sample.HorizontalSpeed; });
			return Decide(Out, Path <= MaxDistance && Speed <= BlockedSpeed, FString::Printf(TEXT("%.1f cm, %.1f cm/s"), Path, Speed));
		};
	}

	FCheck DataIntegrity()
	{
		return [](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeCheck(TEXT("Integridade dos dados"), true,
				TEXT("todos os passos amostrados, sem frame inválido, valor não finito ou descontinuidade"));

			static const FName StepEvent(TEXT("Step"));
			static const FName RepositionEvent(TEXT("Reposition"));
			TArray<double> StepTimes;
			TArray<double> RepositionTimes;
			for (const FHMTelemetryEvent& Event : Observation.Events)
			{
				if (Event.Name == StepEvent)
				{
					StepTimes.Add(Event.Time);
				}
				else if (Event.Name == RepositionEvent)
				{
					RepositionTimes.Add(Event.Time);
				}
			}
			// Um passo que reposiciona o personagem recomeça a coleta, e o aquecimento com ela. O teleporte é do teste, não do personagem.
			const auto IsRepositioning = [&RepositionTimes](const double Time)
			{
				const int32 Last = Algo::UpperBound(RepositionTimes, Time) - 1;
				return RepositionTimes.IsValidIndex(Last) && Time - RepositionTimes[Last] <= WarmupSeconds;
			};
			if (Observation.Samples.IsEmpty() || StepTimes.IsEmpty())
			{
				FHMCheckResult Judged = Out;
				Judged.bCollectionFailure = true;
				return Decide(Judged, false, FString::Printf(TEXT("%d amostras e %d passos registrados"), Observation.Samples.Num(), StepTimes.Num()));
			}

			const double Warm = FMath::Max(Observation.Samples[0].Time, StepTimes[0]) + WarmupSeconds;
			TArray<int32> SamplesPerStep;
			SamplesPerStep.SetNumZeroed(StepTimes.Num());
			int32 NumInvalid = 0;
			int32 NumNonFinite = 0;
			int32 NumJumps = 0;
			FString FirstInvalid;
			const FHMFrameSample* Previous = nullptr;
			for (const FHMFrameSample& Sample : Observation.Samples)
			{
				NumNonFinite += HasOnlyFiniteValues(Sample) ? 0 : 1;
				if (!Sample.bValid)
				{
					if (Sample.Time > Warm && !IsRepositioning(Sample.Time))
					{
						if (NumInvalid == 0)
						{
							FirstInvalid = FString::Printf(TEXT(" (o primeiro em %.2f s, com delta de %.0f ms)"), Sample.Time, Sample.DeltaTime * 1000.0);
						}
						++NumInvalid;
					}
					Previous = nullptr;
					continue;
				}
				if (Previous && Sample.Time > Warm && Sample.DeltaTime > UE_DOUBLE_SMALL_NUMBER
					&& FVector::Dist(Sample.ActorLocation, Previous->ActorLocation) > MaxPlausibleActorSpeed * Sample.DeltaTime)
				{
					++NumJumps;
				}
				Previous = &Sample;

				const int32 StepIndex = Algo::UpperBound(StepTimes, Sample.Time) - 1;
				if (SamplesPerStep.IsValidIndex(StepIndex))
				{
					++SamplesPerStep[StepIndex];
				}
			}

			int32 NumTeleports = 0;
			for (const FHMTelemetryEvent& Event : Observation.Events)
			{
				NumTeleports += Event.Name == HumanMotion::Events::Teleport && Event.Time > Warm && !IsRepositioning(Event.Time) ? 1 : 0;
			}
			int32 NumEmptySteps = 0;
			for (const int32 Count : SamplesPerStep)
			{
				NumEmptySteps += Count == 0 ? 1 : 0;
			}

			const bool bPassed = NumInvalid == 0 && NumNonFinite == 0 && NumJumps == 0 && NumTeleports == 0 && NumEmptySteps == 0;
			// Salto de posição e teleporte podem ser do personagem; o resto é da coleta.
			FHMCheckResult Judged = Out;
			Judged.bCollectionFailure = !bPassed && NumJumps == 0 && NumTeleports == 0;
			return Decide(Judged, bPassed, FString::Printf(
				TEXT("%d amostras; %d inválidas após o aquecimento%s; %d com valor não finito; %d saltos de posição; %d teleportes; %d passos sem amostra"),
				Observation.Samples.Num(), NumInvalid, *FirstInvalid, NumNonFinite, NumJumps, NumTeleports, NumEmptySteps));
		};
	}

	FCheck FootSlideP95(double MaxSpeed)
	{
		return [MaxSpeed](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			return JudgeFeet(MakeQualityCheck(TEXT("Deslizamento dos pés (p95)"), GET_MEMBER_NAME_CHECKED(FHMOriginalReference, FootSlideP95), FString::Printf(TEXT("até %.0f cm/s em cada pé"), MaxSpeed)),
				Observation.Summary.FootLeft.SlideSpeed, Observation.Summary.FootRight.SlideSpeed, &FHMDistribution::P95, MaxSpeed, TEXT("cm/s"));
		};
	}

	FCheck StancePathMedian(double MaxDistance)
	{
		return [MaxDistance](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			return JudgeFeet(MakeQualityCheck(TEXT("Deslocamento por apoio (mediana)"), GET_MEMBER_NAME_CHECKED(FHMOriginalReference, StancePathMedian), FString::Printf(TEXT("até %.0f cm em cada pé"), MaxDistance)),
				Observation.Summary.FootLeft.StancePath, Observation.Summary.FootRight.StancePath, &FHMDistribution::Median, MaxDistance, TEXT("cm"));
		};
	}

	FCheck FootPenetrationP95(double MaxDepth)
	{
		return [MaxDepth](const FHMTestObservation& Observation) -> FHMCheckResult
		{
			using namespace HumanMotion::TestLibraryPrivate;
			const FHMCheckResult Out = MakeQualityCheck(TEXT("Penetração dos pés no piso (p95)"), GET_MEMBER_NAME_CHECKED(FHMOriginalReference, FootPenetrationP95), FString::Printf(TEXT("até %.0f cm"), MaxDepth));
			const FHMDistribution& Penetration = Observation.Summary.Motion.FootPenetration;
			if (!Penetration.IsValid())
			{
				return Skip(Out, TEXT("altura da sola indisponível"));
			}
			FHMCheckResult Judged = Out;
			Judged.Value = Penetration.P95;
			return Decide(Judged, Penetration.P95 <= MaxDepth, FString::Printf(TEXT("%.1f cm (n=%d)"), Penetration.P95, Penetration.NumSamples));
		};
	}
}
