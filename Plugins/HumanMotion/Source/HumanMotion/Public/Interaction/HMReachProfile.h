// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Interaction/HMReachTypes.h"
#include "HMReachProfile.generated.h"

/** Até onde o corpo vai, e quanto cada parte participa. Independe do tamanho do personagem: distâncias relativas ao braço. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMReachLimits
{
	GENERATED_BODY()

	/** Extensão do braço, em fração dele, até a qual o tronco não precisa ajudar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0.4", ClampMax = "0.95"))
	float ComfortableExtension = 0.80f;

	/** Extensão máxima. O que falta até 1 afasta o cotovelo da singularidade; acima de 0,955 o nó de pose já freia o braço antes do alvo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0.7", ClampMax = "0.95"))
	float MaxExtension = 0.95f;

	/** Mais perto do ombro que isto, o cotovelo dobraria além do que a anatomia permite. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0.1", ClampMax = "0.7"))
	float MinExtension = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0", ClampMax = "30", Units = "deg"))
	float MaxClavicle = 14.0f;

	/** Punho dobrado para o lado da palma, para o do dorso e para os lados. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MaxWristFlexion = 65.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MaxWristExtension = 70.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0", ClampMax = "50", Units = "deg"))
	float MaxWristDeviation = 28.0f;

	/** Quanto a mão pode passar da linha média do corpo para o outro lado, em fração do braço. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arm", meta = (ClampMin = "0", ClampMax = "1"))
	float MaxCrossing = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trunk", meta = (ClampMin = "0", ClampMax = "70", Units = "deg"))
	float MaxTwist = 42.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trunk", meta = (ClampMin = "0", ClampMax = "85", Units = "deg"))
	float MaxForwardLean = 62.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trunk", meta = (ClampMin = "0", ClampMax = "20", Units = "deg"))
	float MaxBackwardLean = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trunk", meta = (ClampMin = "0", ClampMax = "30", Units = "deg"))
	float MaxSideLean = 14.0f;

	/** Quanto a pelve desce dobrando os joelhos, em fração da perna. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trunk", meta = (ClampMin = "0", ClampMax = "0.6"))
	float MaxPelvisDrop = 0.56f;

	/** Deslocamento horizontal da pelve com os pés no lugar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trunk", meta = (ClampMin = "0", ClampMax = "30", Units = "cm"))
	float MaxPelvisShift = 14.0f;

	/** Folga mínima entre o centro de massa e a borda da base de apoio. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Balance", meta = (ClampMin = "-5", ClampMax = "10", Units = "cm"))
	float MinBalanceMargin = 1.5f;

	/** Participação de cada região além do mínimo necessário. 1 = natural de quem não tem pressa. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Influence", meta = (ClampMin = "0", ClampMax = "1"))
	float TrunkInfluence = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Influence", meta = (ClampMin = "0", ClampMax = "1"))
	float PelvisInfluence = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Influence", meta = (ClampMin = "0", ClampMax = "1"))
	float ClavicleInfluence = 1.0f;

	/** Quanto o peso vai para o pé do lado do alvo. cm de deslocamento lateral da pelve com o alvo distante e para o lado. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Influence", meta = (ClampMin = "0", ClampMax = "15", Units = "cm"))
	float WeightShift = 5.0f;
};

/** Ritmo da ação. As durações se adaptam à distância e ao esforço; não há espera fixa entre as partes do corpo. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMReachTiming
{
	GENERATED_BODY()

	/** Quanto o olhar e o tronco saem antes da mão. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0", ClampMax = "0.6", Units = "s"))
	float GazeLead = 0.20f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0", ClampMax = "0.5", Units = "s"))
	float TrunkLead = 0.10f;

	/** Duração do alcance: Base + PerMeter · distância da mão + PerEffort · esforço, entre Min e Max. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.1", Units = "s"))
	float ReachBase = 0.42f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0"))
	float ReachPerMeter = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0", Units = "s"))
	float ReachPerEffort = 0.40f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.1", Units = "s"))
	float MinReachTime = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.1", Units = "s"))
	float MaxReachTime = 1.5f;

	/** Instante do pico de velocidade da mão, em fração da duração. Menos de 0,5: a chegada é mais longa e precisa que a saída. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.25", ClampMax = "0.6"))
	float VelocityPeak = 0.40f;

	/** Permanência em contato quando o alvo não define a dele. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0", Units = "s"))
	float HoldTime = 0.6f;

	/** Duração do recolhimento em fração da do alcance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.2", ClampMax = "2"))
	float RetractScale = 0.9f;

	/** Quanto o tronco e o olhar demoram a mais que a mão para voltar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0", Units = "s"))
	float RecoveryTime = 0.25f;

	/** Distância da superfície, na normal, em que começa a chegada. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Path", meta = (ClampMin = "0", ClampMax = "20", Units = "cm"))
	float PreContactDistance = 6.0f;

	/** Curvatura do caminho em fração da distância. Zero seria uma reta. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Path", meta = (ClampMin = "0", ClampMax = "0.5"))
	float PathArc = 0.14f;

	/** Saída de um cancelamento comum e de um urgente (salto, queda, sprint). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cancel", meta = (ClampMin = "0.05", Units = "s"))
	float CancelTime = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cancel", meta = (ClampMin = "0.05", Units = "s"))
	float UrgentCancelTime = 0.24f;
};

/** Contato com a superfície e alvos que se movem. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMContactSettings
{
	GENERATED_BODY()

	/** Erro da palma até o qual o contato vale. Um ponto pode trazer o próprio valor, que o substitui. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Contact", meta = (ClampMin = "0.1", Units = "cm"))
	float Tolerance = 2.0f;

	/** Folga entre a pele e a superfície, para a malha não atravessá-la. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Contact", meta = (ClampMin = "0", ClampMax = "3", Units = "cm"))
	float SurfaceMargin = 0.3f;

	/** Tempo fora da tolerância antes de o contato ser dado como perdido. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Contact", meta = (ClampMin = "0", Units = "s"))
	float LostContactTime = 0.25f;

	/** Velocidade de um alvo acima da qual ele não é acompanhado. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moving", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float MaxTargetSpeed = 75.0f;

	/** Rapidez com que a mão corrige o alvo que saiu do lugar. rad/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moving", meta = (ClampMin = "1", ClampMax = "60"))
	float FollowFrequency = 16.0f;
};

/** Atenção: para onde a cabeça se volta durante a ação. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMGazeSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaze", meta = (ClampMin = "0", ClampMax = "1"))
	float Weight = 0.85f;

	/** Limites em relação ao tórax. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaze", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MaxYaw = 62.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaze", meta = (ClampMin = "0", ClampMax = "80", Units = "deg"))
	float MaxPitchUp = 38.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaze", meta = (ClampMin = "0", ClampMax = "80", Units = "deg"))
	float MaxPitchDown = 48.0f;

	/** graus/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaze", meta = (ClampMin = "10"))
	float MaxSpeed = 240.0f;

	/** Rapidez da mola da cabeça. rad/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaze", meta = (ClampMin = "1", ClampMax = "40"))
	float Frequency = 9.0f;
};

/** Escolha de alvo. Cada nota vai de 0 a 1; os pesos dizem quanto cada uma conta e não precisam somar 1. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMTargetScoring
{
	GENERATED_BODY()

	/** Raio da percepção em volta do personagem. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "50", Units = "cm"))
	float Radius = 350.0f;

	/** Desvio máximo entre a câmera e o alvo sem pedido explícito. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "5", ClampMax = "180", Units = "deg"))
	float MaxCameraAngle = 55.0f;

	/**
	 * Escolhe só pelo centro da tela. Desligado, conta também o desvio visto do corpo, o que evita o vizinho quando a câmera fica longe; de
	 * perto, porém, quem centra uma gaveta na tela não consegue escolhê-la, porque o ombro da câmera desloca as duas miras.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range")
	bool bAimByScreen = false;

	/** Desvio máximo entre a frente do corpo e o alvo, quando a câmera também não olha para ele. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Range", meta = (ClampMin = "5", ClampMax = "180", Units = "deg"))
	float MaxBodyAngle = 110.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weights", meta = (ClampMin = "0"))
	float Camera = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weights", meta = (ClampMin = "0"))
	float Body = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weights", meta = (ClampMin = "0"))
	float Distance = 1.5f;

	/** Menos esforço para alcançar vale mais. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weights", meta = (ClampMin = "0"))
	float Reach = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weights", meta = (ClampMin = "0"))
	float Priority = 1.5f;

	/** Vantagem do alvo atual sobre os outros: impede a troca constante entre vizinhos. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hysteresis", meta = (ClampMin = "0", ClampMax = "0.5"))
	float SwitchMargin = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hysteresis", meta = (ClampMin = "0", Units = "s"))
	float MinSelectionTime = 0.25f;

	/** Consultas ao mundo por atualização. O que não couber fica para a seguinte. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "1", ClampMax = "32"))
	int32 MaxQueries = 4;

	/** Atualizações por segundo sem alvo por perto, com alvo por perto e durante uma interação. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "1", ClampMax = "60"))
	float IdleRate = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "1", ClampMax = "60"))
	float NearRate = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "1", ClampMax = "60"))
	float ActiveRate = 20.0f;

	/** Validade de um resultado de visibilidade. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "0", Units = "s"))
	float VisibilityLifetime = 0.35f;
};

/** Onde ficar para alcançar, e quanto o sistema pode mover o personagem. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMApproachSettings
{
	GENERATED_BODY()

	/** Maior correção no modo Assisted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0", Units = "cm"))
	float AssistedDistance = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float AssistedTurn = 75.0f;

	/** Maior aproximação no modo Automatic. Não há navegação: o caminho é uma reta livre. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0", Units = "cm"))
	float AutomaticDistance = 320.0f;

	/** Abaixo disto o corpo absorve a diferença, sem dar um passo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0", ClampMax = "20", Units = "cm"))
	float PosturalDistance = 7.0f;

	/** Parado, o corpo só dá passos para virar a partir disto; abaixo, o giro que falta é do tronco. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "10", ClampMax = "60", Units = "deg"))
	float MinBodyTurn = 25.0f;

	/** Até aqui conta como um ou dois passos (RequiresStep); além, como aproximação. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "10", Units = "cm"))
	float StepDistance = 60.0f;

	/** Esforço que a posição escolhida procura: 0 = colado ao alvo, 1 = no limite. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0", ClampMax = "1"))
	float PreferredEffort = 0.22f;

	/** Folga entre a cápsula e a geometria na posição escolhida. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0", Units = "cm"))
	float BodyClearance = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "10", Units = "CentimetersPerSecond"))
	float MaxSpeed = 165.0f;

	/** Entrada do jogador que cancela a aproximação. Deflexão, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0", ClampMax = "1"))
	float CancelInput = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach", meta = (ClampMin = "0.5", Units = "s"))
	float Timeout = 6.0f;

	/** Posições avaliadas por pedido, e quantas delas são conferidas no mundo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "4", ClampMax = "128"))
	int32 MaxCandidates = 48;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Budget", meta = (ClampMin = "1", ClampMax = "32"))
	int32 MaxValidated = 10;
};

/** Volumes com que o braço é conferido contra a geometria. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMClearanceSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clearance", meta = (ClampMin = "0.5", Units = "cm"))
	float HandRadius = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clearance", meta = (ClampMin = "0.5", Units = "cm"))
	float ForearmRadius = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clearance", meta = (ClampMin = "0.5", Units = "cm"))
	float UpperArmRadius = 5.0f;

	/** Do centro da cabeça à pele. Zero = não conferir se ela bate em algo ao se inclinar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clearance", meta = (ClampMin = "0", Units = "cm"))
	float HeadRadius = 11.0f;

	/** Amostras do caminho da mão, contando as duas pontas. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clearance", meta = (ClampMin = "3", ClampMax = "16"))
	int32 PathSamples = 7;

	/** Caminhos alternativos tentados, além do natural. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clearance", meta = (ClampMin = "0", ClampMax = "6"))
	int32 MaxDetours = 6;

	/** Conferências por segundo durante o alcance, para obstáculos que aparecem no meio dele. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clearance", meta = (ClampMin = "0", ClampMax = "60"))
	float RecheckRate = 12.0f;
};

/** Estilo completo das interações. Trocar de perfil muda o ritmo e a participação do corpo, não as regras. */
UCLASS(BlueprintType)
class HUMANMOTION_API UHMReachProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	FName ProfileName = TEXT("Reach");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	FText Description;

	/** Mão usada quando o alvo serve às duas igualmente. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	EHMHand DominantHand = EHMHand::Right;

	/** Quanto a mão dominante é preferida, na mesma escala do esforço (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ClampMin = "0", ClampMax = "0.5"))
	float DominantBias = 0.06f;

	/** Prioridade dos pedidos ao controle corporal. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	int32 BodyPriority = 20;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	FHMReachLimits Limits;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	FHMReachTiming Timing;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	FHMContactSettings Contact;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	FHMGazeSettings Gaze;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Selection")
	FHMTargetScoring Scoring;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Approach")
	FHMApproachSettings Approach;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Obstacles")
	FHMClearanceSettings Clearance;
};
