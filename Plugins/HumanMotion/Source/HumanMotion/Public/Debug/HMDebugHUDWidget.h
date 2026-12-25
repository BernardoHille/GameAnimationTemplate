// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "HMDebugHUDWidget.generated.h"

class SDPIScaler;
class SHMDebugHUD;
class UHMCharacterTelemetryComponent;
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

	/** Textos definidos por quem controla o laboratório ou o teste. */
	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText ZoneName;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText TestName;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	FText CameraName;

	UPROPERTY(BlueprintReadWrite, Category = "HumanMotion|HUD")
	float TimeScale = 1.0f;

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
};
