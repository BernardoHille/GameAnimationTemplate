// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "HMDebugDrawComponent.generated.h"

class UHMCharacterTelemetryComponent;

UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EHMDebugDrawFlags : uint8
{
	None = 0 UMETA(Hidden),
	/** Velocidade (azul), direção desejada (branco) e frente do corpo (violeta), a partir da base da cápsula. */
	Directions = 1 << 0,
	/** Trajetória prevista pelo Motion Matching, quando disponível. */
	PredictedTrajectory = 1 << 1,
	/** Caminho realmente percorrido. */
	ActualTrajectory = 1 << 2,
	Capsule = 1 << 3,
	/** Pelve e mãos. */
	Body = 1 << 4,
	/** Pontos da sola coloridos pelo deslizamento e normais do piso. */
	Feet = 1 << 5,
	/** Rastro do deslocamento de cada pé durante o apoio. */
	FootHistory = 1 << 6,
};
ENUM_CLASS_FLAGS(EHMDebugDrawFlags);

/**
 * Desenha a última amostra da telemetria do mesmo ator. Não mede nada por conta própria e não toca no personagem.
 * Desligado, não tem tick nem delegate.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Debug Draw"))
class HUMANMOTION_API UHMDebugDrawComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMDebugDrawComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Debug", meta = (Bitmask, BitmaskEnum = "/Script/HumanMotion.EHMDebugDrawFlags"))
	int32 DrawFlags = 0x7F;

	/** Duração do rastro, em segundos. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Debug", meta = (ClampMin = "0", Units = "s"))
	float HistorySeconds = 4.0f;

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Debug")
	void SetDrawEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Debug")
	bool IsDrawEnabled() const { return bDrawEnabled; }

	/** Fonte de dados. Se não definida, usa o componente de telemetria do dono. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Debug")
	void SetTelemetry(UHMCharacterTelemetryComponent* InTelemetry);

	/** Cinza = sem contato/indisponível, verde = estável, amarelo = moderado, vermelho = elevado. */
	static FColor GetSlideColor(EHMFootSlideState State);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FTrailPoint
	{
		FVector Actor;
		FVector LeftBall;
		FVector RightBall;
		EHMFootSlideState LeftState;
		EHMFootSlideState RightState;
		bool bLeftContact;
		bool bRightContact;
		bool bBreak;
		double Time;
	};

	/** Onde o ball estava quando o apoio atual começou. */
	struct FStanceMark
	{
		FVector Start = FVector::ZeroVector;
		bool bActive = false;
		void Update(const FHMFootFrame& Foot);
	};

	void Bind();
	void Unbind();
	void HandleSample(const FHMFrameSample& Sample);
	/**
	 * Desenha aqui, e não em HandleSample: com SampleInterval > 0 ou o jogo pausado há quadros sem amostra, e as
	 * primitivas de um quadro piscariam ou sumiriam.
	 */
	void HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void PushTrailPoint(FTrailPoint Point);
	FTrailPoint& TrailAt(int32 Index) { return Trail[(TrailStart + Index) % Trail.Num()]; }
	const FTrailPoint& TrailAt(int32 Index) const { return Trail[(TrailStart + Index) % Trail.Num()]; }
	void DrawSample(const UWorld& World, const FHMFrameSample& Sample) const;
	void DrawTrail(const UWorld& World, bool bActorPath, bool bFootPaths) const;
	void DrawFoot(const UWorld& World, const FHMFootFrame& Foot, const FStanceMark& Stance) const;

	UPROPERTY(EditAnywhere, Category = "HumanMotion|Debug", meta = (AllowPrivateAccess = "true"))
	bool bDrawEnabled = false;

	TWeakObjectPtr<UHMCharacterTelemetryComponent> Telemetry;
	FDelegateHandle SampleHandle;
	FDelegateHandle TickEndHandle;

	/** Buffer circular de tamanho fixo; TrailStart é o ponto mais antigo. */
	TArray<FTrailPoint> Trail;
	int32 TrailStart = 0;
	int32 TrailCount = 0;
	bool bTrailBroken = true;
	/** Soma dos deltas das amostras: tempo de jogo, já dilatado, que não reinicia com a sessão. */
	double TrailTime = 0.0;

	FStanceMark LeftStance;
	FStanceMark RightStance;
};
