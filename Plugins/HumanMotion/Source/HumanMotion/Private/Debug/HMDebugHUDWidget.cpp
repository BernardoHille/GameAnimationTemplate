// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Debug/HMDebugHUDWidget.h"

#include "BodyControl/HMBodyControlComponent.h"
#include "Debug/SHMDebugHUD.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "Telemetry/HMCharacterTelemetryComponent.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMDebugHUDWidget)

#define LOCTEXT_NAMESPACE "HMDebugHUDWidget"

namespace HumanMotion::DebugHUDWidgetPrivate
{
	constexpr double RefreshInterval = 0.1;
	/** Constante de tempo da média do tempo de quadro. s. */
	constexpr double SmoothingSeconds = 0.4;
	/** Intervalo que indica interrupção (ponto de parada, janela oculta), não um quadro lento. s. */
	constexpr double MaxFrameSeconds = 1.0;
	/** Quanto o resultado de uma interação fica na linha de aviso. s. */
	constexpr double OutcomeSeconds = 2.5;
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
	SeenOutcomeId = 0;
	OutcomeEndSeconds = 0.0;
	UpdateSampleBinding();
	RefreshText();
}

void UHMDebugHUDWidget::ShowNotice(const FText& Text, float Seconds)
{
	if (HUDWidget.IsValid() && FMath::IsFinite(Seconds))
	{
		const bool bVisible = !Text.IsEmpty() && Seconds > 0.0f;
		HUDWidget->SetNotice(bVisible ? Text : FText::GetEmpty());
		NoticeEndSeconds = bVisible ? FPlatformTime::Seconds() + Seconds : 0.0;
	}
}

FText UHMDebugHUDWidget::GetFeatureName(EHMLocomotionFeature Feature)
{
	switch (Feature)
	{
	case EHMLocomotionFeature::Inertia: return LOCTEXT("FeatureInertia", "Inércia e aceleração");
	case EHMLocomotionFeature::Braking: return LOCTEXT("FeatureBraking", "Frenagem");
	case EHMLocomotionFeature::CurveCorrections: return LOCTEXT("FeatureCurves", "Curvas e viradas");
	case EHMLocomotionFeature::FootStabilization: return LOCTEXT("FeatureFeet", "Estabilização dos pés");
	case EHMLocomotionFeature::PelvisAdjustment: return LOCTEXT("FeaturePelvis", "Ajuste da pelve");
	case EHMLocomotionFeature::ProceduralLean: return LOCTEXT("FeatureLean", "Inclinação do corpo");
	case EHMLocomotionFeature::SecondaryMotion: return LOCTEXT("FeatureSecondary", "Movimento secundário");
	case EHMLocomotionFeature::Breathing: return LOCTEXT("FeatureBreathing", "Respiração");
	case EHMLocomotionFeature::IdleVariations: return LOCTEXT("FeatureIdle", "Variações de repouso");
	case EHMLocomotionFeature::BodyControl: return LOCTEXT("FeatureBodyControl", "Controle corporal");
	case EHMLocomotionFeature::MotionMatching: return LOCTEXT("FeatureMotionMatching", "Bancos e misturas do perfil");
	case EHMLocomotionFeature::Count:
	default: return FText::GetEmpty();
	}
}

FText UHMDebugHUDWidget::GetApproachModeName(EHMApproachMode ApproachMode)
{
	switch (ApproachMode)
	{
	case EHMApproachMode::Manual: return LOCTEXT("ApproachManual", "manual");
	case EHMApproachMode::Assisted: return LOCTEXT("ApproachAssisted", "assistido");
	case EHMApproachMode::Automatic: return LOCTEXT("ApproachAutomatic", "automático");
	default: return FText::GetEmpty();
	}
}

FText UHMDebugHUDWidget::GetHandRuleName(EHMHandRule HandRule)
{
	switch (HandRule)
	{
	case EHMHandRule::Any: return LOCTEXT("HandAny", "automática");
	case EHMHandRule::PreferLeft: return LOCTEXT("HandPreferLeft", "de preferência a esquerda");
	case EHMHandRule::PreferRight: return LOCTEXT("HandPreferRight", "de preferência a direita");
	case EHMHandRule::OnlyLeft: return LOCTEXT("HandOnlyLeft", "só a esquerda");
	case EHMHandRule::OnlyRight: return LOCTEXT("HandOnlyRight", "só a direita");
	default: return FText::GetEmpty();
	}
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

bool UHMDebugHUDWidget::UpdateOutcome(const UHMInteractionComponent* Interaction)
{
	using namespace HumanMotion::DebugHUDWidgetPrivate;

	const UWorld* World = Interaction ? Interaction->GetWorld() : nullptr;
	if (!World || Interaction->GetRecord().Id == 0 || Interaction->IsInteracting())
	{
		return false;
	}
	const FHMInteractionRecord& Record = Interaction->GetRecord();
	const double NowSeconds = FPlatformTime::Seconds();
	if (Record.Id != SeenOutcomeId)
	{
		SeenOutcomeId = Record.Id;
		// Com o HUD escondido ninguém o viu acabar: se já faz tempo, não é mais notícia.
		const double Age = World->GetTimeSeconds() - (Record.StartTime + Record.Elapsed);
		OutcomeEndSeconds = Age < OutcomeSeconds ? NowSeconds + OutcomeSeconds : 0.0;
	}
	return NowSeconds < OutcomeEndSeconds;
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
	if (const AActor* Observed = State.Telemetry ? State.Telemetry->GetObservedActor() : nullptr)
	{
		State.Locomotion = Observed->FindComponentByClass<UHMLocomotionComponent>();
		State.BodyControl = Observed->FindComponentByClass<UHMBodyControlComponent>();
		State.Interaction = Observed->FindComponentByClass<UHMInteractionComponent>();
		State.Reach = Observed->FindComponentByClass<UHMReachComponent>();
		State.Awareness = Observed->FindComponentByClass<UHMSpatialAwarenessComponent>();
	}
	State.InteractKey = InteractKey;
	State.CancelKey = CancelKey;
	State.bShowOutcome = UpdateOutcome(State.Interaction);
	State.SelectedFeature = SelectedFeature;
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
	NoticeEndSeconds = 0.0;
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

	const double NowSeconds = FPlatformTime::Seconds();
	if (NoticeEndSeconds > 0.0 && NowSeconds >= NoticeEndSeconds)
	{
		ShowNotice(FText::GetEmpty());
	}

	if (Mode == EHMHUDMode::Hidden && !bHelpVisible && NoticeEndSeconds <= 0.0)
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

#undef LOCTEXT_NAMESPACE
