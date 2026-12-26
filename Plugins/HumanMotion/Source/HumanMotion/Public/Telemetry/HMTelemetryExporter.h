// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Telemetry/HMTelemetryTypes.h"

/** Cópia independente de uma sessão. Não contém nenhuma referência a UObject: pode cruzar threads. */
struct FHMSessionData
{
	FHMSessionSummary Summary;
	/** Configuração e ambiente: mapa, build, limiares, codificação das curvas etc. */
	TMap<FString, FString> Metadata;
	TArray<FHMFrameSample> Samples;
	/** Vazia se o ator observado não tinha UHMLocomotionComponent. */
	TArray<FHMProceduralSample> ProceduralSamples;
	TArray<FHMTelemetryEvent> Events;
	TArray<FHMFootStance> StancesLeft;
	TArray<FHMFootStance> StancesRight;
};

/**
 * Grava sessões em Saved/HumanMotion. A escrita sempre acontece fora da game thread e só ao fim da sessão.
 * Dados indisponíveis viram célula vazia no CSV e null no JSON, nunca zero.
 */
class HUMANMOTION_API FHMTelemetryExporter
{
public:
	/** <Projeto>/Saved/HumanMotion, absoluto. */
	static FString GetOutputRoot();

	/** Subpastas: Sessions, Telemetry, Benchmarks, Screenshots, Videos, Reports, Logs. */
	static FString GetOutputDirectory(const TCHAR* Subfolder);

	/** AAAAMMDD-HHMMSS-mmm_<TestId>_<4 hex>. Único mesmo para sessões iniciadas no mesmo segundo. */
	static FString MakeSessionId(FName TestId);

	/** Pasta em que a sessão será gravada: Sessions/<SessionId>. */
	static FString GetSessionDirectory(const FString& SessionId);

	/**
	 * Enfileira a gravação de frames.csv, stances.csv, events.csv e session.json. Retorna imediatamente.
	 * Também grava procedural.csv quando a sessão tem amostras procedurais; as colunas frame e time_s o ligam a frames.csv.
	 */
	static void ExportAsync(TSharedRef<const FHMSessionData> Session);

	/** Bloqueia até que toda gravação pendente termine. Chamado ao descarregar o módulo e por testes. */
	static void Flush();

	/** Conteúdo exato dos arquivos, separado da escrita para poder ser testado. */
	static FString BuildFramesCsv(const FHMSessionData& Session);
	static FString BuildProceduralCsv(const FHMSessionData& Session);
	static FString BuildStancesCsv(const FHMSessionData& Session);
	static FString BuildEventsCsv(const FHMSessionData& Session);
	static FString BuildSessionJson(const FHMSessionData& Session);
};

/** Conversões para JSON compartilhadas com o executor de testes. */
class FJsonObject;
namespace HumanMotion::Json
{
	/** Sem amostras, só numSamples é número. Dentro dos resumos abaixo, uma distribuição vazia vira null. */
	HUMANMOTION_API TSharedRef<FJsonObject> ToJson(const FHMDistribution& Value);
	HUMANMOTION_API TSharedRef<FJsonObject> ToJson(const FHMFootSlideSummary& Value);
	HUMANMOTION_API TSharedRef<FJsonObject> ToJson(const FHMMotionSummary& Value);
	HUMANMOTION_API TSharedRef<FJsonObject> ToJson(const FHMSessionSummary& Value);
	HUMANMOTION_API FString ToString(const TSharedRef<FJsonObject>& Object);
	/**
	 * UTF-8 sem BOM; grava em .tmp e renomeia: o destino nunca fica com conteúdo parcial. Se ele já existia, o motor o apaga antes de
	 * renomear, então um processo encerrado nesse instante deixa só o .tmp, completo.
	 */
	HUMANMOTION_API bool SaveAtomically(const FString& Content, const FString& FilePath);
}
