// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "CoreGlobals.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HumanMotionLog.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Telemetry/HMTelemetryExporter.h"
#include "Textures/SlateIcon.h"
#include "ToolMenus.h"
#include "UnrealEdGlobals.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "HumanMotionEditor"

namespace HumanMotion::EditorMenuPrivate
{
	const FName LabMapName(TEXT("L_HM_AnimationLab"));

	void Notify(const FText& Message, SNotificationItem::ECompletionState State)
	{
		FNotificationInfo Info(Message);
		Info.ExpireDuration = 6.0f;
		const TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);
		if (Item.IsValid())
		{
			Item->SetCompletionState(State);
		}
	}

	/** O módulo não conhece o plugin que contém o laboratório: procura o mapa pelo nome em todo conteúdo montado. */
	FName FindLabPackage()
	{
		FARFilter Filter;
		Filter.ClassPaths.Add(UWorld::StaticClass()->GetClassPathName());

		TArray<FAssetData> Worlds;
		IAssetRegistry::GetChecked().GetAssets(Filter, Worlds);

		TArray<FName> Candidates;
		for (const FAssetData& World : Worlds)
		{
			if (World.AssetName == LabMapName)
			{
				Candidates.AddUnique(World.PackageName);
			}
		}
		if (Candidates.IsEmpty())
		{
			return NAME_None;
		}

		Candidates.Sort(FNameLexicalLess());
		if (Candidates.Num() > 1)
		{
			UE_LOG(LogHumanMotionLab, Warning, TEXT("Há %d mapas chamados %s; usando %s."), Candidates.Num(), *LabMapName.ToString(), *Candidates[0].ToString());
		}
		return Candidates[0];
	}

	/** Trocar de mapa ou iniciar testes com uma sessão de jogo ativa a derrubaria ou seria recusado pela engine. */
	bool CanAct()
	{
		return GEditor && !GEditor->IsPlaySessionInProgress() && !GIsAutomationTesting;
	}

	void OpenLab()
	{
		if (!CanAct())
		{
			return;
		}

		const FName Package = FindLabPackage();
		if (Package.IsNone())
		{
			const bool bScanning = IAssetRegistry::GetChecked().IsLoadingAssets();
			Notify(bScanning
				? LOCTEXT("LabScanning", "O editor ainda está catalogando os assets. Tente novamente em instantes.")
				: FText::Format(LOCTEXT("LabMissing", "Mapa {0} não encontrado em nenhum conteúdo montado."), FText::FromName(LabMapName)),
				SNotificationItem::CS_Fail);
			return;
		}

		const UWorld* Current = GEditor->GetEditorWorldContext().World();
		if (Current && Current->GetPackage()->GetFName() == Package)
		{
			Notify(LOCTEXT("LabAlreadyOpen", "O laboratório já está aberto."), SNotificationItem::CS_None);
			return;
		}

		// LoadMap descarta alterações sem perguntar; cancelar o diálogo de salvamento cancela a abertura.
		const bool bPromptUserToSave = true;
		const bool bSaveMapPackages = true;
		const bool bSaveContentPackages = true;
		if (!FEditorFileUtils::SaveDirtyPackages(bPromptUserToSave, bSaveMapPackages, bSaveContentPackages))
		{
			return;
		}

		if (!FEditorFileUtils::LoadMap(Package.ToString()))
		{
			UE_LOG(LogHumanMotionLab, Warning, TEXT("Não foi possível abrir o laboratório %s."), *Package.ToString());
			Notify(LOCTEXT("LabLoadFailed", "Não foi possível abrir o laboratório. Veja o Output Log."), SNotificationItem::CS_Fail);
		}
	}

	void RunTests(const TCHAR* Command)
	{
		if (!CanAct() || !GUnrealEd)
		{
			return;
		}
		if (GUnrealEd->Exec(GEditor->GetEditorWorldContext().World(), Command))
		{
			Notify(LOCTEXT("TestsQueued", "Testes enfileirados. Acompanhe pelo Output Log."), SNotificationItem::CS_None);
		}
		else
		{
			UE_LOG(LogHumanMotionTest, Warning, TEXT("O editor não reconheceu o comando: %s"), Command);
			Notify(LOCTEXT("TestsRejected", "O editor não reconheceu o comando de testes. Veja o Output Log."), SNotificationItem::CS_Fail);
		}
	}

	void RunCoreTests()
	{
		RunTests(TEXT("Automation RunTests HumanMotion.Core"));
	}

	void RunGameplayTests()
	{
		RunTests(TEXT("Automation RunTests HumanMotion.Gameplay"));
	}

	void OpenResults()
	{
		const FString Root = FHMTelemetryExporter::GetOutputRoot();
		// Antes da primeira sessão a pasta não existe, e o Explorer abriria outro lugar.
		if (!IFileManager::Get().MakeDirectory(*Root, true))
		{
			UE_LOG(LogHumanMotion, Warning, TEXT("Não foi possível criar a pasta de resultados: %s"), *Root);
			Notify(LOCTEXT("ResultsMissing", "Não foi possível criar a pasta de resultados. Veja o Output Log."), SNotificationItem::CS_Fail);
			return;
		}
		FPlatformProcess::ExploreFolder(*Root);
	}

	void FillMenu(UToolMenu* Menu)
	{
		const FName Style = FAppStyle::GetAppStyleSetName();

		FToolMenuSection& LabSection = Menu->FindOrAddSection(TEXT("HumanMotionLab"), LOCTEXT("LabSection", "Laboratório"));
		LabSection.AddMenuEntry(
			TEXT("HumanMotionOpenLab"),
			LOCTEXT("OpenLab", "Abrir laboratório"),
			LOCTEXT("OpenLabTip", "Oferece salvar as alterações pendentes e abre o mapa do laboratório de animação."),
			FSlateIcon(Style, TEXT("Icons.Level")),
			FUIAction(FExecuteAction::CreateStatic(&OpenLab), FCanExecuteAction::CreateStatic(&CanAct)));

		FToolMenuSection& TestSection = Menu->FindOrAddSection(TEXT("HumanMotionTests"), LOCTEXT("TestSection", "Testes"));
		TestSection.AddMenuEntry(
			TEXT("HumanMotionRunCoreTests"),
			LOCTEXT("RunCoreTests", "Executar testes de unidade"),
			LOCTEXT("RunCoreTestsTip", "Verifica estatísticas, análise de deslizamento, métricas de movimento e exportação. Não abre mapa."),
			FSlateIcon(Style, TEXT("AutomationTools.TestAutomation")),
			FUIAction(FExecuteAction::CreateStatic(&RunCoreTests), FCanExecuteAction::CreateStatic(&CanAct)));
		TestSection.AddMenuEntry(
			TEXT("HumanMotionRunGameplayTests"),
			LOCTEXT("RunGameplayTests", "Executar testes de movimento"),
			LOCTEXT("RunGameplayTestsTip", "Abre o laboratório em PIE e conduz o personagem pelos cenários de movimento."),
			FSlateIcon(Style, TEXT("Icons.Play")),
			FUIAction(FExecuteAction::CreateStatic(&RunGameplayTests), FCanExecuteAction::CreateStatic(&CanAct)));

		FToolMenuSection& ResultSection = Menu->FindOrAddSection(TEXT("HumanMotionResults"), LOCTEXT("ResultSection", "Resultados"));
		ResultSection.AddMenuEntry(
			TEXT("HumanMotionOpenResults"),
			LOCTEXT("OpenResults", "Abrir pasta de resultados"),
			LOCTEXT("OpenResultsTip", "Mostra no Explorer as sessões, relatórios e benchmarks gravados."),
			FSlateIcon(Style, TEXT("Icons.FolderOpen")),
			FUIAction(FExecuteAction::CreateStatic(&OpenResults)));
	}
}

class FHumanMotionEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FHumanMotionEditorModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}

private:
	void RegisterMenus()
	{
		const FToolMenuOwnerScoped OwnerScoped(this);

		UToolMenu* MainMenu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu"));
		FToolMenuEntry& Entry = MainMenu->FindOrAddSection(NAME_None).AddSubMenu(
			TEXT("HumanMotion"),
			LOCTEXT("MainMenu", "HumanMotion"),
			LOCTEXT("MainMenuTip", "Laboratório, testes e resultados do HumanMotion."),
			FNewToolMenuDelegate::CreateStatic(&HumanMotion::EditorMenuPrivate::FillMenu));
		Entry.InsertPosition = FToolMenuInsert(TEXT("Help"), EToolMenuInsertType::Before);
	}
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FHumanMotionEditorModule, HumanMotionEditor)
