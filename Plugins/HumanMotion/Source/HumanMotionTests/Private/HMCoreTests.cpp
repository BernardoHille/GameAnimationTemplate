// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Containers/StringConv.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "HMRunJournal.h"
#include "HMTestLibrary.h"
#include "HMTestSettings.h"
#include "Input/HMInputProfile.h"
#include "Internationalization/Regex.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/Csv/CsvParser.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Telemetry/HMFootSlideAnalyzer.h"
#include "Telemetry/HMMotionAnalysis.h"
#include "Telemetry/HMSkeletonProfile.h"
#include "Telemetry/HMStatistics.h"
#include "Telemetry/HMTelemetryExporter.h"
#include "Telemetry/HMTelemetryTypes.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Os valores esperados foram calculados à mão a partir da definição de cada métrica, nunca copiados da saída do código.
 */
namespace HumanMotion::CoreTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double Frame60 = 1.0 / 60.0;

	// --- Pé sintético -------------------------------------------------------------------------------------------

	// Pé de 21 cm apontando para +X: calcanhar em 0, ball em 15, ponta em 21. O osso ball fica 3 cm acima da sola.
	constexpr double BallOffset = 15.0;
	constexpr double ToeOffset = 21.0;
	constexpr double BallBoneHeight = 3.0;

	FHMFootInput MakeFlatFoot(const FVector& Heel, float Contact = 1.0f)
	{
		FHMFootInput Input;
		Input.SolePoints.Add(Heel);
		Input.SolePoints.Add(Heel + FVector(BallOffset, 0.0, 0.0));
		Input.SolePoints.Add(Heel + FVector(ToeOffset, 0.0, 0.0));
		Input.SoleHeights.Init(0.0, 3);
		Input.BallBone = Heel + FVector(BallOffset, 0.0, BallBoneHeight);
		Input.NormalizedContact = Contact;
		Input.bHasContactCurve = true;
		return Input;
	}

	/** Pé rígido girado em torno de um ponto da sola que permanece parado. Ângulo positivo levanta a ponta. */
	FHMFootInput MakePitchedFoot(double PivotOffset, double PitchDegrees)
	{
		const double Cosine = FMath::Cos(FMath::DegreesToRadians(PitchDegrees));
		const double Sine = FMath::Sin(FMath::DegreesToRadians(PitchDegrees));
		const auto Transform = [&](double Along, double Up)
		{
			const double Lever = Along - PivotOffset;
			return FVector(PivotOffset + Lever * Cosine - Up * Sine, 0.0, Lever * Sine + Up * Cosine);
		};

		FHMFootInput Input = MakeFlatFoot(FVector::ZeroVector);
		const double Offsets[] = { 0.0, BallOffset, ToeOffset };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Input.SolePoints[Index] = Transform(Offsets[Index], 0.0);
			Input.SoleHeights[Index] = Input.SolePoints[Index].Z;
		}
		Input.BallBone = Transform(BallOffset, BallBoneHeight);
		return Input;
	}

	FHMFootSlideSettings MakeSettings(int32 WarmupSamples)
	{
		FHMFootSlideSettings Settings;
		Settings.WarmupSamples = WarmupSamples;
		return Settings;
	}

	/** Alimenta o analisador frame a frame com o contexto corrente. */
	struct FFootDriver
	{
		explicit FFootDriver(double InDeltaTime, int32 WarmupSamples = 0)
			: DeltaTime(InDeltaTime)
			, Analyzer(MakeSettings(WarmupSamples))
		{
		}

		FHMFootSlideSample Step(const FHMFootInput& Input, bool bDiscontinuity = false)
		{
			Time += bFirst ? 0.0 : DeltaTime;
			bFirst = false;

			FHMFootFrameContext Context;
			Context.DeltaTime = DeltaTime;
			Context.Time = Time;
			Context.bGrounded = bGrounded;
			Context.MovementStateKey = MovementStateKey;
			Context.bDiscontinuity = bDiscontinuity;
			return Analyzer.Update(Input, Context);
		}

		double DeltaTime = 0.0;
		FHMFootSlideAnalyzer Analyzer;
		double Time = 0.0;
		int32 MovementStateKey = 0;
		bool bGrounded = true;
		bool bFirst = true;
	};

	template <typename FootFn>
	TArray<FHMFootSlideSample> Simulate(FFootDriver& Driver, int32 NumFrames, FootFn&& MakeFoot)
	{
		TArray<FHMFootSlideSample> Samples;
		Samples.Reserve(NumFrames);
		for (int32 Index = 0; Index < NumFrames; ++Index)
		{
			Samples.Add(Driver.Step(MakeFoot(Index)));
		}
		return Samples;
	}

	int32 CountValid(const TArray<FHMFootSlideSample>& Samples)
	{
		int32 Count = 0;
		for (const FHMFootSlideSample& Sample : Samples)
		{
			Count += Sample.bValid ? 1 : 0;
		}
		return Count;
	}

	// --- Movimento sintético ------------------------------------------------------------------------------------

	// Entrada em 1,0 s; 0,1 s de latência; 500 cm/s² até 400 cm/s em 1,9 s; solta em 4,0 s; freia a 800 cm/s² até 4,5 s.
	constexpr double InputStartTime = 1.0;
	constexpr double InputReleaseTime = 4.0;

	double ProfileSpeed(double Time)
	{
		if (Time <= 1.1)
		{
			return 0.0;
		}
		if (Time <= 1.9)
		{
			return 500.0 * (Time - 1.1);
		}
		if (Time <= 4.0)
		{
			return 400.0;
		}
		return FMath::Max(0.0, 400.0 - 800.0 * (Time - 4.0));
	}

	double ProfileDistance(double Time)
	{
		if (Time <= 1.1)
		{
			return 0.0;
		}
		if (Time <= 1.9)
		{
			return 250.0 * FMath::Square(Time - 1.1);
		}
		if (Time <= 4.0)
		{
			return 160.0 + 400.0 * (Time - 1.9);
		}
		const double Braking = FMath::Min(Time - 4.0, 0.5);
		return 1000.0 + 400.0 * Braking - 400.0 * FMath::Square(Braking);
	}

	FHMFrameSample MakeMotionSample(int32 Index, double Position, double Speed)
	{
		FHMFrameSample Sample;
		Sample.FrameNumber = Index;
		Sample.Time = Index / 60.0;
		Sample.DeltaTime = Frame60;
		Sample.RealDeltaTime = Frame60;
		Sample.bValid = true;
		Sample.ActorLocation = FVector(Position, 0.0, 90.0);
		Sample.Velocity = FVector(Speed, 0.0, 0.0);
		Sample.HorizontalSpeed = Speed;
		Sample.DistanceTravelled = Position;
		Sample.bOnGround = true;
		return Sample;
	}

	/** Seis segundos do perfil a 60 Hz. */
	TArray<FHMFrameSample> MakeProfile(bool bWithDesiredDirection)
	{
		TArray<FHMFrameSample> Samples;
		for (int32 Index = 0; Index <= 360; ++Index)
		{
			const double Time = Index / 60.0;
			FHMFrameSample Sample = MakeMotionSample(Index, ProfileDistance(Time), ProfileSpeed(Time));
			if (bWithDesiredDirection)
			{
				const bool bInput = Time >= InputStartTime && Time < InputReleaseTime;
				Sample.DesiredDirection = bInput ? FVector::ForwardVector : FVector::ZeroVector;
				Sample.Available = EHMDataField::DesiredDirection;
			}
			Samples.Add(Sample);
		}
		return Samples;
	}

	FHMTelemetryEvent MakeEvent(double Time, FName Name, const FString& Detail = FString())
	{
		FHMTelemetryEvent Event;
		Event.Time = Time;
		Event.Name = Name;
		Event.Detail = Detail;
		return Event;
	}

	/** A velocidade é linear por trechos, então os cruzamentos são exatos: 1,12 s, 1,86 s e 4,49375 s. */
	void TestProfileResponse(FAutomationTestBase& Test, const FHMMotionSummary& Motion)
	{
		constexpr double TimeTolerance = 0.002;
		Test.TestTrue(TEXT("Latência disponível"), Motion.InputToMotionTime.bAvailable);
		Test.TestNearlyEqual(TEXT("Latência: 0,1 s parado + 10 cm/s a 500 cm/s²"), Motion.InputToMotionTime.Value, 0.12, TimeTolerance);
		Test.TestTrue(TEXT("Velocidade estável disponível"), Motion.SteadySpeed.bAvailable);
		Test.TestNearlyEqual(TEXT("Velocidade estável"), Motion.SteadySpeed.Value, 400.0, 1.0e-6);
		Test.TestTrue(TEXT("Tempo até a velocidade estável disponível"), Motion.TimeToSteadySpeed.bAvailable);
		Test.TestNearlyEqual(TEXT("Tempo até 95% de 400 cm/s"), Motion.TimeToSteadySpeed.Value, 0.86, TimeTolerance);
		Test.TestTrue(TEXT("Tempo de parada disponível"), Motion.ReleaseToStopTime.bAvailable);
		Test.TestNearlyEqual(TEXT("Tempo de parada: (400 - 5) / 800"), Motion.ReleaseToStopTime.Value, 0.49375, TimeTolerance);
		Test.TestTrue(TEXT("Distância de frenagem disponível"), Motion.BrakingDistance.bAvailable);
		Test.TestNearlyEqual(TEXT("Distância de frenagem: (400² - 5²) / 1600"), Motion.BrakingDistance.Value, 99.984, 0.1);
	}

	// --- Exportação ---------------------------------------------------------------------------------------------

	constexpr EHMDataField AllFields = static_cast<EHMDataField>((1u << 17) - 1u);

	/** Texto com tudo que costuma quebrar CSV e JSON. */
	const TCHAR* const HostileText = TEXT("Início, \"rápido\"; ação\nsegunda linha \\ fim — 日本");

	FHMFootFrame MakeFootFrame(double Base)
	{
		FHMFootFrame Foot;
		Foot.Position = FVector(Base + 1.0, Base + 2.0, Base + 3.0);
		Foot.Rotation = FRotator(4.5, 5.5, 6.5);
		Foot.Ball = FVector(Base + 7.0, Base + 8.0, Base + 9.0);
		Foot.Slide.bInContact = true;
		Foot.Slide.bValid = true;
		Foot.Slide.ContactSource = EHMContactSource::AnimCurve;
		Foot.Slide.State = EHMFootSlideState::Moderate;
		Foot.Slide.SlideSpeed = Base + 10.25;
		Foot.Slide.bAuditValid = true;
		Foot.Slide.AuditHorizontalSpeed = Base + 11.25;
		Foot.Slide.bHasStance = true;
		Foot.Slide.StancePath = Base + 12.25;
		Foot.Slide.StanceDrift = Base + 13.25;
		Foot.Slide.StanceTime = 0.75;
		Foot.Slide.bHasSoleHeight = true;
		Foot.Slide.SoleHeight = -0.5;
		return Foot;
	}

	FHMFrameSample MakeCompleteSample()
	{
		FHMFrameSample Sample;
		Sample.FrameNumber = 42;
		Sample.Time = 1.25;
		Sample.DeltaTime = 0.0125;
		Sample.RealDeltaTime = 0.0175;
		Sample.bValid = true;
		Sample.ActorLocation = FVector(100.5, -200.25, 88.0);
		Sample.ActorRotation = FRotator(0.0, 33.5, 0.0);
		Sample.Velocity = FVector(300.0, 400.0, -12.5);
		Sample.HorizontalSpeed = 500.0;
		Sample.VerticalSpeed = -12.5;
		Sample.HorizontalAcceleration = FVector(30.0, -40.0, 0.0);
		Sample.TangentialAcceleration = -14.0;
		Sample.YawRate = 21.0;
		Sample.DesiredDirection = FVector(0.6, 0.8, 0.0);
		Sample.DesiredSpeed = 510.0;
		Sample.MovementAngle = 19.63;
		Sample.DesiredDirectionError = 1.5;
		Sample.DistanceTravelled = 625.0;
		Sample.MovementMode = TEXT("Walking");
		Sample.bOnGround = true;
		Sample.bCrouched = false;
		Sample.FloorNormal = FVector(0.0, -0.5, 0.866);
		Sample.FloorSlope = 30.0;
		Sample.SlopeAlongMovement = 23.5;
		Sample.Root = FVector(101.0, 102.0, 103.0);
		Sample.RootYaw = 34.5;
		Sample.Pelvis = FVector(104.0, 105.0, 106.0);
		Sample.HandLeft = FVector(107.0, 108.0, 109.0);
		Sample.HandRight = FVector(110.0, 111.0, 112.0);
		Sample.RootCapsuleOffset = 2.25;
		Sample.PelvisCapsuleOffset = 3.25;
		Sample.FootLeft = MakeFootFrame(1000.0);
		Sample.FootRight = MakeFootFrame(2000.0);
		Sample.LocomotionType = EHMLocomotionType::Run;
		Sample.Animation.AnimationName = TEXT("Corrida, início \"A\"");
		Sample.Animation.DatabaseName = TEXT("Banco_Ação");
		Sample.Animation.MontageName = TEXT("Salto_Montagem");
		Sample.Animation.Gait = TEXT("Run");
		Sample.Animation.AnimationTime = 0.625f;
		Sample.Animation.PlayRate = 1.125f;
		Sample.Animation.SearchCost = 0.375f;
		Sample.Animation.NumBlendingAnimations = 3;
		Sample.Animation.MainAnimationWeight = 0.875f;
		Sample.Animation.ContactLeft = 0.9375f;
		Sample.Animation.ContactRight = 0.0625f;
		Sample.Animation.Available = AllFields;
		Sample.Available = AllFields;
		return Sample;
	}

	FHMFootStance MakeStance(double StartTime, EHMStanceEndReason EndReason)
	{
		FHMFootStance Stance;
		Stance.StartTime = StartTime;
		Stance.Duration = 0.5;
		Stance.Path = 4.0;
		Stance.NetDrift = 2.0;
		Stance.MaxDrift = 3.0;
		Stance.MaxSpeed = 15.0;
		Stance.NumSamples = 30;
		Stance.EndReason = EndReason;
		return Stance;
	}

	TSharedRef<FHMSessionData> MakeSession()
	{
		const TSharedRef<FHMSessionData> Session = MakeShared<FHMSessionData>();
		Session->Summary.SessionId = TEXT("sessao-de-teste");
		Session->Summary.TestId = TEXT("HM_001");
		Session->Summary.SubjectClass = TEXT("Personagem Açaí");
		Session->Summary.Level = EHMTelemetryLevel::Advanced;
		Session->Summary.NumFrames = 2;
		Session->Summary.bTimeDilated = true;
		Session->Summary.FootLeft.SlideSpeed = Statistics::Summarize(TArray<double>{ 1.0, 2.0, 6.0 });
		Session->Summary.Motion.InputToMotionTime = FHMOptionalMetric(0.25);
		Session->Metadata.Add(TEXT("observação"), HostileText);
		Session->Samples.Add(MakeCompleteSample());

		// Personagem que só oferece movimento: nenhum campo opcional existe.
		FHMFrameSample Bare;
		Bare.FrameNumber = 43;
		Bare.Time = 1.2625;
		Bare.DeltaTime = 0.0125;
		Bare.bValid = true;
		Session->Samples.Add(Bare);

		Session->Events.Add(MakeEvent(0.5, HumanMotion::Events::InputStart, HostileText));
		Session->Events.Add(MakeEvent(1.5, HumanMotion::Events::InputRelease));
		Session->StancesLeft.Add(MakeStance(0.25, EHMStanceEndReason::LeftGround));
		Session->StancesRight.Add(MakeStance(0.75, EHMStanceEndReason::SessionEnded));
		return Session;
	}

	/** Valores distintos em cada campo, com os mesmos quadro e tempo da primeira amostra de MakeSession. */
	FHMProceduralSample MakeProceduralSample()
	{
		FHMProceduralSample Sample;
		Sample.FrameNumber = 42;
		Sample.Time = 1.25;
		Sample.FeatureMask = 2045;
		Sample.ComponentCostMs = 0.25f;

		FHMLocomotionState& State = Sample.State;
		State.Profile = TEXT("Perfil, leve");
		State.bPassthrough = false;
		State.Gait = EHMGait::Sprint;
		State.InputMagnitude = 0.75f;
		State.bHasInput = true;
		State.DesiredSpeed = 650.0f;
		State.CurrentSpeed = 612.5f;
		State.LocalAcceleration = FVector(-310.5, 120.25, 4.5);
		State.TurnRate = 45.5f;
		State.TurnAngle = -22.5f;
		State.bGrounded = true;
		State.bBraking = true;
		State.PredictedStopDistance = 128.25f;
		State.BrakingDeceleration = 900.0f;
		State.bStopMatched = true;
		State.LastStopDistance = 95.5f;
		State.LastStopTime = 0.4375f;
		State.bPathMeasured = true;
		State.StairAlpha = 0.625f;
		State.PathSlope = 12.5f;
		State.Effort = 0.3125f;
		State.Breath = 0.5625f;
		State.BreathPeriod = 3.5f;
		State.IdleTime = 0.125f;

		Sample.bHasBody = true;
		FHMBodyMechanicsOutput& Body = Sample.Body;
		Body.LeanLateral = 2.125f;
		Body.LeanForward = -1.5f;
		Body.PostureCorrection = 3.25f;
		Body.PelvisOffset = FVector(0.5, -0.75, -2.5);
		Body.LeftFootLift = 4.5f;
		Body.RightFootLift = -1.25f;
		Body.LeftFootSlide = -5.5f;
		Body.RightFootSlide = 3.75f;
		Body.LeftContact = 0.9375f;
		Body.RightContact = 0.0625f;
		Body.BreathingAngle = 0.875f;
		Body.ActiveControls = 2;
		Body.CostMs = 0.03125f;
		return Sample;
	}

	/** A sessão de MakeSession em um personagem com o componente de locomoção; no segundo quadro, sem o nó de pose. */
	TSharedRef<FHMSessionData> MakeProceduralSession()
	{
		const TSharedRef<FHMSessionData> Session = MakeSession();
		Session->ProceduralSamples.Add(MakeProceduralSample());

		FHMProceduralSample Bare;
		Bare.FrameNumber = 43;
		Bare.Time = 1.2625;
		Bare.State.TurnRate = std::numeric_limits<float>::quiet_NaN();
		Session->ProceduralSamples.Add(Bare);
		return Session;
	}

	/** Cabeçalho do contrato, escrito de forma independente do exportador. */
	FString GetExpectedFramesHeader()
	{
		FString Header = TEXT("frame,time_s,dt_s,real_dt_s,valid,x,y,z,yaw,vx,vy,vz,speed_h,speed_v,accel_tangential,accel_h,yaw_rate,")
			TEXT("desired_x,desired_y,desired_speed,move_angle,desired_error,distance,movement_mode,on_ground,crouched,slope,slope_along,")
			TEXT("floor_nx,floor_ny,floor_nz,root_x,root_y,root_z,root_yaw,pelvis_x,pelvis_y,pelvis_z,hand_l_x,hand_l_y,hand_l_z,")
			TEXT("hand_r_x,hand_r_y,hand_r_z,root_capsule_offset,pelvis_capsule_offset,locomotion,gait,animation,anim_time,play_rate,")
			TEXT("database,search_cost,montage,blend_count,blend_weight");
		for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
		{
			for (const TCHAR* Column : { TEXT("foot_S_x"), TEXT("foot_S_y"), TEXT("foot_S_z"), TEXT("foot_S_pitch"), TEXT("foot_S_yaw"),
				TEXT("foot_S_roll"), TEXT("ball_S_x"), TEXT("ball_S_y"), TEXT("ball_S_z"), TEXT("contact_S"), TEXT("in_contact_S"),
				TEXT("contact_source_S"), TEXT("slide_S"), TEXT("audit_slide_S"), TEXT("slide_state_S"), TEXT("stance_path_S"),
				TEXT("stance_drift_S"), TEXT("stance_time_S"), TEXT("sole_height_S") })
			{
				Header += TEXT(",");
				Header += FString(Column).Replace(TEXT("_S"), *FString::Printf(TEXT("_%s"), Side), ESearchCase::CaseSensitive);
			}
		}
		return Header;
	}

	struct FNumberCell
	{
		const TCHAR* Column;
		double Value;
	};

	struct FTextCell
	{
		const TCHAR* Column;
		const TCHAR* Value;
	};

	/** Tabela lida de volta por um parser RFC 4180 da engine, não por código nosso. */
	struct FCsvTable
	{
		explicit FCsvTable(const FString& Content)
		{
			const FCsvParser Parser(Content);
			for (const TArray<const TCHAR*>& SourceRow : Parser.GetRows())
			{
				TArray<FString> Row;
				for (const TCHAR* Cell : SourceRow)
				{
					Row.Add(Cell);
				}
				if (Header.IsEmpty())
				{
					Header = MoveTemp(Row);
				}
				else
				{
					Rows.Add(MoveTemp(Row));
				}
			}
		}

		FString GetCell(int32 Row, const TCHAR* Column) const
		{
			const int32 Index = Header.IndexOfByKey(FString(Column));
			if (!Rows.IsValidIndex(Row) || !Rows[Row].IsValidIndex(Index))
			{
				return FString::Printf(TEXT("<sem célula %s>"), Column);
			}
			return Rows[Row][Index];
		}

		TArray<FString> Header;
		TArray<TArray<FString>> Rows;
	};

	TSharedPtr<FJsonObject> ParseJson(const FString& Content)
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Content);
		return FJsonSerializer::Deserialize(Reader, Root) ? Root : TSharedPtr<FJsonObject>();
	}

	/** Valor em um caminho separado por pontos; nulo (ponteiro) se a chave não existir. */
	TSharedPtr<FJsonValue> FindJson(const TSharedPtr<FJsonObject>& Root, const TCHAR* Path)
	{
		TArray<FString> Keys;
		FString(Path).ParseIntoArray(Keys, TEXT("."));

		TSharedPtr<FJsonObject> Object = Root;
		TSharedPtr<FJsonValue> Value;
		for (const FString& Key : Keys)
		{
			Value = Object.IsValid() ? Object->TryGetField(Key) : TSharedPtr<FJsonValue>();
			Object.Reset();
			if (Value.IsValid() && Value->Type == EJson::Object)
			{
				Object = Value->AsObject();
			}
		}
		return Value;
	}

	void TestJsonNumber(FAutomationTestBase& Test, const TSharedPtr<FJsonObject>& Root, const TCHAR* Path, double Expected)
	{
		const TSharedPtr<FJsonValue> Value = FindJson(Root, Path);
		if (Test.TestTrue(FString::Printf(TEXT("%s é número"), Path), Value.IsValid() && Value->Type == EJson::Number))
		{
			Test.TestNearlyEqual(Path, Value->AsNumber(), Expected, 1.0e-9);
		}
	}

	void TestJsonString(FAutomationTestBase& Test, const TSharedPtr<FJsonObject>& Root, const TCHAR* Path, const FString& Expected)
	{
		const TSharedPtr<FJsonValue> Value = FindJson(Root, Path);
		if (Test.TestTrue(FString::Printf(TEXT("%s é texto"), Path), Value.IsValid() && Value->Type == EJson::String))
		{
			Test.TestEqualSensitive(Path, Value->AsString(), Expected);
		}
	}

	void TestJsonNull(FAutomationTestBase& Test, const TSharedPtr<FJsonObject>& Root, const TCHAR* Path)
	{
		const TSharedPtr<FJsonValue> Value = FindJson(Root, Path);
		Test.TestTrue(FString::Printf(TEXT("%s existe e é null"), Path), Value.IsValid() && Value->Type == EJson::Null);
	}
}

// ===================================================================================================================
// Estatística
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStatisticsPercentilesTest, "HumanMotion.Core.Statistics.Percentiles", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreStatisticsPercentilesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Statistics;

	const TArray<double> Four = { 10.0, 20.0, 30.0, 40.0 };
	TestNearlyEqual(TEXT("Mínimo"), PercentileSorted(Four, 0.0), 10.0, 1.0e-12);
	TestNearlyEqual(TEXT("Mediana interpolada entre 20 e 30"), PercentileSorted(Four, 0.5), 25.0, 1.0e-12);
	TestNearlyEqual(TEXT("p95 = 30 + 0,85 * 10"), PercentileSorted(Four, 0.95), 38.5, 1.0e-9);
	TestNearlyEqual(TEXT("Máximo"), PercentileSorted(Four, 1.0), 40.0, 1.0e-12);
	TestNearlyEqual(TEXT("Fração acima de 1 é limitada"), PercentileSorted(Four, 1.5), 40.0, 1.0e-12);
	TestNearlyEqual(TEXT("Fração negativa é limitada"), PercentileSorted(Four, -0.5), 10.0, 1.0e-12);

	// A auditoria usa o elemento floor(n * f), sem interpolar: índice 2 de 4 é 30, não 25.
	TestNearlyEqual(TEXT("Mediana da auditoria"), AuditPercentileSorted(Four, 0.5), 30.0, 1.0e-12);
	TestNearlyEqual(TEXT("p95 da auditoria"), AuditPercentileSorted(Four, 0.95), 40.0, 1.0e-12);
	TestNearlyEqual(TEXT("Fração 1 não passa do último elemento"), AuditPercentileSorted(Four, 1.0), 40.0, 1.0e-12);

	TArray<double> Hundred;
	for (int32 Value = 1; Value <= 100; ++Value)
	{
		Hundred.Add(Value);
	}
	TestNearlyEqual(TEXT("p95 de 1..100"), PercentileSorted(Hundred, 0.95), 95.05, 1.0e-9);
	TestNearlyEqual(TEXT("p99 de 1..100"), PercentileSorted(Hundred, 0.99), 99.01, 1.0e-9);
	TestNearlyEqual(TEXT("p95 de 1..100 pela auditoria"), AuditPercentileSorted(Hundred, 0.95), 96.0, 1.0e-12);
	TestNearlyEqual(TEXT("p99 de 1..100 pela auditoria"), AuditPercentileSorted(Hundred, 0.99), 100.0, 1.0e-12);

	const TArray<double> One = { 7.0 };
	TestNearlyEqual(TEXT("Amostra única"), PercentileSorted(One, 0.95), 7.0, 1.0e-12);
	TestNearlyEqual(TEXT("Amostra única pela auditoria"), AuditPercentileSorted(One, 0.95), 7.0, 1.0e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStatisticsDistributionTest, "HumanMotion.Core.Statistics.Distribution", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreStatisticsDistributionTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Statistics;

	// Fora de ordem de propósito.
	const TArray<double> Values = { 5.0, 1.0, 4.0, 2.0, 3.0 };
	const FHMDistribution Linear = Summarize(Values);
	TestEqual(TEXT("Número de amostras"), Linear.NumSamples, 5);
	TestNearlyEqual(TEXT("Média"), Linear.Mean, 3.0, 1.0e-12);
	TestNearlyEqual(TEXT("Desvio amostral: raiz de 10/4"), Linear.StdDev, 1.5811388300841898, 1.0e-12);
	TestNearlyEqual(TEXT("Mínimo"), Linear.Min, 1.0, 1.0e-12);
	TestNearlyEqual(TEXT("Mediana"), Linear.Median, 3.0, 1.0e-12);
	TestNearlyEqual(TEXT("p95"), Linear.P95, 4.8, 1.0e-9);
	TestNearlyEqual(TEXT("p99"), Linear.P99, 4.96, 1.0e-9);
	TestNearlyEqual(TEXT("Máximo"), Linear.Max, 5.0, 1.0e-12);

	const FHMDistribution Audit = SummarizeAudit(Values);
	TestNearlyEqual(TEXT("Mediana da auditoria"), Audit.Median, 3.0, 1.0e-12);
	TestNearlyEqual(TEXT("p95 da auditoria"), Audit.P95, 5.0, 1.0e-12);
	TestNearlyEqual(TEXT("Média não depende do método de percentil"), Audit.Mean, 3.0, 1.0e-12);

	const FHMDistribution Single = Summarize(TArray<double>{ 7.0 });
	TestEqual(TEXT("Uma amostra"), Single.NumSamples, 1);
	TestNearlyEqual(TEXT("Desvio de uma amostra"), Single.StdDev, 0.0, 1.0e-12);

	TestFalse(TEXT("Conjunto vazio é indisponível, não zero"), Summarize(TArray<double>()).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreStatisticsNonFiniteTest, "HumanMotion.Core.Statistics.NonFinite", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreStatisticsNonFiniteTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::Statistics;

	const double Infinity = std::numeric_limits<double>::infinity();
	const double NotANumber = std::numeric_limits<double>::quiet_NaN();
	const TArray<double> Dirty = { NotANumber, 3.0, Infinity, 1.0, -Infinity };
	const FHMDistribution Result = Summarize(Dirty);
	TestEqual(TEXT("Só os valores finitos contam"), Result.NumSamples, 2);
	TestNearlyEqual(TEXT("Média dos finitos"), Result.Mean, 2.0, 1.0e-12);
	TestNearlyEqual(TEXT("Mínimo dos finitos"), Result.Min, 1.0, 1.0e-12);
	TestNearlyEqual(TEXT("Máximo dos finitos"), Result.Max, 3.0, 1.0e-12);
	TestEqual(TEXT("A variante da auditoria filtra do mesmo modo"), SummarizeAudit(Dirty).NumSamples, 2);
	TestFalse(TEXT("Só valores inválidos equivale a sem dados"), Summarize(TArray<double>{ NotANumber, Infinity }).IsValid());
	return true;
}

// ===================================================================================================================
// Deslizamento dos pés
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootPlantedTest, "HumanMotion.Core.FootSlide.PlantedFoot", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootPlantedTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	FFootDriver Driver(Frame60);
	const TArray<FHMFootSlideSample> Samples = Simulate(Driver, 61, [](int32) { return MakeFlatFoot(FVector(500.0, -300.0, 20.0)); });
	Driver.Analyzer.Finish();
	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();

	TestEqual(TEXT("Um par de frames por amostra"), CountValid(Samples), 60);
	TestTrue(TEXT("Estado estável"), Samples.Last().State == EHMFootSlideState::Stable);
	TestTrue(TEXT("Origem do contato"), Samples.Last().ContactSource == EHMContactSource::AnimCurve);
	TestEqual(TEXT("Amostras na estatística"), Summary.SlideSpeed.NumSamples, 60);
	TestNearlyEqual(TEXT("Deslizamento máximo"), Summary.SlideSpeed.Max, 0.0, 1.0e-9);
	TestNearlyEqual(TEXT("Métrica da auditoria"), Summary.AuditHorizontalSpeed.Max, 0.0, 1.0e-9);
	TestNearlyEqual(TEXT("Tempo de contato"), Summary.ValidContactTime, 1.0, 1.0e-9);
	TestNearlyEqual(TEXT("Tempo acima do limite moderado"), Summary.PercentTimeAboveModerate, 0.0, 1.0e-9);
	if (TestEqual(TEXT("Um apoio"), Driver.Analyzer.GetStances().Num(), 1))
	{
		const FHMFootStance& Stance = Driver.Analyzer.GetStances()[0];
		TestNearlyEqual(TEXT("Deslocamento do apoio"), Stance.Path, 0.0, 1.0e-9);
		TestTrue(TEXT("Encerrado pelo fim da sessão"), Stance.EndReason == EHMStanceEndReason::SessionEnded);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootConstantSlideTest, "HumanMotion.Core.FootSlide.ConstantSlide", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootConstantSlideTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// (15, 20) cm/s = 25 cm/s, por 60 intervalos de 1/60 s.
	FFootDriver Driver(Frame60);
	const TArray<FHMFootSlideSample> Samples = Simulate(Driver, 61, [](int32 Index) { return MakeFlatFoot(FVector(15.0, 20.0, 0.0) * (Index * Frame60)); });
	Driver.Analyzer.Finish();
	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();

	TestEqual(TEXT("Amostras"), Summary.SlideSpeed.NumSamples, 60);
	TestNearlyEqual(TEXT("Menor deslizamento"), Summary.SlideSpeed.Min, 25.0, 1.0e-6);
	TestNearlyEqual(TEXT("Maior deslizamento"), Summary.SlideSpeed.Max, 25.0, 1.0e-6);
	TestNearlyEqual(TEXT("Em plano, a auditoria mede o mesmo"), Summary.AuditHorizontalSpeed.Mean, 25.0, 1.0e-6);
	TestTrue(TEXT("Classificado como moderado"), Samples.Last().State == EHMFootSlideState::Moderate);
	TestNearlyEqual(TEXT("Deslocamento instantâneo do apoio"), Samples.Last().StancePath, 25.0, 1.0e-6);
	TestNearlyEqual(TEXT("Desvio instantâneo do apoio"), Samples.Last().StanceDrift, 25.0, 1.0e-6);
	TestNearlyEqual(TEXT("Tempo instantâneo do apoio"), Samples.Last().StanceTime, 1.0, 1.0e-9);
	if (TestEqual(TEXT("Um apoio"), Driver.Analyzer.GetStances().Num(), 1))
	{
		const FHMFootStance& Stance = Driver.Analyzer.GetStances()[0];
		TestNearlyEqual(TEXT("Caminho do apoio"), Stance.Path, 25.0, 1.0e-6);
		TestNearlyEqual(TEXT("Desvio líquido"), Stance.NetDrift, 25.0, 1.0e-6);
		TestNearlyEqual(TEXT("Velocidade máxima"), Stance.MaxSpeed, 25.0, 1.0e-6);
		TestNearlyEqual(TEXT("Duração"), Stance.Duration, 1.0, 1.0e-9);
		TestEqual(TEXT("Amostras do apoio"), Stance.NumSamples, 60);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootHeelToToeTest, "HumanMotion.Core.FootSlide.HeelToToeRoll", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootHeelToToeTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// Calcanhar parado enquanto a ponta desce de 20° a 0°; depois a ponta parada enquanto o calcanhar sobe até 30°.
	FFootDriver Driver(Frame60);
	const TArray<FHMFootSlideSample> Samples = Simulate(Driver, 21, [](int32 Index)
	{
		return Index <= 10 ? MakePitchedFoot(0.0, 20.0 - 2.0 * Index) : MakePitchedFoot(ToeOffset, -3.0 * (Index - 10));
	});
	Driver.Analyzer.Finish();
	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();

	TestEqual(TEXT("Amostras"), Summary.SlideSpeed.NumSamples, 20);
	TestNearlyEqual(TEXT("Rolar não é deslizar"), Summary.SlideSpeed.Max, 0.0, 1.0e-6);
	TestNearlyEqual(TEXT("Rolar não acumula deslocamento"), Summary.StancePath.Max, 0.0, 1.0e-6);

	// Último frame da primeira fase, 2° -> 0°: o osso ball avança 15 - (15 cos 2° - 3 sen 2°) = 0,113836 cm.
	TestNearlyEqual(TEXT("A auditoria acusa o rolamento"), Samples[10].AuditHorizontalSpeed, 6.830165, 1.0e-5);
	TestEqual(TEXT("Auditoria válida nas mesmas amostras"), Summary.AuditHorizontalSpeed.NumSamples, 20);
	TestGreaterThan(TEXT("Auditoria nunca chega perto de zero"), Summary.AuditHorizontalSpeed.Min, 6.0);
	TestGreaterThan(TEXT("Auditoria no fim do rolamento"), Summary.AuditHorizontalSpeed.Max, 17.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootBallPivotTest, "HumanMotion.Core.FootSlide.BallPivot", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootBallPivotTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const auto MakePivotingFoot = [](int32 Index)
	{
		// 90°/s em torno do ball, com toda a sola no chão.
		const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(1.5 * Index));
		FHMFootInput Input = MakeFlatFoot(FVector::ZeroVector);
		const FVector Pivot = Input.SolePoints[1];
		for (FVector& Point : Input.SolePoints)
		{
			Point = Pivot + Rotation.RotateVector(Point - Pivot);
		}
		return Input;
	};

	FFootDriver Driver(Frame60);
	Simulate(Driver, 31, MakePivotingFoot);
	Driver.Analyzer.Finish();
	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();
	TestEqual(TEXT("Amostras"), Summary.SlideSpeed.NumSamples, 30);
	TestNearlyEqual(TEXT("Girar sobre o ball não é deslizar"), Summary.SlideSpeed.Max, 0.0, 1.0e-6);

	// Sem o ponto de pivô, o mesmo giro é deslizamento: corda de 1,5° a 15 cm = 0,392688 cm por frame.
	FFootDriver HeelOnly(Frame60);
	Simulate(HeelOnly, 31, [&](int32 Index)
	{
		FHMFootInput Input = MakePivotingFoot(Index);
		Input.SolePoints.SetNum(1);
		Input.SoleHeights.SetNum(1);
		return Input;
	});
	TestNearlyEqual(TEXT("Velocidade do calcanhar isolado"), HeelOnly.Analyzer.Summarize().SlideSpeed.Mean, 23.561272, 1.0e-5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootRaisedPointTest, "HumanMotion.Core.FootSlide.RaisedPointIsNotPivot", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootRaisedPointTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// Calcanhar parado no ar (8 cm) enquanto a frente do pé escorrega a 40 cm/s: o calcanhar não sustenta o pé.
	const auto MakeFoot = [](int32 Index, double HeelHeight)
	{
		FHMFootInput Input = MakeFlatFoot(FVector(40.0 * Index * Frame60, 0.0, 0.0));
		Input.SolePoints[0] = FVector(0.0, 0.0, HeelHeight);
		Input.SoleHeights[0] = HeelHeight;
		return Input;
	};

	FFootDriver Raised(Frame60);
	const TArray<FHMFootSlideSample> Samples = Simulate(Raised, 11, [&](int32 Index) { return MakeFoot(Index, 8.0); });
	TestNearlyEqual(TEXT("Ponto erguido não conta como pivô"), Raised.Analyzer.Summarize().SlideSpeed.Min, 40.0, 1.0e-6);
	TestTrue(TEXT("Classificado como elevado"), Samples.Last().State == EHMFootSlideState::Severe);

	FFootDriver Lowered(Frame60);
	Simulate(Lowered, 11, [&](int32 Index) { return MakeFoot(Index, 1.0); });
	TestNearlyEqual(TEXT("O mesmo ponto no chão é pivô"), Lowered.Analyzer.Summarize().SlideSpeed.Max, 0.0, 1.0e-6);

	// Todos os pontos erguidos com a curva em contato (pé flutuando): a medida continua existindo.
	FFootDriver Floating(Frame60);
	Simulate(Floating, 11, [](int32 Index)
	{
		FHMFootInput Input = MakeFlatFoot(FVector(40.0 * Index * Frame60, 0.0, 9.0));
		Input.SoleHeights.Init(9.0, 3);
		return Input;
	});
	const FHMFootSlideSummary FloatingSummary = Floating.Analyzer.Summarize();
	TestEqual(TEXT("Pé flutuando ainda é medido"), FloatingSummary.SlideSpeed.NumSamples, 10);
	TestNearlyEqual(TEXT("Deslizamento do pé flutuando"), FloatingSummary.SlideSpeed.Mean, 40.0, 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootSlopeTest, "HumanMotion.Core.FootSlide.Slope", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootSlopeTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const double Sine = 0.5;
	const double Cosine = 0.8660254037844386;
	const FVector Uphill(Cosine, 0.0, Sine);
	const FVector Normal(-Sine, 0.0, Cosine);

	const auto Run = [&](double LiftSpeed)
	{
		FFootDriver Driver(Frame60);
		Simulate(Driver, 61, [&](int32 Index)
		{
			FHMFootInput Input = MakeFlatFoot((Uphill * 20.0 + Normal * LiftSpeed) * (Index * Frame60));
			Input.SurfaceNormal = Normal;
			return Input;
		});
		Driver.Analyzer.Finish();
		return Driver.Analyzer.Summarize();
	};

	const FHMFootSlideSummary Sliding = Run(0.0);
	TestNearlyEqual(TEXT("Velocidade medida ao longo da rampa"), Sliding.SlideSpeed.Mean, 20.0, 1.0e-6);
	TestNearlyEqual(TEXT("Caminho medido ao longo da rampa"), Sliding.StancePath.Max, 20.0, 1.0e-6);
	TestNearlyEqual(TEXT("A auditoria só vê a projeção horizontal: 20 cos 30°"), Sliding.AuditHorizontalSpeed.Mean, 17.320508, 1.0e-5);

	const FHMFootSlideSummary Lifting = Run(5.0);
	TestNearlyEqual(TEXT("Afastar-se da rampa pela normal não é deslizar"), Lifting.SlideSpeed.Mean, 20.0, 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootPlatformTest, "HumanMotion.Core.FootSlide.MovingPlatform", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootPlatformTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const FVector Platform(120.0, -35.0, 10.0);
	const auto Run = [&](const FVector& RelativeVelocity)
	{
		FFootDriver Driver(Frame60);
		Simulate(Driver, 31, [&](int32 Index)
		{
			FHMFootInput Input = MakeFlatFoot((Platform + RelativeVelocity) * (Index * Frame60));
			Input.BaseVelocity = Platform;
			return Input;
		});
		return Driver.Analyzer.Summarize();
	};

	const FHMFootSlideSummary Riding = Run(FVector::ZeroVector);
	TestEqual(TEXT("Amostras"), Riding.SlideSpeed.NumSamples, 30);
	TestNearlyEqual(TEXT("Acompanhar a plataforma não é deslizar"), Riding.SlideSpeed.Max, 0.0, 1.0e-6);
	TestNearlyEqual(TEXT("A auditoria não desconta a plataforma"), Riding.AuditHorizontalSpeed.Mean, 125.0, 1.0e-6);

	const FHMFootSlideSummary Slipping = Run(FVector(0.0, 18.0, 0.0));
	TestNearlyEqual(TEXT("Deslizamento relativo à plataforma"), Slipping.SlideSpeed.Mean, 18.0, 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootTimeDilationTest, "HumanMotion.Core.FootSlide.TimeDilation", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootTimeDilationTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// Um segundo de jogo de x(t) = 20 t + 3 sen(2 pi t): média 20 cm/s, pico 20 + 6 pi = 38,85 cm/s, sem reversão.
	const auto Run = [](double TimeScale)
	{
		const double GameDelta = Frame60 * TimeScale;
		FFootDriver Driver(GameDelta);
		Simulate(Driver, FMath::RoundToInt32(1.0 / GameDelta) + 1, [GameDelta](int32 Index)
		{
			const double GameTime = Index * GameDelta;
			return MakeFlatFoot(FVector(20.0 * GameTime + 3.0 * FMath::Sin(UE_DOUBLE_TWO_PI * GameTime), 0.0, 0.0));
		});
		Driver.Analyzer.Finish();
		return Driver.Analyzer.Summarize();
	};

	const FHMFootSlideSummary RealTime = Run(1.0);
	const FHMFootSlideSummary SlowMotion = Run(0.25);
	TestEqual(TEXT("Amostras em tempo normal"), RealTime.SlideSpeed.NumSamples, 60);
	TestEqual(TEXT("Amostras em câmera lenta"), SlowMotion.SlideSpeed.NumSamples, 240);
	TestNearlyEqual(TEXT("Média em tempo normal"), RealTime.SlideSpeed.Mean, 20.0, 1.0e-6);
	TestNearlyEqual(TEXT("Média em câmera lenta"), SlowMotion.SlideSpeed.Mean, 20.0, 1.0e-6);
	TestNearlyEqual(TEXT("Pico em tempo normal"), RealTime.SlideSpeed.Max, 38.85, 0.05);
	TestNearlyEqual(TEXT("Pico em câmera lenta"), SlowMotion.SlideSpeed.Max, 38.85, 0.05);
	TestNearlyEqual(TEXT("Mesmo caminho por apoio"), SlowMotion.StancePath.Max, RealTime.StancePath.Max, 1.0e-6);
	TestNearlyEqual(TEXT("Mesma duração em tempo de jogo"), SlowMotion.StanceDuration.Max, RealTime.StanceDuration.Max, 1.0e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootFrameRateTest, "HumanMotion.Core.FootSlide.FrameRateIndependence", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootFrameRateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	for (const int32 FrameRate : { 30, 60, 120 })
	{
		const double Delta = 1.0 / FrameRate;
		FFootDriver Driver(Delta);
		Simulate(Driver, FrameRate + 1, [Delta](int32 Index) { return MakeFlatFoot(FVector(0.0, -25.0 * Index * Delta, 0.0)); });
		Driver.Analyzer.Finish();
		const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();

		TestEqual(FString::Printf(TEXT("Amostras a %d Hz"), FrameRate), Summary.SlideSpeed.NumSamples, FrameRate);
		TestNearlyEqual(FString::Printf(TEXT("p95 a %d Hz"), FrameRate), Summary.SlideSpeed.P95, 25.0, 1.0e-6);
		TestNearlyEqual(FString::Printf(TEXT("Caminho a %d Hz"), FrameRate), Summary.StancePath.Max, 25.0, 1.0e-6);
		TestNearlyEqual(FString::Printf(TEXT("Tempo de contato a %d Hz"), FrameRate), Summary.ValidContactTime, 1.0, 1.0e-9);
		TestNearlyEqual(FString::Printf(TEXT("Tempo acima do moderado a %d Hz"), FrameRate), Summary.PercentTimeAboveModerate, 100.0, 1.0e-6);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootTeleportTest, "HumanMotion.Core.FootSlide.Teleport", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootTeleportTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	struct FTeleportCase
	{
		const TCHAR* Name;
		double Jump;
		bool bFlagged;
	};
	// 20 cm em um frame (1200 cm/s) é plausível para um pé e só é reconhecido se sinalizado; 500 cm não é.
	const FTeleportCase Cases[] = { { TEXT("sinalizado"), 20.0, true }, { TEXT("não sinalizado"), 500.0, false } };
	for (const FTeleportCase& Case : Cases)
	{
		const FString Label = Case.Name;
		FFootDriver Driver(Frame60, 2);
		TArray<FHMFootSlideSample> Samples;
		for (int32 Index = 0; Index < 20; ++Index)
		{
			const double Position = 12.0 * Index * Frame60 + (Index >= 10 ? Case.Jump : 0.0);
			Samples.Add(Driver.Step(MakeFlatFoot(FVector(Position, 0.0, 0.0)), Case.bFlagged && Index == 10));
		}
		Driver.Analyzer.Finish();
		const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();

		TestEqual(Label + TEXT(": uma descontinuidade"), Summary.NumDiscontinuities, 1);
		TestNearlyEqual(Label + TEXT(": nenhum pico no deslizamento"), Summary.SlideSpeed.Max, 12.0, 1.0e-6);
		TestNearlyEqual(Label + TEXT(": nenhum pico na auditoria"), Summary.AuditHorizontalSpeed.Max, 12.0, 1.0e-6);
		TestFalse(Label + TEXT(": frame do salto inválido"), Samples[10].bValid);
		TestFalse(Label + TEXT(": aquecimento após o salto"), Samples[11].bValid);
		TestTrue(Label + TEXT(": medição retomada"), Samples[12].bValid);

		const TArray<FHMFootStance>& Stances = Driver.Analyzer.GetStances();
		if (TestEqual(Label + TEXT(": dois apoios"), Stances.Num(), 2))
		{
			TestTrue(Label + TEXT(": primeiro apoio interrompido"), Stances[0].EndReason == EHMStanceEndReason::Discontinuity);
			TestEqual(Label + TEXT(": amostras antes"), Stances[0].NumSamples, 8);
			TestNearlyEqual(Label + TEXT(": caminho antes"), Stances[0].Path, 1.6, 1.0e-6);
			TestEqual(Label + TEXT(": amostras depois"), Stances[1].NumSamples, 8);
			TestNearlyEqual(Label + TEXT(": o salto não entra no desvio"), Stances[1].NetDrift, 1.6, 1.0e-6);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootLeftGroundTest, "HumanMotion.Core.FootSlide.LeftGround", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootLeftGroundTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// A curva continua em 1 durante o salto: sem chão não há apoio, por mais que a animação diga o contrário.
	FFootDriver Driver(Frame60);
	double Position = 0.0;
	TArray<FHMFootSlideSample> Samples;
	for (int32 Index = 0; Index < 18; ++Index)
	{
		Driver.bGrounded = Index < 10 || Index > 12;
		Position += Driver.bGrounded ? 0.0 : 5.0;
		Samples.Add(Driver.Step(MakeFlatFoot(FVector(Position, 0.0, 0.0))));
	}
	Driver.Analyzer.Finish();

	TestFalse(TEXT("Sem contato no ar"), Samples[10].bInContact);
	TestFalse(TEXT("Sem medida no ar"), Samples[11].bValid);
	TestTrue(TEXT("Estado indisponível no ar"), Samples[11].State == EHMFootSlideState::Unavailable);
	TestTrue(TEXT("Contato ao aterrissar"), Samples[13].bInContact);
	TestFalse(TEXT("O primeiro frame no chão não tem par em contato"), Samples[13].bValid);

	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();
	TestEqual(TEXT("Salto não é descontinuidade"), Summary.NumDiscontinuities, 0);
	TestNearlyEqual(TEXT("O deslocamento aéreo não conta"), Summary.SlideSpeed.Max, 0.0, 1.0e-9);
	const TArray<FHMFootStance>& Stances = Driver.Analyzer.GetStances();
	if (TestEqual(TEXT("Um apoio antes e um depois"), Stances.Num(), 2))
	{
		TestTrue(TEXT("Motivo do fim"), Stances[0].EndReason == EHMStanceEndReason::LeftGround);
		TestEqual(TEXT("Amostras antes do salto"), Stances[0].NumSamples, 9);
		TestEqual(TEXT("Amostras depois do salto"), Stances[1].NumSamples, 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootMovementStateTest, "HumanMotion.Core.FootSlide.MovementStateChange", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootMovementStateTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	FFootDriver Driver(Frame60);
	TArray<FHMFootSlideSample> Samples;
	for (int32 Index = 0; Index < 12; ++Index)
	{
		Driver.MovementStateKey = Index < 6 ? 0 : 1;
		Samples.Add(Driver.Step(MakeFlatFoot(FVector(12.0 * Index * Frame60, 0.0, 0.0))));
	}
	Driver.Analyzer.Finish();

	TestTrue(TEXT("O contato continua na mudança"), Samples[6].bInContact);
	TestFalse(TEXT("O par que atravessa a mudança não é medido"), Samples[6].bValid);
	TestFalse(TEXT("Nem pela métrica da auditoria"), Samples[6].bAuditValid);
	TestTrue(TEXT("Medição retomada no par seguinte"), Samples[7].bValid);
	const TArray<FHMFootStance>& Stances = Driver.Analyzer.GetStances();
	if (TestEqual(TEXT("Dois apoios"), Stances.Num(), 2))
	{
		TestTrue(TEXT("Motivo do fim"), Stances[0].EndReason == EHMStanceEndReason::MovementStateChanged);
		TestEqual(TEXT("Amostras do primeiro"), Stances[0].NumSamples, 5);
		TestEqual(TEXT("Amostras do segundo"), Stances[1].NumSamples, 5);
		TestNearlyEqual(TEXT("Caminho do segundo"), Stances[1].Path, 1.0, 1.0e-6);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootHysteresisTest, "HumanMotion.Core.FootSlide.ContactHysteresis", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootHysteresisTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// Entra em 0,9 e só sai abaixo de 0,8: 0,85 mantém um apoio existente, mas não inicia um novo.
	const TArray<float> Contacts = { 0.5f, 0.85f, 0.95f, 0.85f, 0.81f, 0.79f, 0.85f, 0.95f };
	const TArray<bool> Expected = { false, false, true, true, true, false, false, true };
	FFootDriver Driver(Frame60);
	const TArray<FHMFootSlideSample> Samples = Simulate(Driver, Contacts.Num(), [&](int32 Index) { return MakeFlatFoot(FVector::ZeroVector, Contacts[Index]); });
	Driver.Analyzer.Finish();

	for (int32 Index = 0; Index < Contacts.Num(); ++Index)
	{
		TestTrue(FString::Printf(TEXT("Contato no frame %d (curva %.2f)"), Index, Contacts[Index]), Samples[Index].bInContact == Expected[Index]);
	}
	if (TestEqual(TEXT("Um apoio com amostras"), Driver.Analyzer.GetStances().Num(), 1))
	{
		TestEqual(TEXT("Amostras do apoio"), Driver.Analyzer.GetStances()[0].NumSamples, 2);
		TestTrue(TEXT("Motivo do fim"), Driver.Analyzer.GetStances()[0].EndReason == EHMStanceEndReason::ContactReleased);
	}
	// A auditoria exige mais de 0,9 nos dois frames, sem histerese: nenhum par desta sequência atende.
	TestEqual(TEXT("Auditoria sem histerese"), Driver.Analyzer.Summarize().AuditHorizontalSpeed.NumSamples, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootInvalidDeltaTest, "HumanMotion.Core.FootSlide.InvalidDeltaTime", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootInvalidDeltaTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	FFootDriver Driver(Frame60);
	double Position = 0.0;
	for (int32 Index = 0; Index < 15; ++Index)
	{
		// Frame 5: jogo pausado. Frame 10: engasgo de 0,25 s, acima do máximo de 0,1 s.
		Driver.DeltaTime = Index == 5 ? 0.0 : Index == 10 ? 0.25 : Frame60;
		Position += Index == 5 ? 0.2 : 12.0 * Driver.DeltaTime;
		const FHMFootSlideSample Sample = Driver.Step(MakeFlatFoot(FVector(Position, 0.0, 0.0)));

		TestTrue(FString::Printf(TEXT("Velocidade finita no frame %d"), Index), FMath::IsFinite(Sample.SlideSpeed) && FMath::IsFinite(Sample.AuditHorizontalSpeed));
		TestTrue(FString::Printf(TEXT("Validade no frame %d"), Index), Sample.bValid == (Index != 0 && Index != 5 && Index != 10));
	}
	Driver.Analyzer.Finish();

	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();
	TestEqual(TEXT("Duas descontinuidades"), Summary.NumDiscontinuities, 2);
	TestEqual(TEXT("Amostras medidas"), Summary.SlideSpeed.NumSamples, 12);
	TestNearlyEqual(TEXT("Velocidade não contaminada"), Summary.SlideSpeed.Max, 12.0, 1.0e-6);
	TestNearlyEqual(TEXT("Tempo de contato sem o engasgo"), Summary.ValidContactTime, 0.2, 1.0e-9);
	TestEqual(TEXT("Três apoios"), Summary.NumStances, 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootWarmupTest, "HumanMotion.Core.FootSlide.WarmupSamples", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootWarmupTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	TestEqual(TEXT("Aquecimento padrão"), FHMFootSlideSettings().WarmupSamples, 2);
	for (const int32 WarmupSamples : { 0, 2, 5 })
	{
		FFootDriver Driver(Frame60, WarmupSamples);
		const TArray<FHMFootSlideSample> Samples = Simulate(Driver, 10, [](int32) { return MakeFlatFoot(FVector::ZeroVector); });
		// Mesmo sem aquecimento, o primeiro frame não tem par.
		const int32 FirstValid = FMath::Max(1, WarmupSamples);
		for (int32 Index = 0; Index < Samples.Num(); ++Index)
		{
			TestTrue(FString::Printf(TEXT("Aquecimento %d, frame %d"), WarmupSamples, Index), Samples[Index].bValid == (Index >= FirstValid));
		}
		TestEqual(FString::Printf(TEXT("Amostras com aquecimento %d"), WarmupSamples), Driver.Analyzer.Summarize().SlideSpeed.NumSamples, 10 - FirstValid);

		Driver.Analyzer.Reset();
		TestEqual(TEXT("Reset esquece as estatísticas"), Driver.Analyzer.Summarize().SlideSpeed.NumSamples, 0);
		TestFalse(TEXT("Reset esquece o frame anterior"), Driver.Step(MakeFlatFoot(FVector(9000.0, 0.0, 0.0))).bValid);
		TestEqual(TEXT("Reset não conta como descontinuidade"), Driver.Analyzer.Summarize().NumDiscontinuities, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootGeometricTest, "HumanMotion.Core.FootSlide.GeometricFallback", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootGeometricTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// Sem curva, a sola a até 4 cm do piso é contato. O pé sobe para 5 cm nos últimos quatro frames.
	FFootDriver Driver(Frame60);
	const TArray<FHMFootSlideSample> Samples = Simulate(Driver, 10, [](int32 Index)
	{
		const double Height = Index < 6 ? 1.0 : 5.0;
		FHMFootInput Input = MakeFlatFoot(FVector(12.0 * Index * Frame60, 0.0, Height), 0.0f);
		Input.bHasContactCurve = false;
		Input.SoleHeights[0] = Height + 1.0;
		Input.SoleHeights[1] = Height;
		Input.SoleHeights[2] = Height + 2.0;
		return Input;
	});
	Driver.Analyzer.Finish();

	TestTrue(TEXT("Origem geométrica"), Samples[3].ContactSource == EHMContactSource::Geometric);
	TestTrue(TEXT("Em contato"), Samples[3].bInContact);
	TestNearlyEqual(TEXT("Deslizamento medido"), Samples[3].SlideSpeed, 12.0, 1.0e-6);
	TestTrue(TEXT("Altura da sola disponível"), Samples[3].bHasSoleHeight);
	TestNearlyEqual(TEXT("Altura do ponto mais baixo"), Samples[3].SoleHeight, 1.0, 1.0e-12);
	TestFalse(TEXT("A auditoria depende da curva"), Samples[3].bAuditValid);
	TestFalse(TEXT("Acima do limite não há contato"), Samples[7].bInContact);

	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();
	TestEqual(TEXT("Amostras"), Summary.SlideSpeed.NumSamples, 5);
	TestEqual(TEXT("Auditoria indisponível"), Summary.AuditHorizontalSpeed.NumSamples, 0);
	TestTrue(TEXT("Origem relatada no resumo"), Summary.ContactSource == EHMContactSource::Geometric);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootUnavailableTest, "HumanMotion.Core.FootSlide.UnavailableContact", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootUnavailableTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	FFootDriver Driver(Frame60);
	const TArray<FHMFootSlideSample> Samples = Simulate(Driver, 10, [](int32 Index)
	{
		FHMFootInput Input = MakeFlatFoot(FVector(50.0 * Index * Frame60, 0.0, 0.0), 0.0f);
		Input.bHasContactCurve = false;
		Input.SoleHeights.Reset();
		return Input;
	});
	Driver.Analyzer.Finish();

	for (const FHMFootSlideSample& Sample : Samples)
	{
		TestFalse(TEXT("Sem contato"), Sample.bInContact);
		TestFalse(TEXT("Sem medida"), Sample.bValid);
		TestFalse(TEXT("Sem altura da sola"), Sample.bHasSoleHeight);
		TestTrue(TEXT("Origem indisponível"), Sample.ContactSource == EHMContactSource::Unavailable);
		TestTrue(TEXT("Estado indisponível, não estável"), Sample.State == EHMFootSlideState::Unavailable);
	}
	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();
	TestFalse(TEXT("Distribuição indisponível"), Summary.SlideSpeed.IsValid());
	TestEqual(TEXT("Nenhum apoio"), Summary.NumStances, 0);
	TestNearlyEqual(TEXT("Nenhum tempo de contato"), Summary.ValidContactTime, 0.0, 1.0e-12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootPathVersusDriftTest, "HumanMotion.Core.FootSlide.PathVersusNetDrift", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootPathVersusDriftTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// Vai 5 cm e volta 5 cm a 30 cm/s: caminho 10, desvio líquido 0, desvio máximo 5.
	FFootDriver Driver(Frame60);
	Simulate(Driver, 21, [](int32 Index) { return MakeFlatFoot(FVector(0.5 * (Index <= 10 ? Index : 20 - Index), 0.0, 0.0)); });
	Driver.Analyzer.Finish();

	if (TestEqual(TEXT("Um apoio"), Driver.Analyzer.GetStances().Num(), 1))
	{
		const FHMFootStance& Stance = Driver.Analyzer.GetStances()[0];
		TestNearlyEqual(TEXT("Caminho acumulado"), Stance.Path, 10.0, 1.0e-6);
		TestNearlyEqual(TEXT("Desvio líquido"), Stance.NetDrift, 0.0, 1.0e-6);
		TestNearlyEqual(TEXT("Desvio máximo"), Stance.MaxDrift, 5.0, 1.0e-6);
		TestNearlyEqual(TEXT("Velocidade máxima"), Stance.MaxSpeed, 30.0, 1.0e-6);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootLimitsTest, "HumanMotion.Core.FootSlide.TimeAboveLimits", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootLimitsTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const FHMFootSlideAnalyzer Classifier;
	TestTrue(TEXT("9,99 é estável"), Classifier.Classify(9.99) == EHMFootSlideState::Stable);
	TestTrue(TEXT("10 é moderado"), Classifier.Classify(10.0) == EHMFootSlideState::Moderate);
	TestTrue(TEXT("29,99 é moderado"), Classifier.Classify(29.99) == EHMFootSlideState::Moderate);
	TestTrue(TEXT("30 é elevado"), Classifier.Classify(30.0) == EHMFootSlideState::Severe);

	// Dez frames a 5, dez a 15 e dez a 40 cm/s.
	const auto Run = [](FFootDriver& Target)
	{
		double Position = 0.0;
		return Simulate(Target, 31, [&Position](int32 Index)
		{
			const double Speed = Index == 0 ? 0.0 : Index <= 10 ? 5.0 : Index <= 20 ? 15.0 : 40.0;
			Position += Speed * Frame60;
			return MakeFlatFoot(FVector(Position, 0.0, 0.0));
		});
	};

	FFootDriver Driver(Frame60);
	Run(Driver);
	Driver.Analyzer.Finish();
	const FHMFootSlideSummary Summary = Driver.Analyzer.Summarize();
	TestNearlyEqual(TEXT("Dois terços acima do moderado"), Summary.PercentTimeAboveModerate, 200.0 / 3.0, 1.0e-6);
	TestNearlyEqual(TEXT("Um terço acima do elevado"), Summary.PercentTimeAboveSevere, 100.0 / 3.0, 1.0e-6);
	TestNearlyEqual(TEXT("Média: (5 + 15 + 40) / 3"), Summary.SlideSpeed.Mean, 20.0, 1.0e-6);

	// Uso contínuo (HUD): a leitura instantânea continua, mas nada se acumula.
	FFootDriver Continuous(Frame60);
	Continuous.Analyzer.SetAccumulate(false);
	const TArray<FHMFootSlideSample> Samples = Run(Continuous);
	Continuous.Analyzer.Finish();
	TestNearlyEqual(TEXT("Leitura instantânea sem acumular"), Samples.Last().SlideSpeed, 40.0, 1.0e-6);
	TestEqual(TEXT("Nenhuma amostra guardada"), Continuous.Analyzer.Summarize().SlideSpeed.NumSamples, 0);
	TestEqual(TEXT("Nenhum apoio guardado"), Continuous.Analyzer.GetStances().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreFootStanceIntervalTest, "HumanMotion.Core.FootSlide.StanceInterval", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreFootStanceIntervalTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	// Início + duração precisa apontar para o último frame em contato: é assim que stances.csv é cruzado com frames.csv.
	FFootDriver Stepping(Frame60);
	Simulate(Stepping, 16, [](int32 Index) { return MakeFlatFoot(FVector::ZeroVector, Index >= 5 && Index <= 14 ? 1.0f : 0.0f); });
	if (TestEqual(TEXT("Um apoio completo"), Stepping.Analyzer.GetStances().Num(), 1))
	{
		const FHMFootStance& Stance = Stepping.Analyzer.GetStances()[0];
		TestNearlyEqual(TEXT("Início no primeiro frame em contato"), Stance.StartTime, 5.0 * Frame60, 1.0e-9);
		TestNearlyEqual(TEXT("Fim no último frame em contato"), Stance.StartTime + Stance.Duration, 14.0 * Frame60, 1.0e-9);
	}

	FFootDriver AfterWarmup(Frame60, 2);
	Simulate(AfterWarmup, 10, [](int32) { return MakeFlatFoot(FVector::ZeroVector); });
	AfterWarmup.Analyzer.Finish();
	if (TestEqual(TEXT("Um apoio após o aquecimento"), AfterWarmup.Analyzer.GetStances().Num(), 1))
	{
		const FHMFootStance& Stance = AfterWarmup.Analyzer.GetStances()[0];
		TestNearlyEqual(TEXT("Fim no último frame, com aquecimento"), Stance.StartTime + Stance.Duration, 9.0 * Frame60, 1.0e-9);
	}
	return true;
}

// ===================================================================================================================
// Perfil do esqueleto
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreSkeletonContactTest, "HumanMotion.Core.SkeletonProfile.NormalizeContact", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreSkeletonContactTest::RunTest(const FString& Parameters)
{
	UHMSkeletonProfile* Profile = NewObject<UHMSkeletonProfile>();

	struct FContactCase
	{
		EHMContactCurveEncoding Encoding;
		float Raw;
		float Expected;
	};
	const FContactCase Cases[] =
	{
		{ EHMContactCurveEncoding::PlantedIsOne, 0.0f, 0.0f },
		{ EHMContactCurveEncoding::PlantedIsOne, 0.35f, 0.35f },
		{ EHMContactCurveEncoding::PlantedIsOne, 1.0f, 1.0f },
		{ EHMContactCurveEncoding::PlantedIsOne, 1.4f, 1.0f },
		{ EHMContactCurveEncoding::PlantedIsOne, -0.2f, 0.0f },
		// (1 - contato) * 100: zero é pé apoiado.
		{ EHMContactCurveEncoding::InvertedPercent, 0.0f, 1.0f },
		{ EHMContactCurveEncoding::InvertedPercent, 25.0f, 0.75f },
		{ EHMContactCurveEncoding::InvertedPercent, 100.0f, 0.0f },
		{ EHMContactCurveEncoding::InvertedPercent, 130.0f, 0.0f },
		{ EHMContactCurveEncoding::InvertedPercent, -5.0f, 1.0f },
	};
	for (const FContactCase& Case : Cases)
	{
		Profile->ContactCurveEncoding = Case.Encoding;
		TestNearlyEqual(FString::Printf(TEXT("Codificação %d, valor bruto %.2f"), static_cast<int32>(Case.Encoding), Case.Raw),
			Profile->NormalizeContact(Case.Raw), Case.Expected, 1.0e-6f);
	}
	return true;
}

// ===================================================================================================================
// Análise de movimento
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreSavitzkyGolayTest, "HumanMotion.Core.MotionAnalysis.SavitzkyGolay", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreSavitzkyGolayTest::RunTest(const FString& Parameters)
{
	using HumanMotion::Analysis::SavitzkyGolayDerivatives;

	constexpr double Rate = 60.0;
	TArray<FVector2D> First;
	TArray<FVector2D> Second;

	// Amostras já na grade de 60 Hz: X = 100 t³ e Y = 50 t² - 20 t + 3. O último tempo cai entre dois pontos da grade.
	{
		TArray<double> Times;
		TArray<FVector2D> Values;
		for (int32 Index = 0; Index <= 61; ++Index)
		{
			const double Time = Index <= 60 ? Index / Rate : 60.5 / Rate;
			Times.Add(Time);
			Values.Add(FVector2D(100.0 * Time * Time * Time, 50.0 * Time * Time - 20.0 * Time + 3.0));
		}
		TestTrue(TEXT("Derivadas calculadas"), SavitzkyGolayDerivatives(Times, Values, Rate, First, Second));
		if (TestEqual(TEXT("61 pontos menos 3 em cada borda"), First.Num(), 55) && TestEqual(TEXT("Mesma quantidade na segunda derivada"), Second.Num(), 55))
		{
			// O ajuste quadrático superestima a primeira derivada de uma cúbica em 7 c h²; a segunda é exata.
			const double CubicBias = 7.0 * 100.0 / (Rate * Rate);
			double WorstFirst = 0.0;
			double WorstSecond = 0.0;
			for (int32 Index = 0; Index < First.Num(); ++Index)
			{
				const double Time = (Index + 3) / Rate;
				const FVector2D ExpectedFirst(300.0 * Time * Time + CubicBias, 100.0 * Time - 20.0);
				const FVector2D ExpectedSecond(600.0 * Time, 100.0);
				WorstFirst = FMath::Max(WorstFirst, (First[Index] - ExpectedFirst).Size());
				WorstSecond = FMath::Max(WorstSecond, (Second[Index] - ExpectedSecond).Size());
			}
			TestNearlyEqual(TEXT("Maior erro da primeira derivada"), WorstFirst, 0.0, 1.0e-6);
			TestNearlyEqual(TEXT("Maior erro da segunda derivada"), WorstSecond, 0.0, 1.0e-4);
		}
	}

	// Amostragem irregular e grosseira de uma reta: a interpolação é exata, então as derivadas também.
	{
		const double Steps[] = { 0.010, 0.040, 0.025, 0.033 };
		TArray<double> Times;
		TArray<FVector2D> Values;
		double Time = 2.0;
		for (int32 Index = 0; Index < 40; ++Index)
		{
			Times.Add(Time);
			Values.Add(FVector2D(120.0 * Time - 7.0, -45.0 * Time + 2.0));
			Time += Steps[Index % UE_ARRAY_COUNT(Steps)];
		}
		TestTrue(TEXT("Reta irregular calculada"), SavitzkyGolayDerivatives(Times, Values, Rate, First, Second));
		double WorstFirst = 0.0;
		double WorstSecond = 0.0;
		for (int32 Index = 0; Index < First.Num(); ++Index)
		{
			WorstFirst = FMath::Max(WorstFirst, (First[Index] - FVector2D(120.0, -45.0)).Size());
			WorstSecond = FMath::Max(WorstSecond, Second[Index].Size());
		}
		TestGreaterThan(TEXT("Há resultados"), First.Num(), 50);
		TestNearlyEqual(TEXT("Inclinação da reta"), WorstFirst, 0.0, 1.0e-6);
		TestNearlyEqual(TEXT("Curvatura da reta"), WorstSecond, 0.0, 1.0e-4);
	}

	// Amostragem irregular e densa de uma quadrática. O erro de interpolação é no máximo f'' H²/8 com H = 1/220 s,
	// o que limita o desvio a 0,006 na primeira derivada e 0,36 na segunda.
	{
		const double Steps[] = { 1.0 / 300.0, 1.0 / 220.0, 1.0 / 260.0 };
		TArray<double> Times;
		TArray<FVector2D> Values;
		double Time = 0.0;
		for (int32 Index = 0; Index < 300; ++Index)
		{
			Times.Add(Time);
			Values.Add(FVector2D(50.0 * Time * Time + 10.0 * Time, -80.0 * Time * Time + 5.0));
			Time += Steps[Index % UE_ARRAY_COUNT(Steps)];
		}
		TestTrue(TEXT("Quadrática irregular calculada"), SavitzkyGolayDerivatives(Times, Values, Rate, First, Second));
		double WorstFirst = 0.0;
		double WorstSecond = 0.0;
		for (int32 Index = 0; Index < First.Num(); ++Index)
		{
			const double SampleTime = (Index + 3) / Rate;
			WorstFirst = FMath::Max(WorstFirst, (First[Index] - FVector2D(100.0 * SampleTime + 10.0, -160.0 * SampleTime)).GetAbsMax());
			WorstSecond = FMath::Max(WorstSecond, (Second[Index] - FVector2D(100.0, -160.0)).GetAbsMax());
		}
		TestGreaterThan(TEXT("Há resultados na quadrática"), First.Num(), 50);
		TestNearlyEqual(TEXT("Primeira derivada da quadrática"), WorstFirst, 0.0, 0.01);
		TestNearlyEqual(TEXT("Segunda derivada da quadrática"), WorstSecond, 0.0, 0.4);
	}

	// Seis pontos na grade não preenchem a janela de sete; o sétimo produz exatamente um resultado.
	for (const int32 NumIntervals : { 5, 6 })
	{
		TArray<double> Times;
		TArray<FVector2D> Values;
		for (int32 Index = 0; Index <= NumIntervals; ++Index)
		{
			Times.Add(Index / Rate);
			Values.Add(FVector2D(Index, 0.0));
		}
		Times.Add((NumIntervals + 0.5) / Rate);
		Values.Add(FVector2D(NumIntervals + 0.5, 0.0));
		const bool bCalculated = SavitzkyGolayDerivatives(Times, Values, Rate, First, Second);
		TestTrue(FString::Printf(TEXT("Janela com %d pontos"), NumIntervals + 1), bCalculated == (NumIntervals == 6));
		TestEqual(FString::Printf(TEXT("Resultados com %d pontos"), NumIntervals + 1), First.Num(), NumIntervals == 6 ? 1 : 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMotionProfileTest, "HumanMotion.Core.MotionAnalysis.AccelerateCruiseBrake", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreMotionProfileTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;
	using HumanMotion::Analysis::AnalyzeMotion;

	const TArray<FHMFrameSample> Samples = MakeProfile(false);
	TArray<FHMTelemetryEvent> Events;
	Events.Add(MakeEvent(InputStartTime, HumanMotion::Events::InputStart));
	Events.Add(MakeEvent(InputReleaseTime, HumanMotion::Events::InputRelease));

	const FHMMotionSummary Motion = AnalyzeMotion(Samples, Events);
	TestProfileResponse(*this, Motion);
	TestNearlyEqual(TEXT("Velocidade máxima"), Motion.MaxHorizontalSpeed, 400.0, 1.0e-6);
	TestNearlyEqual(TEXT("Distância: 160 + 840 + 100"), Motion.DistanceTravelled, 1100.0, 1.0e-3);
	TestNearlyEqual(TEXT("Aceleração máxima é a da frenagem"), Motion.Acceleration.Max, 800.0, 0.01);
	TestNearlyEqual(TEXT("Aceleração mínima"), Motion.Acceleration.Min, 0.0, 0.01);
	// Quina de 800 cm/s² sobre um ponto da grade: 800 * 60 * 12/42, pela soma dos pesos da segunda derivada.
	TestNearlyEqual(TEXT("Jerk máximo"), Motion.Jerk.Max, 13714.2857, 1.0);
	TestNearlyEqual(TEXT("Jerk mediano: a maior parte do perfil é uniforme"), Motion.Jerk.Median, 0.0, 0.01);
	TestNearlyEqual(TEXT("Tempo de quadro"), Motion.FrameTimeMs.Mean, 1000.0 / 60.0, 1.0e-6);
	TestNearlyEqual(TEXT("Sem variação vertical"), Motion.VerticalRange, 0.0, 1.0e-9);
	TestNearlyEqual(TEXT("Sem giro"), Motion.MaxYawStep, 0.0, 1.0e-9);

	// Uma soltura breve no meio não redefine a latência nem a parada: valem o primeiro início e a última soltura.
	Events.Insert(MakeEvent(2.0, HumanMotion::Events::InputRelease), 1);
	Events.Insert(MakeEvent(2.05, HumanMotion::Events::InputStart), 2);
	TestProfileResponse(*this, AnalyzeMotion(Samples, Events));

	// Sem eventos, as transições da direção desejada dizem o mesmo.
	TestProfileResponse(*this, AnalyzeMotion(MakeProfile(true), TConstArrayView<FHMTelemetryEvent>()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMotionUnavailableTest, "HumanMotion.Core.MotionAnalysis.UnavailableMetrics", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreMotionUnavailableTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;
	using HumanMotion::Analysis::AnalyzeMotion;

	const FHMMotionSummary NoInput = AnalyzeMotion(MakeProfile(false), TConstArrayView<FHMTelemetryEvent>());
	TestFalse(TEXT("Sem entrada conhecida não há latência"), NoInput.InputToMotionTime.bAvailable);
	TestFalse(TEXT("Sem entrada conhecida não há tempo de parada"), NoInput.ReleaseToStopTime.bAvailable);
	TestFalse(TEXT("Sem entrada conhecida não há distância de frenagem"), NoInput.BrakingDistance.bAvailable);
	TestNearlyEqual(TEXT("A distância não depende da entrada"), NoInput.DistanceTravelled, 1100.0, 1.0e-3);

	// Entrada aplicada, mas o personagem não saiu do lugar.
	TArray<FHMFrameSample> Blocked;
	for (int32 Index = 0; Index < 120; ++Index)
	{
		Blocked.Add(MakeMotionSample(Index, 0.0, 0.0));
	}
	const TArray<FHMTelemetryEvent> Start = { MakeEvent(0.5, HumanMotion::Events::InputStart) };
	const FHMMotionSummary Still = AnalyzeMotion(Blocked, Start);
	TestFalse(TEXT("Nunca começou a andar"), Still.InputToMotionTime.bAvailable);
	TestFalse(TEXT("Nunca atingiu velocidade estável"), Still.TimeToSteadySpeed.bAvailable);
	TestFalse(TEXT("Sem altura da pelve"), Still.PelvisHeight.IsValid());

	const FHMMotionSummary Empty = AnalyzeMotion(TConstArrayView<FHMFrameSample>(), Start);
	TestFalse(TEXT("Sessão vazia não tem aceleração"), Empty.Acceleration.IsValid());
	TestFalse(TEXT("Sessão vazia não tem latência"), Empty.InputToMotionTime.bAvailable);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMotionBreakTest, "HumanMotion.Core.MotionAnalysis.InvalidFramesBreakSeries", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreMotionBreakTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;
	using HumanMotion::Analysis::AnalyzeMotion;

	// Parado, teleporte de 50 m com giro de 90° e, do outro lado, 400 cm/s constantes.
	TArray<FHMFrameSample> Samples;
	for (int32 Index = 0; Index < 61; ++Index)
	{
		const bool bBefore = Index < 30;
		FHMFrameSample Sample = MakeMotionSample(Index, bBefore ? 0.0 : 5000.0 + 400.0 * (Index - 31) * Frame60, bBefore ? 0.0 : 400.0);
		Sample.ActorRotation.Yaw = bBefore ? 0.0 : 90.0;
		Sample.bValid = Index != 30;
		Samples.Add(Sample);
	}
	const FHMMotionSummary Broken = AnalyzeMotion(Samples, TConstArrayView<FHMTelemetryEvent>());
	TestEqual(TEXT("Dois trechos de 30 amostras, menos as bordas"), Broken.Acceleration.NumSamples, 48);
	TestNearlyEqual(TEXT("Nenhuma aceleração atravessa a quebra"), Broken.Acceleration.Max, 0.0, 1.0e-6);
	TestNearlyEqual(TEXT("Nenhum jerk atravessa a quebra"), Broken.Jerk.Max, 0.0, 1.0e-3);
	TestNearlyEqual(TEXT("O giro do teleporte não conta"), Broken.MaxYawStep, 0.0, 1.0e-9);
	TestNearlyEqual(TEXT("O salto não entra na distância: 29 passos de 6,667 cm"), Broken.DistanceTravelled, 29.0 * 400.0 / 60.0, 1.0e-3);

	// A velocidade sobe e desce enquanto não há amostras: os instantes são desconhecidos, não os da amostra seguinte.
	const TArray<FHMTelemetryEvent> HiddenStart = { MakeEvent(29.0 * Frame60, HumanMotion::Events::InputStart) };
	const FHMMotionSummary HiddenRise = AnalyzeMotion(Samples, HiddenStart);
	TestFalse(TEXT("Partida dentro da quebra: latência indisponível"), HiddenRise.InputToMotionTime.bAvailable);
	TestFalse(TEXT("Partida dentro da quebra: tempo até a velocidade estável indisponível"), HiddenRise.TimeToSteadySpeed.bAvailable);
	TestTrue(TEXT("A velocidade estável continua conhecida"), HiddenRise.SteadySpeed.bAvailable);

	TArray<FHMFrameSample> Stopping;
	for (int32 Index = 0; Index < 61; ++Index)
	{
		const bool bBefore = Index < 30;
		FHMFrameSample Sample = MakeMotionSample(Index, 400.0 * FMath::Min(Index, 30) * Frame60, bBefore ? 400.0 : 0.0);
		Sample.bValid = Index != 30;
		Stopping.Add(Sample);
	}
	const TArray<FHMTelemetryEvent> HiddenEnd = { MakeEvent(0.0, HumanMotion::Events::InputStart), MakeEvent(29.0 * Frame60, HumanMotion::Events::InputRelease) };
	const FHMMotionSummary HiddenStop = AnalyzeMotion(Stopping, HiddenEnd);
	TestFalse(TEXT("Parada dentro da quebra: tempo de parada indisponível"), HiddenStop.ReleaseToStopTime.bAvailable);
	TestFalse(TEXT("Parada dentro da quebra: frenagem indisponível"), HiddenStop.BrakingDistance.bAvailable);

	// Dois movimentos separados por uma parada: 400 cm/s e depois 200 cm/s. A velocidade estável é a do primeiro, o mesmo
	// em que o tempo até ela é medido.
	TArray<FHMFrameSample> TwoMoves;
	double Path = 0.0;
	for (int32 Index = 0; Index < 360; ++Index)
	{
		const double Time = Index * Frame60;
		const double Speed = Time < 2.0 ? FMath::Min(400.0, 800.0 * Time) : Time < 3.0 ? FMath::Max(0.0, 400.0 - 800.0 * (Time - 2.0))
			: Time < 5.0 ? FMath::Min(200.0, 800.0 * (Time - 3.0)) : 200.0;
		Path += Speed * Frame60;
		TwoMoves.Add(MakeMotionSample(Index, Path, Speed));
	}
	const TArray<FHMTelemetryEvent> TwoMoveEvents = { MakeEvent(0.0, HumanMotion::Events::InputStart), MakeEvent(2.0, HumanMotion::Events::InputRelease),
		MakeEvent(3.0, HumanMotion::Events::InputStart), MakeEvent(5.9, HumanMotion::Events::InputRelease) };
	const FHMMotionSummary First = AnalyzeMotion(TwoMoves, TwoMoveEvents);
	TestNearlyEqual(TEXT("Velocidade estável do primeiro movimento"), First.SteadySpeed.Value, 400.0, 1.0e-6);
	TestNearlyEqual(TEXT("Tempo até 95% de 400 cm/s a 800 cm/s²"), First.TimeToSteadySpeed.Value, 0.475, 1.0e-3);

	// O mesmo sem eventos, como em uma gravação manual: as transições da direção desejada delimitam o primeiro movimento.
	for (FHMFrameSample& Sample : TwoMoves)
	{
		const bool bInput = (Sample.Time > 0.0 && Sample.Time < 2.0) || (Sample.Time >= 3.0 && Sample.Time < 5.9);
		Sample.DesiredDirection = bInput ? FVector::ForwardVector : FVector::ZeroVector;
		Sample.Available = EHMDataField::DesiredDirection;
	}
	const FHMMotionSummary Derived = AnalyzeMotion(TwoMoves, TConstArrayView<FHMTelemetryEvent>());
	TestNearlyEqual(TEXT("Sem eventos, a velocidade estável também é a do primeiro movimento"), Derived.SteadySpeed.Value, 400.0, 1.0e-6);

	// Giro contínuo de 3° por frame que passa por 180°.
	TArray<FHMFrameSample> Turning;
	for (int32 Index = 0; Index < 20; ++Index)
	{
		FHMFrameSample Sample = MakeMotionSample(Index, 0.0, 0.0);
		Sample.ActorRotation.Yaw = FRotator::NormalizeAxis(170.0 + 3.0 * Index);
		Sample.ActorLocation.Z = 90.0 + (Index == 7 ? 12.0 : Index == 9 ? -4.0 : 0.0);
		Sample.YawRate = -180.0;
		Turning.Add(Sample);
	}
	const FHMMotionSummary Turn = AnalyzeMotion(Turning, TConstArrayView<FHMTelemetryEvent>());
	TestNearlyEqual(TEXT("Passo de yaw através de 180°"), Turn.MaxYawStep, 3.0, 1.0e-6);
	TestNearlyEqual(TEXT("Velocidade de giro em módulo"), Turn.YawRate.Mean, 180.0, 1.0e-9);
	TestNearlyEqual(TEXT("Amplitude vertical"), Turn.VerticalRange, 16.0, 1.0e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreMotionSoleHeightTest, "HumanMotion.Core.MotionAnalysis.PenetrationAndFloating", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreMotionSoleHeightTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	TArray<FHMFrameSample> Samples;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		FHMFrameSample Sample = MakeMotionSample(Index, 0.0, 0.0);
		Sample.FootLeft.Slide.bInContact = true;
		Sample.FootLeft.Slide.bHasSoleHeight = true;
		Sample.FootLeft.Slide.SoleHeight = -1.5;
		// Um pé em balanço a 20 cm não está flutuando: só o contato conta.
		Sample.FootRight.Slide.bInContact = Index < 5;
		Sample.FootRight.Slide.bHasSoleHeight = true;
		Sample.FootRight.Slide.SoleHeight = Index < 5 ? 2.0 : 20.0;
		Samples.Add(Sample);
	}
	const FHMMotionSummary Motion = HumanMotion::Analysis::AnalyzeMotion(Samples, TConstArrayView<FHMTelemetryEvent>());
	TestEqual(TEXT("Dez amostras de um pé e cinco do outro"), Motion.FootPenetration.NumSamples, 15);
	TestNearlyEqual(TEXT("Penetração máxima"), Motion.FootPenetration.Max, 1.5, 1.0e-9);
	TestNearlyEqual(TEXT("Penetração média: 10 * 1,5 / 15"), Motion.FootPenetration.Mean, 1.0, 1.0e-9);
	TestNearlyEqual(TEXT("Flutuação máxima"), Motion.FootFloating.Max, 2.0, 1.0e-9);
	return true;
}

// ===================================================================================================================
// Exportação
// ===================================================================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportFramesTest, "HumanMotion.Core.Exporter.FramesCsv", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportFramesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const FCsvTable Table(FHMTelemetryExporter::BuildFramesCsv(*MakeSession()));
	TestEqualSensitive(TEXT("Cabeçalho do contrato"), FString::Join(Table.Header, TEXT(",")), GetExpectedFramesHeader());
	if (!TestEqual(TEXT("Uma linha por amostra"), Table.Rows.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Colunas da linha completa"), Table.Rows[0].Num(), Table.Header.Num());
	TestEqual(TEXT("Colunas da linha sem dados opcionais"), Table.Rows[1].Num(), Table.Header.Num());

	// Valores distintos em cada coluna: uma troca de ordem entre cabeçalho e linha aparece aqui.
	const FNumberCell Numbers[] =
	{
		{ TEXT("frame"), 42.0 }, { TEXT("time_s"), 1.25 }, { TEXT("dt_s"), 0.0125 }, { TEXT("real_dt_s"), 0.0175 }, { TEXT("valid"), 1.0 },
		{ TEXT("x"), 100.5 }, { TEXT("y"), -200.25 }, { TEXT("z"), 88.0 }, { TEXT("yaw"), 33.5 },
		{ TEXT("vx"), 300.0 }, { TEXT("vy"), 400.0 }, { TEXT("vz"), -12.5 }, { TEXT("speed_h"), 500.0 }, { TEXT("speed_v"), -12.5 },
		{ TEXT("accel_tangential"), -14.0 }, { TEXT("accel_h"), 50.0 }, { TEXT("yaw_rate"), 21.0 },
		{ TEXT("desired_x"), 0.6 }, { TEXT("desired_y"), 0.8 }, { TEXT("desired_speed"), 510.0 }, { TEXT("move_angle"), 19.63 },
		{ TEXT("desired_error"), 1.5 }, { TEXT("distance"), 625.0 }, { TEXT("on_ground"), 1.0 }, { TEXT("crouched"), 0.0 },
		{ TEXT("slope"), 30.0 }, { TEXT("slope_along"), 23.5 }, { TEXT("floor_ny"), -0.5 }, { TEXT("floor_nz"), 0.866 },
		{ TEXT("root_x"), 101.0 }, { TEXT("root_z"), 103.0 }, { TEXT("root_yaw"), 34.5 }, { TEXT("pelvis_y"), 105.0 },
		{ TEXT("hand_l_z"), 109.0 }, { TEXT("hand_r_x"), 110.0 }, { TEXT("root_capsule_offset"), 2.25 }, { TEXT("pelvis_capsule_offset"), 3.25 },
		{ TEXT("anim_time"), 0.625 }, { TEXT("play_rate"), 1.125 }, { TEXT("search_cost"), 0.375 }, { TEXT("blend_count"), 3.0 }, { TEXT("blend_weight"), 0.875 },
		{ TEXT("foot_l_x"), 1001.0 }, { TEXT("foot_l_pitch"), 4.5 }, { TEXT("foot_l_yaw"), 5.5 }, { TEXT("foot_l_roll"), 6.5 }, { TEXT("ball_l_z"), 1009.0 },
		{ TEXT("contact_l"), 0.9375 }, { TEXT("in_contact_l"), 1.0 }, { TEXT("slide_l"), 1010.25 }, { TEXT("audit_slide_l"), 1011.25 },
		{ TEXT("stance_path_l"), 1012.25 }, { TEXT("stance_drift_l"), 1013.25 }, { TEXT("stance_time_l"), 0.75 }, { TEXT("sole_height_l"), -0.5 },
		{ TEXT("foot_r_y"), 2002.0 }, { TEXT("contact_r"), 0.0625 }, { TEXT("slide_r"), 2010.25 }, { TEXT("sole_height_r"), -0.5 },
	};
	for (const FNumberCell& Number : Numbers)
	{
		const FString Cell = Table.GetCell(0, Number.Column);
		if (TestTrue(FString::Printf(TEXT("%s é número: '%s'"), Number.Column, *Cell), Cell.IsNumeric()))
		{
			TestNearlyEqual(Number.Column, FCString::Atod(*Cell), Number.Value, 1.0e-3);
		}
	}

	const FTextCell Texts[] =
	{
		{ TEXT("movement_mode"), TEXT("Walking") }, { TEXT("locomotion"), TEXT("Run") }, { TEXT("gait"), TEXT("Run") },
		{ TEXT("animation"), TEXT("Corrida, início \"A\"") }, { TEXT("database"), TEXT("Banco_Ação") }, { TEXT("montage"), TEXT("Salto_Montagem") },
		{ TEXT("contact_source_l"), TEXT("AnimCurve") }, { TEXT("slide_state_l"), TEXT("Moderate") },
	};
	for (const FTextCell& Text : Texts)
	{
		TestEqualSensitive(Text.Column, Table.GetCell(0, Text.Column), FString(Text.Value));
	}

	const TCHAR* const Unavailable[] =
	{
		TEXT("move_angle"), TEXT("root_x"), TEXT("root_z"), TEXT("root_yaw"), TEXT("root_capsule_offset"),
		TEXT("desired_x"), TEXT("desired_y"), TEXT("desired_speed"), TEXT("desired_error"), TEXT("slope"), TEXT("floor_nx"), TEXT("floor_nz"),
		TEXT("pelvis_x"), TEXT("pelvis_z"), TEXT("pelvis_capsule_offset"), TEXT("hand_l_x"), TEXT("hand_r_z"), TEXT("gait"), TEXT("animation"),
		TEXT("anim_time"), TEXT("play_rate"), TEXT("database"), TEXT("search_cost"), TEXT("montage"), TEXT("blend_count"), TEXT("blend_weight"),
		TEXT("contact_l"), TEXT("slide_l"), TEXT("audit_slide_l"), TEXT("sole_height_l"),
		TEXT("contact_r"), TEXT("slide_r"), TEXT("audit_slide_r"), TEXT("sole_height_r"),
	};
	for (const TCHAR* Column : Unavailable)
	{
		TestEqual(FString::Printf(TEXT("%s indisponível é célula vazia, não zero"), Column), Table.GetCell(1, Column), FString());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportProceduralTest, "HumanMotion.Core.Exporter.ProceduralCsv", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportProceduralTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const TSharedRef<FHMSessionData> Session = MakeProceduralSession();
	const FCsvTable Table(FHMTelemetryExporter::BuildProceduralCsv(*Session));
	TestEqualSensitive(TEXT("Cabeçalho do contrato"), FString::Join(Table.Header, TEXT(",")),
		FString(TEXT("frame,time_s,profile,passthrough,feature_mask,requested_gait,input_magnitude,has_input,target_speed,current_speed,")
			TEXT("body_accel_forward,body_accel_right,body_accel_up,turn_rate,turn_angle,grounded,braking,predicted_stop_distance,")
			TEXT("braking_deceleration,stop_matched,last_stop_distance,last_stop_time,stair_alpha,path_slope,effort,breath,")
			TEXT("breath_period,idle_time,component_cost_ms,lean_lateral,lean_forward,posture_correction,pelvis_offset_forward,")
			TEXT("pelvis_offset_right,pelvis_offset_up,foot_lift_l,foot_lift_r,node_contact_l,node_contact_r,breathing_angle,")
			TEXT("active_controls,node_cost_ms,foot_slide_l,foot_slide_r")));
	if (!TestEqual(TEXT("Uma linha por amostra"), Table.Rows.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Colunas da linha completa"), Table.Rows[0].Num(), Table.Header.Num());
	TestEqual(TEXT("Colunas da linha sem o nó de pose"), Table.Rows[1].Num(), Table.Header.Num());

	const FNumberCell Numbers[] =
	{
		{ TEXT("passthrough"), 0.0 }, { TEXT("feature_mask"), 2045.0 }, { TEXT("input_magnitude"), 0.75 }, { TEXT("has_input"), 1.0 },
		{ TEXT("target_speed"), 650.0 }, { TEXT("current_speed"), 612.5 }, { TEXT("body_accel_forward"), -310.5 }, { TEXT("body_accel_right"), 120.25 },
		{ TEXT("body_accel_up"), 4.5 }, { TEXT("turn_rate"), 45.5 }, { TEXT("turn_angle"), -22.5 }, { TEXT("grounded"), 1.0 }, { TEXT("braking"), 1.0 },
		{ TEXT("predicted_stop_distance"), 128.25 }, { TEXT("braking_deceleration"), 900.0 }, { TEXT("stop_matched"), 1.0 },
		{ TEXT("last_stop_distance"), 95.5 }, { TEXT("last_stop_time"), 0.4375 }, { TEXT("stair_alpha"), 0.625 }, { TEXT("path_slope"), 12.5 },
		{ TEXT("effort"), 0.3125 }, { TEXT("breath"), 0.5625 }, { TEXT("breath_period"), 3.5 }, { TEXT("idle_time"), 0.125 },
		{ TEXT("component_cost_ms"), 0.25 }, { TEXT("lean_lateral"), 2.125 }, { TEXT("lean_forward"), -1.5 }, { TEXT("posture_correction"), 3.25 },
		{ TEXT("pelvis_offset_forward"), 0.5 }, { TEXT("pelvis_offset_right"), -0.75 }, { TEXT("pelvis_offset_up"), -2.5 },
		{ TEXT("foot_lift_l"), 4.5 }, { TEXT("foot_lift_r"), -1.25 }, { TEXT("node_contact_l"), 0.9375 }, { TEXT("node_contact_r"), 0.0625 },
		{ TEXT("breathing_angle"), 0.875 }, { TEXT("active_controls"), 2.0 }, { TEXT("node_cost_ms"), 0.03125 },
		{ TEXT("foot_slide_l"), -5.5 }, { TEXT("foot_slide_r"), 3.75 },
	};
	for (const FNumberCell& Number : Numbers)
	{
		const FString Cell = Table.GetCell(0, Number.Column);
		if (TestTrue(FString::Printf(TEXT("%s é número: '%s'"), Number.Column, *Cell), Cell.IsNumeric()))
		{
			TestNearlyEqual(Number.Column, FCString::Atod(*Cell), Number.Value, 1.0e-4);
		}
	}
	TestEqualSensitive(TEXT("Perfil com vírgula no nome"), Table.GetCell(0, TEXT("profile")), FString(TEXT("Perfil, leve")));
	TestEqualSensitive(TEXT("Marcha pedida"), Table.GetCell(0, TEXT("requested_gait")), FString(TEXT("Sprint")));

	const TCHAR* const Unavailable[] =
	{
		TEXT("profile"), TEXT("turn_rate"), TEXT("last_stop_distance"), TEXT("last_stop_time"), TEXT("breath_period"),
		TEXT("lean_lateral"), TEXT("lean_forward"), TEXT("posture_correction"), TEXT("pelvis_offset_forward"), TEXT("pelvis_offset_right"),
		TEXT("pelvis_offset_up"), TEXT("foot_lift_l"), TEXT("foot_lift_r"), TEXT("node_contact_l"), TEXT("node_contact_r"),
		TEXT("breathing_angle"), TEXT("active_controls"), TEXT("node_cost_ms"), TEXT("foot_slide_l"), TEXT("foot_slide_r"),
	};
	for (const TCHAR* Column : Unavailable)
	{
		TestEqual(FString::Printf(TEXT("%s indisponível é célula vazia, não zero"), Column), Table.GetCell(1, Column), FString());
	}

	// O que permite unir os dois arquivos: mesmas chaves, escritas do mesmo jeito, e nenhum outro nome em comum.
	const FCsvTable Frames(FHMTelemetryExporter::BuildFramesCsv(*Session));
	for (int32 Row = 0; Row < 2; ++Row)
	{
		TestEqualSensitive(TEXT("Quadro igual ao de frames.csv"), Table.GetCell(Row, TEXT("frame")), Frames.GetCell(Row, TEXT("frame")));
		TestEqualSensitive(TEXT("Tempo igual ao de frames.csv"), Table.GetCell(Row, TEXT("time_s")), Frames.GetCell(Row, TEXT("time_s")));
	}
	for (const FString& Column : Table.Header)
	{
		if (Column != TEXT("frame") && Column != TEXT("time_s"))
		{
			TestFalse(FString::Printf(TEXT("%s não existe em frames.csv"), *Column), Frames.Header.Contains(Column));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportWithoutProceduralTest, "HumanMotion.Core.Exporter.ProceduralOnlyWithComponent", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportWithoutProceduralTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const TSharedRef<FHMSessionData> Original = MakeSession();
	const TSharedRef<FHMSessionData> Procedural = MakeProceduralSession();
	TestEqual(TEXT("Sem componente, nenhuma linha"), FCsvTable(FHMTelemetryExporter::BuildProceduralCsv(*Original)).Rows.Num(), 0);
	TestEqualSensitive(TEXT("frames.csv não muda por causa do componente"),
		FHMTelemetryExporter::BuildFramesCsv(*Procedural), FHMTelemetryExporter::BuildFramesCsv(*Original));

	for (const TSharedRef<FHMSessionData>& Session : { Original, Procedural })
	{
		const bool bExpected = !Session->ProceduralSamples.IsEmpty();
		const FString Id = FHMTelemetryExporter::MakeSessionId(TEXT("CoreProceduralExport"));
		const FString Directory = FHMTelemetryExporter::GetSessionDirectory(Id);
		Session->Summary.SessionId = Id;
		ON_SCOPE_EXIT
		{
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
		};

		FHMTelemetryExporter::ExportAsync(Session);
		FHMTelemetryExporter::Flush();
		TestTrue(TEXT("session.json existe"), IFileManager::Get().FileExists(*(Directory / TEXT("session.json"))));
		TestTrue(bExpected ? TEXT("procedural.csv existe com o componente") : TEXT("procedural.csv não existe sem o componente"),
			IFileManager::Get().FileExists(*(Directory / TEXT("procedural.csv"))) == bExpected);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportTablesTest, "HumanMotion.Core.Exporter.StancesAndEventsCsv", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportTablesTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const TSharedRef<FHMSessionData> Session = MakeSession();

	const FCsvTable Stances(FHMTelemetryExporter::BuildStancesCsv(*Session));
	TestEqualSensitive(TEXT("Cabeçalho dos apoios"), FString::Join(Stances.Header, TEXT(",")),
		FString(TEXT("foot,start_s,duration_s,path_cm,net_drift_cm,max_drift_cm,max_speed_cm_s,samples,end_reason")));
	if (TestEqual(TEXT("Um apoio por pé"), Stances.Rows.Num(), 2))
	{
		for (const TArray<FString>& Row : Stances.Rows)
		{
			TestEqual(TEXT("Colunas do apoio"), Row.Num(), Stances.Header.Num());
		}
		TestNotEqual(TEXT("Os pés são distinguíveis"), Stances.GetCell(0, TEXT("foot")), Stances.GetCell(1, TEXT("foot")));
		TestNearlyEqual(TEXT("Início"), FCString::Atod(*Stances.GetCell(0, TEXT("start_s"))), 0.25, 1.0e-6);
		TestNearlyEqual(TEXT("Caminho"), FCString::Atod(*Stances.GetCell(0, TEXT("path_cm"))), 4.0, 1.0e-6);
		TestNearlyEqual(TEXT("Desvio líquido"), FCString::Atod(*Stances.GetCell(0, TEXT("net_drift_cm"))), 2.0, 1.0e-6);
		TestNearlyEqual(TEXT("Desvio máximo"), FCString::Atod(*Stances.GetCell(0, TEXT("max_drift_cm"))), 3.0, 1.0e-6);
		TestEqual(TEXT("Amostras"), Stances.GetCell(0, TEXT("samples")), FString(TEXT("30")));
		TestEqualSensitive(TEXT("Motivo do fim à esquerda"), Stances.GetCell(0, TEXT("end_reason")), FString(TEXT("LeftGround")));
		TestEqualSensitive(TEXT("Motivo do fim à direita"), Stances.GetCell(1, TEXT("end_reason")), FString(TEXT("SessionEnded")));
	}

	const FCsvTable Events(FHMTelemetryExporter::BuildEventsCsv(*Session));
	TestEqualSensitive(TEXT("Cabeçalho dos eventos"), FString::Join(Events.Header, TEXT(",")), FString(TEXT("time_s,name,detail")));
	if (TestEqual(TEXT("A quebra de linha no detalhe não cria outra linha"), Events.Rows.Num(), 2))
	{
		TestEqual(TEXT("Colunas do evento"), Events.Rows[0].Num(), 3);
		TestNearlyEqual(TEXT("Tempo do evento"), FCString::Atod(*Events.GetCell(0, TEXT("time_s"))), 0.5, 1.0e-6);
		TestEqualSensitive(TEXT("Nome do evento"), Events.GetCell(0, TEXT("name")), FString(TEXT("InputStart")));
		TestEqualSensitive(TEXT("Vírgula, aspas, acentos e quebra de linha sobrevivem"), Events.GetCell(0, TEXT("detail")), FString(HostileText));
		TestEqual(TEXT("Detalhe vazio"), Events.GetCell(1, TEXT("detail")), FString());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportJsonTest, "HumanMotion.Core.Exporter.SessionJson", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportJsonTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const TSharedRef<FHMSessionData> Session = MakeSession();
	// NaN não existe em JSON: gravado como número, tornaria o arquivo inteiro ilegível.
	Session->Summary.Motion.BrakingDistance = FHMOptionalMetric(std::numeric_limits<double>::quiet_NaN());

	const TSharedPtr<FJsonObject> Root = ParseJson(FHMTelemetryExporter::BuildSessionJson(*Session));
	if (!TestTrue(TEXT("O JSON é lido de volta"), Root.IsValid()))
	{
		return false;
	}

	TestJsonNumber(*this, Root, TEXT("schemaVersion"), 1.0);
	TestJsonString(*this, Root, TEXT("units.length"), TEXT("cm"));
	TestJsonString(*this, Root, TEXT("units.time"), TEXT("s"));
	TestJsonString(*this, Root, TEXT("units.angle"), TEXT("deg"));
	TestJsonString(*this, Root, TEXT("metadata.observação"), HostileText);
	TestJsonString(*this, Root, TEXT("summary.sessionId"), TEXT("sessao-de-teste"));
	TestJsonString(*this, Root, TEXT("summary.testId"), TEXT("HM_001"));
	TestJsonString(*this, Root, TEXT("summary.subjectClass"), TEXT("Personagem Açaí"));
	TestJsonString(*this, Root, TEXT("summary.level"), TEXT("Advanced"));
	TestJsonNumber(*this, Root, TEXT("summary.numFrames"), 2.0);

	const TSharedPtr<FJsonValue> TimeDilated = FindJson(Root, TEXT("summary.timeDilated"));
	TestTrue(TEXT("timeDilated sem o prefixo b"), TimeDilated.IsValid() && TimeDilated->Type == EJson::Boolean && TimeDilated->AsBool());

	TestJsonNumber(*this, Root, TEXT("summary.footLeft.slideSpeed.numSamples"), 3.0);
	TestJsonNumber(*this, Root, TEXT("summary.footLeft.slideSpeed.mean"), 3.0);
	TestJsonNumber(*this, Root, TEXT("summary.footLeft.slideSpeed.p95"), 5.6);
	TestJsonNumber(*this, Root, TEXT("summary.footLeft.slideSpeed.max"), 6.0);
	TestJsonNull(*this, Root, TEXT("summary.footRight.slideSpeed"));
	TestJsonNumber(*this, Root, TEXT("summary.motion.inputToMotionTime"), 0.25);
	TestJsonNull(*this, Root, TEXT("summary.motion.releaseToStopTime"));
	TestJsonNull(*this, Root, TEXT("summary.motion.brakingDistance"));
	TestJsonNull(*this, Root, TEXT("summary.motion.jerk"));

	const TSharedPtr<FJsonValue> EventList = FindJson(Root, TEXT("events"));
	if (TestTrue(TEXT("events é lista"), EventList.IsValid() && EventList->Type == EJson::Array)
		&& TestEqual(TEXT("Dois eventos"), EventList->AsArray().Num(), 2))
	{
		const TSharedPtr<FJsonObject> Event = EventList->AsArray()[0]->AsObject();
		TestJsonNumber(*this, Event, TEXT("time"), 0.5);
		TestJsonString(*this, Event, TEXT("name"), TEXT("InputStart"));
		TestJsonString(*this, Event, TEXT("detail"), HostileText);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportSessionIdTest, "HumanMotion.Core.Exporter.SessionIds", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportSessionIdTest::RunTest(const FString& Parameters)
{
	constexpr int32 NumIds = 1000;
	TSet<FString> Ids;
	for (int32 Index = 0; Index < NumIds; ++Index)
	{
		Ids.Add(FHMTelemetryExporter::MakeSessionId(TEXT("HM_001")));
	}
	// Duas sessões com o mesmo Id gravariam na mesma pasta, e a segunda apagaria a primeira.
	TestEqual(TEXT("Mil sessões seguidas, mil identificadores"), Ids.Num(), NumIds);

	const FString Id = FHMTelemetryExporter::MakeSessionId(TEXT("HM_001"));
	FRegexMatcher Matcher(FRegexPattern(TEXT("^\\d{8}-\\d{6}-\\d{3}_HM_001_[0-9A-Fa-f]{4}$")), Id);
	TestTrue(FString::Printf(TEXT("Formato documentado: %s"), *Id), Matcher.FindNext());

	const FString Root = FHMTelemetryExporter::GetOutputRoot();
	TestFalse(TEXT("Raiz absoluta"), FPaths::IsRelative(Root));
	TestTrue(TEXT("Raiz em Saved/HumanMotion"), Root.EndsWith(TEXT("Saved/HumanMotion")));
	TestTrue(TEXT("Pasta da sessão"), FPaths::IsSamePath(FHMTelemetryExporter::GetSessionDirectory(Id), Root / TEXT("Sessions") / Id));
	TestTrue(TEXT("Pasta de relatórios"), FPaths::IsSamePath(FHMTelemetryExporter::GetOutputDirectory(TEXT("Reports")), Root / TEXT("Reports")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportAtomicSaveTest, "HumanMotion.Core.Exporter.AtomicSave", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportAtomicSaveTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	IFileManager& FileManager = IFileManager::Get();
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("HumanMotion") / FGuid::NewGuid().ToString());
	const FString FilePath = Directory / TEXT("arquivo.json");
	ON_SCOPE_EXIT
	{
		FileManager.DeleteDirectory(*Directory, false, true);
	};

	// A segunda gravação é mais curta: sobra da primeira indicaria escrita por cima em vez de substituição.
	const FString Contents[] = { FString(HostileText) + TEXT(" primeira versão, mais longa"), FString(HostileText) };
	for (const FString& Content : Contents)
	{
		TestTrue(TEXT("Gravação relatada como bem-sucedida"), HumanMotion::Json::SaveAtomically(Content, FilePath));

		TArray<uint8> Bytes;
		TestTrue(TEXT("Arquivo legível"), FFileHelper::LoadFileToArray(Bytes, *FilePath));
		const FTCHARToUTF8 Expected(*Content);
		TestTrue(TEXT("Conteúdo idêntico em UTF-8 sem BOM"),
			Bytes.Num() == Expected.Length() && FMemory::Memcmp(Bytes.GetData(), Expected.Get(), Bytes.Num()) == 0);
	}

	TArray<FString> Files;
	FileManager.FindFiles(Files, *(Directory / TEXT("*")), true, false);
	TestEqual(TEXT("Nenhum arquivo temporário deixado para trás"), Files.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreExportAsyncTest, "HumanMotion.Core.Exporter.AsyncExport", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreExportAsyncTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const TSharedRef<FHMSessionData> Session = MakeSession();
	const FString Id = FHMTelemetryExporter::MakeSessionId(TEXT("CoreAsyncExport"));
	const FString Directory = FHMTelemetryExporter::GetSessionDirectory(Id);
	Session->Summary.SessionId = Id;
	Session->Summary.OutputDirectory = Directory;
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	};

	FHMTelemetryExporter::ExportAsync(Session);
	FHMTelemetryExporter::Flush();
	for (const TCHAR* Name : { TEXT("frames.csv"), TEXT("stances.csv"), TEXT("events.csv"), TEXT("session.json") })
	{
		TestTrue(FString::Printf(TEXT("%s existe ao fim de Flush"), Name), IFileManager::Get().FileExists(*(Directory / Name)));
	}

	TArray<uint8> Bytes;
	if (TestTrue(TEXT("session.json legível"), FFileHelper::LoadFileToArray(Bytes, *(Directory / TEXT("session.json")))))
	{
		const FString Content = FString::ConstructFromPtrSize(reinterpret_cast<const UTF8CHAR*>(Bytes.GetData()), Bytes.Num());
		const TSharedPtr<FJsonObject> Root = ParseJson(Content);
		TestJsonString(*this, Root, TEXT("summary.sessionId"), Id);
		TestJsonString(*this, Root, TEXT("metadata.observação"), HostileText);
	}
	return true;
}

// --- Diário das execuções ---------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreRunJournalTest, "HumanMotion.Core.Runner.Journal", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreRunJournalTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::CoreTestsPrivate;

	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("HumanMotion") / FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	};

	FHMRunJournal Journal(Directory / TEXT("Journal") / TEXT("diario.jsonl"));
	const auto ReadLines = [&Journal]()
	{
		FString Content;
		FFileHelper::LoadFileToString(Content, *Journal.GetFilePath());
		TArray<FString> Lines;
		Content.ParseIntoArrayLines(Lines);
		return Lines;
	};

	const TSharedRef<FJsonObject> Started = MakeShared<FJsonObject>();
	Started->SetStringField(TEXT("id"), TEXT("HM_TEST"));
	TestTrue(TEXT("Início gravado"), Journal.Record(TEXT("started"), Started));
	// Lido entre as duas gravações: se o processo morresse aqui, é isto que restaria.
	TestEqual(TEXT("O início já está no disco antes do fim"), ReadLines().Num(), 1);

	const TSharedRef<FJsonObject> Finished = MakeShared<FJsonObject>();
	Finished->SetStringField(TEXT("id"), TEXT("HM_TEST"));
	// Uma quebra de linha no texto não pode partir o registro em dois.
	Finished->SetStringField(TEXT("message"), HostileText);
	TestTrue(TEXT("Fim gravado"), Journal.Record(TEXT("finished"), Finished));

	const TArray<FString> Lines = ReadLines();
	if (TestEqual(TEXT("Uma linha por evento, sem sobrescrever a anterior"), Lines.Num(), 2))
	{
		const TSharedPtr<FJsonObject> First = ParseJson(Lines[0]);
		const TSharedPtr<FJsonObject> Second = ParseJson(Lines[1]);
		TestJsonString(*this, First, TEXT("event"), TEXT("started"));
		TestJsonString(*this, First, TEXT("id"), TEXT("HM_TEST"));
		TestJsonString(*this, Second, TEXT("event"), TEXT("finished"));
		TestJsonString(*this, Second, TEXT("message"), HostileText);
		TestTrue(TEXT("Memória registrada"), First.IsValid() && First->GetNumberField(TEXT("privateMB")) > 0.0);
	}
	return true;
}

// --- Biblioteca de testes ---------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHMCoreLibraryReferenceTest, "HumanMotion.Core.TestLibrary.QualityChecksHaveReference", HumanMotion::CoreTestsPrivate::TestFlags)
bool FHMCoreLibraryReferenceTest::RunTest(const FString& Parameters)
{
	FHMOriginalReference Reference;
	Reference.FootSlideP95 = 12.5f;
	Reference.StancePathMedian = 1.5f;
	Reference.FootPenetrationP95 = 0.5f;
	Reference.WindowDragMean = 1.0f;
	Reference.WindowDragP95 = 2.0f;
	Reference.WindowDragMax = 3.0f;
	Reference.WindowScrapeP95 = 3.5f;
	Reference.RestYawError = 4.0f;
	Reference.MoveToError = 5.0f;
	TestEqual(TEXT("Deslizamento"), Reference.Find(TEXT("FootSlideP95")).Get(-1.0), 12.5);
	TestEqual(TEXT("Deslocamento por apoio"), Reference.Find(TEXT("StancePathMedian")).Get(-1.0), 1.5);
	TestEqual(TEXT("Penetração"), Reference.Find(TEXT("FootPenetrationP95")).Get(-1.0), 0.5);
	TestFalse(TEXT("Medida desconhecida não tem referência"), Reference.Find(TEXT("Inexistente")).IsSet());
	TestFalse(TEXT("Medida que o original não teve não vira zero"), FHMOriginalReference().Find(TEXT("FootSlideP95")).IsSet());

	// Sem amostras, cada verificação ainda declara o que mede. Uma sem referência jamais seria "limitação conhecida".
	const FHMSessionSummary Summary;
	const FHMTestObservation Observation{ Summary, {}, {}, *GetDefault<UHMInputProfile>() };
	const TArray<FHMTestDefinition>& Tests = FHMTestLibrary::GetAll();
	constexpr int32 NumTests = 119;
	TestEqual(TEXT("Testes definidos"), Tests.Num(), NumTests);
	TSet<FName> Ids;
	for (const FHMTestDefinition& Test : Tests)
	{
		Ids.Add(Test.Id);
		// O original não interage: não há medida dele com que comparar, e um limite excedido é sempre preocupação de qualidade.
		const bool bNoOriginal = EnumHasAnyFlags(Test.Requires, EHMTestCapability::Interaction);
		for (const FHMTestDefinition::FCheck& Check : Test.Checks)
		{
			const FHMCheckResult Outcome = Check(Observation);
			TestTrue(FString::Printf(TEXT("%s, %s: medida declarada só nas verificações de qualidade"), *Test.Id.ToString(), *Outcome.Name),
				Outcome.bFunctional == Outcome.Metric.IsNone() && (Outcome.bFunctional || bNoOriginal || Reference.Find(Outcome.Metric).IsSet()));
		}
	}
	TestEqual(TEXT("Identificadores únicos"), Ids.Num(), Tests.Num());
	for (int32 Number = 1; Number <= NumTests; ++Number)
	{
		const FName Id(*FString::Printf(TEXT("HM_%03d"), Number));
		TestTrue(FString::Printf(TEXT("%s definido"), *Id.ToString()), Ids.Contains(Id));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
