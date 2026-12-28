// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HMRunJournal.h"
#include "HMTestLibrary.h"
#include "HMTestRunnerSubsystem.h"
#include "HMTestSettings.h"
#include "HMTestTypes.h"
#include "HumanMotionLog.h"
#include "IAssetViewport.h"
#include "LevelEditor.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PlayInEditorDataTypes.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

namespace HumanMotion::GameplayTestsPrivate
{
	/** Nome da classe do teste, como a macro de automação o registra. */
	const TCHAR* const TestClassName = TEXT("FHMGameplayTest");
	const TCHAR* const ConfigurationName = TEXT("Automation");

	constexpr double LabReadyTimeout = 120.0;
	constexpr double PlayEndTimeout = 30.0;
	/** O executor repete até duas vezes um teste contaminado por engasgo da máquina. */
	constexpr double ScenarioAttempts = 3.0;
	/** Além da duração dos passos: controlador, indexação dos bancos de Motion Matching, estabilização e parada. */
	constexpr double ScenarioTimeoutMargin = 160.0;
	/** Sem nenhum comando ativo por este tempo, o lote terminou ou foi interrompido. */
	constexpr double IdleTimeout = 15.0;

	/**
	 * A sessão de PIE compartilhada pelos testes de um lote. Fica aberta entre um teste e o seguinte para poupar tempo e é
	 * encerrada quando começa um teste de outra classe, quando o lote acaba ou, se os comandos forem descartados sem aviso
	 * (botão de parar do Session Frontend), por inatividade. Uma sessão aberta pelo usuário nunca é usada nem encerrada.
	 */
	class FLabSession
	{
	public:
		static FLabSession& Get()
		{
			static FLabSession Instance;
			return Instance;
		}

		bool IsOwned() const { return bOwned; }
		void KeepAlive() { IdleTime = 0.0; }
		bool Start(FAutomationTestBase& Test);
		/** Pede o encerramento; ele acontece no próximo tick do editor. */
		void RequestEnd() const;

	private:
		void Bind();
		void Release();
		void HandleTestStart(FAutomationTestBase* Test);
		void HandleAllTestsEnded();
		void HandleEndPIE(bool bIsSimulating);
		bool TickWatchdog(float DeltaTime);

		bool bOwned = false;
		double IdleTime = 0.0;
		FDelegateHandle TestStartHandle;
		FDelegateHandle AllTestsEndedHandle;
		FDelegateHandle EndPIEHandle;
		FTSTicker::FDelegateHandle WatchdogHandle;
	};

	bool FLabSession::Start(FAutomationTestBase& Test)
	{
		// Cópia das preferências do usuário: nada aqui é salvo na configuração dele.
		ULevelEditorPlaySettings* PlaySettings = NewObject<ULevelEditorPlaySettings>();
		PlaySettings->SetPlayNetMode(EPlayNetMode::PIE_Standalone);
		PlaySettings->SetPlayNumberOfClients(1);
		PlaySettings->SetRunUnderOneProcess(true);
		PlaySettings->GameGetsMouseControl = false;

		FRequestPlaySessionParams Params;
		Params.EditorPlaySettings = PlaySettings;
		const TSharedPtr<IAssetViewport> Viewport = FModuleManager::LoadModuleChecked<FLevelEditorModule>(TEXT("LevelEditor")).GetFirstActiveViewport();
		if (Viewport.IsValid())
		{
			Params.DestinationSlateViewport = TWeakPtr<IAssetViewport>(Viewport);
		}
		else
		{
			Test.AddWarning(TEXT("Nenhum viewport de nível ativo: o PIE abrirá em janela própria."));
		}

		Bind();
		{
			// Avisos do editor (Blueprint com erro, por exemplo) viram log em vez de um diálogo que travaria o lote.
			TGuardValue<bool> UnattendedGuard(GIsRunningUnattendedScript, true);
			GEditor->RequestPlaySession(Params);
			GEditor->StartQueuedPlaySessionRequest();
		}
		if (!GEditor->IsPlaySessionInProgress())
		{
			Release();
			return false;
		}
		return true;
	}

	void FLabSession::RequestEnd() const
	{
		if (!bOwned || !GEditor)
		{
			return;
		}
		if (GEditor->PlayWorld)
		{
			GEditor->RequestEndPlayMap();
		}
		else if (GEditor->IsPlaySessionRequestQueued())
		{
			GEditor->CancelRequestPlaySession();
		}
	}

	void FLabSession::Bind()
	{
		Release();
		bOwned = true;
		IdleTime = 0.0;
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		TestStartHandle = Framework.OnTestStartEvent.AddRaw(this, &FLabSession::HandleTestStart);
		AllTestsEndedHandle = Framework.OnAfterAllTestsEvent.AddRaw(this, &FLabSession::HandleAllTestsEnded);
		EndPIEHandle = FEditorDelegates::EndPIE.AddRaw(this, &FLabSession::HandleEndPIE);
		WatchdogHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FLabSession::TickWatchdog));
	}

	void FLabSession::Release()
	{
		bOwned = false;
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		Framework.OnTestStartEvent.Remove(TestStartHandle);
		Framework.OnAfterAllTestsEvent.Remove(AllTestsEndedHandle);
		FEditorDelegates::EndPIE.Remove(EndPIEHandle);
		TestStartHandle.Reset();
		AllTestsEndedHandle.Reset();
		EndPIEHandle.Reset();
		if (WatchdogHandle.IsValid())
		{
			FTSTicker::RemoveTicker(WatchdogHandle);
			WatchdogHandle.Reset();
		}
	}

	void FLabSession::HandleTestStart(FAutomationTestBase* Test)
	{
		if (!Test || Test->GetTestName() == TestClassName || !GEditor || !GEditor->PlayWorld)
		{
			return;
		}
		// Encerramento imediato: o outro teste começa logo em seguida e não pode encontrar o editor em PIE.
		TGuardValue<bool> UnattendedGuard(GIsRunningUnattendedScript, true);
		GEditor->EndPlayMap();
	}

	void FLabSession::HandleAllTestsEnded()
	{
		RequestEnd();
	}

	void FLabSession::HandleEndPIE(bool bIsSimulating)
	{
		Release();
	}

	bool FLabSession::TickWatchdog(float DeltaTime)
	{
		if (!GEditor || !GEditor->IsPlaySessionInProgress())
		{
			// O próprio retorno remove este ticker.
			WatchdogHandle.Reset();
			Release();
			return false;
		}
		// Um engasgo longo (carga, compilação de shaders) não é inatividade.
		IdleTime += FMath::Min(DeltaTime, 0.1f);
		if (IdleTime > IdleTimeout)
		{
			UE_LOG(LogHumanMotionTest, Log, TEXT("Nenhum teste HumanMotion ativo: encerrando o PIE aberto pelo lote."));
			IdleTime = 0.0;
			RequestEnd();
		}
		return true;
	}

	// --- Relatório ---

	template <typename EnumType>
	FString EnumName(EnumType Value)
	{
		return StaticEnum<EnumType>()->GetNameStringByValue(static_cast<int64>(Value));
	}

	FHMOptionalMetric Percentile95(const FHMDistribution& Distribution)
	{
		return Distribution.IsValid() ? FHMOptionalMetric(Distribution.P95) : FHMOptionalMetric();
	}

	FHMOptionalMetric MedianValue(const FHMDistribution& Distribution)
	{
		return Distribution.IsValid() ? FHMOptionalMetric(Distribution.Median) : FHMOptionalMetric();
	}

	struct FReportedMetric
	{
		const TCHAR* Key;
		const TCHAR* Title;
		const TCHAR* Unit;
		FHMOptionalMetric Value;
	};

	TArray<FReportedMetric> CollectMetrics(const FHMSessionSummary& Summary)
	{
		const FHMMotionSummary& Motion = Summary.Motion;
		return {
			{ TEXT("slideP95Left"), TEXT("deslizamento p95 esquerdo"), TEXT("cm/s"), Percentile95(Summary.FootLeft.SlideSpeed) },
			{ TEXT("slideP95Right"), TEXT("deslizamento p95 direito"), TEXT("cm/s"), Percentile95(Summary.FootRight.SlideSpeed) },
			{ TEXT("auditSpeedP95Left"), TEXT("métrica da auditoria p95 esquerdo"), TEXT("cm/s"), Percentile95(Summary.FootLeft.AuditHorizontalSpeed) },
			{ TEXT("auditSpeedP95Right"), TEXT("métrica da auditoria p95 direito"), TEXT("cm/s"), Percentile95(Summary.FootRight.AuditHorizontalSpeed) },
			{ TEXT("stancePathMedianLeft"), TEXT("deslocamento por apoio mediano esquerdo"), TEXT("cm"), MedianValue(Summary.FootLeft.StancePath) },
			{ TEXT("stancePathMedianRight"), TEXT("deslocamento por apoio mediano direito"), TEXT("cm"), MedianValue(Summary.FootRight.StancePath) },
			{ TEXT("footPenetrationP95"), TEXT("penetração p95"), TEXT("cm"), Percentile95(Motion.FootPenetration) },
			{ TEXT("inputToMotionTime"), TEXT("entrada até o movimento"), TEXT("s"), Motion.InputToMotionTime },
			{ TEXT("steadySpeed"), TEXT("velocidade estável"), TEXT("cm/s"), Motion.SteadySpeed },
			{ TEXT("releaseToStopTime"), TEXT("soltar até parar"), TEXT("s"), Motion.ReleaseToStopTime },
			{ TEXT("brakingDistance"), TEXT("frenagem"), TEXT("cm"), Motion.BrakingDistance },
			{ TEXT("distanceTravelled"), TEXT("distância"), TEXT("cm"), Summary.NumFrames > 0 ? FHMOptionalMetric(Motion.DistanceTravelled) : FHMOptionalMetric() },
			{ TEXT("frameTimeP95"), TEXT("tempo de quadro p95"), TEXT("ms"), Percentile95(Motion.FrameTimeMs) }
		};
	}

	/** Uma linha por teste, para extração automática: prefixo HM_RESULT seguido de JSON. */
	void LogMachineLine(const FString& Id, const FHMTestResult& Result, const TArray<FReportedMetric>& Metrics)
	{
		const TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
		for (const FReportedMetric& Metric : Metrics)
		{
			if (Metric.Value.bAvailable && FMath::IsFinite(Metric.Value.Value))
			{
				Values->SetNumberField(Metric.Key, Metric.Value.Value);
			}
			else
			{
				Values->SetField(Metric.Key, MakeShared<FJsonValueNull>());
			}
		}

		FString ResultFile = Result.ResultFile;
		if (!ResultFile.IsEmpty())
		{
			FPaths::MakePathRelativeTo(ResultFile, *FPaths::ProjectDir());
		}

		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("id"), Id);
		Root->SetStringField(TEXT("execution"), EnumName(Result.Execution));
		Root->SetStringField(TEXT("quality"), EnumName(Result.Quality));
		Root->SetStringField(TEXT("message"), Result.Message);
		Root->SetNumberField(TEXT("numFrames"), Result.Summary.NumFrames);
		Root->SetNumberField(TEXT("numInvalidFrames"), Result.Summary.NumInvalidFrames);
		Root->SetObjectField(TEXT("metrics"), Values);
		Root->SetStringField(TEXT("resultFile"), ResultFile);

		FString Line;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Line);
		FJsonSerializer::Serialize(Root, Writer);
		UE_LOG(LogHumanMotionTest, Log, TEXT("HM_RESULT %s"), *Line);
	}

	void Report(FAutomationTestBase& Test, const FHMTestDefinition& Definition, const FHMTestResult& Result)
	{
		const FString Id = Definition.Id.ToString();
		const TArray<FReportedMetric> Metrics = CollectMetrics(Result.Summary);
		LogMachineLine(Id, Result, Metrics);

		constexpr EHMTestCapability OptionalComponents = EHMTestCapability::Analog | EHMTestCapability::LocomotionProfile | EHMTestCapability::BodyControl | EHMTestCapability::Interaction;
		if (Result.Execution == EHMExecutionStatus::Unsupported && EnumHasAnyFlags(Definition.Requires, OptionalComponents))
		{
			// O personagem original não tem esses componentes, e não os ter não é defeito dele.
			Test.AddWarning(FString::Printf(TEXT("%s não se aplica a este personagem: %s"), *Id, *Result.Message));
			return;
		}
		if (Result.Execution != EHMExecutionStatus::Executed)
		{
			// Sem execução completa não há métrica que valha a pena mostrar.
			Test.AddError(FString::Printf(TEXT("%s não foi executado (%s): %s"), *Id, *EnumName(Result.Execution),
				Result.Message.IsEmpty() ? TEXT("sem explicação do executor") : *Result.Message));
			return;
		}

		int32 NumFunctionalFailures = 0;
		TArray<FString> Concerns;
		for (const FHMCheckResult& Check : Result.Checks)
		{
			const FString Line = FString::Printf(TEXT("%s: esperado %s; observado %s"), *Check.Name, *Check.Expected, *Check.Observed);
			if (Check.bSkipped)
			{
				Test.AddInfo(FString::Printf(TEXT("[não avaliado] %s"), *Line));
			}
			else if (Check.bPassed)
			{
				Test.AddInfo(FString::Printf(TEXT("[ok] %s"), *Line));
			}
			else if (Check.bFunctional)
			{
				++NumFunctionalFailures;
				Test.AddError(FString::Printf(TEXT("%s - %s"), *Id, *Line));
			}
			else
			{
				Concerns.Add(Line);
			}
		}

		switch (Result.Quality)
		{
		case EHMQualityStatus::FunctionalFailure:
			if (NumFunctionalFailures == 0)
			{
				Test.AddError(FString::Printf(TEXT("%s - falha funcional: %s"), *Id, *Result.Message));
			}
			break;
		case EHMQualityStatus::KnownLimitation:
			Test.AddWarning(FString::Printf(TEXT("%s - limitação conhecida. %s (%s)"), *Id, *FString::Join(Concerns, TEXT(" | ")), *Result.KnownLimitation));
			break;
		case EHMQualityStatus::QualityConcern:
			Test.AddWarning(FString::Printf(TEXT("%s - limite de qualidade (experimental) excedido. %s"), *Id, *FString::Join(Concerns, TEXT(" | "))));
			break;
		case EHMQualityStatus::NotEvaluated:
			Test.AddError(FString::Printf(TEXT("%s - executado, mas não avaliado: %s"), *Id, *Result.Message));
			break;
		case EHMQualityStatus::Approved:
			break;
		}

		if (!Result.Anomalies.IsEmpty())
		{
			Test.AddWarning(FString::Printf(TEXT("%s - ocorrências anormais: %s"), *Id, *FString::Join(Result.Anomalies, TEXT(" | "))));
		}

		TArray<FString> Described;
		for (const FReportedMetric& Metric : Metrics)
		{
			Described.Add(Metric.Value.bAvailable ? FString::Printf(TEXT("%s %.2f %s"), Metric.Title, Metric.Value.Value, Metric.Unit)
				: FString::Printf(TEXT("%s indisponível"), Metric.Title));
		}
		Test.AddInfo(FString::Printf(TEXT("%s, %d frames (%d inválidos): %s"), *EnumName(Result.Quality), Result.Summary.NumFrames,
			Result.Summary.NumInvalidFrames, *FString::Join(Described, TEXT("; "))));
		if (!Result.ResultFile.IsEmpty())
		{
			Test.AddInfo(FString::Printf(TEXT("Resultado: %s"), *Result.ResultFile));
		}
	}

	// --- Comandos ---

	/** Compartilhado pelos comandos de um teste. */
	struct FRunContext
	{
		FRunContext(FAutomationTestBase& InTest, const FHMTestDefinition& InDefinition)
			: Test(InTest)
			, Definition(InDefinition)
		{
		}

		void Fail(const FString& Message, bool bInEndSession)
		{
			Test.AddError(Message);
			bFailed = true;
			bEndSession |= bInEndSession;
		}

		FAutomationTestBase& Test;
		const FHMTestDefinition& Definition;
		bool bFailed = false;
		/** O PIE ficou em estado duvidoso: o próximo teste deve abrir outro. */
		bool bEndSession = false;
	};

	/** Vazio quando o mundo está pronto; caso contrário, o que ainda falta. */
	FString DescribeMissing(const UWorld* World)
	{
		if (!World || !World->AreActorsInitialized())
		{
			return TEXT("o mundo de jogo");
		}
		const AGameStateBase* GameState = World->GetGameState();
		if (!GameState || !GameState->HasMatchStarted())
		{
			return TEXT("o início da partida");
		}
		const APlayerController* PlayerController = World->GetFirstPlayerController();
		if (!PlayerController)
		{
			return TEXT("o controlador do jogador");
		}
		return PlayerController->GetPawn() ? FString() : FString(TEXT("o personagem do jogador"));
	}

	/** Deixa o editor em PIE no mapa do laboratório, com o personagem do jogador criado. */
	class FPrepareLabCommand final : public IAutomationLatentCommand
	{
	public:
		explicit FPrepareLabCommand(const TSharedRef<FRunContext>& InContext) : Context(InContext) {}

		virtual bool Update() override
		{
			FLabSession::Get().KeepAlive();
			return bStarted ? WaitForPlayer() : StartOrReuse();
		}

	private:
		bool StartOrReuse()
		{
			if (GEditor->IsPlaySessionInProgress())
			{
				// O encerramento pedido pelo teste anterior só acontece no próximo tick do editor.
				if (GEditor->ShouldEndPlayMap())
				{
					if (GetCurrentRunTime() > PlayEndTimeout)
					{
						Context->Fail(TEXT("O PIE anterior não terminou."), false);
						return true;
					}
					return false;
				}
				if (!FLabSession::Get().IsOwned())
				{
					Context->Fail(TEXT("Há uma sessão de PIE que não foi aberta por estes testes. Encerre-a e execute de novo."), false);
					return true;
				}
				bStarted = true;
				return WaitForPlayer();
			}

			FString Error;
			if (!OpenLabMap(Error))
			{
				Context->Fail(Error, false);
				return true;
			}
			if (!FLabSession::Get().Start(Context->Test))
			{
				Context->Fail(TEXT("O editor recusou o início do PIE. O motivo está no Output Log."), false);
				return true;
			}
			bStarted = true;
			return false;
		}

		static bool OpenLabMap(FString& OutError)
		{
			const FString LabPackage = GetDefault<UHMTestSettings>()->LabMap.GetLongPackageName();
			if (LabPackage.IsEmpty())
			{
				OutError = TEXT("Nenhum mapa de laboratório configurado em Project Settings > Plugins > HumanMotion - Testes.");
				return false;
			}
			if (!FPackageName::DoesPackageExist(LabPackage))
			{
				OutError = FString::Printf(TEXT("O mapa de laboratório %s não existe."), *LabPackage);
				return false;
			}

			// Trocar de mapa descartaria alterações do usuário, e um mapa alterado não é o laboratório conhecido.
			TArray<UPackage*> DirtyMaps;
			UEditorLoadingAndSavingUtils::GetDirtyMapPackages(DirtyMaps);
			if (!DirtyMaps.IsEmpty())
			{
				const FString Names = FString::JoinBy(DirtyMaps, TEXT(", "), [](const UPackage* Package) { return Package->GetName(); });
				OutError = FString::Printf(TEXT("Há mapas com alterações não salvas (%s). Salve ou descarte antes de executar os testes."), *Names);
				return false;
			}

			if (GetEditorMapPackage() == LabPackage)
			{
				return true;
			}
			TGuardValue<bool> UnattendedGuard(GIsRunningUnattendedScript, true);
			if (!FEditorFileUtils::LoadMap(LabPackage, false, false) || GetEditorMapPackage() != LabPackage)
			{
				OutError = FString::Printf(TEXT("Não foi possível abrir o mapa %s."), *LabPackage);
				return false;
			}
			return true;
		}

		static FString GetEditorMapPackage()
		{
			const UWorld* World = GEditor->GetEditorWorldContext().World();
			return World ? World->GetOutermost()->GetName() : FString();
		}

		bool WaitForPlayer()
		{
			if (!GEditor->IsPlaySessionInProgress())
			{
				Context->Fail(TEXT("O PIE terminou antes de o personagem ficar pronto."), false);
				return true;
			}
			const FString Missing = DescribeMissing(GEditor->PlayWorld);
			if (Missing.IsEmpty())
			{
				return true;
			}
			if (GetCurrentRunTime() > LabReadyTimeout)
			{
				Context->Fail(FString::Printf(TEXT("O laboratório não ficou pronto em %.0f s: falta %s."), LabReadyTimeout, *Missing), true);
				return true;
			}
			return false;
		}

		TSharedRef<FRunContext> Context;
		bool bStarted = false;
	};

	class FRunScenarioCommand final : public IAutomationLatentCommand
	{
	public:
		explicit FRunScenarioCommand(const TSharedRef<FRunContext>& InContext) : Context(InContext) {}

		virtual bool Update() override
		{
			FLabSession::Get().KeepAlive();
			if (Context->bFailed)
			{
				return true;
			}
			if (!bStarted)
			{
				bStarted = true;
				return !Begin();
			}

			UHMTestRunnerSubsystem* ActiveRunner = Runner.Get();
			// O subsistema continua válido até a coleta de lixo; o mundo dele, não.
			if (!ActiveRunner || !GEditor->PlayWorld || ActiveRunner->GetWorld() != GEditor->PlayWorld)
			{
				Context->Fail(FString::Printf(TEXT("%s: o PIE terminou durante o teste."), *Context->Definition.Id.ToString()), true);
				return true;
			}
			if (ActiveRunner->IsRunning())
			{
				const double Timeout = ScenarioAttempts * Context->Definition.GetDuration() + ScenarioTimeoutMargin;
				if (GetCurrentRunTime() <= Timeout)
				{
					return false;
				}
				const FString Reason = FString::Printf(TEXT("Tempo limite de %.0f s excedido"), Timeout);
				ActiveRunner->Abort(Reason);
				Context->Fail(FString::Printf(TEXT("%s: %s."), *Context->Definition.Id.ToString(), *Reason), true);
				return true;
			}
			Conclude(ActiveRunner->GetLastResult());
			return true;
		}

	private:
		/** Falso se não há nada para esperar. */
		bool Begin()
		{
			UHMTestRunnerSubsystem* NewRunner = GEditor->PlayWorld ? GEditor->PlayWorld->GetSubsystem<UHMTestRunnerSubsystem>() : nullptr;
			if (!NewRunner)
			{
				Context->Fail(TEXT("O executor de testes não existe no mundo do PIE."), true);
				return false;
			}
			if (NewRunner->IsRunning())
			{
				Context->Fail(TEXT("O executor já está ocupado com outro teste ou benchmark."), true);
				return false;
			}
			if (!NewRunner->ConfigureFromSettings())
			{
				Context->Fail(TEXT("Os perfis de entrada e de esqueleto indicados nas configurações não puderam ser carregados."), false);
				return false;
			}

			FHMTestOptions Options;
			Options.Configuration = ConfigurationName;
			// Uma pasta por processo do editor e um número por repetição: nenhum resultado substitui outro, e os de compilações
			// diferentes não se misturam. Apagar e regravar os mesmos arquivos em rajada também é a causa provável de o Defender ter
			// confundido o editor com ransomware e o encerrado (Docs/HumanMotion/08_KnownIssues.md).
			static TMap<FName, int32> NumRuns;
			Options.OutputSubfolder = TEXT("Reports/Runs") / FHMRunJournal::Get().GetName();
			Options.RunIndex = NumRuns.FindOrAdd(Context->Definition.Id)++;
			if (!NewRunner->StartTest(Context->Definition.Id, Options))
			{
				Conclude(NewRunner->GetLastResult());
				return false;
			}
			Runner = NewRunner;
			return true;
		}

		void Conclude(const FHMTestResult& Result)
		{
			Report(Context->Test, Context->Definition, Result);
			Context->bFailed = Result.Execution != EHMExecutionStatus::Executed;
			Context->bEndSession |= Result.Execution == EHMExecutionStatus::InfrastructureFailure;
		}

		TSharedRef<FRunContext> Context;
		TWeakObjectPtr<UHMTestRunnerSubsystem> Runner;
		bool bStarted = false;
	};

	/** Encerra o PIE só quando ele não serve mais ao próximo teste; os demais casos ficam com FLabSession. */
	class FFinishLabCommand final : public IAutomationLatentCommand
	{
	public:
		explicit FFinishLabCommand(const TSharedRef<FRunContext>& InContext) : Context(InContext) {}

		virtual bool Update() override
		{
			FLabSession& Session = FLabSession::Get();
			Session.KeepAlive();
			if (!bRequested)
			{
				if (!Context->bEndSession || !Session.IsOwned())
				{
					return true;
				}
				bRequested = true;
				Session.RequestEnd();
			}
			if (!GEditor->PlayWorld && !GEditor->IsPlaySessionInProgress())
			{
				return true;
			}
			if (GetCurrentRunTime() > PlayEndTimeout)
			{
				Context->Test.AddError(FString::Printf(TEXT("O PIE não terminou em %.0f s."), PlayEndTimeout));
				return true;
			}
			return false;
		}

	private:
		TSharedRef<FRunContext> Context;
		bool bRequested = false;
	};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FHMGameplayTest, "HumanMotion.Gameplay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FHMGameplayTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	for (const FHMTestDefinition& Definition : FHMTestLibrary::GetAll())
	{
		const FString Id = Definition.Id.ToString();
		OutBeautifiedNames.Add(FString::Printf(TEXT("%s %s"), *Id, *Definition.Title));
		OutTestCommands.Add(Id);
	}
}

bool FHMGameplayTest::RunTest(const FString& Parameters)
{
	using namespace HumanMotion::GameplayTestsPrivate;

	const FHMTestDefinition* Definition = FHMTestLibrary::Find(FName(*Parameters));
	if (!Definition)
	{
		AddError(FString::Printf(TEXT("Teste desconhecido: %s"), *Parameters));
		return false;
	}

	for (const FString& KnownError : GetDefault<UHMTestSettings>()->KnownTemplateErrors)
	{
		if (!KnownError.IsEmpty())
		{
			// Ocorrências negativas: ignora o erro se aparecer, sem exigir que apareça.
			AddExpectedErrorPlain(KnownError, EAutomationExpectedErrorFlags::Contains, -1);
		}
	}

	const TSharedRef<FRunContext> Context = MakeShared<FRunContext>(*this, *Definition);
	ADD_LATENT_AUTOMATION_COMMAND(FPrepareLabCommand(Context));
	ADD_LATENT_AUTOMATION_COMMAND(FRunScenarioCommand(Context));
	ADD_LATENT_AUTOMATION_COMMAND(FFinishLabCommand(Context));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
