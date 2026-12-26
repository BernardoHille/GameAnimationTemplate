// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Locomotion/HMLocomotionTypes.h"
#include "Telemetry/HMFootSlideAnalyzer.h"
#include "HMTelemetryTypes.generated.h"

/** Custo cresce com o nível. Off não registra callbacks nem tick. */
UENUM(BlueprintType)
enum class EHMTelemetryLevel : uint8
{
	/** Nenhuma coleta; componente inerte. */
	Off,
	/** Movimento, ossos, contato e deslizamento usando o plano do piso da cápsula. Sem traços por pé. */
	Basic,
	/** Basic + um traço por pé + estado interno do Motion Matching e do blending. */
	Advanced
};

/** Classificação da locomoção derivada do movimento real, não do nome da animação. */
UENUM(BlueprintType)
enum class EHMLocomotionType : uint8
{
	Unknown,
	Idle,
	Walk,
	Run,
	Sprint,
	CrouchIdle,
	CrouchMove,
	InAir,
	/** Montage no controle (traversal, interação). */
	Scripted
};

/** Dados que podem não existir para um personagem. Indisponível nunca é gravado como zero. */
UENUM()
enum class EHMDataField : uint32
{
	None = 0,
	DesiredDirection = 1 << 0,
	DesiredSpeed = 1 << 1,
	MovementState = 1 << 2,
	FloorNormal = 1 << 3,
	ContactCurveLeft = 1 << 4,
	ContactCurveRight = 1 << 5,
	ActiveAnimation = 1 << 6,
	ActiveDatabase = 1 << 7,
	PlayRate = 1 << 8,
	BlendInfo = 1 << 9,
	PredictedTrajectory = 1 << 10,
	FootTrace = 1 << 11,
	Pelvis = 1 << 12,
	Hands = 1 << 13,
	SearchCost = 1 << 14,
	Gait = 1 << 15,
	/** Osso raiz lido de uma pose avaliada neste quadro: posição, yaw, afastamento da cápsula e ângulo de movimento. */
	Root = 1 << 16
};
ENUM_CLASS_FLAGS(EHMDataField);

/** O que a sonda de animação conseguiu ler neste frame. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMAnimationState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	FName AnimationName;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	FName DatabaseName;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	FName MontageName;

	/** Marcha declarada pelo personagem (ex.: Walk, Run, Sprint). */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	FName Gait;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	float AnimationTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	float PlayRate = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	float SearchCost = 0.0f;

	/** Quantidade de animações sendo misturadas e peso da mais recente. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	int32 NumBlendingAnimations = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	float MainAnimationWeight = 0.0f;

	/** Contato normalizado (1 = apoiado), já convertido da codificação do ABP. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	float ContactLeft = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	float ContactRight = 0.0f;

	/** Pontos futuros da trajetória prevista, em mundo. */
	TArray<FVector, TInlineAllocator<16>> PredictedTrajectory;

	/** Campos efetivamente preenchidos. */
	EHMDataField Available = EHMDataField::None;
};

/** Um pé em um frame. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMFootFrame
{
	GENERATED_BODY()

	/** Osso do tornozelo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FVector Position = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FVector Ball = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FVector SurfacePoint = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FVector SurfaceNormal = FVector::UpVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FHMFootSlideSample Slide;
};

/** Amostra completa de um frame. Unidades: cm, s, graus. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMFrameSample
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Frame")
	int64 FrameNumber = 0;

	/** Tempo de jogo desde o início da sessão (dilatado). */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Frame")
	double Time = 0.0;

	/** Delta de jogo. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Frame")
	double DeltaTime = 0.0;

	/** Delta real, para tempo de quadro. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Frame")
	double RealDeltaTime = 0.0;

	/** Falso em inicialização, teleporte, delta inválido ou frame sem avaliação da animação. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Frame")
	bool bValid = false;

	// --- Movimento ---
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	FVector ActorLocation = FVector::ZeroVector;

	/** Meia altura da colisão do ator: ActorLocation.Z menos este valor é a base da cápsula, inclusive agachado. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double CollisionHalfHeight = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	FRotator ActorRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double HorizontalSpeed = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double VerticalSpeed = 0.0;

	/** Derivada da velocidade horizontal. cm/s². */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	FVector HorizontalAcceleration = FVector::ZeroVector;

	/** Componente da aceleração na direção do movimento: positivo acelera, negativo freia. cm/s². */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double TangentialAcceleration = 0.0;

	/** Velocidade angular de yaw do ator. graus/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double YawRate = 0.0;

	/** Entrada de movimento do jogador/IA normalizada em mundo; zero = sem entrada. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	FVector DesiredDirection = FVector::ZeroVector;

	/** Velocidade máxima atual do modo de movimento, quando exposta. cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double DesiredSpeed = 0.0;

	/** Ângulo com sinal entre a frente do corpo (mesh) e a velocidade. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double MovementAngle = 0.0;

	/** Ângulo sem sinal entre a direção desejada e a realizada. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double DesiredDirectionError = 0.0;

	/** Distância horizontal acumulada na sessão. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double DistanceTravelled = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	FName MovementMode;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	bool bOnGround = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	bool bCrouched = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	FVector FloorNormal = FVector::UpVector;

	/** Inclinação do piso. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double FloorSlope = 0.0;

	/** Inclinação na direção do movimento: positivo sobe. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Movement")
	double SlopeAlongMovement = 0.0;

	// --- Corpo (pose final, após IK) ---
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	FVector Root = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	double RootYaw = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	FVector Pelvis = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	FVector HandLeft = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	FVector HandRight = FVector::ZeroVector;

	/** Distância horizontal entre o osso raiz e o centro da cápsula. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	double RootCapsuleOffset = 0.0;

	/** Distância horizontal entre a pelve e o centro da cápsula. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	double PelvisCapsuleOffset = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	FHMFootFrame FootLeft;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Body")
	FHMFootFrame FootRight;

	// --- Animação ---
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	EHMLocomotionType LocomotionType = EHMLocomotionType::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Animation")
	FHMAnimationState Animation;

	/** Campos com dado real neste frame. */
	EHMDataField Available = EHMDataField::None;

	bool Has(EHMDataField Field) const { return EnumHasAllFlags(Available, Field); }
};

/**
 * O que a locomoção do HumanMotion decidiu no mesmo quadro de uma FHMFrameSample. Só existe se o ator observado tiver um
 * UHMLocomotionComponent: separada da amostra comum para que sessões do personagem original continuem iguais às antigas.
 */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMProceduralSample
{
	GENERATED_BODY()

	/** O mesmo da FHMFrameSample correspondente. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Procedural")
	int64 FrameNumber = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Procedural")
	double Time = 0.0;

	/** Funcionalidades ligadas. Bit = valor de EHMLocomotionFeature. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Procedural")
	int32 FeatureMask = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Procedural")
	FHMLocomotionState State;

	/** Custo do componente de locomoção na game thread. ms. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Procedural")
	float ComponentCostMs = 0.0f;

	/** Falso se o nó de pose não está instalado na malha: os zeros de Body não são medidas. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Procedural")
	bool bHasBody = false;

	/** O nó devolve o resultado no quadro seguinte: estes valores descrevem a pose do quadro ANTERIOR a FrameNumber. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Procedural")
	FHMBodyMechanicsOutput Body;
};

/** Marcador na linha do tempo da sessão (entrada aplicada, solta, teleporte, ocorrência anormal). */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMTelemetryEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|Event")
	double Time = 0.0;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|Event")
	FName Name;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|Event")
	FString Detail;
};

/** Nomes de eventos com significado para a análise. */
namespace HumanMotion::Events
{
	inline const FName InputStart(TEXT("InputStart"));
	inline const FName InputRelease(TEXT("InputRelease"));
	inline const FName DirectionChange(TEXT("DirectionChange"));
	inline const FName Teleport(TEXT("Teleport"));
	inline const FName Anomaly(TEXT("Anomaly"));
	/** O perfil ou as funcionalidades da locomoção mudaram durante a sessão. */
	inline const FName LocomotionChanged(TEXT("LocomotionChanged"));
}

/** Métrica escalar que pode não existir. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMOptionalMetric
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	bool bAvailable = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	double Value = 0.0;

	FHMOptionalMetric() = default;
	explicit FHMOptionalMetric(double InValue) : bAvailable(true), Value(InValue) {}
};

/**
 * Métricas objetivas de movimento. Não existe pontuação única de "realismo": a avaliação artística é separada.
 * Definições em Docs/HumanMotion/04_Telemetry.md.
 */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMMotionSummary
{
	GENERATED_BODY()

	/** InputStart até a velocidade horizontal passar de 10 cm/s. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMOptionalMetric InputToMotionTime;

	/** InputRelease até a velocidade horizontal cair abaixo de 5 cm/s. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMOptionalMetric ReleaseToStopTime;

	/** Distância horizontal percorrida entre InputRelease e a parada. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMOptionalMetric BrakingDistance;

	/** InputStart até 95% da velocidade estável, no mesmo movimento. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMOptionalMetric TimeToSteadySpeed;

	/** Mediana do último terço do primeiro movimento, que vai do início da entrada até a soltura em que o personagem para. cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMOptionalMetric SteadySpeed;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	double MaxHorizontalSpeed = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	double DistanceTravelled = 0.0;

	/** Módulo da aceleração horizontal, filtrada. cm/s². */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution Acceleration;

	/** Módulo do jerk linear horizontal (Savitzky-Golay a 60 Hz). cm/s³. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution Jerk;

	/** Módulo da velocidade angular de yaw. graus/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution YawRate;

	/** Maior variação de yaw entre dois frames válidos consecutivos. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	double MaxYawStep = 0.0;

	/** Altura da pelve relativa à base da cápsula. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution PelvisHeight;

	/** Altura do osso raiz relativa à base da cápsula. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution RootHeight;

	/** Erro angular entre direção desejada e realizada, com entrada ativa. graus. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution DesiredDirectionError;

	/** Profundidade da sola abaixo do piso durante contato (0 = sem penetração). cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution FootPenetration;

	/** Altura da sola acima do piso durante contato (0 = tocando). cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution FootFloating;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution RootCapsuleOffset;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution PelvisCapsuleOffset;

	/** Tempo real de quadro durante a sessão. ms. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	FHMDistribution FrameTimeMs;

	/** Amplitude vertical total do movimento do ator. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Metric")
	double VerticalRange = 0.0;
};

/** Resultado de uma sessão de telemetria. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMSessionSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FString SessionId;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FString TestId;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FString SubjectClass;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	EHMTelemetryLevel Level = EHMTelemetryLevel::Off;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	double Duration = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	int32 NumFrames = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	int32 NumInvalidFrames = 0;

	/** Sessão com dilatação de tempo diferente de 1 não pode ser usada como medida de desempenho. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	bool bTimeDilated = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FHMFootSlideSummary FootLeft;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FHMFootSlideSummary FootRight;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FHMMotionSummary Motion;

	/** Animações na ordem em que apareceram (sem repetição consecutiva). */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	TArray<FName> AnimationSequence;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	TArray<FName> Montages;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	TArray<FName> MovementModes;

	/** Campos nunca disponíveis nesta sessão, por nome. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	TArray<FString> UnavailableFields;

	/** Custo próprio da coleta na game thread, por frame. ms. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FHMDistribution CollectionCostMs;

	/** Pasta com frames.csv e session.json; vazia se não exportada. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Session")
	FString OutputDirectory;
};
