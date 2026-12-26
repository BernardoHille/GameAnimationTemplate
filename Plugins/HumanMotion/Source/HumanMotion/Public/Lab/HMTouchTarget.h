// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/HMReachTypes.h"
#include "HMTouchTarget.generated.h"

class UHMInteractionTargetComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** Contas do vai e vem, em função do tempo: o lugar não depende de quantos quadros houve até ele. */
namespace HumanMotion::Lab
{
	/**
	 * De 0 a Length e de volta, a Speed constante. Nas pontas a velocidade cai a zero e volta em rampas de RampTime, sem salto de
	 * aceleração. Um percurso curto demais para as rampas pedidas usa rampas menores, e chega a Speed só no meio.
	 */
	HUMANMOTION_API double GetShuttlePosition(double Time, double Length, double Speed, double RampTime);

	/** Rapidez nesse instante, sem sinal. Zero nas pontas. */
	HUMANMOTION_API double GetShuttleSpeed(double Time, double Length, double Speed, double RampTime);

	/** Duração de uma ida. A volta dura o mesmo. */
	HUMANMOTION_API double GetShuttleTravelTime(double Length, double Speed, double RampTime);

	/** O instante do ciclo em que o vai e vem passa por Position. */
	HUMANMOTION_API double FindShuttleTime(double Position, bool bReturning, double Length, double Speed, double RampTime);

	/** Avança um relógio cujo ritmo vai até TargetRate a Slope por segundo (zero = na hora) e devolve o tempo que passou nele. */
	HUMANMOTION_API double AdvanceClock(double& Rate, double TargetRate, double Slope, double DeltaTime);
}

UENUM(BlueprintType)
enum class EHMTouchState : uint8
{
	Idle,
	Selected,
	Touched
};

UENUM(BlueprintType)
enum class EHMTouchMotion : uint8
{
	None,
	Line,
	Circle
};

/** O que o alvo faz quando alguém começa a usá-lo. É assim que o jogador vê um cancelamento que não partiu dele. */
UENUM(BlueprintType)
enum class EHMTouchSurprise : uint8
{
	None,
	Vanish,
	Flee
};

/**
 * Objeto de teste do laboratório: algo para tocar, com uma luz que diz o que o sistema acha dele. Pode se mover, sumir e fugir.
 * A base fica na origem do ator e +Z sai da superfície em que ele está apoiado: mesa e parede só diferem na rotação.
 */
UCLASS()
class HUMANMOTION_API AHMTouchTarget : public AActor
{
	GENERATED_BODY()

public:
	AHMTouchTarget();

	/** Único no mapa. Ex.: Touch_A_30. O rótulo do ator só existe no editor; este vale também no jogo empacotado. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab")
	FName TargetId;

	/** nullptr se não existir, ou se já foi destruído. */
	static AHMTouchTarget* Find(const UWorld* World, FName TargetId);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Aro em volta da base. Sem malha, só o objeto muda de cor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab")
	TObjectPtr<UStaticMeshComponent> Light;

	/** Os pontos tocáveis são dele, no referencial do ator. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HumanMotion|Lab")
	TObjectPtr<UHMInteractionTargetComponent> Target;

	// --- Estado ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Light")
	FLinearColor SelectedColor = FLinearColor(0.90f, 0.42f, 0.05f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Light")
	FLinearColor TouchedColor = FLinearColor(0.06f, 0.62f, 0.22f);

	/** Depois do toque, a cor dele se apaga ao longo deste tempo: quanto resta dela é há quanto tempo foi. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Light", meta = (ClampMin = "0", Units = "s"))
	float TouchFadeTime = 2.5f;

	/** Chamado por quem escolhe o alvo. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void SetSelected(bool bNewSelected);

	/** Touched enquanto a mão está nele. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	EHMTouchState GetState() const;

	/** Desde o fim do último toque, em tempo de jogo. Zero durante o contato; negativo se nunca foi tocado. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	float GetSecondsSinceTouch() const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	int32 GetNumTouches() const { return NumTouches; }

	// --- Movimento ---

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Motion")
	EHMTouchMotion Motion = EHMTouchMotion::None;

	/** No referencial do ator. Na reta, a direção do percurso, com o ator no meio dele; no círculo, do centro ao ator. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Motion")
	FVector MotionAxis = FVector::YAxisVector;

	/** Comprimento da reta ou raio do círculo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Motion", meta = (ClampMin = "1", Units = "cm"))
	float MotionSize = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Motion", meta = (ClampMin = "0.1", Units = "CentimetersPerSecond"))
	float MotionSpeed = 15.0f;

	/** Duração da freada em cada ponta, e da partida e da parada por SetMotionEnabled. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Motion", meta = (ClampMin = "0", Units = "s"))
	float MotionRampTime = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Motion")
	bool bMoveOnBeginPlay = false;

	/** Parte e para com suavidade, de onde estiver. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void SetMotionEnabled(bool bNewEnabled);

	/** Muda a velocidade no meio do percurso, sem tirar o alvo do lugar nem lhe dar um tranco. Valores não positivos são ignorados. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void SetMotionSpeed(float NewSpeed);

	// --- Imprevistos ---

	/** Dispara SurpriseDelay depois de um personagem reservar o alvo. Os testes podem chamar Vanish e Flee na hora que quiserem. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Surprise")
	EHMTouchSurprise Surprise = EHMTouchSurprise::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Surprise", meta = (ClampMin = "0", Units = "s"))
	float SurpriseDelay = 0.7f;

	/** Volta sozinho depois deste tempo, se ninguém o estiver usando. Zero = não volta. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Surprise", meta = (ClampMin = "0", Units = "s"))
	float ReturnDelay = 0.0f;

	/** Para onde ele foge, no referencial do ator. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Surprise")
	FVector FleeOffset = FVector(60.0, 0.0, 0.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Surprise", meta = (ClampMin = "0.1", Units = "CentimetersPerSecond"))
	float FleeSpeed = 150.0f;

	/** Some do mundo: sem imagem, sem colisão e indisponível. Com bDestroy, o ator é destruído e não volta. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void Vanish(bool bDestroy = false);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void Flee();

	/** Volta ao que era no começo do jogo: lugar, movimento, luz e disponibilidade. Não solta quem o estiver usando. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ResetTarget();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	/** Vanished e Fled: esperando para voltar. */
	enum class EPhase : uint8
	{
		Ready,
		Triggered,
		Vanished,
		Fled,
		Returning
	};

	UFUNCTION()
	void HandleTouched(FName Point, AActor* Character, EHMHand Hand);

	UFUNCTION()
	void HandleTouchEnded(FName Point, AActor* Character, EHMHand Hand);

	void SetPhase(EPhase NewPhase);
	void UpdatePhase(float DeltaSeconds);
	void SetPresent(bool bPresent);
	/** Do lugar em que foi colocado até onde deve estar agora, no referencial do ator. */
	FVector GetOffset() const;
	void UpdatePlace(ETeleportType Teleport);
	void UpdateLight();
	void UpdateTickEnabled();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MeshMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LightMaterial;

	/** Cores de quando nada acontece: as do material de cada um. */
	FLinearColor MeshColor = FLinearColor::White;
	FLinearColor LightColor = FLinearColor::White;

	/** Onde foi colocado no mapa. */
	FTransform Rest = FTransform::Identity;

	/** Tempo do percurso, que anda ao ritmo de ClockRate: zero parado, 1 em movimento. */
	double MotionTime = 0.0;
	double ClockRate = 0.0;
	double ClockSlope = 0.0;
	bool bMotionEnabled = false;

	EPhase Phase = EPhase::Ready;
	double PhaseTime = 0.0;

	/** Fim do último toque, em tempo de jogo. */
	double LastTouchTime = 0.0;
	int32 NumTouches = 0;
	int32 NumContacts = 0;
	bool bSelected = false;
};
