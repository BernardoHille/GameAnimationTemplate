// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMRunJournal.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformProcess.h"
#include "HumanMotionLog.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Telemetry/HMTelemetryExporter.h"
#include "UObject/UObjectArray.h"

FHMRunJournal& FHMRunJournal::Get()
{
	static FHMRunJournal Instance = []
	{
		const uint32 ProcessId = FPlatformProcess::GetCurrentProcessId();
		FHMRunJournal Journal(FHMTelemetryExporter::GetOutputDirectory(TEXT("Reports")) / TEXT("Journal")
			/ FString::Printf(TEXT("%s_%u.jsonl"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), ProcessId));

		const TSharedRef<FJsonObject> Process = MakeShared<FJsonObject>();
		Process->SetNumberField(TEXT("processId"), ProcessId);
		Process->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString());
		Process->SetObjectField(TEXT("build"), DescribeBuild());
		Journal.Record(TEXT("process"), Process);
		return Journal;
	}();
	return Instance;
}

FHMRunJournal::FHMRunJournal(const FString& InFilePath)
	: FilePath(InFilePath)
{
}

FString FHMRunJournal::GetName() const
{
	return FPaths::GetBaseFilename(FilePath);
}

bool FHMRunJournal::Record(const TCHAR* const Event, const TSharedRef<FJsonObject>& Fields)
{
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	constexpr double BytesPerMegabyte = 1024.0 * 1024.0;

	const TSharedRef<FJsonObject> Line = MakeShared<FJsonObject>();
	Line->SetStringField(TEXT("event"), Event);
	Line->SetStringField(TEXT("time"), FDateTime::UtcNow().ToIso8601());
	Line->SetNumberField(TEXT("workingSetMB"), FMath::RoundToDouble(Memory.UsedPhysical / BytesPerMegabyte));
	Line->SetNumberField(TEXT("privateMB"), FMath::RoundToDouble(Memory.UsedVirtual / BytesPerMegabyte));
	Line->SetNumberField(TEXT("numObjects"), GUObjectArray.GetObjectArrayNumMinusAvailable());
	for (const auto& Field : Fields->Values)
	{
		Line->SetField(FString(Field.Key), Field.Value);
	}

	FString Text;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
	FJsonSerializer::Serialize(Line, Writer);
	Text += TEXT("\n");

	// Abrir e fechar a cada linha deixa o arquivo livre para leitura e não retém nada em memória do processo.
	bool bSaved = false;
	if (const TUniquePtr<FArchive> File{ IFileManager::Get().CreateFileWriter(*FilePath, FILEWRITE_Append | FILEWRITE_AllowRead) })
	{
		const FTCHARToUTF8 Utf8(*Text);
		File->Serialize(const_cast<ANSICHAR*>(reinterpret_cast<const ANSICHAR*>(Utf8.Get())), Utf8.Length());
		bSaved = File->Close();
	}
	if (!bSaved && !bWarned)
	{
		bWarned = true;
		UE_LOG(LogHumanMotionTest, Warning, TEXT("O diário das execuções não pôde ser gravado em %s."), *FilePath);
	}
	return bSaved;
}

TSharedRef<FJsonObject> FHMRunJournal::DescribeBuild()
{
	const TSharedRef<FJsonObject> Build = MakeShared<FJsonObject>();
	for (const TCHAR* const Module : { TEXT("HumanMotion"), TEXT("HumanMotionTests") })
	{
		const FString Path = FModuleManager::Get().GetModuleFilename(Module);
		Build->SetStringField(Module, FPaths::GetCleanFilename(Path) + TEXT(" ") + IFileManager::Get().GetTimeStamp(*Path).ToIso8601());
	}
	return Build;
}
