// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Interaction/HMReachTypes.h"
#include "Locomotion/HMLocomotionTypes.h"
#include "HMDebugHUDWidget.generated.h"

class SDPIScaler;
class SHMDebugHUD;
class UHMCharacterTelemetryComponent;
class UHMInteractionComponent;
struct FHMFrameSample;

UENUM(BlueprintType)
enum class EHMHUDMode : uint8
{
	Hidden,
	/** FPS, velocidade, estado e deslizamento dos pés em uma faixa curta. */
	Compact,
	/** Tudo que é útil para avaliar movimento. */
	Full,
	/** Full + estado interno do Motion Matching, blending, custos e campos indisponíveis. */
	Technical,
	Count UMETA(Hidden)
};

/**
 * HUD de diagnóstico. O layout é Slate nativo, então funciona sem asset; um Widget Blueprint filho pode acrescentar
 * elementos por cima. Atualiza o texto a 10 Hz e só lê a telemetria: escondê-lo não muda nada na locomoção.
 * Em qualquer modo menos Hidden, uma linha embaixo diz o que o personagem pode fazer com o alvo da vez.
 */
UCLASS(Blueprintable)
class HUMANMOTION_API UHMDebugHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UHMDebugHUDWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|HUD")
	void SetMode(EHMHUDMode NewMode);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|HUD")
	EHMHUDMode GetMode() const { return Mode; }

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|HUD")
	void CycleMode();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|HUD")
	void SetHelpVisible(bool bVisible);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|HUD")
	bool IsHelpVisible() const { return bHelpVisible; }

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|HUD")
	void SetTelemetry(UHMCharacterTelemetryComponent* InTelemetry);

	UHMCharacterTelemetryComponent* GetTelemetry() const { return Telemetry.Get(); }

	/** Mensagem curta em qualquer modo, inclusive Hidden: a resposta a uma tecla. Uma nova substitui a anterior. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|HUD")
	void ShowNotice(const FText& Text, float Seconds = 2.5f);

	/** Nome da funcionalidade como aparece na interface. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|HUD")
	static FText GetFeatureName(EHMLocomotionFeature Feature);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|HUD")
	static FText GetApproachModeName(EHMApproachMode ApproachMode);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|HUD")
	static FText GetHandRuleName(EHMHandRule HandRule);

	/** Textos definidos por quem controla o laboratório ou o teste. */
	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText ZoneName;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText TestName;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText CameraName;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	float TimeScale = 1.0f;

	/** Teclas citadas na linha da interação, por quem as registrou. Vazio = a linha só diz o que é possível. */
	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText InteractKey;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText CancelKey;

	/** Linha destacada na lista de funcionalidades da locomoção. Count = nenhuma. */
	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	EHMLocomotionFeature SelectedFeature = EHMLocomotionFeature::Count;

	/** Linhas "tecla<TAB>descrição" do painel de ajuda. */
	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	TArray<FText> HelpLines;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** Os gráficos só existem nos modos Full e Technical; fora deles não há delegate registrado. */
	void UpdateSampleBinding();
	void ReleaseSampleBinding();
	void HandleSample(const FHMFrameSample& Sample);
	void RefreshText();
	/** Verdadeiro por um tempo depois que um pedido termina. */
	bool UpdateOutcome(const UHMInteractionComponent* Interaction);

	TSharedPtr<SHMDebugHUD> HUDWidget;
	TSharedPtr<SDPIScaler> Scaler;
	TWeakObjectPtr<UHMCharacterTelemetryComponent> Telemetry;
	EHMHUDMode Mode = EHMHUDMode::Compact;
	bool bHelpVisible = false;
	FDelegateHandle SampleHandle;
	double SinceRefresh = 0.0;
	double SmoothedFrameMs = 0.0;
	/** Relógio de parede do tick anterior; 0 = sem referência. */
	double LastTickSeconds = 0.0;
	/** Relógio de parede em que o aviso some; 0 = não há aviso. */
	double NoticeEndSeconds = 0.0;
	/** Último pedido cujo resultado já foi visto, e o relógio de parede em que ele some. */
	int32 SeenOutcomeId = 0;
	double OutcomeEndSeconds = 0.0;
};
