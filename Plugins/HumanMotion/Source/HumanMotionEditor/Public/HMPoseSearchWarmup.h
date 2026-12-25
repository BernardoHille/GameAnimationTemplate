// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HMPoseSearchWarmup.generated.h"

/** Situação dos índices de Pose Search. Medir antes de Ready produz animação incorreta: buscas são puladas. */
UENUM(BlueprintType)
enum class EHMIndexStatus : uint8
{
	Building,
	Ready,
	Failed
};

UCLASS()
class HUMANMOTIONEDITOR_API UHMPoseSearchWarmup : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Pede a construção dos índices de todos os bancos nas pastas e informa a situação. Não bloqueia: chamar uma vez por
	 * frame até deixar de ser Building. OutPending e OutTotal servem para relatar progresso.
	 */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Editor")
	static EHMIndexStatus RequestIndexes(const TArray<FString>& PackageFolders, int32& OutPending, int32& OutTotal);
};
