// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "HMTestSettings.generated.h"

class UHMInputProfile;
class UHMSkeletonProfile;

/**
 * O que o personagem original mediu em um teste: o pior das repetições da baseline. Um limite de qualidade excedido só é
 * "limitação conhecida" quando o original também chega àquele valor. Gerado por `hm_report.py limits`.
 */
USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMOriginalReference
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Reference")
	FName Test;

	/** cm/s, pior pé. Negativo = não medido. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Reference")
	float FootSlideP95 = -1.0f;

	/** cm, pior pé. Negativo = não medido. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Reference")
	float StancePathMedian = -1.0f;

	/** cm. Negativo = não medido. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Reference")
	float FootPenetrationP95 = -1.0f;

	/** Valor da medida, pelo nome da propriedade. Vazio se a medida não existe ou não foi feita. */
	TOptional<double> Find(FName Metric) const;
};

/**
 * Onde os testes automatizados encontram o laboratório. Os valores vêm de Config/Game.ini do plugin de integração; o
 * código não conhece o conteúdo do template.
 *
 * Um plugin só acrescenta camadas a ramos de configuração que já existem, e o ramo Game sempre existe. Sem DefaultConfig
 * de propósito: a camada do plugin prevalece sobre Config/DefaultGame.ini do projeto, então uma edição gravada lá seria
 * ignorada. Edições feitas no editor ficam em Saved/Config, que prevalece sobre o plugin.
 */
UCLASS(Config = Game, meta = (DisplayName = "HumanMotion - Testes"))
class HUMANMOTIONTESTS_API UHMTestSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	UPROPERTY(Config, EditAnywhere, Category = "Lab", meta = (AllowedClasses = "/Script/Engine.World"))
	FSoftObjectPath LabMap;

	UPROPERTY(Config, EditAnywhere, Category = "Profiles")
	TSoftObjectPtr<UHMInputProfile> InputProfile;

	UPROPERTY(Config, EditAnywhere, Category = "Profiles")
	TSoftObjectPtr<UHMSkeletonProfile> SkeletonProfile;

	/** Bancos de Motion Matching que precisam estar indexados antes de medir. Pastas são percorridas. */
	UPROPERTY(Config, EditAnywhere, Category = "Warmup")
	TArray<FString> PoseSearchDatabaseFolders;

	/** Erros de log preexistentes do template que não devem reprovar um teste. Comparados por trecho. */
	UPROPERTY(Config, EditAnywhere, Category = "Logs")
	TArray<FString> KnownTemplateErrors;

	/** Medidas do personagem original, por teste. */
	UPROPERTY(Config, EditAnywhere, Category = "Baseline", meta = (TitleProperty = "Test"))
	TArray<FHMOriginalReference> OriginalReferences;

	/** Folga sobre a referência, como fração. Cobre a variação entre execuções, não uma piora real. */
	UPROPERTY(Config, EditAnywhere, Category = "Baseline", meta = (ClampMin = "0", ClampMax = "1"))
	float OriginalTolerance = 0.1f;
};
