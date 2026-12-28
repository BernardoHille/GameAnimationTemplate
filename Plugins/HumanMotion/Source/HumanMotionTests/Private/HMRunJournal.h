// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/**
 * Diário das execuções: um arquivo JSONL por processo do editor, em Saved/HumanMotion/Reports/Journal. Cada linha é acrescentada
 * e entregue ao sistema operacional no ato, então tudo que já foi medido sobrevive se o processo for encerrado à força. Um
 * "started" sem o "finished" correspondente identifica o teste interrompido.
 */
class FHMRunJournal
{
public:
	/** O diário deste processo. A primeira linha identifica o processo e os binários. Só na game thread. */
	static FHMRunJournal& Get();

	explicit FHMRunJournal(const FString& InFilePath);

	/** Acrescenta uma linha com o evento, a hora UTC, a memória e os campos dados. Falso se não foi possível gravar. */
	bool Record(const TCHAR* Event, const TSharedRef<FJsonObject>& Fields);

	const FString& GetFilePath() const { return FilePath; }

	/** Nome sem extensão: AAAAMMDD-HHMMSS_<PID>. Também nomeia a pasta de resultados deste processo. */
	FString GetName() const;

	/** Caminho e data dos módulos carregados: diferencia resultados de compilações distintas. */
	static TSharedRef<FJsonObject> DescribeBuild();

private:
	FString FilePath;
	/** Um diário que não pode ser gravado avisa uma vez, não a cada teste. */
	bool bWarned = false;
};
