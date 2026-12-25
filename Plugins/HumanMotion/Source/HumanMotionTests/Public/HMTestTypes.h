// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "HMTestTypes.generated.h"

/** O que aconteceu com a execução. Independe da qualidade do movimento. */
UENUM(BlueprintType)
enum class EHMExecutionStatus : uint8
{
	NotRun,
	/** Os passos foram aplicados e a telemetria é válida. */
	Executed,
	/** O personagem não oferece a entrada necessária. */
	Unsupported,
	/** Faltou uma pré-condição externa (mapa, marcador, asset). */
	Blocked,
	/** Defeito do próprio teste ou da coleta. */
	InfrastructureFailure
};

/** Avaliação do resultado medido. */
UENUM(BlueprintType)
enum class EHMQualityStatus : uint8
{
	NotEvaluated,
	/** Todas as verificações funcionais passaram e nenhum limite de qualidade foi excedido. */
	Approved,
	/** Funcionou, mas reproduziu uma limitação já documentada do template. */
	KnownLimitation,
	/** Funcionou, mas algum limite de qualidade foi excedido sem explicação registrada. */
	QualityConcern,
	/** Uma verificação funcional falhou. A causa (HumanMotion ou template) só é decidida comparando com o original. */
	FunctionalFailure
};

/** Entrada mantida durante um intervalo. Botões "Hold" ficam pressionados; "Toggle" recebem um toque no início. */
USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMTestStep
{
	GENERATED_BODY()

	/** Rótulo do trecho na linha do tempo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FName Label;

	/** Tempo de jogo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	float Duration = 1.0f;

	/** X = direita, Y = frente, relativo ao yaw de controle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FVector2D Move = FVector2D::ZeroVector;

	/** Giro do controle durante o passo. graus/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	float ControlYawRate = 0.0f;

	/** Marcha desejada neste passo. O executor converte em toques ou pressão conforme o perfil. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	bool bWalk = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	bool bSprint = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	bool bCrouch = false;

	/** Um toque no início do passo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	bool bJump = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	bool bTraverse = false;
};

/** Resultado de uma verificação. */
USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMCheckResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Check")
	FString Name;

	/** Verificação funcional (falha = FunctionalFailure) ou de qualidade (falha = QualityConcern/KnownLimitation). */
	UPROPERTY(BlueprintReadOnly, Category = "Check")
	bool bFunctional = true;

	UPROPERTY(BlueprintReadOnly, Category = "Check")
	bool bPassed = false;

	/** Sem dado para decidir. Não conta como aprovação nem como falha, mas é relatada. */
	UPROPERTY(BlueprintReadOnly, Category = "Check")
	bool bSkipped = false;

	/** A falha descreve a coleta, não o personagem: invalida a execução em vez de reprovar o movimento. */
	UPROPERTY(BlueprintReadOnly, Category = "Check")
	bool bCollectionFailure = false;

	/** Só nas verificações de qualidade: identifica a medida na referência do personagem original (FHMOriginalReference). */
	UPROPERTY(BlueprintReadOnly, Category = "Check")
	FName Metric;

	/** Só nas verificações de qualidade: pior valor medido, na unidade de Expected. */
	UPROPERTY(BlueprintReadOnly, Category = "Check")
	double Value = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Check")
	FString Expected;

	UPROPERTY(BlueprintReadOnly, Category = "Check")
	FString Observed;
};

/** Dados entregues às verificações. */
struct FHMTestObservation
{
	const FHMSessionSummary& Summary;
	TConstArrayView<FHMFrameSample> Samples;
	TConstArrayView<FHMTelemetryEvent> Events;
	const class UHMInputProfile& Input;

	/** Amostras válidas entre o início do passo Label e o início do seguinte. */
	TArray<const FHMFrameSample*> SamplesInStep(FName Label) const;
};

/** Requisitos de entrada de um teste, para distinguir "não suportado" de "falhou". */
enum class EHMTestCapability : uint8
{
	None = 0,
	Walk = 1 << 0,
	Sprint = 1 << 1,
	Crouch = 1 << 2,
	Jump = 1 << 3,
	Traverse = 1 << 4
};
ENUM_CLASS_FLAGS(EHMTestCapability);

/** Definição de um teste. Os dados descrevem a entrada; as verificações são funções puras sobre o que foi medido. */
struct FHMTestDefinition
{
	using FCheck = TFunction<FHMCheckResult(const FHMTestObservation&)>;

	FName Id;             // HM_001
	FString Title;
	FString Description;
	FString InitialConditions;
	FString Expected;
	FName StartMarker;    // AHMLabMarker::MarkerId
	/** Orientar o corpo pela câmera. Falso = orientar pelo movimento. */
	bool bStrafe = false;
	EHMTestCapability Requires = EHMTestCapability::None;
	TArray<FHMTestStep> Steps;
	TArray<FCheck> Checks;

	double GetDuration() const;
};

USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMTestOptions
{
	GENERATED_BODY()

	/** Vazio = usar o pawn atual do jogador. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	TSubclassOf<APawn> PawnClass;

	/** Nome da configuração nos relatórios. Ex.: A_Original, B_TelemetryOff, C_TelemetryOn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	FName Configuration = TEXT("Default");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	EHMTelemetryLevel TelemetryLevel = EHMTelemetryLevel::Advanced;

	/** Repetição (0, 1, 2...) para os relatórios. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	int32 RunIndex = 0;

	/** Teto de quadros por segundo durante o teste, para dt comparável. 0 = não limitar. Restaurado ao fim. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	float MaxFPS = 60.0f;

	/** Pasta (dentro de Saved/HumanMotion) do resultado. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	FString OutputSubfolder = TEXT("Reports");
};

USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMTestResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FName Id;

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FString Title;

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	EHMExecutionStatus Execution = EHMExecutionStatus::NotRun;

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	EHMQualityStatus Quality = EHMQualityStatus::NotEvaluated;

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FString Message;

	/** O que o personagem original mede nos limites excedidos. Vazio se nenhum foi, ou se não há referência. */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FString KnownLimitation;

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	TArray<FHMCheckResult> Checks;

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	TArray<FString> Anomalies;

	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FHMSessionSummary Summary;

	/** Caminho do JSON do resultado. */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FString ResultFile;

	/**
	 * Tentativas repetidas porque a máquina engasgou durante a medição, com o motivo. O critério é só o tempo de quadro:
	 * nenhuma tentativa é descartada pelo que mediu.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	TArray<FString> DiscardedAttempts;
};
