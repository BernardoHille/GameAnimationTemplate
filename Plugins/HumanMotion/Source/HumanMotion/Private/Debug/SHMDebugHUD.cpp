// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Debug/SHMDebugHUD.h"

#include "BodyControl/HMBodyControlComponent.h"
#include "Debug/HMDebugDrawComponent.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Locomotion/HMLocomotionComponent.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Telemetry/HMCharacterTelemetryComponent.h"
#include "Telemetry/HMMotionAnalysis.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace HumanMotion::DebugHUDPrivate
{
	const TCHAR* const Dash = TEXT("–");

	constexpr float ScreenMargin = 16.0f;
	constexpr float PanelWidth = 330.0f;
	constexpr float PanelPadding = 14.0f;
	/** Espaço entre painéis vizinhos. */
	constexpr float PanelGap = 8.0f;
	/** Acima da borda inferior, onde os jogos costumam ter a própria interface. */
	constexpr float NoticeMargin = 56.0f;
	/** Abaixo do aviso das teclas: os dois podem aparecer juntos. */
	constexpr float PromptMargin = 20.0f;
	/** Avanço da fonte monoespaçada no tamanho usado para valores; define a largura das colunas. */
	constexpr float CharWidth = 7.25f;
	constexpr float FootColumnWidth = 92.0f;
	constexpr float GraphHeight = 36.0f;
	constexpr float GraphGutter = 26.0f;
	constexpr float GutterLabelHeight = 11.0f;
	constexpr double KmhPerCms = 0.036;
	/** Um alvo recusado só é comentado se o jogador está olhando para ele. graus. */
	constexpr float NearMissAngle = 25.0f;
	const TCHAR* const PromptSeparator = TEXT("  ·  ");

	FLinearColor TextColor() { return FLinearColor(FColor(232, 235, 240)); }
	FLinearColor MutedColor() { return FLinearColor(FColor(150, 157, 168)); }
	FLinearColor AccentColor() { return FLinearColor(FColor(79, 157, 247)); }
	FLinearColor HairlineColor() { return FLinearColor(1.0f, 1.0f, 1.0f, 0.10f); }
	FLinearColor PanelColor() { return FLinearColor(FColor(12, 14, 18, 199)); }

	FSlateFontInfo LabelFont() { return FCoreStyle::GetDefaultFontStyle("Regular", 9.0f); }
	FSlateFontInfo ValueFont() { return FCoreStyle::GetDefaultFontStyle("Mono", 9.0f); }
	FSlateFontInfo AxisFont() { return FCoreStyle::GetDefaultFontStyle("Mono", 7.0f); }

	TSharedRef<STextBlock> MakeLabel(const TCHAR* Text)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Text))
			.Font(LabelFont())
			.ColorAndOpacity(FSlateColor(MutedColor()));
	}

	/** Título de uma coluna de números, alinhado com eles. */
	TSharedRef<SWidget> MakeColumnHeading(const TCHAR* Text)
	{
		const TSharedRef<STextBlock> Heading = MakeLabel(Text);
		Heading->SetJustification(ETextJustify::Right);
		return Heading;
	}

	/** Vírgula decimal, como no resto da interface; os arquivos exportados usam ponto. */
	FString Number(double Value, int32 Decimals, bool bSigned = false)
	{
		if (!FMath::IsFinite(Value))
		{
			return Dash;
		}
		// Sem isto, ruído em torno de zero apareceria como "-0,0".
		if (FMath::Abs(Value) < 0.5 * FMath::Pow(10.0, static_cast<double>(-Decimals)))
		{
			Value = 0.0;
		}
		FString Out = bSigned && Value != 0.0
			? FString::Printf(TEXT("%+.*f"), Decimals, Value)
			: FString::Printf(TEXT("%.*f"), Decimals, Value);
		Out.ReplaceCharInline(TEXT('.'), TEXT(','));
		return Out;
	}

	/** Nomes de animação diferem no começo e no fim; o meio é a parte dispensável. */
	FString ElideMiddle(const FString& Text, int32 MaxChars)
	{
		if (MaxChars <= 0 || Text.Len() <= MaxChars)
		{
			return Text;
		}
		const int32 Tail = (MaxChars - 1) / 2;
		const int32 Head = MaxChars - 1 - Tail;
		return Text.Left(Head) + TEXT("…") + Text.Right(Tail);
	}

	FString NameOrDash(FName Name)
	{
		return Name.IsNone() ? FString(Dash) : Name.ToString();
	}

	FString TextOrDash(const FText& Text)
	{
		return Text.IsEmpty() ? FString(Dash) : Text.ToString();
	}

	FString Clock(double Seconds)
	{
		const int32 Total = FMath::Max(0, FMath::FloorToInt32(Seconds));
		return FString::Printf(TEXT("%02d:%02d"), Total / 60, Total % 60);
	}

	const TCHAR* DescribeLocomotion(EHMLocomotionType Type)
	{
		switch (Type)
		{
		case EHMLocomotionType::Idle:
			return TEXT("parado");
		case EHMLocomotionType::Walk:
			return TEXT("andando");
		case EHMLocomotionType::Run:
			return TEXT("correndo");
		case EHMLocomotionType::Sprint:
			return TEXT("sprint");
		case EHMLocomotionType::CrouchIdle:
			return TEXT("agachado, parado");
		case EHMLocomotionType::CrouchMove:
			return TEXT("agachado, andando");
		case EHMLocomotionType::InAir:
			return TEXT("no ar");
		case EHMLocomotionType::Scripted:
			return TEXT("sob montage");
		case EHMLocomotionType::Unknown:
		default:
			return Dash;
		}
	}

	const TCHAR* DescribeGait(EHMGait Gait)
	{
		switch (Gait)
		{
		case EHMGait::Walk:
			return TEXT("andar");
		case EHMGait::Run:
			return TEXT("correr");
		case EHMGait::Sprint:
			return TEXT("sprint");
		default:
			return Dash;
		}
	}

	const TCHAR* DescribeRegion(EHMBodyRegion Region)
	{
		switch (Region)
		{
		case EHMBodyRegion::Root:
			return TEXT("raiz");
		case EHMBodyRegion::Pelvis:
			return TEXT("pelve");
		case EHMBodyRegion::LowerBody:
			return TEXT("inferior");
		case EHMBodyRegion::Spine:
			return TEXT("coluna");
		case EHMBodyRegion::Chest:
			return TEXT("tórax");
		case EHMBodyRegion::Head:
			return TEXT("cabeça");
		case EHMBodyRegion::LeftArm:
			return TEXT("braço esq.");
		case EHMBodyRegion::RightArm:
			return TEXT("braço dir.");
		case EHMBodyRegion::LeftHand:
			return TEXT("mão esq.");
		case EHMBodyRegion::RightHand:
			return TEXT("mão dir.");
		case EHMBodyRegion::LeftLeg:
			return TEXT("perna esq.");
		case EHMBodyRegion::RightLeg:
			return TEXT("perna dir.");
		case EHMBodyRegion::LeftFoot:
			return TEXT("pé esq.");
		case EHMBodyRegion::RightFoot:
			return TEXT("pé dir.");
		default:
			return Dash;
		}
	}

	const TCHAR* DescribePhase(EHMBodyControlPhase Phase)
	{
		switch (Phase)
		{
		case EHMBodyControlPhase::Waiting:
			return TEXT("espera");
		case EHMBodyControlPhase::BlendingIn:
			return TEXT("entra");
		case EHMBodyControlPhase::Active:
			return TEXT("ativo");
		case EHMBodyControlPhase::BlendingOut:
			return TEXT("sai");
		case EHMBodyControlPhase::Finished:
		default:
			return TEXT("fim");
		}
	}

	const TCHAR* DescribeFootState(const FHMFootSlideSample& Slide)
	{
		switch (Slide.State)
		{
		case EHMFootSlideState::Stable:
			return TEXT("estável");
		case EHMFootSlideState::Moderate:
			return TEXT("moderado");
		case EHMFootSlideState::Severe:
			return TEXT("elevado");
		case EHMFootSlideState::Unavailable:
		default:
			// Cinza tem dois significados; a palavra os separa.
			return !Slide.bInContact && Slide.ContactSource != EHMContactSource::Unavailable ? TEXT("sem contato") : TEXT("indisponível");
		}
	}

	FString DescribeError(double Distance, double Angle)
	{
		return Number(Distance, 1) + TEXT(" cm · ") + Number(Angle, 0) + TEXT("°");
	}

	FString WithKey(const FText& Key, const TCHAR* Action)
	{
		return Key.IsEmpty() ? FString(Action) : FString::Printf(TEXT("[%s] %s"), *Key.ToString(), Action);
	}

	/** O alvo para o qual o jogador olha e que não pode ser escolhido. Os que ele nem vê, ou que estão desligados, não contam. */
	const FHMInteractionCandidate* FindNearMiss(const UHMSpatialAwarenessComponent& Awareness)
	{
		const FHMInteractionCandidate* Best = nullptr;
		for (const FHMInteractionCandidate& Candidate : Awareness.GetCandidates())
		{
			switch (Candidate.Rejection)
			{
			case EHMReachReason::None:
			case EHMReachReason::InvalidData:
			case EHMReachReason::TargetDisabled:
			case EHMReachReason::TargetDestroyed:
			case EHMReachReason::Occluded:
				continue;
			default:
				break;
			}
			if (FMath::Abs(Candidate.CameraAngle) <= NearMissAngle && (!Best || FMath::Abs(Candidate.CameraAngle) < FMath::Abs(Best->CameraAngle)))
			{
				Best = &Candidate;
			}
		}
		return Best;
	}

	FString DescribeAction(const FHMBodyReachSolution& Reach, const FText& Key)
	{
		const TCHAR* How = nullptr;
		switch (Reach.Class)
		{
		case EHMReachClass::DirectReach:
			How = TEXT("alcance direto");
			break;
		case EHMReachClass::UpperBodyReach:
			How = TEXT("braço e tronco");
			break;
		case EHMReachClass::FullBodyReach:
			How = TEXT("corpo inteiro");
			break;
		case EHMReachClass::RequiresTurn:
			return WithKey(Key, TEXT("Virar e tocar"));
		case EHMReachClass::RequiresStep:
			return WithKey(Key, TEXT("Dar um passo e tocar"));
		case EHMReachClass::RequiresApproach:
			return WithKey(Key, TEXT("Aproximar e tocar"));
		default:
			return FString();
		}
		return WithKey(Key, TEXT("Tocar")) + PromptSeparator + How + TEXT(", mão ") + HumanMotion::Reach::ToString(Reach.Hand);
	}

	FString DescribeRefusal(EHMReachReason Reason)
	{
		switch (Reason)
		{
		case EHMReachReason::TooFar:
		case EHMReachReason::TooClose:
		case EHMReachReason::TooHigh:
		case EHMReachReason::TooLow:
		case EHMReachReason::WristLimit:
		case EHMReachReason::Unbalanced:
			return TEXT("Fora de alcance: ") + HumanMotion::Reach::ToString(Reason);
		default:
			return TEXT("Indisponível: ") + HumanMotion::Reach::ToString(Reason);
		}
	}

	FString DescribeOutcome(const FHMInteractionRecord& Record)
	{
		switch (Record.Outcome)
		{
		case EHMInteractionOutcome::Completed:
			// Um toque sem permanência termina antes da primeira medida: zero, ali, não seria um erro nulo.
			return Record.MaxError > 0.0f ? TEXT("Tocou  ·  erro médio ") + DescribeError(Record.MeanError, Record.MeanAngle) : FString(TEXT("Tocou"));
		case EHMInteractionOutcome::Cancelled:
			if (Record.Reason == EHMReachReason::PlayerCancelled)
			{
				return TEXT("Cancelado");
			}
			return TEXT("Cancelado: ") + (Record.Reason == EHMReachReason::PlayerMoved
				? FString(TEXT("o jogador voltou a andar"))
				: HumanMotion::Reach::ToString(Record.Reason));
		case EHMInteractionOutcome::Failed:
			return TEXT("Falhou: ") + HumanMotion::Reach::ToString(Record.Reason);
		case EHMInteractionOutcome::Refused:
			return TEXT("Recusado: ") + HumanMotion::Reach::ToString(Record.Reason);
		default:
			return FString();
		}
	}

	/** O que dá para fazer agora, ou por que não dá. Vazio = nada a dizer. */
	FString DescribePrompt(const FHMDebugHUDState& State)
	{
		if (!State.HasInteraction())
		{
			return FString();
		}
		const FHMInteractionRecord& Record = State.Interaction->GetRecord();
		if (State.Interaction->IsInteracting())
		{
			const bool bTouching = Record.State == EHMInteractionState::Contact || Record.State == EHMInteractionState::Holding;
			const FString Cancel = Record.Interrupt != EHMInterruptPolicy::Locked ? WithKey(State.CancelKey, TEXT("Cancelar")) : FString();
			if (bTouching)
			{
				return WithKey(State.InteractKey, TEXT("Soltar")) + (Cancel.IsEmpty() ? FString() : PromptSeparator + Cancel);
			}
			return (Cancel.IsEmpty() ? FString() : Cancel + PromptSeparator) + HumanMotion::Reach::ToString(Record.State);
		}
		if (State.bShowOutcome)
		{
			return DescribeOutcome(Record);
		}
		if (const FHMInteractionCandidate* Selected = State.Awareness->FindCandidate(State.Awareness->GetSelected()))
		{
			return DescribeAction(Selected->Reach, State.InteractKey);
		}
		const FHMInteractionCandidate* NearMiss = FindNearMiss(*State.Awareness);
		return NearMiss ? DescribeRefusal(NearMiss->Rejection) : FString();
	}

	FString ListUnavailable(const FHMFrameSample& Sample)
	{
		struct FEntry
		{
			EHMDataField Field;
			const TCHAR* Name;
		};
		static const FEntry Entries[] =
		{
			{ EHMDataField::DesiredDirection, TEXT("direção desejada") },
			{ EHMDataField::DesiredSpeed, TEXT("velocidade desejada") },
			{ EHMDataField::MovementState, TEXT("estado de movimento") },
			{ EHMDataField::FloorNormal, TEXT("normal do piso") },
			{ EHMDataField::ContactCurveLeft, TEXT("curva de contato esq.") },
			{ EHMDataField::ContactCurveRight, TEXT("curva de contato dir.") },
			{ EHMDataField::ActiveAnimation, TEXT("animação ativa") },
			{ EHMDataField::ActiveDatabase, TEXT("banco ativo") },
			{ EHMDataField::PlayRate, TEXT("taxa de reprodução") },
			{ EHMDataField::BlendInfo, TEXT("mistura") },
			{ EHMDataField::PredictedTrajectory, TEXT("trajetória prevista") },
			{ EHMDataField::FootTrace, TEXT("traço por pé") },
			{ EHMDataField::Pelvis, TEXT("pelve") },
			{ EHMDataField::Hands, TEXT("mãos") },
			{ EHMDataField::SearchCost, TEXT("custo da busca") },
			{ EHMDataField::Gait, TEXT("marcha") },
			{ EHMDataField::Root, TEXT("osso raiz") },
		};

		FString Out;
		for (const FEntry& Entry : Entries)
		{
			if (!Sample.Has(Entry.Field))
			{
				Out += Out.IsEmpty() ? TEXT("") : TEXT(", ");
				Out += Entry.Name;
			}
		}
		return Out.IsEmpty() ? FString(TEXT("nenhum")) : Out;
	}
}

// --- SHMSparkline ---

void SHMSparkline::Construct(const FArguments& InArgs)
{
	MinimumTop = InArgs._MinimumTop;
	MaximumTop = FMath::Max(InArgs._MaximumTop, MinimumTop);
	TopStep = FMath::Max(InArgs._TopStep, UE_DOUBLE_KINDA_SMALL_NUMBER);
	SetCanTick(false);
	UpdateTop();
}

void SHMSparkline::Push(double DeltaTime, TOptional<float> First, TOptional<float> Second)
{
	Now += FMath::Max(DeltaTime, 0.0);

	FPoint Point;
	Point.Time = Now;
	Point.bValid[0] = First.IsSet();
	Point.Values[0] = First.Get(0.0f);
	Point.bValid[1] = Second.IsSet();
	Point.Values[1] = Second.Get(0.0f);

	while (Count > 0 && At(0).Time < Now - WindowSeconds)
	{
		Start = (Start + 1) % Capacity;
		--Count;
	}

	if (Count >= 2 && At(Count - 1).Time - At(Count - 2).Time < MinSpacing)
	{
		// Acima de ~66 fps os quadros se juntam guardando o pico: um deslizamento de um quadro não pode sumir.
		FPoint& Last = At(Count - 1);
		for (int32 Series = 0; Series < MaxSeries; ++Series)
		{
			if (Last.bValid[Series])
			{
				Point.Values[Series] = Point.bValid[Series] ? FMath::Max(Point.Values[Series], Last.Values[Series]) : Last.Values[Series];
				Point.bValid[Series] = true;
			}
		}
		Last = Point;
	}
	else
	{
		if (Count == Capacity)
		{
			Start = (Start + 1) % Capacity;
			--Count;
		}
		++Count;
		At(Count - 1) = Point;
	}

	UpdateTop();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SHMSparkline::Clear()
{
	Start = 0;
	Count = 0;
	Now = 0.0;
	UpdateTop();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SHMSparkline::SetLimits(double Moderate, double Severe)
{
	if (bHasLimits && Moderate == ModerateLimit && Severe == SevereLimit)
	{
		return;
	}
	bHasLimits = true;
	ModerateLimit = Moderate;
	SevereLimit = Severe;
	ModerateLabel = FString::Printf(TEXT("%.0f"), Moderate);
	SevereLabel = FString::Printf(TEXT("%.0f"), Severe);

	// Os limites ocupam sempre uma fração legível do gráfico; picos enormes encostam no topo em vez de achatá-los.
	const double Reference = FMath::Max3(Moderate, Severe, 1.0);
	MinimumTop = Reference * 1.5;
	MaximumTop = Reference * 5.0;
	TopStep = Reference * 0.5;
	UpdateTop();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SHMSparkline::UpdateTop()
{
	double Peak = 0.0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FPoint& Point = At(Index);
		for (int32 Series = 0; Series < MaxSeries; ++Series)
		{
			if (Point.bValid[Series])
			{
				Peak = FMath::Max(Peak, static_cast<double>(Point.Values[Series]));
			}
		}
	}
	const double Wanted = FMath::Clamp(FMath::CeilToDouble(Peak / TopStep) * TopStep, MinimumTop, MaximumTop);
	if (Wanted != Top)
	{
		Top = Wanted;
		TopLabel = FString::Printf(TEXT("%.0f"), Top);
	}
}

FVector2D SHMSparkline::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(120.0, HumanMotion::DebugHUDPrivate::GraphHeight);
}

int32 SHMSparkline::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace HumanMotion::DebugHUDPrivate;

	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const float GraphWidth = Size.X - GraphGutter;
	if (GraphWidth <= 1.0f || Size.Y <= 2.0f || Top <= 0.0)
	{
		return LayerId;
	}

	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	const FPaintGeometry GraphGeometry = AllottedGeometry.ToPaintGeometry();
	const FSlateFontInfo Font = AxisFont();

	const auto ToY = [&Size, this](double Value)
	{
		const double Ratio = FMath::Clamp(Value / Top, 0.0, 1.0);
		return static_cast<float>(1.0 + (1.0 - Ratio) * (Size.Y - 2.0));
	};

	const auto DrawReference = [&](double Value, const FLinearColor& Color)
	{
		const float Y = ToY(Value);
		TArray<FVector2f> Ends;
		Ends.Reserve(2);
		Ends.Add(FVector2f(0.0f, Y));
		Ends.Add(FVector2f(GraphWidth, Y));
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, GraphGeometry, MoveTemp(Ends), ESlateDrawEffect::None, Color * Tint, false, 1.0f);
	};

	// Rótulos em ordem de importância: o que colidir com um anterior não é desenhado.
	TArray<float, TInlineAllocator<4>> OccupiedRows;
	const auto DrawAxisLabel = [&](double Value, const FString& Label)
	{
		const float Y = FMath::Clamp(ToY(Value) - GutterLabelHeight * 0.5f, 0.0f, FMath::Max(0.0f, Size.Y - GutterLabelHeight));
		for (const float Row : OccupiedRows)
		{
			if (FMath::Abs(Row - Y) < GutterLabelHeight - 1.0f)
			{
				return;
			}
		}
		OccupiedRows.Add(Y);
		const FPaintGeometry LabelGeometry = AllottedGeometry.ToPaintGeometry(FVector2f(GraphGutter, GutterLabelHeight),
			FSlateLayoutTransform(FVector2f(GraphWidth + 5.0f, Y)));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId, LabelGeometry, Label, Font, ESlateDrawEffect::None, MutedColor() * Tint);
	};

	DrawReference(0.0, HairlineColor());
	if (bHasLimits)
	{
		const FLinearColor Faded(1.0f, 1.0f, 1.0f, 0.55f);
		DrawReference(SevereLimit, FLinearColor(UHMDebugDrawComponent::GetSlideColor(EHMFootSlideState::Severe)) * Faded);
		DrawReference(ModerateLimit, FLinearColor(UHMDebugDrawComponent::GetSlideColor(EHMFootSlideState::Moderate)) * Faded);
		DrawAxisLabel(SevereLimit, SevereLabel);
		DrawAxisLabel(ModerateLimit, ModerateLabel);
	}
	DrawAxisLabel(Top, TopLabel);
	if (!bHasLimits)
	{
		static const FString ZeroLabel(TEXT("0"));
		DrawAxisLabel(0.0, ZeroLabel);
	}

	const FLinearColor SeriesColors[MaxSeries] = { AccentColor() * Tint, TextColor() * Tint };
	for (int32 Series = 0; Series < MaxSeries; ++Series)
	{
		TArray<FVector2f> Polyline;
		const auto Flush = [&]()
		{
			if (Polyline.Num() > 1)
			{
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, GraphGeometry, MoveTemp(Polyline), ESlateDrawEffect::None, SeriesColors[Series], true, 1.5f);
			}
			Polyline.Reset();
		};
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FPoint& Point = At(Index);
			if (!Point.bValid[Series])
			{
				Flush();
				continue;
			}
			const float X = static_cast<float>(GraphWidth * FMath::Clamp(1.0 - (Now - Point.Time) / WindowSeconds, 0.0, 1.0));
			Polyline.Add(FVector2f(X, ToY(Point.Values[Series])));
		}
		Flush();
	}
	return LayerId + 1;
}

// --- SHMDebugHUD ---

SHMDebugHUD::SHMDebugHUD()
	: PanelBrush(HumanMotion::DebugHUDPrivate::PanelColor(), 6.0f)
	, DotBrush(FLinearColor::White, 4.0f, FVector2f(8.0f, 8.0f))
	, FillBrush(FLinearColor::White)
{
}

void SHMDebugHUD::FCell::Set(const FString& Value)
{
	if (Text.IsValid() && !Shown.Equals(Value, ESearchCase::CaseSensitive))
	{
		Shown = Value;
		Text->SetText(FText::FromString(HumanMotion::DebugHUDPrivate::ElideMiddle(Value, MaxChars)));
	}
}

void SHMDebugHUD::Construct(const FArguments& InArgs)
{
	using namespace HumanMotion::DebugHUDPrivate;

	SetCanTick(false);
	SetVisibility(EVisibility::HitTestInvisible);

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(ScreenMargin)
		[
			BuildStrip()
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(ScreenMargin)
		[
			BuildPanel()
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(ScreenMargin)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
			[
				BuildHelp()
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(PanelGap, 0.0f, 0.0f, 0.0f)
			[
				BuildLocomotionPanel()
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(ScreenMargin, ScreenMargin, ScreenMargin, NoticeMargin)
		[
			BuildNotice()
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(ScreenMargin, ScreenMargin, ScreenMargin, PromptMargin)
		[
			BuildPrompt()
		]
	];

	SetMode(EHMHUDMode::Hidden);
	SetHelpVisible(false);
	SetNotice(FText::GetEmpty());
}

TSharedRef<SWidget> SHMDebugHUD::MakeHairline() const
{
	return SNew(SBox)
		.HeightOverride(1.0f)
		[
			SNew(SImage)
			.Image(&FillBrush)
			.ColorAndOpacity(FSlateColor(HumanMotion::DebugHUDPrivate::HairlineColor()))
		];
}

void SHMDebugHUD::AddRow(SVerticalBox& Box, const TSharedRef<SWidget>& Row, bool bTechnical)
{
	Box.AddSlot().AutoHeight().Padding(0.0f, 1.0f)
	[
		Row
	];
	if (bTechnical)
	{
		TechnicalWidgets.Add(Row);
	}
}

TSharedRef<SWidget> SHMDebugHUD::MakeRow(EValue Value, const TCHAR* Label, int32 MaxChars)
{
	using namespace HumanMotion::DebugHUDPrivate;

	FCell& Cell = Values[static_cast<int32>(Value)];
	Cell.MaxChars = MaxChars;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			MakeLabel(Label)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(MaxChars * CharWidth)
			[
				SAssignNew(Cell.Text, STextBlock)
				.Font(ValueFont())
				.ColorAndOpacity(FSlateColor(TextColor()))
				.Justification(ETextJustify::Right)
			]
		];
}

TSharedRef<SWidget> SHMDebugHUD::MakeStripValue(FCell& Cell, float MinWidth)
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SAssignNew(Cell.Text, STextBlock)
		.Font(ValueFont())
		.ColorAndOpacity(FSlateColor(TextColor()))
		.Justification(ETextJustify::Right)
		.MinDesiredWidth(MinWidth);
}

TSharedRef<SWidget> SHMDebugHUD::MakeStripFoot(const TCHAR* Label, FFootCells& Cells)
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			MakeLabel(Label)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			SAssignNew(Cells.Dot, SImage)
			.Image(&DotBrush)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeStripValue(Cells.Slide, 5.0f * CharWidth)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f, 8.0f, 0.0f)
		[
			MakeLabel(TEXT("cm/s"))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SAssignNew(Cells.State.Text, STextBlock)
			.Font(LabelFont())
			.ColorAndOpacity(FSlateColor(TextColor()))
			.MinDesiredWidth(70.0f)
		];
}

TSharedRef<SWidget> SHMDebugHUD::BuildStrip()
{
	using namespace HumanMotion::DebugHUDPrivate;

	const auto MakeDivider = [this]() -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.WidthOverride(1.0f)
			.HeightOverride(14.0f)
			[
				SNew(SImage)
				.Image(&FillBrush)
				.ColorAndOpacity(FSlateColor(HairlineColor()))
			];
	};
	const FMargin DividerPadding(12.0f, 0.0f);

	return SAssignNew(Strip, SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(PanelPadding, 7.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeStripValue(StripFps, 7.0f * CharWidth)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.0f, 0.0f, 0.0f, 0.0f)
			[
				MakeStripValue(StripFrameTime, 8.0f * CharWidth)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(DividerPadding)
			[
				MakeDivider()
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(StripTelemetry, SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeStripValue(StripSpeed, 9.0f * CharWidth)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.0f, 0.0f, 0.0f, 0.0f)
				[
					MakeStripValue(StripSpeedKmh, 9.0f * CharWidth)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(DividerPadding)
				[
					MakeDivider()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(StripLocomotion.Text, STextBlock)
					.Font(LabelFont())
					.ColorAndOpacity(FSlateColor(TextColor()))
					.MinDesiredWidth(108.0f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(DividerPadding)
				[
					MakeDivider()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeStripFoot(TEXT("Pé esq."), StripFeet[0])
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.0f, 0.0f, 0.0f, 0.0f)
				[
					MakeStripFoot(TEXT("Pé dir."), StripFeet[1])
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(StripNoTelemetry, STextBlock)
				.Text(FText::FromString(TEXT("sem telemetria")))
				.Font(LabelFont())
				.ColorAndOpacity(FSlateColor(MutedColor()))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(StripProfile, SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(DividerPadding)
				[
					MakeDivider()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					MakeLabel(TEXT("Perfil"))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(StripProfileName.Text, STextBlock)
					.Font(LabelFont())
					.ColorAndOpacity(FSlateColor(TextColor()))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(StripRecording, SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(DividerPadding)
				[
					MakeDivider()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(SImage)
					.Image(&DotBrush)
					.ColorAndOpacity(FSlateColor(AccentColor()))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("gravando")))
					.Font(LabelFont())
					.ColorAndOpacity(FSlateColor(TextColor()))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeStripValue(StripSessionTime, 5.0f * CharWidth)
				]
			]
		];
}

TSharedRef<SWidget> SHMDebugHUD::BuildMovementSection()
{
	using namespace HumanMotion::DebugHUDPrivate;

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddRow(*Box, MakeRow(EValue::Locomotion, TEXT("Estado")));
	AddRow(*Box, MakeRow(EValue::Speed, TEXT("Velocidade")));
	AddRow(*Box, MakeRow(EValue::DesiredSpeed, TEXT("Velocidade desejada")));
	AddRow(*Box, MakeRow(EValue::Acceleration, TEXT("Aceleração tangencial")));
	AddRow(*Box, MakeRow(EValue::Direction, TEXT("Direção")));
	AddRow(*Box, MakeRow(EValue::Slope, TEXT("Inclinação")));
	AddRow(*Box, MakeRow(EValue::MovementMode, TEXT("Modo de movimento")));
	AddRow(*Box, MakeRow(EValue::YawRate, TEXT("Giro")), true);
	AddRow(*Box, MakeRow(EValue::RootOffset, TEXT("Raiz à cápsula")), true);
	AddRow(*Box, MakeRow(EValue::PelvisOffset, TEXT("Pelve à cápsula")), true);

	Box->AddSlot().AutoHeight().Padding(0.0f, 7.0f, 0.0f, 3.0f)
	[
		MakeLabel(TEXT("Velocidade nos últimos 5 s, cm/s"))
	];
	Box->AddSlot().AutoHeight()
	[
		SAssignNew(SpeedGraph, SHMSparkline)
		.MinimumTop(200.0)
		.TopStep(200.0)
	];
	return Box;
}

TSharedRef<SWidget> SHMDebugHUD::MakeFootValue(FCell& Cell)
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SAssignNew(Cell.Text, STextBlock)
		.Font(ValueFont())
		.ColorAndOpacity(FSlateColor(TextColor()))
		.Justification(ETextJustify::Right);
}

TSharedRef<SWidget> SHMDebugHUD::MakeFootState(FFootCells& Cells)
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			SNew(SBox)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 5.0f, 0.0f)
		[
			SAssignNew(Cells.Dot, SImage)
			.Image(&DotBrush)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SAssignNew(Cells.State.Text, STextBlock)
			.Font(LabelFont())
			.ColorAndOpacity(FSlateColor(TextColor()))
		];
}

TSharedRef<SWidget> SHMDebugHUD::MakeFeetRow(const TCHAR* Label, const TSharedRef<SWidget>& Left, const TSharedRef<SWidget>& Right)
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			MakeLabel(Label)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(FootColumnWidth)
			[
				Left
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(FootColumnWidth)
			[
				Right
			]
		];
}

TSharedRef<SWidget> SHMDebugHUD::BuildFeetSection()
{
	using namespace HumanMotion::DebugHUDPrivate;

	const auto MakeLegend = [this](const TCHAR* Text, const FLinearColor& Color) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(10.0f)
				.HeightOverride(2.0f)
				[
					SNew(SImage)
					.Image(&FillBrush)
					.ColorAndOpacity(FSlateColor(Color))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakeLabel(Text)
			];
	};

	FFootCells& Left = PanelFeet[0];
	FFootCells& Right = PanelFeet[1];

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddRow(*Box, MakeFeetRow(TEXT("Pés"), MakeColumnHeading(TEXT("esquerdo")), MakeColumnHeading(TEXT("direito"))));
	AddRow(*Box, MakeFeetRow(TEXT("Deslizamento, cm/s"), MakeFootValue(Left.Slide), MakeFootValue(Right.Slide)));
	AddRow(*Box, MakeFeetRow(TEXT("Situação"), MakeFootState(Left), MakeFootState(Right)));
	AddRow(*Box, MakeFeetRow(TEXT("Contato"), MakeFootValue(Left.Contact), MakeFootValue(Right.Contact)));
	AddRow(*Box, MakeFeetRow(TEXT("Deriva do apoio, cm"), MakeFootValue(Left.Drift), MakeFootValue(Right.Drift)));
	AddRow(*Box, MakeFeetRow(TEXT("Altura da sola, cm"), MakeFootValue(Left.SoleHeight), MakeFootValue(Right.SoleHeight)), true);

	Box->AddSlot().AutoHeight().Padding(0.0f, 7.0f, 0.0f, 3.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			MakeLabel(TEXT("Deslizamento nos últimos 5 s"))
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			MakeLegend(TEXT("esq."), AccentColor())
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			MakeLegend(TEXT("dir."), TextColor())
		]
	];
	Box->AddSlot().AutoHeight()
	[
		SAssignNew(SlideGraph, SHMSparkline)
	];
	return Box;
}

TSharedRef<SWidget> SHMDebugHUD::BuildAnimationSection()
{
	// Nomes de assets precisam de uma coluna mais larga que os números.
	constexpr int32 NameChars = 31;

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddRow(*Box, MakeRow(EValue::Database, TEXT("Banco"), NameChars));
	AddRow(*Box, MakeRow(EValue::Animation, TEXT("Animação"), NameChars));
	AddRow(*Box, MakeRow(EValue::PlayRate, TEXT("Taxa de reprodução")), true);
	AddRow(*Box, MakeRow(EValue::AnimationTime, TEXT("Tempo da animação")), true);
	AddRow(*Box, MakeRow(EValue::SearchCost, TEXT("Custo da busca")), true);
	AddRow(*Box, MakeRow(EValue::Blend, TEXT("Mistura")), true);
	return Box;
}

TSharedRef<SWidget> SHMDebugHUD::BuildPanel()
{
	using namespace HumanMotion::DebugHUDPrivate;

	const FMargin SectionGap(0.0f, 7.0f);

	const TSharedRef<SVerticalBox> Header = SNew(SVerticalBox);
	AddRow(*Header, MakeRow(EValue::Frame, TEXT("Quadro")));
	AddRow(*Header, MakeRow(EValue::Session, TEXT("Sessão")));

	const TSharedRef<SVerticalBox> Context = SNew(SVerticalBox);
	AddRow(*Context, MakeRow(EValue::Zone, TEXT("Zona")));
	AddRow(*Context, MakeRow(EValue::Test, TEXT("Teste")));
	AddRow(*Context, MakeRow(EValue::Camera, TEXT("Câmera")));
	AddRow(*Context, MakeRow(EValue::TimeScale, TEXT("Escala de tempo")));
	AddRow(*Context, MakeRow(EValue::CollectionCost, TEXT("Custo da coleta")), true);
	AddRow(*Context,
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f, 0.0f, 1.0f)
		[
			MakeLabel(TEXT("Campos indisponíveis"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(UnavailableFields.Text, STextBlock)
			.Font(LabelFont())
			.ColorAndOpacity(FSlateColor(TextColor()))
			.WrapTextAt(PanelWidth - 2.0f * PanelPadding)
		],
		true);

	return SAssignNew(Panel, SBox)
		.WidthOverride(PanelWidth)
		[
			SNew(SBorder)
			.BorderImage(&PanelBrush)
			.Padding(FMargin(PanelPadding, 12.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					Header
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(SectionGap)
				[
					MakeHairline()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(PanelTelemetry, SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						BuildMovementSection()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(SectionGap)
					[
						MakeHairline()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						BuildFeetSection()
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(SectionGap)
					[
						MakeHairline()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						BuildAnimationSection()
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(PanelNoTelemetry, STextBlock)
					.Text(FText::FromString(TEXT("sem telemetria")))
					.Font(LabelFont())
					.ColorAndOpacity(FSlateColor(MutedColor()))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(SectionGap)
				[
					MakeHairline()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Context
				]
			]
		];
}

TSharedRef<SWidget> SHMDebugHUD::BuildLayerSection()
{
	using namespace HumanMotion::DebugHUDPrivate;

	// Os rótulos com duas ou três grandezas precisam de mais espaço que os valores.
	constexpr int32 LeanChars = 17;
	constexpr int32 PelvisChars = 22;

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddRow(*Box, MakeRow(EValue::LayerProfile, TEXT("Perfil de locomoção"), 22));
	AddRow(*Box, MakeRow(EValue::LayerGait, TEXT("Marcha")));
	AddRow(*Box, MakeRow(EValue::LayerSpeed, TEXT("Desejada / atual")));
	AddRow(*Box, MakeRow(EValue::LayerAcceleration, TEXT("Aceleração, cm/s²")));
	AddRow(*Box, MakeRow(EValue::LayerBraking, TEXT("Frenagem prevista")));
	AddRow(*Box, MakeRow(EValue::LayerLastStop, TEXT("Última parada")));
	AddRow(*Box, MakeRow(EValue::LayerLean, TEXT("Corpo: lateral / frente"), LeanChars));
	AddRow(*Box, MakeRow(EValue::LayerPelvis, TEXT("Pelve: fr. / dir. / alto"), PelvisChars));
	AddRow(*Box, MakeFeetRow(TEXT("Pés na camada de pose"), MakeColumnHeading(TEXT("esquerdo")), MakeColumnHeading(TEXT("direito"))));
	AddRow(*Box, MakeFeetRow(TEXT("Apoio"), MakeFootValue(LayerFeet[0].Support), MakeFootValue(LayerFeet[1].Support)));
	AddRow(*Box, MakeFeetRow(TEXT("Correção, cm"), MakeFootValue(LayerFeet[0].Lift), MakeFootValue(LayerFeet[1].Lift)));
	AddRow(*Box, MakeRow(EValue::LayerEffort, TEXT("Esforço")), true);
	AddRow(*Box, MakeRow(EValue::LayerBreath, TEXT("Respiração")), true);
	AddRow(*Box, MakeRow(EValue::LayerComponentCost, TEXT("Custo do componente")), true);
	AddRow(*Box, MakeRow(EValue::LayerNodeCost, TEXT("Custo do nó de pose")), true);
	return Box;
}

TSharedRef<SWidget> SHMDebugHUD::BuildControlsSection()
{
	using namespace HumanMotion::DebugHUDPrivate;

	constexpr int32 DetailChars = 26;

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddRow(*Box, MakeRow(EValue::LayerControls, TEXT("Regiões controladas")));
	for (FControlCells& Cells : ControlCells)
	{
		Cells.Label.MaxChars = 17;
		Cells.Detail.MaxChars = DetailChars;
		const TSharedRef<SWidget> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SAssignNew(Cells.Label.Text, STextBlock)
				.Font(LabelFont())
				.ColorAndOpacity(FSlateColor(TextColor()))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(DetailChars * CharWidth)
				[
					SAssignNew(Cells.Detail.Text, STextBlock)
					.Font(ValueFont())
					.ColorAndOpacity(FSlateColor(TextColor()))
					.Justification(ETextJustify::Right)
				]
			];
		Row->SetVisibility(EVisibility::Collapsed);
		Cells.Row = Row;
		AddRow(*Box, Row);
	}
	return Box;
}

TSharedRef<SWidget> SHMDebugHUD::BuildInteractionSection()
{
	// O motivo é uma frase, e o alvo, dois nomes: ocupam quase a linha inteira.
	constexpr int32 PhraseChars = 34;
	constexpr int32 MarginChars = 14;

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddRow(*Box, MakeRow(EValue::InteractionMode, TEXT("Modo de aproximação"), MarginChars));
	AddRow(*Box, MakeRow(EValue::InteractionStyle, TEXT("Estilo de alcance"), 22));
	AddRow(*Box, MakeRow(EValue::InteractionTarget, TEXT("Alvo"), PhraseChars));
	AddRow(*Box, MakeRow(EValue::InteractionClass, TEXT("Classe")));
	AddRow(*Box, MakeRow(EValue::InteractionReason, TEXT("Motivo"), PhraseChars));
	AddRow(*Box, MakeRow(EValue::InteractionState, TEXT("Estado")));
	AddRow(*Box, MakeRow(EValue::InteractionHand, TEXT("Mão")));
	AddRow(*Box, MakeRow(EValue::InteractionEffort, TEXT("Esforço")));
	AddRow(*Box, MakeRow(EValue::InteractionError, TEXT("Erro da palma")));
	AddRow(*Box, MakeRow(EValue::InteractionBalance, TEXT("Margem de equilíbrio"), MarginChars));
	AddRow(*Box, MakeRow(EValue::InteractionLast, TEXT("Último"), PhraseChars));
	AddRow(*Box, MakeRow(EValue::InteractionCandidates, TEXT("Candidatos")), true);
	AddRow(*Box, MakeRow(EValue::InteractionQueries, TEXT("Percepção"), PhraseChars - 4), true);
	AddRow(*Box, MakeRow(EValue::AwarenessCost, TEXT("Custo da percepção"), MarginChars), true);
	AddRow(*Box, MakeRow(EValue::ReachCost, TEXT("Custo do alcance"), MarginChars), true);
	AddRow(*Box, MakeRow(EValue::InteractionCost, TEXT("Custo da interação"), MarginChars), true);
	AddRow(*Box, MakeRow(EValue::PlanCost, TEXT("Último plano")), true);
	Box->AddSlot().AutoHeight().Padding(0.0f, 7.0f)
	[
		MakeHairline()
	];
	Box->SetVisibility(EVisibility::Collapsed);
	InteractionSection = Box;
	return Box;
}

TSharedRef<SWidget> SHMDebugHUD::BuildFeaturesSection()
{
	using namespace HumanMotion::DebugHUDPrivate;

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddRow(*Box, MakeRow(EValue::LayerFeatures, TEXT("Funcionalidades")));
	for (int32 Index = 0; Index < NumFeatures; ++Index)
	{
		FFeatureCells& Cells = FeatureCells[Index];
		// Sem espaço entre as linhas: o destaque da selecionada ocupa a altura inteira.
		Box->AddSlot().AutoHeight()
		[
			SAssignNew(Cells.Row, SBorder)
			.BorderImage(&FillBrush)
			.BorderBackgroundColor(FSlateColor(FLinearColor::Transparent))
			.Padding(FMargin(6.0f, 1.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 7.0f, 0.0f)
				[
					SAssignNew(Cells.Dot, SImage)
					.Image(&DotBrush)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(UHMDebugHUDWidget::GetFeatureName(static_cast<EHMLocomotionFeature>(Index)))
					.Font(LabelFont())
					.ColorAndOpacity(FSlateColor(TextColor()))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(Cells.State.Text, STextBlock)
					.Font(LabelFont())
				]
			]
		];
	}
	return Box;
}

TSharedRef<SWidget> SHMDebugHUD::BuildLocomotionPanel()
{
	using namespace HumanMotion::DebugHUDPrivate;

	const FMargin SectionGap(0.0f, 7.0f);

	return SAssignNew(LocomotionPanel, SBox)
		.WidthOverride(PanelWidth)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SBorder)
			.BorderImage(&PanelBrush)
			.Padding(FMargin(PanelPadding, 12.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					BuildLayerSection()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(SectionGap)
				[
					MakeHairline()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					BuildControlsSection()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(SectionGap)
				[
					MakeHairline()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					BuildInteractionSection()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					BuildFeaturesSection()
				]
			]
		];
}

TSharedRef<SWidget> SHMDebugHUD::BuildNotice()
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SAssignNew(NoticeBox, SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(PanelPadding, 8.0f))
		[
			SAssignNew(Notice.Text, STextBlock)
			.Font(LabelFont())
			.ColorAndOpacity(FSlateColor(TextColor()))
			.Justification(ETextJustify::Center)
			.WrapTextAt(520.0f)
		];
}

TSharedRef<SWidget> SHMDebugHUD::BuildPrompt()
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SAssignNew(PromptBox, SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(PanelPadding, 5.0f))
		.Visibility(EVisibility::Collapsed)
		[
			SAssignNew(Prompt.Text, STextBlock)
			.Font(LabelFont())
			.ColorAndOpacity(FSlateColor(TextColor()))
		];
}

TSharedRef<SWidget> SHMDebugHUD::BuildHelp()
{
	using namespace HumanMotion::DebugHUDPrivate;

	return SAssignNew(Help, SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(PanelPadding, 12.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				MakeLabel(TEXT("Atalhos"))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(HelpGrid, SGridPanel)
			]
		];
}

void SHMDebugHUD::SetMode(EHMHUDMode NewMode)
{
	Mode = NewMode;
	const bool bPanel = Mode == EHMHUDMode::Full || Mode == EHMHUDMode::Technical;
	Strip->SetVisibility(Mode == EHMHUDMode::Compact ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	Panel->SetVisibility(bPanel ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	for (const TSharedRef<SWidget>& Technical : TechnicalWidgets)
	{
		Technical->SetVisibility(Mode == EHMHUDMode::Technical ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
}

void SHMDebugHUD::SetHelpVisible(bool bVisible)
{
	Help->SetVisibility(bVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
}

void SHMDebugHUD::SetHelpLines(const TArray<FText>& Lines)
{
	using namespace HumanMotion::DebugHUDPrivate;

	bool bSame = Lines.Num() == ShownHelpLines.Num() && HelpGrid->GetChildren()->Num() > 0;
	for (int32 Index = 0; bSame && Index < Lines.Num(); ++Index)
	{
		bSame = Lines[Index].ToString().Equals(ShownHelpLines[Index], ESearchCase::CaseSensitive);
	}
	if (bSame)
	{
		return;
	}

	ShownHelpLines.Reset(Lines.Num());
	HelpGrid->ClearChildren();
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const FString& Line = ShownHelpLines.Add_GetRef(Lines[Index].ToString());
		FString Key;
		FString Description;
		if (!Line.Split(TEXT("\t"), &Key, &Description))
		{
			Description = Line;
		}
		HelpGrid->AddSlot(0, Index).Padding(0.0f, 2.0f, 16.0f, 2.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Key))
			.Font(ValueFont())
			.ColorAndOpacity(FSlateColor(TextColor()))
		];
		HelpGrid->AddSlot(1, Index).Padding(0.0f, 2.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Description))
			.Font(LabelFont())
			.ColorAndOpacity(FSlateColor(MutedColor()))
			.WrapTextAt(260.0f)
		];
	}
	if (Lines.IsEmpty())
	{
		HelpGrid->AddSlot(0, 0)
		[
			MakeLabel(TEXT("nenhum atalho registrado"))
		];
	}
}

void SHMDebugHUD::SetNotice(const FText& Text)
{
	Notice.Set(Text.ToString());
	NoticeBox->SetVisibility(Text.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SHMDebugHUD::PushSample(const FHMFrameSample& Sample)
{
	TOptional<float> Speed;
	TOptional<float> SlideLeft;
	TOptional<float> SlideRight;
	if (Sample.bValid)
	{
		Speed = static_cast<float>(Sample.HorizontalSpeed);
		if (Sample.FootLeft.Slide.bValid)
		{
			SlideLeft = static_cast<float>(Sample.FootLeft.Slide.SlideSpeed);
		}
		if (Sample.FootRight.Slide.bValid)
		{
			SlideRight = static_cast<float>(Sample.FootRight.Slide.SlideSpeed);
		}
	}
	SpeedGraph->Push(Sample.DeltaTime, Speed);
	SlideGraph->Push(Sample.DeltaTime, SlideLeft, SlideRight);
}

void SHMDebugHUD::ClearHistory()
{
	SpeedGraph->Clear();
	SlideGraph->Clear();
}

void SHMDebugHUD::Refresh(const FHMDebugHUDState& State)
{
	using namespace HumanMotion::DebugHUDPrivate;

	const bool bHasSample = State.Telemetry && State.Telemetry->GetTelemetryLevel() != EHMTelemetryLevel::Off && State.Telemetry->HasSample();
	const FHMFrameSample* Sample = bHasSample ? &State.Telemetry->GetLatestSample() : nullptr;
	const bool bPanel = Mode == EHMHUDMode::Full || Mode == EHMHUDMode::Technical;
	if (Mode == EHMHUDMode::Compact)
	{
		RefreshStrip(State, Sample);
	}
	else if (bPanel)
	{
		RefreshPanel(State, Sample);
	}

	const bool bLocomotionPanel = bPanel && State.Locomotion;
	LocomotionPanel->SetVisibility(bLocomotionPanel ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (bLocomotionPanel)
	{
		RefreshLocomotion(*State.Locomotion);
		RefreshControls(State.BodyControl);
		RefreshInteraction(State);
		RefreshFeatures(*State.Locomotion, State.SelectedFeature);
	}

	const FString Action = Mode != EHMHUDMode::Hidden ? DescribePrompt(State) : FString();
	Prompt.Set(Action);
	PromptBox->SetVisibility(Action.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void SHMDebugHUD::RefreshStrip(const FHMDebugHUDState& State, const FHMFrameSample* Sample)
{
	using namespace HumanMotion::DebugHUDPrivate;

	const bool bHasFrame = State.FrameMs > 0.0;
	StripFps.Set((bHasFrame ? Number(1000.0 / State.FrameMs, 0) : FString(Dash)) + TEXT(" fps"));
	StripFrameTime.Set((bHasFrame ? Number(State.FrameMs, 1) : FString(Dash)) + TEXT(" ms"));

	StripTelemetry->SetVisibility(Sample ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	StripNoTelemetry->SetVisibility(Sample ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	if (Sample)
	{
		StripSpeed.Set(Number(Sample->HorizontalSpeed, 0) + TEXT(" cm/s"));
		StripSpeedKmh.Set(Number(Sample->HorizontalSpeed * KmhPerCms, 1) + TEXT(" km/h"));
		StripLocomotion.Set(DescribeLocomotion(Sample->LocomotionType));
		RefreshFoot(*Sample, true, StripFeet[0]);
		RefreshFoot(*Sample, false, StripFeet[1]);
	}

	StripProfile->SetVisibility(State.Locomotion ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (State.Locomotion)
	{
		StripProfileName.Set(NameOrDash(State.Locomotion->GetState().Profile));
	}

	const bool bRecording = State.Telemetry && State.Telemetry->IsRecording();
	StripRecording->SetVisibility(bRecording ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (bRecording)
	{
		StripSessionTime.Set(Sample ? Clock(Sample->Time) : FString(Dash));
	}
}

void SHMDebugHUD::RefreshPanel(const FHMDebugHUDState& State, const FHMFrameSample* Sample)
{
	using namespace HumanMotion::DebugHUDPrivate;

	const UHMCharacterTelemetryComponent* Telemetry = State.Telemetry;
	SetValue(EValue::Frame, State.FrameMs > 0.0
		? Number(1000.0 / State.FrameMs, 0) + TEXT(" fps · ") + Number(State.FrameMs, 1) + TEXT(" ms")
		: FString(Dash));

	const bool bRecording = Telemetry && Telemetry->IsRecording();
	SetValue(EValue::Session, bRecording
		? FString(TEXT("gravando ")) + (Sample ? Clock(Sample->Time) : FString(Dash))
		: FString(TEXT("sem gravação")));
	Values[static_cast<int32>(EValue::Session)].Text->SetColorAndOpacity(FSlateColor(bRecording ? AccentColor() : MutedColor()));

	PanelTelemetry->SetVisibility(Sample ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	PanelNoTelemetry->SetVisibility(Sample ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	if (Telemetry)
	{
		SlideGraph->SetLimits(Telemetry->FootSlideSettings.ModerateSpeed, Telemetry->FootSlideSettings.SevereSpeed);
	}
	if (Sample)
	{
		RefreshMovement(*Sample);
		RefreshFoot(*Sample, true, PanelFeet[0]);
		RefreshFoot(*Sample, false, PanelFeet[1]);
		RefreshAnimation(*Sample);
	}

	SetValue(EValue::Zone, TextOrDash(State.Zone));
	const bool bUseSessionTest = State.Test.IsEmpty() && bRecording;
	SetValue(EValue::Test, bUseSessionTest ? NameOrDash(Telemetry->GetTestId()) : TextOrDash(State.Test));
	SetValue(EValue::Camera, TextOrDash(State.Camera));
	FString TimeScale = FString::SanitizeFloat(State.TimeScale, 0);
	TimeScale.ReplaceCharInline(TEXT('.'), TEXT(','));
	SetValue(EValue::TimeScale, TimeScale + TEXT("×"));

	if (Mode == EHMHUDMode::Technical)
	{
		SetValue(EValue::CollectionCost, Sample
			? Number(Telemetry->GetLastCollectionCostMs(), 3) + (Telemetry->GetTelemetryLevel() == EHMTelemetryLevel::Advanced ? TEXT(" ms, avançada") : TEXT(" ms, básica"))
			: FString(Dash));
		UnavailableFields.Set(Sample ? ListUnavailable(*Sample) : FString(Dash));
	}
}

void SHMDebugHUD::RefreshMovement(const FHMFrameSample& Sample)
{
	using namespace HumanMotion::DebugHUDPrivate;

	const FString Unavailable(Dash);
	SetValue(EValue::Locomotion, DescribeLocomotion(Sample.LocomotionType));
	SetValue(EValue::Speed, Number(Sample.HorizontalSpeed, 0) + TEXT(" cm/s · ") + Number(Sample.HorizontalSpeed * KmhPerCms, 1) + TEXT(" km/h"));
	SetValue(EValue::DesiredSpeed, Sample.Has(EHMDataField::DesiredSpeed) ? Number(Sample.DesiredSpeed, 0) + TEXT(" cm/s") : Unavailable);
	SetValue(EValue::Acceleration, Sample.bValid ? Number(Sample.TangentialAcceleration, 0, true) + TEXT(" cm/s²") : Unavailable);

	// Parado, ou sem osso raiz no esqueleto, o ângulo entre o corpo e a velocidade não existe.
	const bool bHasRoot = Sample.bValid && Sample.Has(EHMDataField::Root);
	const bool bMoving = Sample.HorizontalSpeed >= HumanMotion::Analysis::StopSpeedThreshold;
	SetValue(EValue::Direction, bHasRoot && bMoving ? Number(Sample.MovementAngle, 0, true) + TEXT("°") : Unavailable);

	if (Sample.bOnGround && Sample.Has(EHMDataField::FloorNormal))
	{
		FString Slope = Number(Sample.FloorSlope, 1) + TEXT("°");
		if (bMoving)
		{
			Slope += TEXT(", ao longo ") + Number(Sample.SlopeAlongMovement, 1, true) + TEXT("°");
		}
		SetValue(EValue::Slope, Slope);
	}
	else
	{
		SetValue(EValue::Slope, Unavailable);
	}
	SetValue(EValue::MovementMode, NameOrDash(Sample.MovementMode));

	if (Mode == EHMHUDMode::Technical)
	{
		SetValue(EValue::YawRate, Sample.bValid ? Number(Sample.YawRate, 0, true) + TEXT("°/s") : Unavailable);
		SetValue(EValue::RootOffset, bHasRoot ? Number(Sample.RootCapsuleOffset, 1) + TEXT(" cm") : Unavailable);
		SetValue(EValue::PelvisOffset, Sample.bValid && Sample.Has(EHMDataField::Pelvis) ? Number(Sample.PelvisCapsuleOffset, 1) + TEXT(" cm") : Unavailable);
	}
}

void SHMDebugHUD::RefreshAnimation(const FHMFrameSample& Sample)
{
	using namespace HumanMotion::DebugHUDPrivate;

	const FString Unavailable(Dash);
	const FHMAnimationState& Animation = Sample.Animation;
	SetValue(EValue::Database, Sample.Has(EHMDataField::ActiveDatabase) ? NameOrDash(Animation.DatabaseName) : Unavailable);
	SetValue(EValue::Animation, Sample.Has(EHMDataField::ActiveAnimation) ? NameOrDash(Animation.AnimationName) : Unavailable);

	if (Mode == EHMHUDMode::Technical)
	{
		SetValue(EValue::PlayRate, Sample.Has(EHMDataField::PlayRate) ? Number(Animation.PlayRate, 2) + TEXT("×") : Unavailable);
		SetValue(EValue::AnimationTime, Sample.Has(EHMDataField::ActiveAnimation) ? Number(Animation.AnimationTime, 2) + TEXT(" s") : Unavailable);
		SetValue(EValue::SearchCost, Sample.Has(EHMDataField::SearchCost) ? Number(Animation.SearchCost, 3) : Unavailable);
		SetValue(EValue::Blend, Sample.Has(EHMDataField::BlendInfo)
			? FString::Printf(TEXT("%d, principal %.0f%%"), Animation.NumBlendingAnimations, Animation.MainAnimationWeight * 100.0f)
			: Unavailable);
	}
}

void SHMDebugHUD::RefreshLocomotion(const UHMLocomotionComponent& Component)
{
	using namespace HumanMotion::DebugHUDPrivate;

	const FString Unavailable(Dash);
	const FHMLocomotionState& Motion = Component.GetState();
	SetValue(EValue::LayerProfile, NameOrDash(Motion.Profile));
	SetValue(EValue::LayerGait, FString(DescribeGait(Motion.Gait)) + (Motion.bHasInput
		? TEXT(" · entrada ") + Number(Motion.InputMagnitude * 100.0, 0) + TEXT("%")
		: FString(TEXT(" · sem entrada"))));
	SetValue(EValue::LayerSpeed, Number(Motion.DesiredSpeed, 0) + TEXT(" / ") + Number(Motion.CurrentSpeed, 0) + TEXT(" cm/s"));
	SetValue(EValue::LayerAcceleration, TEXT("frente ") + Number(Motion.LocalAcceleration.X, 0, true)
		+ TEXT(", lado ") + Number(Motion.LocalAcceleration.Y, 0, true));

	// "Casada": a frenagem foi ajustada à distância que falta na animação de parada.
	FString Braking = Number(Motion.PredictedStopDistance, 0) + TEXT(" cm");
	if (Motion.bBraking)
	{
		Braking += Motion.bStopMatched ? TEXT(", casada") : TEXT(", freando");
	}
	SetValue(EValue::LayerBraking, Braking);
	SetValue(EValue::LayerLastStop, Motion.LastStopTime > 0.0f
		? Number(Motion.LastStopDistance, 0) + TEXT(" cm em ") + Number(Motion.LastStopTime, 2) + TEXT(" s")
		: Unavailable);

	// Sem o nó de pose instalado, os zeros abaixo não seriam medidas.
	const bool bHasPose = Component.IsPoseLayerInstalled();
	const FHMBodyMechanicsOutput& Body = Component.GetBodyOutput();
	SetValue(EValue::LayerLean, bHasPose
		? Number(Body.LeanLateral, 1, true) + TEXT("° / ") + Number(Body.LeanForward, 1, true) + TEXT("°")
		: Unavailable);
	SetValue(EValue::LayerPelvis, bHasPose
		? Number(Body.PelvisOffset.X, 1, true) + TEXT(" / ") + Number(Body.PelvisOffset.Y, 1, true) + TEXT(" / ") + Number(Body.PelvisOffset.Z, 1, true) + TEXT(" cm")
		: Unavailable);

	const auto RefreshLayerFoot = [&](FLayerFootCells& Cells, float Contact, float Lift)
	{
		Cells.Support.Set(bHasPose ? Number(Contact, 2) + (Contact >= 0.5f ? TEXT(" apoio") : TEXT(" livre")) : Unavailable);
		Cells.Lift.Set(bHasPose ? Number(Lift, 1, true) : Unavailable);
	};
	RefreshLayerFoot(LayerFeet[0], Body.LeftContact, Body.LeftFootLift);
	RefreshLayerFoot(LayerFeet[1], Body.RightContact, Body.RightFootLift);

	if (Mode == EHMHUDMode::Technical)
	{
		SetValue(EValue::LayerEffort, Number(Motion.Effort * 100.0, 0) + TEXT("%"));
		SetValue(EValue::LayerBreath, Motion.BreathPeriod > 0.0f
			? TEXT("volume ") + Number(Motion.Breath * 100.0, 0) + TEXT("% · ") + Number(Motion.BreathPeriod, 1) + TEXT(" s")
			: Unavailable);
		SetValue(EValue::LayerComponentCost, Number(Component.GetLastTickCostMs(), 3) + TEXT(" ms"));
		SetValue(EValue::LayerNodeCost, bHasPose ? Number(Body.CostMs, 3) + TEXT(" ms") : Unavailable);
	}
}

void SHMDebugHUD::RefreshControls(const UHMBodyControlComponent* Component)
{
	using namespace HumanMotion::DebugHUDPrivate;

	TArray<FHMBodyControlStatus> Controls;
	if (Component)
	{
		Controls = Component->GetAllControls();
		Controls.RemoveAll([](const FHMBodyControlStatus& Status) { return Status.Phase == EHMBodyControlPhase::Finished; });
		Controls.StableSort([](const FHMBodyControlStatus& A, const FHMBodyControlStatus& B) { return A.Priority > B.Priority; });
	}

	FString Total(TEXT("nenhuma"));
	if (!Component)
	{
		Total = Dash;
	}
	else if (Controls.Num() > MaxShownControls)
	{
		Total = FString::Printf(TEXT("%d, exibindo %d"), Controls.Num(), MaxShownControls);
	}
	else if (!Controls.IsEmpty())
	{
		Total = FString::FromInt(Controls.Num());
	}
	SetValue(EValue::LayerControls, Total);

	for (int32 Index = 0; Index < MaxShownControls; ++Index)
	{
		FControlCells& Cells = ControlCells[Index];
		const bool bShown = Controls.IsValidIndex(Index);
		Cells.Row->SetVisibility(bShown ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		if (bShown)
		{
			const FHMBodyControlStatus& Status = Controls[Index];
			Cells.Label.Set(Status.Label.IsNone() ? FString(TEXT("sem nome")) : Status.Label.ToString());
			Cells.Detail.Set(FString::Printf(TEXT("%s p%d %.0f%% %s"), DescribeRegion(Status.Region), Status.Priority,
				Status.AppliedWeight * 100.0f, DescribePhase(Status.Phase)));
		}
	}
}

void SHMDebugHUD::RefreshInteraction(const FHMDebugHUDState& State)
{
	using namespace HumanMotion::DebugHUDPrivate;

	const bool bShown = State.HasInteraction();
	InteractionSection->SetVisibility(bShown ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (!bShown)
	{
		return;
	}

	const FString Unavailable(Dash);
	const UHMInteractionComponent& Interaction = *State.Interaction;
	const UHMReachComponent& Reach = *State.Reach;
	const FHMInteractionRecord& Record = Interaction.GetRecord();
	const FHMReachStatus& Status = Reach.GetStatus();
	const bool bInteracting = Interaction.IsInteracting();

	// Sem alvo escolhido, o que interessa é por que aquele para o qual o jogador olha não serve.
	const FHMInteractionCandidate* Candidate = State.Awareness->FindCandidate(bInteracting ? Record.Target : State.Awareness->GetSelected());
	if (!Candidate && !bInteracting)
	{
		Candidate = FindNearMiss(*State.Awareness);
	}
	const FHMInteractionPointRef Target = bInteracting ? Record.Target : Candidate ? Candidate->Ref : FHMInteractionPointRef();
	const FHMBodyReachSolution* Solution = Reach.IsActive() ? &Reach.GetSolution() : Candidate ? &Candidate->Reach : nullptr;
	const EHMReachReason Rejection = Candidate ? Candidate->Rejection : EHMReachReason::None;
	const EHMReachReason Reason = Rejection == EHMReachReason::None && Solution ? Solution->Reason : Rejection;
	const bool bReachable = Solution && Solution->IsReachable();

	SetValue(EValue::InteractionMode, FString::Printf(TEXT("%s, mão %s"), *UHMDebugHUDWidget::GetApproachModeName(Interaction.Defaults.Mode).ToString(),
		*UHMDebugHUDWidget::GetHandRuleName(Interaction.Defaults.Hand).ToString()));
	SetValue(EValue::InteractionStyle, NameOrDash(Reach.GetProfile().ProfileName));
	SetValue(EValue::InteractionTarget, Target.IsSet() ? Target.Describe() : Unavailable);
	SetValue(EValue::InteractionClass, Solution ? HumanMotion::Reach::ToString(Solution->Class) : Unavailable);
	SetValue(EValue::InteractionReason, Reason != EHMReachReason::None ? HumanMotion::Reach::ToString(Reason) : Unavailable);
	SetValue(EValue::InteractionState, HumanMotion::Reach::ToString(Record.State));
	SetValue(EValue::InteractionHand, bReachable ? HumanMotion::Reach::ToString(Solution->Hand) : Unavailable);
	SetValue(EValue::InteractionEffort, bReachable ? Number(Solution->Effort * 100.0, 0) + TEXT("%") : Unavailable);
	SetValue(EValue::InteractionBalance, bReachable ? Number(Solution->BalanceMargin, 1) + TEXT(" cm") : Unavailable);

	// Na ida, o erro deste instante; depois, a média do último contato. Na volta a mão se afasta de propósito.
	const bool bMeasuring = Status.Phase >= EHMInteractionState::Reaching && Status.Phase < EHMInteractionState::Retracting;
	SetValue(EValue::InteractionError, bMeasuring ? DescribeError(Status.LocationError, Status.AngleError)
		: Record.MaxError > 0.0f ? TEXT("média ") + DescribeError(Record.MeanError, Record.MeanAngle)
		: Unavailable);

	FString Last = Record.Id != 0 ? HumanMotion::Reach::ToString(Record.Outcome) : Unavailable;
	if (Record.Reason != EHMReachReason::None)
	{
		Last += TEXT(": ") + HumanMotion::Reach::ToString(Record.Reason);
	}
	SetValue(EValue::InteractionLast, Last);

	if (Mode == EHMHUDMode::Technical)
	{
		const TConstArrayView<FHMInteractionCandidate> Candidates = State.Awareness->GetCandidates();
		int32 NumAccepted = 0;
		for (const FHMInteractionCandidate& Item : Candidates)
		{
			NumAccepted += Item.Rejection == EHMReachReason::None ? 1 : 0;
		}
		const FHMPerceptionStats& Stats = State.Awareness->GetStats();
		SetValue(EValue::InteractionCandidates, FString::Printf(TEXT("%d de %d aceitos"), NumAccepted, Candidates.Num()));
		SetValue(EValue::InteractionQueries, FString::Printf(TEXT("%d cons. · %d aval. · "), Stats.Queries, Stats.Solves) + Number(Stats.UpdatesPerSecond, 0) + TEXT("/s"));
		SetValue(EValue::AwarenessCost, Stats.TotalUpdates > 0 ? Number(Stats.UpdateTime, 3) + TEXT(" ms") : Unavailable);
		SetValue(EValue::ReachCost, Number(Reach.GetLastTickCostMs(), 3) + TEXT(" ms"));
		SetValue(EValue::InteractionCost, Number(Interaction.GetLastTickCostMs(), 3) + TEXT(" ms"));
		SetValue(EValue::PlanCost, Interaction.GetLastPlanCostMs() > 0.0f
			? FString::Printf(TEXT("%d cons. · "), Interaction.GetLastPlanQueries()) + Number(Interaction.GetLastPlanCostMs(), 3) + TEXT(" ms")
			: Unavailable);
	}
}

void SHMDebugHUD::RefreshFeatures(const UHMLocomotionComponent& Component, EHMLocomotionFeature Selected)
{
	using namespace HumanMotion::DebugHUDPrivate;

	SetValue(EValue::LayerFeatures, Component.GetState().bPassthrough ? FString(TEXT("sem efeito no original")) : FString());
	for (int32 Index = 0; Index < NumFeatures; ++Index)
	{
		const EHMLocomotionFeature Feature = static_cast<EHMLocomotionFeature>(Index);
		const bool bEnabled = Component.IsFeatureEnabled(Feature);
		FFeatureCells& Cells = FeatureCells[Index];
		Cells.State.Set(bEnabled ? TEXT("ligado") : TEXT("desligado"));
		Cells.State.Text->SetColorAndOpacity(FSlateColor(bEnabled ? TextColor() : MutedColor()));
		Cells.Dot->SetColorAndOpacity(FSlateColor(bEnabled ? AccentColor() : HairlineColor()));
		Cells.Row->SetBorderBackgroundColor(FSlateColor(Feature == Selected ? AccentColor().CopyWithNewOpacity(0.28f) : FLinearColor::Transparent));
	}
}

void SHMDebugHUD::RefreshFoot(const FHMFrameSample& Sample, bool bLeft, FFootCells& Cells) const
{
	using namespace HumanMotion::DebugHUDPrivate;

	const FString Unavailable(Dash);
	const FHMFootSlideSample& Slide = bLeft ? Sample.FootLeft.Slide : Sample.FootRight.Slide;
	Cells.Dot->SetColorAndOpacity(FLinearColor(UHMDebugDrawComponent::GetSlideColor(Slide.State)));
	Cells.State.Set(DescribeFootState(Slide));
	Cells.Slide.Set(Slide.bValid ? Number(Slide.SlideSpeed, 1) : Unavailable);

	// Valor da curva quando ela existe; senão, só a decisão, dizendo que veio da altura da sola.
	const TCHAR* Decision = Slide.bInContact ? TEXT(" sim") : TEXT(" não");
	if (Sample.Has(bLeft ? EHMDataField::ContactCurveLeft : EHMDataField::ContactCurveRight))
	{
		Cells.Contact.Set(Number(bLeft ? Sample.Animation.ContactLeft : Sample.Animation.ContactRight, 2) + Decision);
	}
	else
	{
		Cells.Contact.Set(Slide.ContactSource == EHMContactSource::Geometric ? FString(TEXT("altura")) + Decision : Unavailable);
	}
	Cells.Drift.Set(Slide.bInContact && Slide.StanceTime > 0.0 ? Number(Slide.StanceDrift, 1) : Unavailable);
	Cells.SoleHeight.Set(Slide.bHasSoleHeight ? Number(Slide.SoleHeight, 1) : Unavailable);
}
