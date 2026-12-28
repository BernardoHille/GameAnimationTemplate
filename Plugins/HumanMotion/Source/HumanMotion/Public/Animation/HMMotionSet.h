// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "HMMotionSet.generated.h"

class UPoseSearchDatabase;

/** O que o personagem está fazendo, do ponto de vista da escolha de animação. */
UENUM(BlueprintType)
enum class EHMMotionSituation : uint8
{
	Idle,
	TurnInPlace,
	Start,
	Loop,
	Pivot,
	/** Giro do corpo sem mudar a direção do deslocamento. */
	Spin,
	Stop,
	LandLight,
	LandHeavy,
	FromTraversal,
	InAir,
	/** O banco não pertence ao conjunto. */
	Unknown UMETA(Hidden)
};

/** Retrato do estado do personagem usado para escolher bancos. Preenchido pelo Animation Blueprint. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMMotionQuery
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bMoving = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bInAir = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bCrouching = false;

	/** Corpo orientado pela câmera. O conjunto não atende: nenhum banco é escolhido e o personagem usa os dele. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bStrafing = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bStarting = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bPivoting = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bSpinning = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bTurningInPlace = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bFromTraversal = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bLandedLight = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bLandedHeavy = false;

	/** A marcha pedida mudou neste quadro. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bGaitChanged = false;

	/** 0 = andar, 1 = correr, 2 = sprint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	uint8 Gait = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (Units = "CentimetersPerSecond"))
	float Speed = 0.0f;
};

/** Uma linha do conjunto: em que condição estes bancos entram na busca. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMMotionSetEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	EHMMotionSituation Situation = EHMMotionSituation::Loop;

	/** Marchas aceitas: 1 = andar, 2 = correr, 4 = sprint, 8 = sem entrada (só separa aterrissagens), somados. Ignorado parado e no ar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (ClampMin = "1", ClampMax = "15"))
	uint8 GaitMask = 15;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bCrouching = false;

	/**
	 * Só entra na busca no quadro em que a marcha muda. Uma transição de marcha disponível o tempo todo concorre com partidas e
	 * curvas, porque também acelera, e entra com o pé errado no chão.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	bool bOnGaitChange = false;

	/** Faixa de velocidade, com o mínimo incluído e o máximo excluído. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (Units = "CentimetersPerSecond"))
	float MinSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (Units = "CentimetersPerSecond"))
	float MaxSpeed = 100000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion")
	TArray<TObjectPtr<UPoseSearchDatabase>> Databases;
};

/**
 * Conjunto de bancos de Motion Matching de um estilo de movimento. Só referencia bancos: não os copia nem os altera.
 * É o que permite trocar de estilo em execução sem editar o Chooser do personagem.
 *
 * Vale para o corpo orientado pelo movimento. Seguindo a câmera, o deslocamento sai em oito direções, e um estilo sem partidas,
 * paradas e inversões diagonais arrastaria os pés nelas: o personagem continua com os bancos dele.
 */
UCLASS(BlueprintType)
class HUMANMOTION_API UHMMotionSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion")
	TArray<FHMMotionSetEntry> Entries;

	/** Todos os bancos que valem para o estado. Não altera nada: pode ser chamado da thread de animação. */
	void Select(const FHMMotionQuery& Query, TArray<UPoseSearchDatabase*>& OutDatabases) const;

	/** Situação a que um banco pertence. Unknown se ele não está no conjunto. */
	EHMMotionSituation FindSituation(const UPoseSearchDatabase* Database) const;
};
