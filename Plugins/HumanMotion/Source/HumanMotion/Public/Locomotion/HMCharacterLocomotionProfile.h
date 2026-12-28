// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Animation/HMMotionMatchingLibrary.h"
#include "Engine/DataAsset.h"
#include "Locomotion/HMLocomotionTypes.h"
#include "HMCharacterLocomotionProfile.generated.h"

class UAnimSequenceBase;
class UHMMotionSet;
class UPoseSearchDatabase;

/** Física de uma marcha. A velocidade lateral e para trás mantém a proporção que o personagem original usa. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMGaitSettings
{
	GENERATED_BODY()

	/** Velocidade para a frente com entrada total. Deve coincidir com a velocidade nativa das animações do conjunto. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float Speed = 500.0f;

	/** Menor velocidade que as animações desta marcha acompanham. Limite inferior da entrada analógica. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float MinSpeed = 425.0f;

	/** Aceleração ao sair do repouso. cm/s². */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "1"))
	float Acceleration = 800.0f;

	/** Aceleração ao chegar à velocidade da marcha: ninguém acelera igual no começo e no fim. cm/s². */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "1"))
	float AccelerationAtSpeed = 800.0f;

	/** Frenagem sem entrada, a partir da velocidade desta marcha. Entre duas marchas o valor é interpolado pela velocidade. cm/s². */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "1"))
	float BrakingDeceleration = 2000.0f;

	/** Frenagem com entrada, quando a velocidade está acima da desejada (passar de corrida para caminhada). cm/s². */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "1"))
	float SlowdownDeceleration = 500.0f;

	/** Limite da aceleração lateral que as pernas produzem nas curvas. Zero = sem limite, só o atrito. cm/s². */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0"))
	float TurnAcceleration = 0.0f;

	/**
	 * Virada em ângulo fechado: quem corre freia, firma o pé e retoma noutra direção. A velocidade vai em linha reta da atual para a
	 * pedida, perdendo a primeira e ganhando a segunda nestes ritmos, que devem ser os das animações de virada e de inversão do
	 * conjunto. PivotDeceleration zero = sem fase própria, só o atrito. cm/s².
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0"))
	float PivotDeceleration = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "1"))
	float PivotAcceleration = 800.0f;

	/**
	 * Quanto a virada de 135° se aproxima da parada antes de retomar. 0 = velocidade em linha reta, que nesse ângulo só cai a 0,38 da
	 * inicial; 1 = para por completo. Age aos poucos a partir de 80°. Há animações que quase param: sem isto, a cápsula passa delas e
	 * arrasta o pé de apoio.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0", ClampMax = "1"))
	float PivotDepth = 0.0f;

	/** Atrito de chão do CharacterMovement: a rapidez com que a velocidade se alinha à entrada. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0"))
	float GroundFriction = 5.0f;

	/**
	 * Fração da velocidade mantida de lado e de costas, quando o corpo segue a câmera. Deve acompanhar as animações do conjunto:
	 * nem todo estilo anda mais devagar nessas direções. Zero = a proporção que o personagem já usa.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0", ClampMax = "1"))
	float LateralSpeedScale = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait", meta = (ClampMin = "0", ClampMax = "1"))
	float BackwardSpeedScale = 0.0f;
};

/** Leitura da alavanca. Não atrasa a entrada: só decide marcha e velocidade a partir da deflexão. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMAnalogSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Analog")
	bool bEnabled = false;

	/** Abaixo disto a deflexão é ruído. Soma-se à zona morta das Input Actions, então deve ser pequena. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Analog", meta = (ClampMin = "0", ClampMax = "0.5"))
	float DeadZone = 0.05f;

	/** Deflexão que já vale como total. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Analog", meta = (ClampMin = "0.5", ClampMax = "1"))
	float Saturation = 0.95f;

	/** Curva de resposta: maior que 1 dá mais precisão nas velocidades baixas. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Analog", meta = (ClampMin = "0.25", ClampMax = "4"))
	float Exponent = 1.4f;

	/** Resposta (já curvada) em que a caminhada vira corrida, e em que a corrida volta a ser caminhada. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Analog", meta = (ClampMin = "0", ClampMax = "1"))
	float RunEnter = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Analog", meta = (ClampMin = "0", ClampMax = "1"))
	float RunExit = 0.55f;

	/** Tempo abaixo de RunExit antes de voltar a caminhar. Só vale para descer de marcha; subir e parar são imediatos. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Analog", meta = (ClampMin = "0", Units = "s"))
	float DownshiftDelay = 0.15f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBrakingSettings
{
	GENERATED_BODY()

	/** Ajusta a frenagem à distância que falta na animação de parada escolhida, para o corpo parar onde os pés param. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Braking")
	bool bMatchStopAnimation = false;

	/** Quanto a frenagem média do ajuste pode se afastar da frenagem da marcha. O pico chega ao dobro de MaxMatchScale. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Braking", meta = (ClampMin = "0.2", ClampMax = "1"))
	float MinMatchScale = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Braking", meta = (ClampMin = "1", ClampMax = "4"))
	float MaxMatchScale = 1.6f;

	/**
	 * Se a entrada é solta a menos que isto do apoio de um pé, a parada só começa com ele no chão, e até lá o corpo mantém a
	 * velocidade. Sem isso a busca escolhe uma parada curta demais, já perto do fim, e o pé que pousa é arrastado.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Braking", meta = (ClampMin = "0", ClampMax = "0.15", Units = "s"))
	float StepWait = 0.0f;

	/**
	 * Entre a caminhada e a corrida, a animação só troca depois que o pé que acabou de pousar, ou que pousa dentro de StepWait, passa
	 * este tempo no chão. A velocidade muda na hora. Sem isso, a animação que sai leva o pé apoiado para a frente durante a mistura.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Braking", meta = (ClampMin = "0", ClampMax = "0.2", Units = "s"))
	float GaitStepSettle = 0.0f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMTurnSettings
{
	GENERATED_BODY()

	/** Ângulo entre entrada e velocidade a partir do qual o corpo precisa frear para virar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Turning", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float SharpAngleStart = 50.0f;

	/** Faz a trajetória prevista acompanhar a curva em vez de sair pela tangente. 0 = original, 1 = giro medido inteiro. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Turning", meta = (ClampMin = "0", ClampMax = "1"))
	float TrajectoryCurvature = 0.0f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMStairSettings
{
	GENERATED_BODY()

	/** Fração da velocidade mantida ao subir e ao descer degraus. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stairs", meta = (ClampMin = "0.3", ClampMax = "1"))
	float UpSpeedScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stairs", meta = (ClampMin = "0.3", ClampMax = "1"))
	float DownSpeedScale = 1.0f;
};

/** Inclinação do corpo pela aceleração. atan(a / g) é o ângulo físico; os arcos autorados usam de 2 a 8 graus. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMLeanSettings
{
	GENERATED_BODY()

	/** Fração do ângulo físico nas curvas. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "1"))
	float LateralScale = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "20", Units = "deg"))
	float MaxLateral = 7.0f;

	/** Fração do ângulo físico ao acelerar e ao frear. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "1"))
	float LongitudinalScale = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "20", Units = "deg"))
	float MaxForward = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "20", Units = "deg"))
	float MaxBackward = 5.0f;

	/** Rapidez da resposta: frequência da mola crítica. rad/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "1", ClampMax = "40"))
	float Frequency = 9.0f;

	/** Parte da inclinação feita pela pelve, com os pés no lugar; o resto se distribui pela coluna. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "1"))
	float PelvisShare = 0.35f;

	/** Deslocamento da pelve para dentro da curva por grau de inclinação. cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "2"))
	float PelvisShiftPerDegree = 0.35f;
};

/** Limite para o tronco dobrado demais das animações rápidas. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMPostureSettings
{
	GENERATED_BODY()

	/** Inclinação do tronco para a frente (pelve ao pescoço) a partir da qual a correção age, parado e na corrida rápida. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float ComfortPitchSlow = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float ComfortPitchFast = 90.0f;

	/** Velocidade em que ComfortPitchFast vale por inteiro. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "1", Units = "CentimetersPerSecond"))
	float FastSpeed = 600.0f;

	/** Fração do excesso removida. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0", ClampMax = "1"))
	float ExcessRemoval = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Posture", meta = (ClampMin = "0", ClampMax = "45", Units = "deg"))
	float MaxCorrection = 22.0f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMFootContactSettings
{
	GENERATED_BODY()

	/** Ergue o pé em balanço que atravessaria um degrau. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet")
	bool bObstacleClearance = false;

	/** Folga entre a sola e a quina durante o balanço. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet", meta = (ClampMin = "0", ClampMax = "15", Units = "cm"))
	float SwingClearance = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet", meta = (ClampMin = "0", ClampMax = "45", Units = "cm"))
	float MaxLift = 28.0f;

	/** Quanto a perna pode se esticar para alcançar o degrau de baixo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet", meta = (ClampMin = "0", ClampMax = "30", Units = "cm"))
	float MaxReach = 10.0f;

	/**
	 * Quanto o pé se ergue quando a trava desiste e a animação o leva embora ainda apoiado: vira um passo curto, em vez de raspar no chão.
	 * Zero = não erguer.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet", meta = (ClampMin = "0", ClampMax = "12", Units = "cm"))
	float StepOutLift = 0.0f;

	/** Frequência das molas ao subir e ao descer o pé. rad/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet", meta = (ClampMin = "1", ClampMax = "80"))
	float RaiseFrequency = 32.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet", meta = (ClampMin = "1", ClampMax = "80"))
	float LowerFrequency = 14.0f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMPelvisSettings
{
	GENERATED_BODY()

	/** Quanto a pelve pode baixar para um pé apoiado alcançar o piso. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pelvis", meta = (ClampMin = "0", ClampMax = "30", Units = "cm"))
	float MaxDrop = 0.0f;

	/** Frequência da mola da pelve. rad/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pelvis", meta = (ClampMin = "1", ClampMax = "60"))
	float Frequency = 16.0f;

	/** Transferência de peso: deslocamento lateral para o pé apoiado, andando. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pelvis", meta = (ClampMin = "0", ClampMax = "5", Units = "cm"))
	float WeightShift = 0.0f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMSecondaryMotionSettings
{
	GENERATED_BODY()

	/** Giro extra do quadril acompanhando a passada, e do tórax no sentido contrário. Amplitude em graus. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "0", ClampMax = "10", Units = "deg"))
	float HipYaw = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "0", ClampMax = "10", Units = "deg"))
	float ThoraxYaw = 0.0f;

	/** A cabeça olha para onde a entrada pede antes de o corpo virar. Fração do ângulo e limite. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadLead = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "0", ClampMax = "60", Units = "deg"))
	float MaxHeadLead = 28.0f;

	/** Quanto o tórax acompanha a cabeça na antecipação. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "0", ClampMax = "1"))
	float ChestLeadShare = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "1", ClampMax = "40"))
	float LeadFrequency = 8.0f;

	/** Fração da oscilação da cabeça (arfagem e rolagem) removida, para o olhar ficar estável. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadStabilization = 0.0f;

	/** Atraso dos ombros na inclinação: frequência própria, menor que a do tronco. rad/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "1", ClampMax = "40"))
	float ShoulderFrequency = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Secondary", meta = (ClampMin = "0", ClampMax = "1"))
	float ShoulderLag = 0.0f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBreathingSettings
{
	GENERATED_BODY()

	/** Intensidade geral. Zero desliga. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "0", ClampMax = "2"))
	float Intensity = 0.0f;

	/** Duração do ciclo em repouso e no esforço máximo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "0.8", Units = "s"))
	float RestPeriod = 3.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "0.8", Units = "s"))
	float EffortPeriod = 1.5f;

	/** Abertura do tórax em repouso e no esforço máximo. As animações de repouso já respiram: somar pouco. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "0", ClampMax = "10", Units = "deg"))
	float RestAngle = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "0", ClampMax = "10", Units = "deg"))
	float EffortAngle = 3.2f;

	/** Elevação das clavículas em relação à abertura do tórax. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "0", ClampMax = "2"))
	float ClavicleShare = 0.8f;

	/** Tempo de corrida rápida até quase o esforço máximo, e de descanso até quase zero. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "1", Units = "s"))
	float BuildUpTime = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breathing", meta = (ClampMin = "1", Units = "s"))
	float RecoveryTime = 28.0f;
};

USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMIdleSettings
{
	GENERATED_BODY()

	/** Balanço lateral contínuo da pelve, com os pés no lugar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (ClampMin = "0", ClampMax = "4", Units = "cm"))
	float SwayAmplitude = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (ClampMin = "2", Units = "s"))
	float SwayPeriod = 7.0f;

	/** Deriva lenta da cabeça. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (ClampMin = "0", ClampMax = "10", Units = "deg"))
	float HeadDrift = 0.0f;

	/** Animações curtas que quebram o laço de repouso. Precisam começar e terminar na pose dele. Vazio = não quebrar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle")
	TArray<TObjectPtr<UAnimSequenceBase>> Breaks;

	/** Intervalo parado antes de uma quebra. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (ClampMin = "1", Units = "s"))
	float BreakMinDelay = 7.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (ClampMin = "1", Units = "s"))
	float BreakMaxDelay = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (ClampMin = "0", Units = "s"))
	float BreakBlendTime = 0.45f;

	/** Saída quando o jogador volta a se mover. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle", meta = (ClampMin = "0", Units = "s"))
	float BreakInterruptTime = 0.18f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Idle")
	FName BreakSlot = TEXT("DefaultSlot");
};

/**
 * Troca o valor de uma propriedade do Animation Blueprint enquanto o perfil está ativo. É o que permite a um perfil ajustar
 * um AnimBP que não é nosso sem copiá-lo: o valor original é guardado e devolvido.
 */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMAnimPropertyOverride
{
	GENERATED_BODY()

	/** Desligar esta funcionalidade devolve o valor original. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
	EHMLocomotionFeature Feature = EHMLocomotionFeature::FootStabilization;

	/** Struct do nó, sem o prefixo F (AnimNode_FootPlacement). Vazio = variável do próprio Animation Blueprint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
	FName NodeStruct;

	/** Caminho até a propriedade, com pontos: PelvisSettings.LinearStiffness. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
	FString Property;

	/** Valor no formato de texto das propriedades: 20.0, True, (X=1.0,Y=0.0,Z=0.0). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Override")
	FString Value;
};

/**
 * Tudo que define como um personagem se move. Trocar de perfil troca o estilo inteiro, durante o jogo.
 * Variações futuras (cansaço, ferimento, furtividade, carga) são outros perfis, não outros campos.
 */
UCLASS(BlueprintType)
class HUMANMOTION_API UHMCharacterLocomotionProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Nome curto mostrado no HUD e gravado nos relatórios. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	FName ProfileName = TEXT("Original");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (MultiLine = "true"))
	FText Description;

	/** Não altera nada: o personagem se comporta como o original. Todos os outros campos são ignorados. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	bool bPassthrough = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaits")
	FHMGaitSettings Walk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaits")
	FHMGaitSettings Run;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gaits")
	FHMGaitSettings Sprint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMAnalogSettings Analog;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMBrakingSettings Braking;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMTurnSettings Turning;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement")
	FHMStairSettings Stairs;

	/** Bancos de animação do estilo. Vazio = os que o Animation Blueprint escolheria. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UHMMotionSet> MotionSet;

	/** Bancos de virada que não estão no MotionSet nem trazem a etiqueta Pivots. Sem isto, a virada neles não seria reconhecida. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TArray<TObjectPtr<UPoseSearchDatabase>> PivotDatabases;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	FHMMotionMatchingTuning MotionMatching;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation", meta = (TitleProperty = "Property"))
	TArray<FHMAnimPropertyOverride> AnimOverrides;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FHMLeanSettings Lean;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FHMPostureSettings Posture;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FHMFootContactSettings Feet;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FHMPelvisSettings Pelvis;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FHMSecondaryMotionSettings Secondary;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FHMBreathingSettings Breathing;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	FHMIdleSettings Idle;

	const FHMGaitSettings& GetGait(EHMGait Gait) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
