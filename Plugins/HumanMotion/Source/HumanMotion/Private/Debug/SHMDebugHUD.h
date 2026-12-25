// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Debug/HMDebugHUDWidget.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class SGridPanel;
class SImage;
class STextBlock;
class SVerticalBox;
class UHMCharacterTelemetryComponent;

/**
 * Gráfico de linha dos últimos segundos de um ou dois sinais. O buffer tem tamanho fixo: amostrar não aloca.
 * Trechos sem dado ficam vazios, nunca em zero.
 */
class SHMSparkline : public SLeafWidget
{
public:
	static constexpr int32 MaxSeries = 2;
	/** Janela, em tempo de jogo, para que a câmera lenta não comprima o gráfico. s. */
	static constexpr double WindowSeconds = 5.0;

	SLATE_BEGIN_ARGS(SHMSparkline)
		: _MinimumTop(100.0)
		, _MaximumTop(TNumericLimits<double>::Max())
		, _TopStep(100.0)
	{}
		/** Menor e maior topo da escala vertical; valores acima do maior encostam na borda. */
		SLATE_ARGUMENT(double, MinimumTop)
		SLATE_ARGUMENT(double, MaximumTop)
		/** O topo cresce em múltiplos deste passo, para a escala não oscilar. */
		SLATE_ARGUMENT(double, TopStep)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void Push(double DeltaTime, TOptional<float> First, TOptional<float> Second = {});
	void Clear();

	/** Linhas de referência dos limites; também ajusta a escala para que ambas apareçam. */
	void SetLimits(double Moderate, double Severe);

private:
	struct FPoint
	{
		double Time = 0.0;
		float Values[MaxSeries] = {};
		bool bValid[MaxSeries] = {};
	};

	static constexpr double MinSpacing = 0.015;
	static constexpr int32 Capacity = 336;
	static_assert(Capacity * MinSpacing > WindowSeconds, "O buffer precisa cobrir a janela inteira.");

	FPoint& At(int32 Index) { return Points[(Start + Index) % Capacity]; }
	const FPoint& At(int32 Index) const { return Points[(Start + Index) % Capacity]; }
	void UpdateTop();

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

	FPoint Points[Capacity];
	int32 Start = 0;
	int32 Count = 0;
	double Now = 0.0;

	double MinimumTop = 0.0;
	double MaximumTop = 0.0;
	double TopStep = 0.0;
	double Top = 0.0;
	FString TopLabel;

	bool bHasLimits = false;
	double ModerateLimit = 0.0;
	double SevereLimit = 0.0;
	FString ModerateLabel;
	FString SevereLabel;
};

/** O que o HUD precisa a cada atualização de texto. */
struct FHMDebugHUDState
{
	const UHMCharacterTelemetryComponent* Telemetry = nullptr;
	double FrameMs = 0.0;
	FText Zone;
	FText Test;
	FText Camera;
	float TimeScale = 1.0f;
};

/** Layout nativo do HUD de diagnóstico. Só recebe dados; quem decide quando atualizar é UHMDebugHUDWidget. */
class SHMDebugHUD : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHMDebugHUD) {}
	SLATE_END_ARGS()

	SHMDebugHUD();
	void Construct(const FArguments& InArgs);

	void SetMode(EHMHUDMode NewMode);
	void SetHelpVisible(bool bVisible);
	/** Reconstrói a lista apenas se o conteúdo mudou. */
	void SetHelpLines(const TArray<FText>& Lines);

	void PushSample(const FHMFrameSample& Sample);
	void ClearHistory();
	void Refresh(const FHMDebugHUDState& State);

private:
	enum class EValue : uint8
	{
		Frame,
		Session,
		Locomotion,
		Speed,
		DesiredSpeed,
		Acceleration,
		Direction,
		Slope,
		MovementMode,
		YawRate,
		RootOffset,
		PelvisOffset,
		Database,
		Animation,
		PlayRate,
		AnimationTime,
		SearchCost,
		Blend,
		Zone,
		Test,
		Camera,
		TimeScale,
		CollectionCost,
		Count
	};

	/** Texto que só invalida o layout quando o conteúdo muda. */
	struct FCell
	{
		TSharedPtr<STextBlock> Text;
		FString Shown;
		/** Acima disto o meio do texto é omitido. 0 = sem limite. */
		int32 MaxChars = 0;
		void Set(const FString& Value);
	};

	struct FFootCells
	{
		TSharedPtr<SImage> Dot;
		FCell State;
		FCell Slide;
		FCell Contact;
		FCell Drift;
		FCell SoleHeight;
	};

	TSharedRef<SWidget> BuildStrip();
	TSharedRef<SWidget> BuildPanel();
	TSharedRef<SWidget> BuildMovementSection();
	TSharedRef<SWidget> BuildFeetSection();
	TSharedRef<SWidget> BuildAnimationSection();
	TSharedRef<SWidget> BuildHelp();

	TSharedRef<SWidget> MakeRow(EValue Value, const TCHAR* Label, int32 MaxChars = 24);
	TSharedRef<SWidget> MakeFeetRow(const TCHAR* Label, const TSharedRef<SWidget>& Left, const TSharedRef<SWidget>& Right);
	TSharedRef<SWidget> MakeFootValue(FCell& Cell);
	TSharedRef<SWidget> MakeFootState(FFootCells& Cells);
	TSharedRef<SWidget> MakeStripValue(FCell& Cell, float MinWidth);
	TSharedRef<SWidget> MakeStripFoot(const TCHAR* Label, FFootCells& Cells);
	TSharedRef<SWidget> MakeHairline() const;
	void AddRow(SVerticalBox& Box, const TSharedRef<SWidget>& Row, bool bTechnical = false);

	void SetValue(EValue Value, const FString& Text) { Values[static_cast<int32>(Value)].Set(Text); }
	void RefreshStrip(const FHMDebugHUDState& State, const FHMFrameSample* Sample);
	void RefreshPanel(const FHMDebugHUDState& State, const FHMFrameSample* Sample);
	void RefreshMovement(const FHMFrameSample& Sample);
	void RefreshAnimation(const FHMFrameSample& Sample);
	void RefreshFoot(const FHMFrameSample& Sample, bool bLeft, FFootCells& Cells) const;

	FSlateRoundedBoxBrush PanelBrush;
	FSlateRoundedBoxBrush DotBrush;
	FSlateColorBrush FillBrush;

	EHMHUDMode Mode = EHMHUDMode::Hidden;

	TSharedPtr<SWidget> Strip;
	TSharedPtr<SWidget> StripTelemetry;
	TSharedPtr<SWidget> StripNoTelemetry;
	TSharedPtr<SWidget> StripRecording;
	FCell StripFps;
	FCell StripFrameTime;
	FCell StripSpeed;
	FCell StripSpeedKmh;
	FCell StripLocomotion;
	FCell StripSessionTime;
	FFootCells StripFeet[2];

	TSharedPtr<SWidget> Panel;
	TSharedPtr<SWidget> PanelTelemetry;
	TSharedPtr<SWidget> PanelNoTelemetry;
	TArray<TSharedRef<SWidget>> TechnicalWidgets;
	FCell Values[static_cast<int32>(EValue::Count)];
	FFootCells PanelFeet[2];
	FCell UnavailableFields;
	TSharedPtr<SHMSparkline> SpeedGraph;
	TSharedPtr<SHMSparkline> SlideGraph;

	TSharedPtr<SWidget> Help;
	TSharedPtr<SGridPanel> HelpGrid;
	TArray<FString> ShownHelpLines;
};
