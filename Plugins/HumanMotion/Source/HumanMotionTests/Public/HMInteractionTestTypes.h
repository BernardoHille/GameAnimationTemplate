// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMInteractionComponent.h"
#include "HMInteractionTestTypes.generated.h"

/** O que uma ação de um passo faz com a interação, com o alvo ou com o que está em volta dele. */
UENUM(BlueprintType)
enum class EHMInteractionTestAction : uint8
{
	None,
	/** Pede o toque em Target com Options. */
	Touch,
	/** Interage com o que a percepção selecionou, como faz a tecla do jogador. */
	Interact,
	Cancel,
	Release,
	/** Options.Mode passa a ser o modo do jogador, que a percepção também usa. */
	SetMode,
	/** Troca o estilo de alcance pelo de nome Name. */
	SetReachProfile,
	/** Value: 0 desliga a percepção, 1 liga. */
	SetPerception,
	/** Some sem ser destruído. Target vazio = o alvo selecionado. */
	VanishTarget,
	FleeTarget,
	ResetTarget,
	/** Value: 0 para o alvo, 1 o põe em movimento. */
	SetTargetMoving,
	/** Value em cm/s. */
	SetTargetSpeed,
	/** Cria uma cópia parada de Target, chamada Name, deslocada de Location. É o que se pode destruir sem estragar o laboratório. */
	CopyTarget,
	/** Destrói uma cópia. Um alvo do mapa nunca é destruído: ele faltaria aos testes seguintes. */
	DestroyCopy,
	/** Caixa sólida de tamanho Size em Location, vista do ponto de Target: X = para o personagem, Z = para cima. */
	PlaceObstacle,
	RemoveObstacles,
	/** Value: 0 desliga o controle corporal na locomoção, 1 liga. */
	SetBodyControl
};

/** O que se espera de um toque pedido. */
UENUM(BlueprintType)
enum class EHMReachExpectation : uint8
{
	/** Decidido pela geometria do corpo medido, sem consultar o solver. Ver HumanMotion::ReachMeasures::JudgeReach. */
	Geometry,
	/** A especificação ou o cenário garantem que dá. */
	Touch,
	/** Impossível: a recusa é o acerto. */
	Refuse,
	/** No limite: tocar ou recusar com motivo, tanto faz. */
	Either,
	/** Interrompido de propósito pelo teste. Quem julga é a verificação de cancelamento. */
	Interrupted,
	/** O componente tem de ignorar o pedido, sem registro nem evento. */
	Ignored
};

/** O que encerra um passo antes de Duration. */
UENUM(BlueprintType)
enum class EHMStepEnd : uint8
{
	Duration,
	/** A interação terminou e o corpo foi devolvido. */
	InteractionOver,
	/** A interação chegou a UntilState, ou terminou sem passar por ela. */
	InteractionState
};

/** Uma ação de interação dentro de um passo. Um passo pode ter várias, cada uma no seu instante. */
USTRUCT(BlueprintType)
struct HUMANMOTIONTESTS_API FHMInteractionTestStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	EHMInteractionTestAction Action = EHMInteractionTestAction::None;

	/** AHMTouchTarget::TargetId, do mapa ou de uma cópia. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FName Target;

	/** Ponto do alvo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FName Point = TEXT("Touch");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FHMInteractionOptions Options;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	EHMReachExpectation Expected = EHMReachExpectation::Geometry;

	/** O cenário não deixa o personagem chegar mais perto: o veredito geométrico não conta com a aproximação. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	bool bFixedStance = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FVector Size = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	float Value = 0.0f;

	/** Atraso: contado do início do passo ou, com When, da chegada a essa etapa. s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	float ActionDelay = 0.0f;

	/** Espera a interação chegar a esta etapa. Idle = não espera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	EHMInteractionState When = EHMInteractionState::Idle;
};

/** O corpo em pé na hora do pedido, lido dos ossos da pose final. No mundo, em cm. Índice 0 = esquerda, 1 = direita. */
struct FHMStandingBody
{
	bool bValid = false;
	/** No piso, entre os pés. */
	FVector Feet = FVector::ZeroVector;
	/** Horizontal e unitária. */
	FVector Forward = FVector::ForwardVector;
	/** Meio das articulações do quadril. */
	FVector Hip = FVector::ZeroVector;
	FVector Shoulders[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** Do ombro ao punho, com o braço reto. */
	double ArmLength[2] = { 0.0, 0.0 };
	/** Do punho à palma e à ponta dos dedos. */
	double PalmLength = 0.0;
	double FingertipLength = 0.0;
};

/** O que a interação não pode deixar mudado no CharacterMovement. */
struct FHMMovementSettings
{
	/** Lido com o personagem parado. Andando, a marcha muda estes valores sem que a interação tenha culpa. */
	bool bValid = false;
	double MaxWalkSpeed = 0.0;
	/** Quanto o piso à frente é escada, 0..1: é o piso, e não a interação, que muda a velocidade ali. As tábuas baixas de uma estante também contam. */
	double StairAlpha = 0.0;
	double YawRotationRate = 0.0;
	bool bOrientToMovement = false;
	bool bFollowController = false;
	bool bUseControllerYaw = false;

	/** Vazio se são iguais. */
	FString DescribeChange(const FHMMovementSettings& After) const;
};

/** Um pedido de toque feito por um passo, e o que resultou dele. */
struct FHMInteractionAttempt
{
	/** Passo que pediu. */
	FName Step;
	/** Id do alvo e ponto. No pedido pela seleção, o que estava selecionado. */
	FName Target;
	FName Point;
	FHMInteractionOptions Options;
	EHMReachExpectation Expected = EHMReachExpectation::Geometry;
	/** Estilo de alcance em vigor. */
	FName Style;

	double RequestTime = 0.0;
	/** Resposta de InteractWith. */
	bool bAccepted = false;
	/** Cópia do registro: a do último evento ou, durante a interação, a da última amostra. Id zero = nunca começou. */
	FHMInteractionRecord Record;
	/** Última etapa em andamento: aquela em que o pedido acabou. O registro já traz a da volta do braço. */
	EHMInteractionState LastState = EHMInteractionState::Idle;
	bool bEnded = false;
	double EndTime = 0.0;
	/** Primeira amostra, depois do fim, sem etapa em andamento e sem controle corporal nosso. */
	bool bReturned = false;
	double ReturnTime = 0.0;

	// --- Situação no pedido, para o veredito que não depende do solver ---
	FHMStandingBody Body;
	bool bHasGoal = false;
	FVector Goal = FVector::ZeroVector;
	/** Altura do alvo acima dos pés. */
	double GoalHeight = 0.0;
	bool bFingertips = false;
	bool bOriented = false;
	/** O que o modo de aproximação permite: cm e graus. */
	double Travel = 0.0;
	double Turn = 0.0;

	// --- Devolução, conferida antes do pedido seguinte ou no fim do teste ---
	int32 TouchesBefore = 0;
	int32 TouchesAfter = 0;
	bool bClosed = false;
	bool bIdleAtClose = false;
	bool bMovingToAtClose = false;
	/** Negativo = o alvo já não existia. */
	int32 ReservationsAtClose = INDEX_NONE;
	int32 ControlsAtClose = 0;
	FHMMovementSettings MovementBefore;
	FHMMovementSettings MovementAfter;

	/** Consultas ao mundo e custo da última procura de onde parar. Negativo = não houve. */
	int32 PlanQueries = INDEX_NONE;
	double PlanCostMs = 0.0;

	bool HasStarted() const { return Record.Id > 0; }
	/** Os dois lados foram lidos com o personagem parado. */
	bool HasMovement() const { return MovementBefore.bValid && MovementAfter.bValid; }
};

/** Um quadro, lido da pose final e no mesmo relógio de FHMFrameSample. Índice 0 = esquerda, 1 = direita. */
struct FHMReachSample
{
	double Time = 0.0;
	double DeltaTime = 0.0;
	/** Os ossos foram lidos, e o quadro é contínuo com o anterior. */
	bool bValid = false;
	/** FHMInteractionRecord::Id. */
	int32 Interaction = 0;
	EHMInteractionState State = EHMInteractionState::Idle;
	EHMInteractionOutcome Outcome = EHMInteractionOutcome::None;
	EHMHand Hand = EHMHand::None;

	// --- Contato, medido pelo componente na pose final ---
	bool bTouching = false;
	double LocationError = 0.0;
	double AngleError = 0.0;
	FVector ContactPoint = FVector::ZeroVector;
	/** Ponto do alvo, lido do próprio alvo. */
	bool bHasGoal = false;
	FVector Goal = FVector::ZeroVector;

	// --- Ossos, no mundo ---
	FVector Shoulders[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector Elbows[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector Wrists[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector Knees[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** Tornozelos. */
	FVector Feet[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** A bola do pé, que fica no chão mesmo quando o calcanhar sobe. */
	FVector Balls[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector Pelvis = FVector::ZeroVector;
	/** Quanto do braço que age, do ombro às pontas dos dedos, está dentro da colisão do cenário. cm. */
	double ArmInside = 0.0;
	/** Entre o antebraço e a direção dos dedos da mão que age. graus. */
	double WristBend = 0.0;
	/** Mãos vistas do peito: o braço que age pode girá-la, mas não de um quadro para o outro. */
	FQuat HandsInChest[2] = { FQuat::Identity, FQuat::Identity };
	/** Cabeça vista do peito, e peito visto da pelve. */
	FQuat HeadInChest = FQuat::Identity;
	FQuat ChestInPelvis = FQuat::Identity;

	FVector ActorLocation = FVector::ZeroVector;
	double ActorYaw = 0.0;
	double Speed = 0.0;
	FVector TrunkTurn = FVector::ZeroVector;
	bool bMovingTo = false;
	/** Pedidos vivos no controle corporal que não foram feitos pelo teste. */
	int32 NumControls = 0;
	/** Alvo escolhido pela percepção. Vazio = nenhum. */
	FName Selected;
};

/** Um dos nove eventos do UHMInteractionComponent. */
struct FHMInteractionEventRecord
{
	double Time = 0.0;
	/** Nome do delegate. */
	FName Name;
	/** Zero em OnTargetSelected, que não é de uma interação. */
	int32 Interaction = 0;
	EHMInteractionOutcome Outcome = EHMInteractionOutcome::None;
	EHMReachReason Reason = EHMReachReason::None;
	FName Target;
};

/** Uma ação de um passo, quando e em que situação foi executada. */
struct FHMInteractionActionRecord
{
	FName Step;
	EHMInteractionTestAction Action = EHMInteractionTestAction::None;
	FName Target;
	/** Falso = o passo terminou sem que a etapa esperada chegasse. */
	bool bExecuted = false;
	bool bSucceeded = false;
	double Time = 0.0;
	/** Etapa da interação no instante da ação. */
	EHMInteractionState State = EHMInteractionState::Idle;
};

/** Situação no início de um passo. */
struct FHMInteractionStepRecord
{
	FName Step;
	double Time = 0.0;
	EHMInteractionState State = EHMInteractionState::Idle;
	int32 Interaction = 0;
};

/** Um candidato, como a percepção o via no fim de um passo. */
struct FHMCandidateRecord
{
	FName Step;
	FName Target;
	bool bSelected = false;
	bool bVisible = false;
	double Score = 0.0;
	double Distance = 0.0;
	/** Entre a câmera e o ponto. graus. */
	double CameraAngle = 0.0;
	EHMReachReason Rejection = EHMReachReason::None;
};

/** Tudo que um teste de interação observou. */
struct FHMInteractionObservation
{
	TArray<FHMReachSample> Samples;
	TArray<FHMInteractionAttempt> Attempts;
	TArray<FHMInteractionEventRecord> Events;
	TArray<FHMInteractionActionRecord> Actions;
	TArray<FHMInteractionStepRecord> Steps;
	TArray<FHMCandidateRecord> Candidates;

	/** Nulo se o passo não pediu nada. */
	const FHMInteractionAttempt* FindAttempt(FName Step) const;
	const FHMInteractionStepRecord* FindStep(FName Step) const;
	void Reset() { *this = FHMInteractionObservation(); }
};
