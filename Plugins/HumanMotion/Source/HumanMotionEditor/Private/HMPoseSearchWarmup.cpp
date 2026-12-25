// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMPoseSearchWarmup.h"

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "HAL/PlatformTime.h"
#include "HumanMotionLog.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/WeakObjectPtrTemplates.h"

#if WITH_EDITOR
#include "PoseSearch/PoseSearchDerivedData.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMPoseSearchWarmup)

#if WITH_EDITOR

namespace HumanMotion::PoseSearchWarmupPrivate
{
	struct FDatabaseEntry
	{
		FSoftObjectPath Path;
		TWeakObjectPtr<UPoseSearchDatabase> Database;
		bool bLoadFailed = false;
	};

	/** Uma rodada vai da primeira chamada até o resultado deixar de ser Building. Só o início consulta o Asset Registry. */
	struct FWarmupRound
	{
		TArray<FString> Folders;
		TArray<FDatabaseEntry> Entries;
		bool bActive = false;
		/** Pastas já relatadas como vazias, para o aviso não se repetir a cada teste. */
		TSet<FString> ReportedEmpty;
	};

	FWarmupRound& GetRound()
	{
		static FWarmupRound Round;
		return Round;
	}

	void DiscoverDatabases(const TArray<FString>& PackageFolders, FWarmupRound& Round)
	{
		Round.Folders = PackageFolders;
		Round.Entries.Reset();
		Round.bActive = true;

		FARFilter Filter;
		Filter.ClassPaths.Add(UPoseSearchDatabase::StaticClass()->GetClassPathName());
		Filter.bRecursiveClasses = true;
		Filter.bRecursivePaths = true;
		for (const FString& Folder : PackageFolders)
		{
			FString Path = Folder.TrimStartAndEnd();
			while (Path.Len() > 1 && Path.EndsWith(TEXT("/"), ESearchCase::CaseSensitive))
			{
				Path.LeftChopInline(1);
			}
			if (!Path.IsEmpty())
			{
				Filter.PackagePaths.AddUnique(FName(*Path));
			}
		}

		// Sem este desvio, um filtro sem pastas devolveria todos os bancos do projeto.
		if (Filter.PackagePaths.IsEmpty())
		{
			return;
		}

		TArray<FAssetData> Assets;
		IAssetRegistry::GetChecked().GetAssets(Filter, Assets);
		Round.Entries.Reserve(Assets.Num());
		for (const FAssetData& Asset : Assets)
		{
			Round.Entries.Add({ Asset.GetSoftObjectPath() });
		}
	}

	UPoseSearchDatabase* ResolveDatabase(FDatabaseEntry& Entry)
	{
		UPoseSearchDatabase* Database = Entry.Database.Get();
		if (!Database && !Entry.bLoadFailed)
		{
			Database = Cast<UPoseSearchDatabase>(Entry.Path.TryLoad());
			Entry.Database = Database;
			Entry.bLoadFailed = Database == nullptr;
		}
		return Database;
	}
}

#endif

EHMIndexStatus UHMPoseSearchWarmup::RequestIndexes(const TArray<FString>& PackageFolders, int32& OutPending, int32& OutTotal)
{
	OutPending = 0;
	OutTotal = 0;

#if WITH_EDITOR
	using namespace HumanMotion::PoseSearchWarmupPrivate;
	using namespace UE::PoseSearch;

	check(IsInGameThread());

	FWarmupRound& Round = GetRound();
	if (!Round.bActive || Round.Folders != PackageFolders)
	{
		// Durante a varredura inicial do disco a consulta viria incompleta e "nenhum banco" pareceria pronto.
		if (IAssetRegistry::GetChecked().IsLoadingAssets())
		{
			return EHMIndexStatus::Building;
		}
		DiscoverDatabases(PackageFolders, Round);
	}

	OutTotal = Round.Entries.Num();
	const FString FolderList = FString::Join(PackageFolders, TEXT(", "));
	if (OutTotal == 0)
	{
		Round.bActive = false;
		if (!Round.ReportedEmpty.Contains(FolderList))
		{
			Round.ReportedEmpty.Add(FolderList);
			UE_LOG(LogHumanMotion, Warning, TEXT("Nenhum banco de Pose Search encontrado em [%s]; não há índice a preparar."), *FolderList);
		}
		return EHMIndexStatus::Ready;
	}
	Round.ReportedEmpty.Remove(FolderList);

	TArray<FString> Failures;
	TArray<FString> Empty;
	// Carregar tudo de uma vez congelaria o editor; o que não couber fica para a próxima chamada. Ao menos um banco é
	// carregado por chamada, portanto a rodada sempre avança.
	constexpr double LoadBudgetSeconds = 0.010;
	const double LoadDeadline = FPlatformTime::Seconds() + LoadBudgetSeconds;
	bool bLoadedAny = false;
	for (FDatabaseEntry& Entry : Round.Entries)
	{
		if (!Entry.Database.IsValid() && !Entry.bLoadFailed)
		{
			if (bLoadedAny && FPlatformTime::Seconds() > LoadDeadline)
			{
				++OutPending;
				continue;
			}
			bLoadedAny = true;
		}
		const UPoseSearchDatabase* Database = ResolveDatabase(Entry);
		if (!Database)
		{
			Failures.Add(Entry.Path.ToString());
			continue;
		}
		if (Database->GetNumAnimationAssets() == 0)
		{
			// O motor devolve Failed para um índice vazio, mas um banco sem animações não tem o que preparar.
			Empty.Add(Entry.Path.GetAssetName());
			continue;
		}

		// As tarefas só avançam no tick do gerenciador: insistir aqui dentro bloquearia para sempre.
		switch (FAsyncPoseSearchDatabasesManagement::RequestAsyncBuildIndex(Database, ERequestAsyncBuildFlag::ContinueRequest))
		{
		case EAsyncBuildIndexResult::Success:
			break;
		case EAsyncBuildIndexResult::Failed:
			Failures.Add(Entry.Path.ToString());
			break;
		case EAsyncBuildIndexResult::InProgress:
		default:
			++OutPending;
			break;
		}
	}

	if (OutPending > 0)
	{
		return EHMIndexStatus::Building;
	}

	// A próxima rodada volta a consultar o Asset Registry, para enxergar bancos criados ou movidos nesse intervalo.
	Round.bActive = false;
	if (!Empty.IsEmpty())
	{
		UE_LOG(LogHumanMotion, Verbose, TEXT("Bancos de Pose Search sem animações, ignorados: %s"), *FString::Join(Empty, TEXT(", ")));
	}
	if (!Failures.IsEmpty())
	{
		UE_LOG(LogHumanMotion, Error, TEXT("Falha ao indexar %d de %d bancos de Pose Search: %s"), Failures.Num(), OutTotal, *FString::Join(Failures, TEXT(", ")));
		return EHMIndexStatus::Failed;
	}
	return EHMIndexStatus::Ready;
#else
	// Fora do editor o índice é serializado junto com o asset cozido.
	return EHMIndexStatus::Ready;
#endif
}
