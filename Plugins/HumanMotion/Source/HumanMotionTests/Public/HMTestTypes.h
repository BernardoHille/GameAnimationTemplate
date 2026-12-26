// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "BodyControl/HMBodyControlTypes.h"
#include "HMInteractionTestTypes.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "HMTestTypes.generated.h"

/** O que aconteceu com a execução. Independe da qualidade do movimento. */
UENUM(BlueprintType)
enum class EHMExecutionStatus : uint8
{
	NotRun,
	/** Os passos foram aplicados e a telemetria é válida. */
	Executed,
	/** O personagem não oferece a entrada ou o componente necessário. */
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

/** Ação sobre o controle corporal no início de um passo. Os pedidos são identificados por Body.Label. */
UENUM(BlueprintType)
enum class EHMBodyTestAction : uint8
{
	None,
	/** Pede com todos os campos de Body. O solicitante é um ator criado pelo executor, um para cada pedido. */
	Request,
	/** O mesmo pedido sem solicitante: tem de ser recusado. */
	RequestWithoutRequester,
	/** Devolve o controle com a transição do pedido. */
	Release,
	/** Troca a prioridade pela de Body. */
	SetPriority,
	/** Destrói o solicitante sem devolver o controle, como um sistema que esquece de fazê-lo. */
	DestroyRequester,
	CancelAll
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

	/** Magnitude de Move no início (X) e no fim (Y) do passo, interpolada no tempo. 1 = curso total da alavanca. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FVector2D InputScale = FVector2D(1.0, 1.0);

	/**
	 * Leva o personagem a um ponto perto dele pelo deslocamento preciso do UHMLocomotionComponent, em vez de por Move. O passo dura
	 * sempre Duration: quem chega antes espera parado.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	bool bMoveTo = false;

	/** Com bMoveTo: do lugar em que o personagem está no início do passo ao destino. X = frente do corpo, Y = direita. cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FVector2D MoveOffset = FVector2D::ZeroVector;

	/** Com bMoveTo: orientação final, relativa à do início do passo. graus, positivo = direita. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	float MoveYaw = 0.0f;

	/** Troca de perfil de locomoção no início do passo. Vazio = manter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FName Profile;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	EHMBodyTestAction BodyAction = EHMBodyTestAction::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FHMBodyControlRequest Body;

	/** Reposiciona o personagem neste marcador, parado, no início do passo. Vazio = fica onde está. O teleporte é declarado na sessão. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FName Marker;

	/** Com Marker: ajuste no referencial dele. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	FTransform MarkerOffset = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	TArray<FHMInteractionTestStep> Interaction;

	/** O passo pode terminar antes de Duration, nunca depois, e sempre com ao menos uma amostra. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	EHMStepEnd Until = EHMStepEnd::Duration;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Step")
	EHMInteractionState UntilState = EHMInteractionState::Idle;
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

/** O que o executor aplicou em um passo. Difere da definição quando o perfil declara outras velocidades. */
struct FHMStepPace
{
	FName Label;
	/** Velocidade para a frente que o personagem declarava no início do passo, na marcha pedida. 0 = sem entrada ou desconhecida. */
	double DeclaredSpeed = 0.0;
	/** Duração efetiva. s. */
	double Duration = 0.0;
};

/** Pedidos de controle corporal vivos em uma amostra, no mesmo relógio de FHMFrameSample. */
struct FHMBodyControlSample
{
	double Time = 0.0;
	TArray<FHMBodyControlStatus, TInlineAllocator<4>> Controls;

	const FHMBodyControlStatus* Find(FName Label) const;
	/** Zero se o pedido não existe: ainda não foi feito, foi recusado ou já terminou. */
	double WeightOf(FName Label) const;
};

/** Resposta do componente a uma ação de um passo. */
struct FHMBodyActionRecord
{
	FName Step;
	EHMBodyTestAction Action = EHMBodyTestAction::None;
	FName Label;
	/** Só nos pedidos. */
	EHMBodyControlResult Result = EHMBodyControlResult::Accepted;
	/** O pedido foi aceito ou posto em espera; nas demais ações, o componente a atendeu. */
	bool bSucceeded = false;
};

/** Dados entregues às verificações. */
struct FHMTestObservation
{
	const FHMSessionSummary& Summary;
	TConstArrayView<FHMFrameSample> Samples;
	TConstArrayView<FHMTelemetryEvent> Events;
	/** Velocidades declaradas pela configuração em teste: as do personagem original ou as do perfil ativo. */
	const class UHMInputProfile& Input;

	/** Velocidades do personagem original. Nulo = as mesmas de Input. */
	const class UHMInputProfile* Original = nullptr;
	TConstArrayView<FHMStepPace> Paces;
	/** As três seguintes ficam vazias se o personagem não tiver o componente correspondente. */
	TConstArrayView<FHMProceduralSample> Procedural;
	TConstArrayView<FHMBodyControlSample> BodyControls;
	TConstArrayView<FHMBodyActionRecord> BodyActions;
	/** Nulo nos testes que não interagem. */
	const FHMInteractionObservation* Interaction = nullptr;

	/** Intervalo do passo na sessão: do início dele ao início do seguinte. Falso se ele não aconteceu. */
	bool FindStep(FName Label, double& OutStart, double& OutEnd) const;
	/** Amostras válidas entre o início do passo Label e o início do seguinte. */
	TArray<const FHMFrameSample*> SamplesInStep(FName Label) const;
};

/** Requisitos de entrada de um teste, para distinguir "não suportado" de "falhou". */
enum class EHMTestCapability : uint16
{
	None = 0,
	Walk = 1 << 0,
	Sprint = 1 << 1,
	Crouch = 1 << 2,
	Jump = 1 << 3,
	Traverse = 1 << 4,
	/** A magnitude da alavanca muda a velocidade: exige um perfil que atue, com a leitura analógica ligada. */
	Analog = 1 << 5,
	/** Um UHMLocomotionComponent com um perfil que atue, ou com os perfis que os passos pedem. */
	LocomotionProfile = 1 << 6,
	/** Um UHMBodyControlComponent cujos pedidos cheguem à pose. */
	BodyControl = 1 << 7,
	/** Percepção, alcance e interação, com o controle corporal de que eles dependem. */
	Interaction = 1 << 8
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
	/** Ajuste do ponto de partida no referencial do marcador. Evita criar um marcador para cada teste. */
	FTransform StartOffset = FTransform::Identity;
	/** Orientar o corpo pela câmera. Falso = orientar pelo movimento. */
	bool bStrafe = false;
	/**
	 * O percurso é ditado pelo mapa (rampa, escada, parede). Um perfil mais lento que o original anda até cobrir a mesma
	 * distância, em vez de parar no meio do caminho por ter o mesmo tempo. Nas velocidades do original nada muda.
	 */
	bool bFixedRoute = false;
	/**
	 * Com bFixedRoute, o percurso vale também para o original, que senão perde a distância da aceleração e para antes dos outros.
	 * Desligado nos testes da fase 1, cujas entradas não mudam.
	 */
	bool bRouteForAll = false;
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

	/** Perfil de locomoção, pelo ProfileName. Vazio = o que o personagem traz. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	FName LocomotionProfile;

	/**
	 * Perfil de estudo, que não está na lista do personagem: isola uma variável de cada vez sem aparecer entre as escolhas do jogador.
	 * Preenchido, vale no lugar de LocomotionProfile.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	TObjectPtr<class UHMCharacterLocomotionProfile> StudyProfile;

	/** Funcionalidades ligadas (bit = valor de EHMLocomotionFeature). -1 = não mexer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	int32 FeatureMask = -1;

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

	/**
	 * Duração de cada quadro, em segundos, repetida em ciclo. Preenchida, o teste corre num relógio sintético (UHMSyntheticTimeStep) e
	 * MaxFPS não vale: mede o efeito do tamanho do quadro sem a cadência da máquina. Vazia = tempo real.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Options")
	TArray<float> FrameTimes;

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
