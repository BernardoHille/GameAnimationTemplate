// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Debug/HMDebugHUDWidget.h"

#include "Debug/SHMDebugHUD.h"
#include "HAL/PlatformTime.h"
#include "Telemetry/HMCharacterTelemetryComponent.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMDebugHUDWidget)

namespace HumanMotion::DebugHUDWidgetPrivate
{
	constexpr double RefreshInterval = 0.1;
	/** Constante de tempo da média do tempo de quadro. s. */
	constexpr double SmoothingSeconds = 0.4;
	/** Intervalo que indica interrupção (ponto de parada, janela oculta), não um quadro lento. s. */
	constexpr double MaxFrameSeconds = 1.0;
}

UHMDebugHUDWidget::UHMDebugHUDWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UHMDebugHUDWidget::SetMode(EHMHUDMode NewMode)
{
	if (NewMode == Mode || NewMode >= EHMHUDMode::Count)
	{
		return;
	}
	Mode = NewMode;
	if (HUDWidget.IsValid())
	{
		HUDWidget->SetMode(Mode);
		UpdateSampleBinding();
		RefreshText();
	}
}

void UHMDebugHUDWidget::CycleMode()
{
	SetMode(static_cast<EHMHUDMode>((static_cast<uint8>(Mode) + 1) % static_cast<uint8>(EHMHUDMode::Count)));
}

void UHMDebugHUDWidget::SetHelpVisible(bool bVisible)
{
	bHelpVisible = bVisible;
	if (HUDWidget.IsValid())
	{
		HUDWidget->SetHelpVisible(bHelpVisible);
		RefreshText();
	}
}

void UHMDebugHUDWidget::SetTelemetry(UHMCharacterTelemetryComponent* InTelemetry)
{
	if (Telemetry.Get() == InTelemetry)
	{
		return;
	}
	ReleaseSampleBinding();
	Telemetry = InTelemetry;
	UpdateSampleBinding();
	RefreshText();
}

void UHMDebugHUDWidget::UpdateSampleBinding()
{
	const bool bWanted = HUDWidget.IsValid() && (Mode == EHMHUDMode::Full || Mode == EHMHUDMode::Technical);
	if (!bWanted)
	{
		ReleaseSampleBinding();
		return;
	}
	UHMCharacterTelemetryComponent* Source = Telemetry.Get();
	if (Source && !SampleHandle.IsValid())
	{
		// O que ficou no gráfico é anterior ao intervalo sem amostras.
		HUDWidget->ClearHistory();
		SampleHandle = Source->OnSample.AddUObject(this, &UHMDebugHUDWidget::HandleSample);
	}
}

void UHMDebugHUDWidget::ReleaseSampleBinding()
{
	if (UHMCharacterTelemetryComponent* Source = Telemetry.Get())
	{
		Source->OnSample.Remove(SampleHandle);
	}
	SampleHandle.Reset();
}

void UHMDebugHUDWidget::HandleSample(const FHMFrameSample& Sample)
{
	if (HUDWidget.IsValid())
	{
		HUDWidget->PushSample(Sample);
	}
}

void UHMDebugHUDWidget::RefreshText()
{
	SinceRefresh = 0.0;
	if (!HUDWidget.IsValid())
	{
		return;
	}
	if (bHelpVisible)
	{
		HUDWidget->SetHelpLines(HelpLines);
	}

	FHMDebugHUDState State;
	State.Telemetry = Telemetry.Get();
	State.FrameMs = SmoothedFrameMs;
	State.Zone = ZoneName;
	State.Test = TestName;
	State.Camera = CameraName;
	State.TimeScale = TimeScale;
	HUDWidget->Refresh(State);
}

TSharedRef<SWidget> UHMDebugHUDWidget::RebuildWidget()
{
	const TSharedRef<SWidget> DesignedContent = Super::RebuildWidget();

	ReleaseSampleBinding();
	const TSharedRef<SHMDebugHUD> NativeHUD = SNew(SHMDebugHUD);
	HUDWidget = NativeHUD;
	NativeHUD->SetMode(Mode);
	NativeHUD->SetHelpVisible(bHelpVisible);
	LastTickSeconds = 0.0;
	SmoothedFrameMs = 0.0;
	UpdateSampleBinding();
	RefreshText();

	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			DesignedContent
		]
		+ SOverlay::Slot()
		[
			SAssignNew(Scaler, SDPIScaler)
			.Visibility(EVisibility::SelfHitTestInvisible)
			.DPIScale(1.0f)
			[
				NativeHUD
			]
		];
}

void UHMDebugHUDWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	ReleaseSampleBinding();
	HUDWidget.Reset();
	Scaler.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UHMDebugHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	using namespace HumanMotion::DebugHUDWidgetPrivate;

	if (Mode == EHMHUDMode::Hidden && !bHelpVisible)
	{
		LastTickSeconds = 0.0;
		SmoothedFrameMs = 0.0;
		return;
	}

	// A curva de DPI do UMG reduz a interface em janelas baixas, como a do PIE dentro do editor, até ficar ilegível.
	// Aqui o HUD volta a 1:1, ou ao maior tamanho em que ainda cabe na altura disponível.
	const double OuterScale = MyGeometry.GetAccumulatedLayoutTransform().GetScale();
	const double ContentHeight = HUDWidget.IsValid() ? HUDWidget->GetDesiredSize().Y : 0.0;
	if (Scaler.IsValid() && OuterScale > UE_DOUBLE_KINDA_SMALL_NUMBER && ContentHeight > 1.0)
	{
		const double Fitting = MyGeometry.GetLocalSize().Y * OuterScale / ContentHeight;
		Scaler->SetDPIScale(static_cast<float>(FMath::Max(OuterScale, FMath::Min(1.0, Fitting)) / OuterScale));
	}

	// InDeltaTime e FApp seguem o passo fixo das capturas; só o relógio de parede diz quanto o quadro demorou.
	const double NowSeconds = FPlatformTime::Seconds();
	const double FrameSeconds = LastTickSeconds > 0.0 ? NowSeconds - LastTickSeconds : 0.0;
	LastTickSeconds = NowSeconds;

	if (FrameSeconds > UE_DOUBLE_SMALL_NUMBER && FrameSeconds < MaxFrameSeconds)
	{
		// A média é feita sobre a taxa, ponderada pelo tempo: equivale a quadros / segundos no período. A média
		// ponderada dos tempos de quadro daria peso demais aos quadros lentos.
		const double Rate = 1.0 / FrameSeconds;
		const double PreviousRate = SmoothedFrameMs > 0.0 ? 1000.0 / SmoothedFrameMs : Rate;
		const double Alpha = 1.0 - FMath::Exp(-FrameSeconds / SmoothingSeconds);
		SmoothedFrameMs = 1000.0 / FMath::Lerp(PreviousRate, Rate, Alpha);
	}

	SinceRefresh += FrameSeconds;
	if (SinceRefresh >= RefreshInterval)
	{
		RefreshText();
	}
}
