// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/HMInteractionTypes.h"
#include "Locomotion/HMLocomotionTypes.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "HMLabDirector.generated.h"

class ACameraActor;
class AHMComparisonController;
class AHMLabZone;
class AHMTouchTarget;
class APlayerController;
class FViewport;
class UHMCharacterTelemetryComponent;
class UHMDebugDrawComponent;
class UHMDebugHUDWidget;
class UHMInteractionComponent;
class UHMInteractionDebugComponent;
class UHMLocomotionComponent;
class UHMReachComponent;
class UHMSkeletonProfile;
class UHMSpatialAwarenessComponent;
class UInputAction;
class UInputMappingContext;
class UTextRenderComponent;
struct FKey;

UENUM(BlueprintType)
enum class EHMReviewCamera : uint8
{
	/** Câmera original do personagem. */
	Gameplay,
	Side,
	Front,
	Rear,
	Top,
	ThreeQuarter,
	FeetCloseUp,
	/** Acompanha a posição sem girar com o personagem. */
	Follow,
	/** Câmera fixa da zona atual. */
	Observation,
	Count UMETA(Hidden)
};

/**
 * Operação do laboratório durante o PIE: teleporte, câmeras, tempo, HUD, gravação e ajuda. Colocar um no mapa.
 * Só acrescenta um contexto de entrada próprio; não modifica o PlayerController nem o personagem.
 *
 * Teclas (nenhuma é usada pelo template ou reservada pelo PIE):
 *   1-9 zonas | 0 início | Backspace reiniciar ponto | V câmera | T tempo | U HUD | O visuais técnicos
 *   K gravar telemetria | P sequência de imagens | H ajuda
 *   L próximo perfil de locomoção | I escolher funcionalidade | Y ligar ou desligar a escolhida
 *   B demonstração do braço direito | G personagem de comparação ao lado do jogador
 *   F tocar o alvo ou soltar | X cancelar | Z modo de aproximação | Q estilo de alcance | . mão | , visuais da interação
 * No controle: direcional para cima toca ou solta, para baixo cancela.
 */
UCLASS()
class HUMANMOTION_API AHMLabDirector : public AActor
{
	GENERATED_BODY()

public:
	AHMLabDirector();

	/** Widget do HUD. Vazio usa UHMDebugHUDWidget diretamente. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab")
	TSoftClassPtr<UHMDebugHUDWidget> HUDClass;

	/** Esqueleto e convenção das curvas de um personagem sem componente de telemetria próprio, que o laboratório observa. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab")
	TObjectPtr<UHMSkeletonProfile> FallbackSkeletonProfile;

	/** Quadros por segundo de jogo nas sequências de imagens. O passo de tempo é fixo: nenhum quadro é perdido. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab", meta = (ClampMin = "5", ClampMax = "60"))
	int32 CaptureFrameRate = 30;

	/** Duração máxima do vídeo resultante. Com o tempo dilatado, cobre proporcionalmente menos tempo de jogo. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab", meta = (ClampMin = "1", ClampMax = "30"))
	float MaxCaptureSeconds = 10.0f;

	/** Resolução das imagens, qualquer que seja o tamanho da janela. Zero = a da janela. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab", meta = (ClampMin = "0", ClampMax = "3840"))
	FIntPoint CaptureSize = FIntPoint(1920, 1080);

	/** Personagem criado ao lado do jogador para repetir as mesmas entradas, em geral o original. Vazio = comparação indisponível. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab")
	TSoftClassPtr<APawn> ComparisonPawnClass;

	/**
	 * Variáveis do personagem copiadas para o de comparação todo quadro, se existirem com o mesmo tipo nos dois. Só estado de
	 * entrada: copiar o que a locomoção decide (a marcha, por exemplo) levaria para o original o que se quer comparar.
	 */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab")
	TArray<FName> MirroredVariables;

	/** Posição em relação ao jogador, no referencial dele: X = frente, Y = direita. */
	UPROPERTY(EditAnywhere, Category = "HumanMotion|Lab", meta = (Units = "cm"))
	FVector ComparisonOffset = FVector(0.0, 250.0, 0.0);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab", meta = (WorldContext = "WorldContextObject"))
	static AHMLabDirector* Get(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	bool TeleportToZone(int32 ZoneNumber);

	/** Volta ao PlayerStart. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void TeleportHome();

	/** Volta ao último ponto de teleporte. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void RestartFromLastPoint();

	/** Transform com os PÉS do personagem na origem. Zera a velocidade e avisa a telemetria. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	bool TeleportPlayer(const FTransform& FeetTransform);

	/**
	 * Recomeça a animação, com o corpo alinhado à cápsula. Para depois de um teleporte: o nó de raiz do template guarda a torção do corpo
	 * em relação a ela, e o personagem chegaria virado para outro lado.
	 */
	static void AlignBody(APawn& Pawn);

	/**
	 * Só muda o ponto de vista. A entrada de movimento continua relativa à rotação de controle, não à câmera de revisão:
	 * "frente" é a mesma direção em todas elas, e a locomoção observada é a mesma do jogo.
	 */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void SetReviewCamera(EHMReviewCamera Camera);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	EHMReviewCamera GetReviewCamera() const { return Camera; }

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleCamera();

	/** 1, 0.5, 0.25, 0.1. Não usar em medições de desempenho. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void SetTimeScale(float Scale);

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleTimeScale();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleHUDMode();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ToggleTechnicalVisuals();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ToggleRecording();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ToggleHelp();

	/** Próximo perfil do UHMLocomotionComponent do jogador. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleLocomotionProfile();

	/** Muda a funcionalidade sobre a qual ToggleSelectedFeature age. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void SelectNextFeature();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ToggleSelectedFeature();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	EHMLocomotionFeature GetSelectedFeature() const { return SelectedFeature; }

	/** Ergue ou devolve o braço direito pelo UHMBodyControlComponent do jogador. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ToggleBodyControlDemo();

	/** Toca o alvo selecionado ou, com a mão nele, solta. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void Interact();

	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CancelInteraction();

	/** Manual, assistido, automático. Vale a partir do próximo pedido. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleApproachMode();

	/** Mão automática, só a esquerda, só a direita. Vale a partir do próximo pedido. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleHand();

	/** Próximo dos Profiles do UHMReachComponent do jogador. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleReachProfile();

	/** Próxima vista do UHMInteractionDebugComponent. Continua a mesma quando o personagem é trocado. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void CycleInteractionView();

	/** Cria ou remove o personagem de comparação. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ToggleComparison();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	APawn* GetComparisonPawn() const { return ComparisonPawn; }

	/** Inicia ou encerra uma sequência PNG numerada em Saved/HumanMotion/Videos/<nome>. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Lab")
	void ToggleImageSequence();

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	bool IsCapturingSequence() const { return bCapturing; }

	/** Zona que contém o jogador, ou nullptr. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	AHMLabZone* GetCurrentZone() const { return CurrentZone.Get(); }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	const TArray<AHMLabZone*>& GetZones() const { return ObjectPtrDecay(Zones); }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	UHMCharacterTelemetryComponent* GetTelemetry() const;

	/** Do personagem do jogador; nullptr no original. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	UHMLocomotionComponent* GetLocomotion() const;

	/** Do personagem do jogador; nullptr em quem não interage. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	UHMInteractionComponent* GetInteraction() const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	UHMReachComponent* GetReach() const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	UHMDebugHUDWidget* GetHUD() const { return HUD; }
	TConstArrayView<FName> GetMirroredVariables() const { return MirroredVariables; }

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	float GetTimeScale() const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FCameraPose
	{
		FVector Location = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		float FieldOfView = 75.0f;
	};

	/** O que estava em vigor a partir de uma imagem da sequência. */
	struct FCaptureMark
	{
		int32 Image = 0;
		EHMReviewCamera Camera = EHMReviewCamera::Gameplay;
		float TimeScale = 1.0f;
		/** Falso no personagem original: perfil e máscara não existem. */
		bool bHasLocomotion = false;
		FName Profile;
		int32 FeatureMask = 0;
		bool bComparison = false;
	};

	/** Espera o PlayerController local e então cria entrada, HUD e câmera. Verdadeiro quando pronto. */
	bool TryInitialize();
	void CreateInput();
	UInputAction* AddKey(const FKey& Key, TFunction<void()> Handler);
	void EnsureMappingContext();
	/** Desfaz TryInitialize e restaura tudo que foi alterado. Seguro em qualquer estado. */
	void Shutdown();

	void ConfigurePawn(APawn* Pawn);
	/** Devolve ao personagem anterior o nível de telemetria e os visuais que ele tinha. */
	void ReleasePawn();
	void ConfigureInteraction(APawn& Pawn);
	void ReleaseInteraction();
	/** Única regra que decide a profundidade da coleta: o que HUD, visuais e gravação exigem, nunca abaixo do nível do dono. */
	void UpdateTelemetryLevel();
	void FinishRecording();

	void UpdateCamera(float DeltaSeconds);
	FCameraPose ComputeCameraPose(const APawn& Pawn) const;
	/** Do jogador ao personagem de comparação, no plano e em eixos do mundo. Zero sem comparação. */
	FVector GetComparisonSeparation(const APawn& Pawn) const;
	void RestoreGameplayView(float BlendTime);
	bool ResolveObservationZone();
	void UpdateCurrentZone();

	void RefreshHUDTexts();
	void RefreshHelpLines();

	/** Responde a uma tecla no HUD, em qualquer modo. */
	void ShowNotice(const FText& Text) const;
	/** O componente de locomoção do jogador, ou nullptr depois de avisar que ele não existe. */
	UHMLocomotionComponent* RequireLocomotion() const;
	/** O mesmo para a interação. */
	UHMInteractionComponent* RequireInteraction() const;

	UFUNCTION()
	void HandleSelectionChanged(const FHMInteractionPointRef& Previous, const FHMInteractionPointRef& Current);
	/** Acende o objeto do ponto escolhido e apaga o anterior. Um objeto pode ter vários pontos. */
	void HighlightTarget(const FHMInteractionPointRef& Selected);

	bool SpawnComparison();
	/** Põe o personagem de comparação ao lado do ponto em que estão os pés do jogador, do lado em que houver espaço. */
	void PlaceComparison(const FTransform& LeaderFeet, bool bOnFloor);
	/** Rótulos sobre as cabeças, e a limpeza se o personagem de comparação sair do mapa. */
	void UpdateComparison();
	void DestroyComparison();
	UTextRenderComponent* CreateLabel();
	void UpdateLabel(UTextRenderComponent* Label, const APawn& Pawn) const;

	void StartCapture();
	void UpdateCapture();
	void StopCapture();
	void WriteCaptureInfo() const;
	FCaptureMark DescribeCaptureState() const;
	void NoteCaptureState();
	void MarkRecordedSessions();
	void HandleViewportRendered(FViewport* Viewport);
	void HandleScreenshotProcessed();
	void SaveImageInBackground(FViewport& Viewport);
	void FinishImageWrite();

	UPROPERTY(Transient)
	TArray<TObjectPtr<AHMLabZone>> Zones;

	UPROPERTY(Transient)
	TObjectPtr<APlayerController> Controller;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> ReviewCameraActor;

	UPROPERTY(Transient)
	TObjectPtr<UHMDebugHUDWidget> HUD;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> Actions;

	/** Usados quando o personagem não tem componentes próprios, para poder inspecionar qualquer pawn sem modificá-lo. */
	UPROPERTY(Transient)
	TObjectPtr<UHMCharacterTelemetryComponent> FallbackTelemetry;

	UPROPERTY(Transient)
	TObjectPtr<UHMDebugDrawComponent> FallbackDebugDraw;

	UPROPERTY(Transient)
	TObjectPtr<UHMInteractionDebugComponent> FallbackInteractionDebug;

	UPROPERTY(Transient)
	TObjectPtr<APawn> ComparisonPawn;

	UPROPERTY(Transient)
	TObjectPtr<AHMComparisonController> ComparisonController;

	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> PlayerLabel;

	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> ComparisonLabel;

	TWeakObjectPtr<AHMLabZone> CurrentZone;
	/** Última zona visitada: a câmera fixa continua nela quando o personagem sai. */
	TWeakObjectPtr<AHMLabZone> ObservationZone;
	TWeakObjectPtr<APawn> ConfiguredPawn;
	TWeakObjectPtr<UHMCharacterTelemetryComponent> Telemetry;
	TWeakObjectPtr<UHMDebugDrawComponent> DebugDraw;
	TWeakObjectPtr<UHMInteractionDebugComponent> InteractionDebug;
	TWeakObjectPtr<UHMSpatialAwarenessComponent> Awareness;
	TWeakObjectPtr<AHMTouchTarget> HighlightedTarget;

	EHMReviewCamera Camera = EHMReviewCamera::Gameplay;
	FVector SmoothedTarget = FVector::ZeroVector;
	double SmoothedYaw = 0.0;
	/** Lado das câmeras laterais: 1 à direita do jogador, -1 à esquerda. Sempre o oposto ao do personagem de comparação. */
	double CameraSide = 1.0;
	bool bCameraNeedsSnap = true;
	bool bBlendIntoReview = false;
	FCameraPose CameraPose;
	FCameraPose CameraBlendStart;
	double CameraBlendRemaining = 0.0;

	FTransform HomeTransform;
	FTransform LastPoint;
	bool bInitialized = false;
	bool bTechnicalVisuals = false;
	bool bDebugDrawBaseline = false;
	/** Camadas escolhidas aqui e as que o componente do personagem já tinha. */
	int32 InteractionDrawFlags = 0;
	int32 InteractionDrawBaseline = 0;
	bool bManualRecording = false;
	bool bComparisonActive = false;
	/** A viewport do jogo foi posta em CaptureSize e precisa voltar a acompanhar a janela. */
	bool bViewportResized = false;
	EHMLocomotionFeature SelectedFeature = EHMLocomotionFeature::Inertia;
	/** Nível que o componente tinha (ou recebeu de outro sistema) e nível que o diretor aplicou por último. */
	EHMTelemetryLevel BaselineLevel = EHMTelemetryLevel::Off;
	EHMTelemetryLevel AppliedLevel = EHMTelemetryLevel::Off;
	float InitialTimeScale = 1.0f;

	bool bCapturing = false;
	bool bImagePending = false;
	int32 CapturedFrames = 0;
	int32 SkippedFrames = 0;
	int32 FailedImages = 0;
	TArray<TFuture<bool>> ImageWrites;
	int32 ActiveFrameRate = 0;
	int32 CaptureFrameLimit = 0;
	uint64 CaptureStartFrame = 0;
	FIntPoint CaptureResolution = FIntPoint::ZeroValue;
	FString CaptureDirectory;
	FString CaptureExtension;
	FString PendingImage;
	TArray<FCaptureMark> CaptureMarks;
	TArray<FString> CapturedSessions;
	FDelegateHandle ViewportRenderedHandle;
	FDelegateHandle ScreenshotProcessedHandle;
};
