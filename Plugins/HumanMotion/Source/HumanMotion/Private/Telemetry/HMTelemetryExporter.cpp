// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Telemetry/HMTelemetryExporter.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HumanMotionLog.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Tasks/Pipe.h"

#include <atomic>

namespace HumanMotion::TelemetryExporterPrivate
{
	constexpr int32 SchemaVersion = 1;

	// Casas decimais. Posições com 0,0001 cm permitem recalcular o deslizamento a 60 Hz com erro abaixo de 0,01 cm/s.
	constexpr int32 DefaultDecimals = 4;
	constexpr int32 TimeDecimals = 6;
	constexpr int32 DeltaDecimals = 8;

	constexpr TCHAR FramesHeader[] =
		TEXT("frame,time_s,dt_s,real_dt_s,valid,x,y,z,yaw,vx,vy,vz,speed_h,speed_v,accel_tangential,accel_h,yaw_rate,")
		TEXT("desired_x,desired_y,desired_speed,move_angle,desired_error,distance,movement_mode,on_ground,crouched,")
		TEXT("slope,slope_along,floor_nx,floor_ny,floor_nz,root_x,root_y,root_z,root_yaw,pelvis_x,pelvis_y,pelvis_z,")
		TEXT("hand_l_x,hand_l_y,hand_l_z,hand_r_x,hand_r_y,hand_r_z,root_capsule_offset,pelvis_capsule_offset,")
		TEXT("locomotion,gait,animation,anim_time,play_rate,database,search_cost,montage,blend_count,blend_weight,")
		TEXT("foot_l_x,foot_l_y,foot_l_z,foot_l_pitch,foot_l_yaw,foot_l_roll,ball_l_x,ball_l_y,ball_l_z,")
		TEXT("contact_l,in_contact_l,contact_source_l,slide_l,audit_slide_l,slide_state_l,")
		TEXT("stance_path_l,stance_drift_l,stance_time_l,sole_height_l,")
		TEXT("foot_r_x,foot_r_y,foot_r_z,foot_r_pitch,foot_r_yaw,foot_r_roll,ball_r_x,ball_r_y,ball_r_z,")
		TEXT("contact_r,in_contact_r,contact_source_r,slide_r,audit_slide_r,slide_state_r,")
		TEXT("stance_path_r,stance_drift_r,stance_time_r,sole_height_r");

	// Nenhum nome repete os de frames.csv além de frame e time_s: os dois arquivos podem ser unidos sem renomear colunas.
	constexpr TCHAR ProceduralHeader[] =
		TEXT("frame,time_s,profile,passthrough,feature_mask,requested_gait,input_magnitude,has_input,target_speed,current_speed,")
		TEXT("body_accel_forward,body_accel_right,body_accel_up,turn_rate,turn_angle,grounded,braking,predicted_stop_distance,")
		TEXT("braking_deceleration,stop_matched,last_stop_distance,last_stop_time,stair_alpha,path_slope,effort,breath,")
		TEXT("breath_period,idle_time,component_cost_ms,lean_lateral,lean_forward,posture_correction,pelvis_offset_forward,")
		TEXT("pelvis_offset_right,pelvis_offset_up,foot_lift_l,foot_lift_r,node_contact_l,node_contact_r,breathing_angle,")
		TEXT("active_controls,node_cost_ms,foot_slide_l,foot_slide_r");

	constexpr TCHAR StancesHeader[] =
		TEXT("foot,start_s,duration_s,path_cm,net_drift_cm,max_drift_cm,max_speed_cm_s,samples,end_reason");

	constexpr TCHAR EventsHeader[] = TEXT("time_s,name,detail");

	template <int32 Size>
	constexpr int32 CountColumns(const TCHAR (&Header)[Size])
	{
		int32 Count = 1;
		for (int32 Index = 0; Index < Size; ++Index)
		{
			Count += Header[Index] == TEXT(',') ? 1 : 0;
		}
		return Count;
	}

	// Nomes escritos à mão em vez de lidos de UEnum: a gravação pode ocorrer enquanto a engine já destrói os UObjects.
	const TCHAR* ToText(EHMTelemetryLevel Value)
	{
		switch (Value)
		{
		case EHMTelemetryLevel::Off: return TEXT("Off");
		case EHMTelemetryLevel::Basic: return TEXT("Basic");
		case EHMTelemetryLevel::Advanced: return TEXT("Advanced");
		}
		return TEXT("");
	}

	const TCHAR* ToText(EHMLocomotionType Value)
	{
		switch (Value)
		{
		case EHMLocomotionType::Unknown: return TEXT("Unknown");
		case EHMLocomotionType::Idle: return TEXT("Idle");
		case EHMLocomotionType::Walk: return TEXT("Walk");
		case EHMLocomotionType::Run: return TEXT("Run");
		case EHMLocomotionType::Sprint: return TEXT("Sprint");
		case EHMLocomotionType::CrouchIdle: return TEXT("CrouchIdle");
		case EHMLocomotionType::CrouchMove: return TEXT("CrouchMove");
		case EHMLocomotionType::InAir: return TEXT("InAir");
		case EHMLocomotionType::Scripted: return TEXT("Scripted");
		}
		return TEXT("");
	}

	const TCHAR* ToText(EHMGait Value)
	{
		switch (Value)
		{
		case EHMGait::Walk: return TEXT("Walk");
		case EHMGait::Run: return TEXT("Run");
		case EHMGait::Sprint: return TEXT("Sprint");
		}
		return TEXT("");
	}

	const TCHAR* ToText(EHMContactSource Value)
	{
		switch (Value)
		{
		case EHMContactSource::Unavailable: return TEXT("Unavailable");
		case EHMContactSource::AnimCurve: return TEXT("AnimCurve");
		case EHMContactSource::Geometric: return TEXT("Geometric");
		}
		return TEXT("");
	}

	const TCHAR* ToText(EHMFootSlideState Value)
	{
		switch (Value)
		{
		case EHMFootSlideState::Unavailable: return TEXT("Unavailable");
		case EHMFootSlideState::Stable: return TEXT("Stable");
		case EHMFootSlideState::Moderate: return TEXT("Moderate");
		case EHMFootSlideState::Severe: return TEXT("Severe");
		}
		return TEXT("");
	}

	const TCHAR* ToText(EHMStanceEndReason Value)
	{
		switch (Value)
		{
		case EHMStanceEndReason::ContactReleased: return TEXT("ContactReleased");
		case EHMStanceEndReason::LeftGround: return TEXT("LeftGround");
		case EHMStanceEndReason::MovementStateChanged: return TEXT("MovementStateChanged");
		case EHMStanceEndReason::Discontinuity: return TEXT("Discontinuity");
		case EHMStanceEndReason::SessionEnded: return TEXT("SessionEnded");
		}
		return TEXT("");
	}

	/**
	 * Escreve células separadas por vírgula. Os números são formatados à mão: printf depende do locale e, com cerca de
	 * três milhões de células em uma sessão longa, custaria segundos.
	 */
	class FCsvWriter
	{
	public:
		FCsvWriter(const TCHAR* Header, int32 InNumColumns, int64 ExpectedRows, int64 CharactersPerRow)
			: NumColumns(InNumColumns)
		{
			constexpr int64 MaxReserve = 512 * 1024 * 1024;
			Output.Reserve(static_cast<int32>(FMath::Min((ExpectedRows + 2) * CharactersPerRow, MaxReserve)));
			Output.Append(Header);
			Output.AppendChar(TEXT('\n'));
		}

		void Empty(int32 Count = 1)
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				BeginCell();
			}
		}

		void Integer(int64 Value)
		{
			BeginCell();
			constexpr int32 BufferSize = 24;
			TCHAR Buffer[BufferSize];
			int32 Position = BufferSize;
			const bool bNegative = Value < 0;
			uint64 Digits = bNegative ? 0 - static_cast<uint64>(Value) : static_cast<uint64>(Value);
			do
			{
				Buffer[--Position] = static_cast<TCHAR>(TEXT('0') + Digits % 10);
				Digits /= 10;
			}
			while (Digits > 0);
			if (bNegative)
			{
				Buffer[--Position] = TEXT('-');
			}
			Output.Append(Buffer + Position, BufferSize - Position);
		}

		void Boolean(bool bValue)
		{
			BeginCell();
			Output.AppendChar(bValue ? TEXT('1') : TEXT('0'));
		}

		/** Ponto fixo com ponto decimal, sem zeros à direita. Valor não finito deixa a célula vazia. */
		void Number(double Value, int32 Decimals = DefaultDecimals)
		{
			static constexpr double Powers[] = { 1.0, 1.0e1, 1.0e2, 1.0e3, 1.0e4, 1.0e5, 1.0e6, 1.0e7, 1.0e8 };
			// Limite de inteiros exatos em double (2^53), com folga.
			constexpr double MaxScaled = 9.0e15;

			BeginCell();
			if (!FMath::IsFinite(Value))
			{
				return;
			}
			const double Scaled = FMath::Abs(Value) * Powers[Decimals];
			if (Scaled >= MaxScaled)
			{
				Output.Appendf(TEXT("%.0f"), Value);
				return;
			}

			uint64 Digits = static_cast<uint64>(Scaled + 0.5);
			const bool bNegative = Value < 0.0 && Digits > 0;
			int32 Fraction = Decimals;
			while (Fraction > 0 && Digits % 10 == 0)
			{
				Digits /= 10;
				--Fraction;
			}

			constexpr int32 BufferSize = 32;
			TCHAR Buffer[BufferSize];
			int32 Position = BufferSize;
			if (Fraction > 0)
			{
				for (; Fraction > 0; --Fraction)
				{
					Buffer[--Position] = static_cast<TCHAR>(TEXT('0') + Digits % 10);
					Digits /= 10;
				}
				Buffer[--Position] = TEXT('.');
			}
			do
			{
				Buffer[--Position] = static_cast<TCHAR>(TEXT('0') + Digits % 10);
				Digits /= 10;
			}
			while (Digits > 0);
			if (bNegative)
			{
				Buffer[--Position] = TEXT('-');
			}
			Output.Append(Buffer + Position, BufferSize - Position);
		}

		void NumberIf(bool bAvailable, double Value, int32 Decimals = DefaultDecimals)
		{
			if (bAvailable)
			{
				Number(Value, Decimals);
			}
			else
			{
				Empty();
			}
		}

		void VectorIf(bool bAvailable, const FVector& Value, int32 Decimals = DefaultDecimals)
		{
			NumberIf(bAvailable, Value.X, Decimals);
			NumberIf(bAvailable, Value.Y, Decimals);
			NumberIf(bAvailable, Value.Z, Decimals);
		}

		void Text(FStringView Value)
		{
			BeginCell();
			bool bNeedsQuotes = false;
			for (const TCHAR Character : Value)
			{
				bNeedsQuotes |= Character == TEXT(',') || Character == TEXT('"') || Character == TEXT('\n') || Character == TEXT('\r');
			}
			if (!bNeedsQuotes)
			{
				Output.Append(Value);
				return;
			}
			Output.AppendChar(TEXT('"'));
			for (const TCHAR Character : Value)
			{
				if (Character == TEXT('"'))
				{
					Output.AppendChar(TEXT('"'));
				}
				Output.AppendChar(Character);
			}
			Output.AppendChar(TEXT('"'));
		}

		void Name(FName Value)
		{
			if (Value.IsNone())
			{
				Empty();
				return;
			}
			const FNameBuilder Buffer(Value);
			Text(Buffer.ToView());
		}

		void NameIf(bool bAvailable, FName Value)
		{
			Name(bAvailable ? Value : FName());
		}

		void EndRow()
		{
			ensureMsgf(Column == NumColumns, TEXT("Linha com %d colunas; o cabeçalho tem %d."), Column, NumColumns);
			Output.AppendChar(TEXT('\n'));
			Column = 0;
		}

		FString Finish()
		{
			return MoveTemp(Output);
		}

	private:
		void BeginCell()
		{
			if (Column++ > 0)
			{
				Output.AppendChar(TEXT(','));
			}
		}

		FString Output;
		int32 NumColumns = 0;
		int32 Column = 0;
	};

	void WriteFoot(FCsvWriter& Csv, const FHMFootFrame& Foot, bool bHasContact, float Contact)
	{
		const FHMFootSlideSample& Slide = Foot.Slide;
		// Tornozelo e ball exatamente na origem do mundo só acontecem quando os ossos não existem ou não foram avaliados.
		const bool bHasPose = !(Foot.Position.IsZero() && Foot.Ball.IsZero());

		Csv.VectorIf(bHasPose, Foot.Position);
		Csv.NumberIf(bHasPose, Foot.Rotation.Pitch);
		Csv.NumberIf(bHasPose, Foot.Rotation.Yaw);
		Csv.NumberIf(bHasPose, Foot.Rotation.Roll);
		Csv.VectorIf(bHasPose, Foot.Ball);

		Csv.NumberIf(bHasContact, Contact);
		if (Slide.ContactSource == EHMContactSource::Unavailable)
		{
			Csv.Empty();
		}
		else
		{
			Csv.Boolean(Slide.bInContact);
		}
		Csv.Text(ToText(Slide.ContactSource));
		Csv.NumberIf(Slide.bValid, Slide.SlideSpeed);
		Csv.NumberIf(Slide.bAuditValid, Slide.AuditHorizontalSpeed);
		Csv.Text(ToText(Slide.State));

		// Fora do apoio, e no aquecimento, estes acumuladores não existem.
		Csv.NumberIf(Slide.bHasStance, Slide.StancePath);
		Csv.NumberIf(Slide.bHasStance, Slide.StanceDrift);
		Csv.NumberIf(Slide.bHasStance, Slide.StanceTime, TimeDecimals);
		Csv.NumberIf(Slide.bHasSoleHeight, Slide.SoleHeight);
	}

	void WriteFrame(FCsvWriter& Csv, const FHMFrameSample& Sample)
	{
		const FHMAnimationState& Animation = Sample.Animation;
		// Sem velocidade não existe direção de movimento, e um ângulo zero seria lido como "alinhado".
		const bool bHasDirection = Sample.HorizontalSpeed > UE_DOUBLE_KINDA_SMALL_NUMBER;
		const bool bHasRoot = Sample.Has(EHMDataField::Root);
		const bool bHasDesired = Sample.Has(EHMDataField::DesiredDirection);
		const bool bHasMovement = Sample.Has(EHMDataField::MovementState);
		const bool bHasFloor = Sample.Has(EHMDataField::FloorNormal);
		const bool bHasPelvis = Sample.Has(EHMDataField::Pelvis);
		const bool bHasHands = Sample.Has(EHMDataField::Hands);
		const bool bHasAnimation = Sample.Has(EHMDataField::ActiveAnimation);
		const bool bHasBlend = Sample.Has(EHMDataField::BlendInfo);

		Csv.Integer(Sample.FrameNumber);
		Csv.Number(Sample.Time, TimeDecimals);
		Csv.Number(Sample.DeltaTime, DeltaDecimals);
		Csv.Number(Sample.RealDeltaTime, DeltaDecimals);
		Csv.Boolean(Sample.bValid);

		Csv.VectorIf(true, Sample.ActorLocation);
		Csv.Number(Sample.ActorRotation.Yaw);
		Csv.VectorIf(true, Sample.Velocity);
		Csv.Number(Sample.HorizontalSpeed);
		Csv.Number(Sample.VerticalSpeed);
		// Derivadas dependem do par de frames; em frame inválido o par não existe.
		Csv.NumberIf(Sample.bValid, Sample.TangentialAcceleration);
		Csv.NumberIf(Sample.bValid, Sample.HorizontalAcceleration.Size2D());
		Csv.NumberIf(Sample.bValid, Sample.YawRate);

		Csv.NumberIf(bHasDesired, Sample.DesiredDirection.X);
		Csv.NumberIf(bHasDesired, Sample.DesiredDirection.Y);
		Csv.NumberIf(Sample.Has(EHMDataField::DesiredSpeed), Sample.DesiredSpeed);
		Csv.NumberIf(bHasDirection && bHasRoot, Sample.MovementAngle);
		Csv.NumberIf(bHasDirection && bHasDesired && !Sample.DesiredDirection.IsNearlyZero(), Sample.DesiredDirectionError);
		Csv.Number(Sample.DistanceTravelled);

		Csv.NameIf(bHasMovement, Sample.MovementMode);
		if (bHasMovement)
		{
			Csv.Boolean(Sample.bOnGround);
			Csv.Boolean(Sample.bCrouched);
		}
		else
		{
			Csv.Empty(2);
		}
		Csv.NumberIf(bHasFloor, Sample.FloorSlope);
		Csv.NumberIf(bHasFloor && bHasDirection, Sample.SlopeAlongMovement);
		Csv.VectorIf(bHasFloor, Sample.FloorNormal, TimeDecimals);

		Csv.VectorIf(bHasRoot, Sample.Root);
		Csv.NumberIf(bHasRoot, Sample.RootYaw);
		Csv.VectorIf(bHasPelvis, Sample.Pelvis);
		Csv.VectorIf(bHasHands, Sample.HandLeft);
		Csv.VectorIf(bHasHands, Sample.HandRight);
		Csv.NumberIf(bHasRoot, Sample.RootCapsuleOffset);
		Csv.NumberIf(bHasPelvis, Sample.PelvisCapsuleOffset);

		Csv.Text(ToText(Sample.LocomotionType));
		Csv.NameIf(Sample.Has(EHMDataField::Gait), Animation.Gait);
		Csv.NameIf(bHasAnimation, Animation.AnimationName);
		Csv.NumberIf(bHasAnimation, Animation.AnimationTime);
		Csv.NumberIf(Sample.Has(EHMDataField::PlayRate), Animation.PlayRate);
		Csv.NameIf(Sample.Has(EHMDataField::ActiveDatabase), Animation.DatabaseName);
		Csv.NumberIf(Sample.Has(EHMDataField::SearchCost), Animation.SearchCost);
		Csv.Name(Animation.MontageName);
		if (bHasBlend)
		{
			Csv.Integer(Animation.NumBlendingAnimations);
			Csv.Number(Animation.MainAnimationWeight);
		}
		else
		{
			Csv.Empty(2);
		}

		WriteFoot(Csv, Sample.FootLeft, Sample.Has(EHMDataField::ContactCurveLeft), Animation.ContactLeft);
		WriteFoot(Csv, Sample.FootRight, Sample.Has(EHMDataField::ContactCurveRight), Animation.ContactRight);
		Csv.EndRow();
	}

	void WriteProcedural(FCsvWriter& Csv, const FHMProceduralSample& Sample)
	{
		const FHMLocomotionState& State = Sample.State;
		const FHMBodyMechanicsOutput& Body = Sample.Body;
		const bool bHasBody = Sample.bHasBody;
		// Duração zero = nenhuma parada terminou ainda. O ciclo respiratório também só existe depois do primeiro cálculo.
		const bool bHasStop = State.LastStopTime > 0.0f;
		const bool bHasBreath = State.BreathPeriod > 0.0f;

		Csv.Integer(Sample.FrameNumber);
		Csv.Number(Sample.Time, TimeDecimals);
		Csv.Name(State.Profile);
		Csv.Boolean(State.bPassthrough);
		Csv.Integer(Sample.FeatureMask);
		Csv.Text(ToText(State.Gait));
		Csv.Number(State.InputMagnitude);
		Csv.Boolean(State.bHasInput);
		Csv.Number(State.DesiredSpeed);
		Csv.Number(State.CurrentSpeed);
		Csv.VectorIf(true, State.LocalAcceleration);
		Csv.Number(State.TurnRate);
		Csv.Number(State.TurnAngle);
		Csv.Boolean(State.bGrounded);
		Csv.Boolean(State.bBraking);
		Csv.Number(State.PredictedStopDistance);
		Csv.Number(State.BrakingDeceleration);
		Csv.Boolean(State.bStopMatched);
		Csv.NumberIf(bHasStop, State.LastStopDistance);
		Csv.NumberIf(bHasStop, State.LastStopTime, TimeDecimals);
		Csv.NumberIf(State.bPathMeasured, State.StairAlpha);
		Csv.NumberIf(State.bPathMeasured, State.PathSlope);
		Csv.Number(State.Effort);
		Csv.Number(State.Breath);
		Csv.NumberIf(bHasBreath, State.BreathPeriod);
		Csv.Number(State.IdleTime);
		Csv.Number(Sample.ComponentCostMs, TimeDecimals);

		Csv.NumberIf(bHasBody, Body.LeanLateral);
		Csv.NumberIf(bHasBody, Body.LeanForward);
		Csv.NumberIf(bHasBody, Body.PostureCorrection);
		Csv.VectorIf(bHasBody, Body.PelvisOffset);
		Csv.NumberIf(bHasBody, Body.LeftFootLift);
		Csv.NumberIf(bHasBody, Body.RightFootLift);
		Csv.NumberIf(bHasBody, Body.LeftContact);
		Csv.NumberIf(bHasBody, Body.RightContact);
		Csv.NumberIf(bHasBody, Body.BreathingAngle);
		if (bHasBody)
		{
			Csv.Integer(Body.ActiveControls);
		}
		else
		{
			Csv.Empty();
		}
		Csv.NumberIf(bHasBody, Body.CostMs, TimeDecimals);
		Csv.NumberIf(bHasBody, Body.LeftFootSlide);
		Csv.NumberIf(bHasBody, Body.RightFootSlide);
		Csv.EndRow();
	}

	void WriteStances(FCsvWriter& Csv, const TCHAR* FootName, const TArray<FHMFootStance>& Stances)
	{
		for (const FHMFootStance& Stance : Stances)
		{
			Csv.Text(FootName);
			Csv.Number(Stance.StartTime, TimeDecimals);
			Csv.Number(Stance.Duration, TimeDecimals);
			Csv.Number(Stance.Path);
			Csv.Number(Stance.NetDrift);
			Csv.Number(Stance.MaxDrift);
			Csv.Number(Stance.MaxSpeed);
			Csv.Integer(Stance.NumSamples);
			Csv.Text(ToText(Stance.EndReason));
			Csv.EndRow();
		}
	}

	void SetNull(FJsonObject& Object, const TCHAR* Key)
	{
		Object.SetField(Key, MakeShared<FJsonValueNull>());
	}

	void SetNumberIf(FJsonObject& Object, const TCHAR* Key, bool bAvailable, double Value)
	{
		// NaN e infinito não existem em JSON e tornariam o arquivo inteiro ilegível.
		if (bAvailable && FMath::IsFinite(Value))
		{
			Object.SetNumberField(Key, Value);
		}
		else
		{
			SetNull(Object, Key);
		}
	}

	void SetMetric(FJsonObject& Object, const TCHAR* Key, const FHMOptionalMetric& Metric)
	{
		SetNumberIf(Object, Key, Metric.bAvailable, Metric.Value);
	}

	void SetDistribution(FJsonObject& Object, const TCHAR* Key, const FHMDistribution& Distribution)
	{
		if (Distribution.IsValid())
		{
			Object.SetObjectField(Key, Json::ToJson(Distribution));
		}
		else
		{
			SetNull(Object, Key);
		}
	}

	void SetNames(FJsonObject& Object, const TCHAR* Key, const TArray<FName>& Names)
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		Values.Reserve(Names.Num());
		for (const FName& Name : Names)
		{
			Values.Add(MakeShared<FJsonValueString>(Name.ToString()));
		}
		Object.SetArrayField(Key, MoveTemp(Values));
	}

	UE::Tasks::FPipe& GetExportPipe()
	{
		// Nunca destruída: o destrutor exige fila vazia, o que não é garantido quando o processo termina sem descarregar
		// os módulos.
		static UE::Tasks::FPipe* const Pipe = new UE::Tasks::FPipe(TEXT("HMTelemetryExport"));
		return *Pipe;
	}

	void ExportSession(const FHMSessionData& Session)
	{
		const FString Directory = FHMTelemetryExporter::GetSessionDirectory(Session.Summary.SessionId);

		// session.json por último: a presença dele indica que os demais arquivos já estão no lugar.
		bool bSaved = Json::SaveAtomically(FHMTelemetryExporter::BuildFramesCsv(Session), Directory / TEXT("frames.csv"));
		bSaved &= Json::SaveAtomically(FHMTelemetryExporter::BuildStancesCsv(Session), Directory / TEXT("stances.csv"));
		bSaved &= Json::SaveAtomically(FHMTelemetryExporter::BuildEventsCsv(Session), Directory / TEXT("events.csv"));
		if (!Session.ProceduralSamples.IsEmpty())
		{
			bSaved &= Json::SaveAtomically(FHMTelemetryExporter::BuildProceduralCsv(Session), Directory / TEXT("procedural.csv"));
		}
		bSaved &= Json::SaveAtomically(FHMTelemetryExporter::BuildSessionJson(Session), Directory / TEXT("session.json"));

		if (bSaved)
		{
			UE_LOG(LogHumanMotionTelemetry, Log, TEXT("Sessão gravada em %s (%d amostras)."), *Directory, Session.Samples.Num());
		}
		else
		{
			UE_LOG(LogHumanMotionTelemetry, Error, TEXT("Sessão %s gravada de forma incompleta em %s."), *Session.Summary.SessionId, *Directory);
		}
	}
}

FString FHMTelemetryExporter::GetOutputRoot()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HumanMotion"));
}

FString FHMTelemetryExporter::GetOutputDirectory(const TCHAR* Subfolder)
{
	return GetOutputRoot() / Subfolder;
}

FString FHMTelemetryExporter::MakeSessionId(FName TestId)
{
	// O contador separa sessões iniciadas no mesmo milissegundo; o início aleatório separa processos diferentes.
	static std::atomic<uint32> Counter{FGuid::NewGuid().A};
	const FString Timestamp = FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S-%s"));
	const FString SafeName = FPaths::MakeValidFileName(TestId.ToString(), TEXT('_')).Left(64);
	return FString::Printf(TEXT("%s_%s_%04X"), *Timestamp, *SafeName, Counter.fetch_add(1) & 0xFFFFu);
}

FString FHMTelemetryExporter::GetSessionDirectory(const FString& SessionId)
{
	return GetOutputDirectory(TEXT("Sessions")) / SessionId;
}

void FHMTelemetryExporter::ExportAsync(TSharedRef<const FHMSessionData> Session)
{
	using namespace HumanMotion::TelemetryExporterPrivate;

	if (Session->Summary.SessionId.IsEmpty())
	{
		UE_LOG(LogHumanMotionTelemetry, Error, TEXT("Sessão sem identificador não pode ser gravada."));
		return;
	}
	GetExportPipe().Launch(TEXT("HMTelemetryExport"), [Session = MoveTemp(Session)]()
	{
		ExportSession(*Session);
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

void FHMTelemetryExporter::Flush()
{
	UE::Tasks::FPipe& Pipe = HumanMotion::TelemetryExporterPrivate::GetExportPipe();
	// Uma gravação que esperasse a própria fila nunca terminaria.
	if (!Pipe.IsInContext())
	{
		Pipe.WaitUntilEmpty();
	}
}

FString FHMTelemetryExporter::BuildFramesCsv(const FHMSessionData& Session)
{
	using namespace HumanMotion::TelemetryExporterPrivate;

	FCsvWriter Csv(FramesHeader, CountColumns(FramesHeader), Session.Samples.Num(), 768);
	for (const FHMFrameSample& Sample : Session.Samples)
	{
		WriteFrame(Csv, Sample);
	}
	return Csv.Finish();
}

FString FHMTelemetryExporter::BuildProceduralCsv(const FHMSessionData& Session)
{
	using namespace HumanMotion::TelemetryExporterPrivate;

	FCsvWriter Csv(ProceduralHeader, CountColumns(ProceduralHeader), Session.ProceduralSamples.Num(), 320);
	for (const FHMProceduralSample& Sample : Session.ProceduralSamples)
	{
		WriteProcedural(Csv, Sample);
	}
	return Csv.Finish();
}

FString FHMTelemetryExporter::BuildStancesCsv(const FHMSessionData& Session)
{
	using namespace HumanMotion::TelemetryExporterPrivate;

	FCsvWriter Csv(StancesHeader, CountColumns(StancesHeader), Session.StancesLeft.Num() + Session.StancesRight.Num(), 96);
	WriteStances(Csv, TEXT("l"), Session.StancesLeft);
	WriteStances(Csv, TEXT("r"), Session.StancesRight);
	return Csv.Finish();
}

FString FHMTelemetryExporter::BuildEventsCsv(const FHMSessionData& Session)
{
	using namespace HumanMotion::TelemetryExporterPrivate;

	FCsvWriter Csv(EventsHeader, CountColumns(EventsHeader), Session.Events.Num(), 64);
	for (const FHMTelemetryEvent& Event : Session.Events)
	{
		Csv.Number(Event.Time, TimeDecimals);
		Csv.Name(Event.Name);
		Csv.Text(Event.Detail);
		Csv.EndRow();
	}
	return Csv.Finish();
}

FString FHMTelemetryExporter::BuildSessionJson(const FHMSessionData& Session)
{
	using namespace HumanMotion::TelemetryExporterPrivate;

	const TSharedRef<FJsonObject> Units = MakeShared<FJsonObject>();
	Units->SetStringField(TEXT("length"), TEXT("cm"));
	Units->SetStringField(TEXT("time"), TEXT("s"));
	Units->SetStringField(TEXT("angle"), TEXT("deg"));

	const TSharedRef<FJsonObject> Metadata = MakeShared<FJsonObject>();
	for (const TPair<FString, FString>& Entry : Session.Metadata)
	{
		Metadata->SetStringField(Entry.Key, Entry.Value);
	}

	TArray<TSharedPtr<FJsonValue>> EventValues;
	EventValues.Reserve(Session.Events.Num());
	for (const FHMTelemetryEvent& Event : Session.Events)
	{
		const TSharedRef<FJsonObject> EventObject = MakeShared<FJsonObject>();
		SetNumberIf(*EventObject, TEXT("time"), true, Event.Time);
		EventObject->SetStringField(TEXT("name"), Event.Name.ToString());
		EventObject->SetStringField(TEXT("detail"), Event.Detail);
		EventValues.Add(MakeShared<FJsonValueObject>(EventObject));
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), SchemaVersion);
	Root->SetObjectField(TEXT("units"), Units);
	Root->SetObjectField(TEXT("metadata"), Metadata);
	Root->SetObjectField(TEXT("summary"), HumanMotion::Json::ToJson(Session.Summary));
	Root->SetArrayField(TEXT("events"), MoveTemp(EventValues));
	return HumanMotion::Json::ToString(Root);
}

namespace HumanMotion::Json
{
	TSharedRef<FJsonObject> ToJson(const FHMDistribution& Value)
	{
		using namespace HumanMotion::TelemetryExporterPrivate;

		const bool bHasSamples = Value.IsValid();
		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetNumberField(TEXT("numSamples"), Value.NumSamples);
		SetNumberIf(*Object, TEXT("mean"), bHasSamples, Value.Mean);
		SetNumberIf(*Object, TEXT("stdDev"), bHasSamples, Value.StdDev);
		SetNumberIf(*Object, TEXT("min"), bHasSamples, Value.Min);
		SetNumberIf(*Object, TEXT("median"), bHasSamples, Value.Median);
		SetNumberIf(*Object, TEXT("p95"), bHasSamples, Value.P95);
		SetNumberIf(*Object, TEXT("p99"), bHasSamples, Value.P99);
		SetNumberIf(*Object, TEXT("max"), bHasSamples, Value.Max);
		return Object;
	}

	TSharedRef<FJsonObject> ToJson(const FHMFootSlideSummary& Value)
	{
		using namespace HumanMotion::TelemetryExporterPrivate;

		// Uma porcentagem de tempo nenhum não é 0%.
		const bool bHasContactTime = Value.ValidContactTime > 0.0;
		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		SetDistribution(*Object, TEXT("slideSpeed"), Value.SlideSpeed);
		SetDistribution(*Object, TEXT("auditHorizontalSpeed"), Value.AuditHorizontalSpeed);
		SetDistribution(*Object, TEXT("stancePath"), Value.StancePath);
		SetDistribution(*Object, TEXT("stanceDuration"), Value.StanceDuration);
		SetNumberIf(*Object, TEXT("percentTimeAboveModerate"), bHasContactTime, Value.PercentTimeAboveModerate);
		SetNumberIf(*Object, TEXT("percentTimeAboveSevere"), bHasContactTime, Value.PercentTimeAboveSevere);
		SetNumberIf(*Object, TEXT("validContactTime"), true, Value.ValidContactTime);
		Object->SetNumberField(TEXT("numStances"), Value.NumStances);
		Object->SetNumberField(TEXT("numDiscontinuities"), Value.NumDiscontinuities);
		Object->SetStringField(TEXT("contactSource"), ToText(Value.ContactSource));
		return Object;
	}

	TSharedRef<FJsonObject> ToJson(const FHMMotionSummary& Value)
	{
		using namespace HumanMotion::TelemetryExporterPrivate;

		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		// YawRate recebe um valor por frame válido: sem ele, um escalar zerado é ausência de medida.
		const auto SetScalar = [&Object, bMeasured = Value.YawRate.IsValid()](const TCHAR* Key, double Scalar)
		{
			SetNumberIf(*Object, Key, bMeasured || Scalar != 0.0, Scalar);
		};

		SetMetric(*Object, TEXT("inputToMotionTime"), Value.InputToMotionTime);
		SetMetric(*Object, TEXT("releaseToStopTime"), Value.ReleaseToStopTime);
		SetMetric(*Object, TEXT("brakingDistance"), Value.BrakingDistance);
		SetMetric(*Object, TEXT("timeToSteadySpeed"), Value.TimeToSteadySpeed);
		SetMetric(*Object, TEXT("steadySpeed"), Value.SteadySpeed);
		SetScalar(TEXT("maxHorizontalSpeed"), Value.MaxHorizontalSpeed);
		SetScalar(TEXT("distanceTravelled"), Value.DistanceTravelled);
		SetDistribution(*Object, TEXT("acceleration"), Value.Acceleration);
		SetDistribution(*Object, TEXT("jerk"), Value.Jerk);
		SetDistribution(*Object, TEXT("yawRate"), Value.YawRate);
		SetScalar(TEXT("maxYawStep"), Value.MaxYawStep);
		SetDistribution(*Object, TEXT("pelvisHeight"), Value.PelvisHeight);
		SetDistribution(*Object, TEXT("rootHeight"), Value.RootHeight);
		SetDistribution(*Object, TEXT("desiredDirectionError"), Value.DesiredDirectionError);
		SetDistribution(*Object, TEXT("footPenetration"), Value.FootPenetration);
		SetDistribution(*Object, TEXT("footFloating"), Value.FootFloating);
		SetDistribution(*Object, TEXT("rootCapsuleOffset"), Value.RootCapsuleOffset);
		SetDistribution(*Object, TEXT("pelvisCapsuleOffset"), Value.PelvisCapsuleOffset);
		SetDistribution(*Object, TEXT("frameTimeMs"), Value.FrameTimeMs);
		SetScalar(TEXT("verticalRange"), Value.VerticalRange);
		return Object;
	}

	TSharedRef<FJsonObject> ToJson(const FHMSessionSummary& Value)
	{
		using namespace HumanMotion::TelemetryExporterPrivate;

		TArray<TSharedPtr<FJsonValue>> UnavailableFields;
		UnavailableFields.Reserve(Value.UnavailableFields.Num());
		for (const FString& Field : Value.UnavailableFields)
		{
			UnavailableFields.Add(MakeShared<FJsonValueString>(Field));
		}

		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("sessionId"), Value.SessionId);
		Object->SetStringField(TEXT("testId"), Value.TestId);
		Object->SetStringField(TEXT("subjectClass"), Value.SubjectClass);
		Object->SetStringField(TEXT("level"), ToText(Value.Level));
		SetNumberIf(*Object, TEXT("duration"), true, Value.Duration);
		Object->SetNumberField(TEXT("numFrames"), Value.NumFrames);
		Object->SetNumberField(TEXT("numInvalidFrames"), Value.NumInvalidFrames);
		Object->SetBoolField(TEXT("timeDilated"), Value.bTimeDilated);
		Object->SetObjectField(TEXT("footLeft"), ToJson(Value.FootLeft));
		Object->SetObjectField(TEXT("footRight"), ToJson(Value.FootRight));
		Object->SetObjectField(TEXT("motion"), ToJson(Value.Motion));
		SetNames(*Object, TEXT("animationSequence"), Value.AnimationSequence);
		SetNames(*Object, TEXT("montages"), Value.Montages);
		SetNames(*Object, TEXT("movementModes"), Value.MovementModes);
		Object->SetArrayField(TEXT("unavailableFields"), MoveTemp(UnavailableFields));
		SetDistribution(*Object, TEXT("collectionCostMs"), Value.CollectionCostMs);
		Object->SetStringField(TEXT("outputDirectory"), Value.OutputDirectory);
		return Object;
	}

	FString ToString(const TSharedRef<FJsonObject>& Object)
	{
		FString Output;
		const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Output);
		if (!FJsonSerializer::Serialize(Object, Writer))
		{
			UE_LOG(LogHumanMotionTelemetry, Error, TEXT("Falha ao converter dados para JSON."));
		}
		return Output;
	}

	bool SaveAtomically(const FString& Content, const FString& FilePath)
	{
		IFileManager& FileManager = IFileManager::Get();
		const FString TemporaryPath = FilePath + TEXT(".tmp");

		if (!FFileHelper::SaveStringToFile(Content, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			const uint32 ErrorCode = FPlatformMisc::GetLastError();
			UE_LOG(LogHumanMotionTelemetry, Error, TEXT("Não foi possível gravar %s (erro do sistema %u)."), *TemporaryPath, ErrorCode);
			FileManager.Delete(*TemporaryPath, /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);
			return false;
		}
		// O arquivo pode estar preso por instantes (antivírus). As esperas de Move são de 0,5 s, longas demais para a game thread.
		const int32 MaxAttempts = IsInGameThread() ? 5 : 100;
		bool bMoved = false;
		for (int32 Attempt = 0; !bMoved && Attempt < MaxAttempts; ++Attempt)
		{
			if (Attempt > 0)
			{
				FPlatformProcess::Sleep(0.02f);
			}
			bMoved = FileManager.Move(*FilePath, *TemporaryPath, /*Replace*/ true, /*EvenIfReadOnly*/ false, /*Attributes*/ false,
				/*bDoNotRetryOrError*/ true);
		}
		if (!bMoved)
		{
			// O conteúdo do .tmp está completo; apagá-lo perderia a medição.
			UE_LOG(LogHumanMotionTelemetry, Error, TEXT("Não foi possível substituir %s; o conteúdo novo ficou em %s."), *FilePath, *TemporaryPath);
			return false;
		}
		return true;
	}
}
