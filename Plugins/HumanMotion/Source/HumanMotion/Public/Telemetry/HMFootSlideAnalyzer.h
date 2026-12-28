// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Telemetry/HMStatistics.h"
#include "HMFootSlideAnalyzer.generated.h"

/** De onde veio a decisão "o pé está apoiado". */
UENUM(BlueprintType)
enum class EHMContactSource : uint8
{
	/** Sem dado suficiente para decidir. */
	Unavailable,
	/** Curva de contato autorada na animação (preferencial: independe do resultado que está sendo medido). */
	AnimCurve,
	/** Apenas altura da sola em relação ao piso. Menos confiável: inclui o balanço rente ao chão. */
	Geometric
};

/** Estado visual do pé: Unavailable = cinza, Stable = verde, Moderate = amarelo, Severe = vermelho. */
UENUM(BlueprintType)
enum class EHMFootSlideState : uint8
{
	Unavailable,
	Stable,
	Moderate,
	Severe
};

/** Por que uma fase de apoio terminou. */
UENUM(BlueprintType)
enum class EHMStanceEndReason : uint8
{
	ContactReleased,
	LeftGround,
	MovementStateChanged,
	Discontinuity,
	SessionEnded
};

/**
 * Critérios EXPERIMENTAIS, sujeitos a calibração. Ver Docs/HumanMotion/04_Telemetry.md.
 */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMFootSlideSettings
{
	GENERATED_BODY()

	/** Contato normalizado (0..1) a partir do qual o pé passa a ser considerado apoiado. 0,9 reproduz a auditoria. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contact", meta = (ClampMin = "0", ClampMax = "1"))
	float ContactEnterThreshold = 0.9f;

	/** Contato normalizado abaixo do qual o apoio termina. Diferente do valor de entrada para evitar oscilação. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contact", meta = (ClampMin = "0", ClampMax = "1"))
	float ContactExitThreshold = 0.8f;

	/** Altura máxima da sola (cm) para contato geométrico e para um ponto da sola contar como pivô possível. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contact", meta = (ClampMin = "0", Units = "cm"))
	float ContactHeight = 4.0f;

	/** Deslizamento a partir do qual o apoio é classificado como moderado (amarelo). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float ModerateSpeed = 10.0f;

	/** Deslizamento a partir do qual o apoio é classificado como elevado (vermelho). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float SevereSpeed = 30.0f;

	/** Frames mais longos que isto não geram velocidade: a derivada deixaria de representar o movimento. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Validity", meta = (ClampMin = "0", Units = "s"))
	float MaxValidDeltaTime = 0.1f;

	/** Velocidade da sola acima da qual o par de frames é tratado como descontinuidade, não como movimento. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Validity", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float MaxPlausibleFootSpeed = 3000.0f;

	/** Amostras descartadas após inicialização, teleporte ou descontinuidade. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Validity", meta = (ClampMin = "0"))
	int32 WarmupSamples = 2;
};

/**
 * Entrada de um pé em um frame, já com a pose final (após IK). Todos os vetores em espaço de mundo, cm.
 * Os pontos da sola permitem distinguir rolamento/pivô natural (algum ponto parado) de deslizamento (nenhum ponto parado).
 */
struct FHMFootInput
{
	static constexpr int32 MaxSolePoints = 4;

	/** Calcanhar, ball (articulação metatarsal), ponta. Índice 1 deve ser sempre o ball. */
	TArray<FVector, TInlineAllocator<MaxSolePoints>> SolePoints;

	/** Distância com sinal de cada ponto ao piso, ao longo da normal. Vazio = indisponível. */
	TArray<double, TInlineAllocator<MaxSolePoints>> SoleHeights;

	/** Posição do osso "ball", usada na métrica horizontal da auditoria. */
	FVector BallBone = FVector::ZeroVector;

	/** Normal da superfície sob o pé. */
	FVector SurfaceNormal = FVector::UpVector;

	/** Velocidade da base móvel (plataforma) na posição do pé. */
	FVector BaseVelocity = FVector::ZeroVector;

	/** 0 = no ar, 1 = plenamente apoiado. */
	float NormalizedContact = 0.0f;
	bool bHasContactCurve = false;
};

/** Contexto comum aos dois pés. */
struct FHMFootFrameContext
{
	/** Delta de tempo de jogo (já dilatado). */
	double DeltaTime = 0.0;
	double Time = 0.0;
	/** O personagem está sobre o chão segundo o movimento. */
	bool bGrounded = false;
	/** Modo de movimento, agachamento etc. Mudança encerra o apoio. */
	int32 MovementStateKey = 0;
	/** Teleporte, inicialização ou frame sem avaliação da animação. */
	bool bDiscontinuity = false;
};

/** Resultado instantâneo. Só é significativo quando bValid. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMFootSlideSample
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	bool bInContact = false;

	/** Há velocidade calculada entre dois frames consecutivos e contínuos, ambos em contato. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	bool bValid = false;

	/** Há uma fase de apoio aberta. Só então StancePath, StanceDrift e StanceTime têm significado. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	bool bHasStance = false;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	EHMContactSource ContactSource = EHMContactSource::Unavailable;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	EHMFootSlideState State = EHMFootSlideState::Unavailable;

	/** Menor velocidade tangencial entre os pontos de sola em contato: zero se o pé apenas rola ou gira. cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double SlideSpeed = 0.0;

	/** Velocidade horizontal do osso ball, mesma definição da auditoria. cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double AuditHorizontalSpeed = 0.0;

	/** A métrica da auditoria é válida neste par de frames (limiar único de 0,9 nos dois frames). */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	bool bAuditValid = false;

	/** Deslocamento acumulado nesta fase de apoio. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double StancePath = 0.0;

	/** Distância tangencial líquida desde o início do apoio. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double StanceDrift = 0.0;

	/** Duração do apoio atual. s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double StanceTime = 0.0;

	/** Menor altura da sola em relação ao piso. Negativo = penetração. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double SoleHeight = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	bool bHasSoleHeight = false;
};

/** Uma fase de apoio concluída. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMFootStance
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double StartTime = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double Duration = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double Path = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double NetDrift = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double MaxDrift = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double MaxSpeed = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	int32 NumSamples = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	EHMStanceEndReason EndReason = EHMStanceEndReason::ContactReleased;
};

/** Estatística de um pé em uma sessão. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMFootSlideSummary
{
	GENERATED_BODY()

	/** Métrica principal: menor velocidade tangencial da sola. cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FHMDistribution SlideSpeed;

	/** Métrica da auditoria (ball, horizontal, percentil por índice). cm/s. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FHMDistribution AuditHorizontalSpeed;

	/** Deslocamento por fase de apoio. cm. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FHMDistribution StancePath;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	FHMDistribution StanceDuration;

	/** Porcentagem do tempo de contato válido acima do limite moderado e do elevado. */
	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double PercentTimeAboveModerate = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double PercentTimeAboveSevere = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	double ValidContactTime = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	int32 NumStances = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	int32 NumDiscontinuities = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HumanMotion|Foot")
	EHMContactSource ContactSource = EHMContactSource::Unavailable;
};

/**
 * Analisador de um pé. C++ puro, sem dependência de mundo ou de UObject, para ser testável isoladamente.
 *
 * Definição de deslizamento: durante o apoio, um pé que rola (calcanhar -> ponta) ou gira sobre a planta sempre tem
 * ao menos um ponto da sola instantaneamente parado em relação ao piso. O deslizamento é, portanto, a MENOR velocidade
 * tangencial entre os pontos da sola que estão em contato. Só é maior que zero quando nenhum ponto está parado.
 *
 * O contato vem da curva autorada, nunca da velocidade medida: usar a velocidade como critério excluiria exatamente
 * os frames com deslizamento.
 */
class HUMANMOTION_API FHMFootSlideAnalyzer
{
public:
	explicit FHMFootSlideAnalyzer(const FHMFootSlideSettings& InSettings = FHMFootSlideSettings());

	void SetSettings(const FHMFootSlideSettings& InSettings) { Settings = InSettings; }
	const FHMFootSlideSettings& GetSettings() const { return Settings; }

	/** Esquece tudo, inclusive as estatísticas. */
	void Reset();

	/** Processa um frame e devolve o resultado instantâneo. */
	FHMFootSlideSample Update(const FHMFootInput& Input, const FHMFootFrameContext& Context);

	/** Encerra o apoio em andamento. Chamar ao fim da sessão. */
	void Finish();

	FHMFootSlideSummary Summarize() const;
	const TArray<FHMFootStance>& GetStances() const { return Stances; }

	EHMFootSlideState Classify(double SlideSpeed) const;

	/** Desativar em uso contínuo (HUD) evita crescimento de memória fora de uma sessão. */
	void SetAccumulate(bool bInAccumulate) { bAccumulate = bInAccumulate; }

private:
	void EndStance(EHMStanceEndReason Reason);
	bool ResolveContact(const FHMFootInput& Input, bool bGrounded, EHMContactSource& OutSource) const;

	FHMFootSlideSettings Settings;

	FHMFootInput Previous;
	FHMFootFrameContext PreviousContext;
	bool bHasPrevious = false;
	bool bPreviousContact = false;
	int32 WarmupRemaining = 0;

	bool bStanceActive = false;
	FHMFootStance Stance;
	FVector StanceDriftVector = FVector::ZeroVector;
	double LastTime = 0.0;

	bool bAccumulate = true;
	TArray<double> SlideSpeeds;
	TArray<double> AuditSpeeds;
	TArray<FHMFootStance> Stances;
	double TimeAboveModerate = 0.0;
	double TimeAboveSevere = 0.0;
	double ValidTime = 0.0;
	int32 Discontinuities = 0;
	/** O quadro anterior já fazia parte de uma interrupção. */
	bool bInDiscontinuity = false;
	EHMContactSource LastSource = EHMContactSource::Unavailable;
};
