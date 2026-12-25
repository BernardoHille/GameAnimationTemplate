// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "HMLabDirector.generated.h"

class ACameraActor;
class AHMLabZone;
class APlayerController;
class FViewport;
class UHMCharacterTelemetryComponent;
class UHMDebugDrawComponent;
class UHMDebugHUDWidget;
class UHMSkeletonProfile;
class UInputAction;
class UInputMappingContext;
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

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Lab")
	UHMDebugHUDWidget* GetHUD() const { return HUD; }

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

	/** Câmera e escala de tempo em vigor a partir de uma imagem da sequência. */
	struct FCaptureMark
	{
		int32 Image = 0;
		EHMReviewCamera Camera = EHMReviewCamera::Gameplay;
		float TimeScale = 1.0f;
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
	/** Única regra que decide a profundidade da coleta: o que HUD, visuais e gravação exigem, nunca abaixo do nível do dono. */
	void UpdateTelemetryLevel();
	void FinishRecording();

	void UpdateCamera(float DeltaSeconds);
	FCameraPose ComputeCameraPose(const APawn& Pawn) const;
	void RestoreGameplayView(float BlendTime);
	bool ResolveObservationZone();
	void UpdateCurrentZone();

	void RefreshHUDTexts();
	void RefreshHelpLines();

	void StartCapture();
	void UpdateCapture();
	void StopCapture();
	void WriteCaptureInfo() const;
	void NoteCaptureState();
	void MarkRecordedSessions();
	void HandleViewportRendered(FViewport* Viewport);
	void HandleScreenshotProcessed();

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

	TWeakObjectPtr<AHMLabZone> CurrentZone;
	/** Última zona visitada: a câmera fixa continua nela quando o personagem sai. */
	TWeakObjectPtr<AHMLabZone> ObservationZone;
	TWeakObjectPtr<APawn> ConfiguredPawn;
	TWeakObjectPtr<UHMCharacterTelemetryComponent> Telemetry;
	TWeakObjectPtr<UHMDebugDrawComponent> DebugDraw;

	EHMReviewCamera Camera = EHMReviewCamera::Gameplay;
	FVector SmoothedTarget = FVector::ZeroVector;
	double SmoothedYaw = 0.0;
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
	bool bManualRecording = false;
	/** Nível que o componente tinha (ou recebeu de outro sistema) e nível que o diretor aplicou por último. */
	EHMTelemetryLevel BaselineLevel = EHMTelemetryLevel::Off;
	EHMTelemetryLevel AppliedLevel = EHMTelemetryLevel::Off;
	float InitialTimeScale = 1.0f;

	bool bCapturing = false;
	bool bImagePending = false;
	int32 CapturedFrames = 0;
	int32 SkippedFrames = 0;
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
	bool bPreviousUseFixedTimeStep = false;
	double PreviousFixedDeltaTime = 0.0;
};
