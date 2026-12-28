// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Interaction/HMInteractionTypes.h"
#include "HMInteractionDebugComponent.generated.h"

class AHUD;
class UHMBodyControlComponent;
class UHMInteractionComponent;
class UHMLocomotionComponent;
class UHMReachComponent;
class UHMSpatialAwarenessComponent;

/**
 * Visualizações independentes. O alvo em foco é o da interação em andamento ou, sem ela, o selecionado.
 * Não é BlueprintType porque são mais de oito, e um enum de Blueprint só tem oito bits; lá, a máscara é um inteiro.
 */
UENUM(meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EHMInteractionDrawFlags : uint16
{
	None = 0 UMETA(Hidden),
	/** Cor pela classe do alcance, cinza se rejeitado; com nota, distância, classe e motivo. */
	Candidates = 1 << 0,
	/** Ombros e o alcance dos braços, confortável e máximo, na cor da classe do alvo em foco. */
	Reach = 1 << 1,
	/** Do último planejamento: escolhida em verde, alcançáveis em azul, recusadas pelo mundo em vermelho, sem alcance em cinza. */
	Stances = 1 << 2,
	/** Previsto em ciano e percorrido em violeta. O percorrido fica até o próximo alcance. */
	Path = 1 << 3,
	/** Alvo com a normal e palma medida na pose final, com a distância entre os dois. */
	Contact = 1 << 4,
	/** Ombro, cotovelo e punho calculados, e não os da pose. */
	Arm = 1 << 5,
	/** Base de apoio e centro de massa previsto com a mão no alvo. Sem alvo ao alcance, o do corpo em pé. */
	Balance = 1 << 6,
	/** Para onde o rosto aponta na pose final e, enquanto olha, a linha até o alvo. */
	Gaze = 1 << 7,
	/** Consultas de visão da última atualização da percepção: livres em verde, barradas em vermelho. */
	Queries = 1 << 8,
	All = (1 << 9) - 1 UMETA(Hidden),
};
ENUM_CLASS_FLAGS(EHMInteractionDrawFlags);

/**
 * Desenha o que a percepção, o alcance e a interação de um personagem já calcularam. Não mede nada e não toca nele: a única coisa que muda
 * nos componentes é a gravação das posições e das consultas, ligada só enquanto a camada correspondente aparece.
 * Sem nenhuma camada, não tem tick nem delegate.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Interaction Debug"))
class HUMANMOTION_API UHMInteractionDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMInteractionDebugComponent();

	/** Combinação de EHMInteractionDrawFlags. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Debug")
	void SetDrawFlags(UPARAM(meta = (Bitmask, BitmaskEnum = "/Script/HumanMotion.EHMInteractionDrawFlags")) int32 NewFlags);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Debug")
	int32 GetDrawFlags() const { return DrawFlags; }

	/** Passa à próxima vista: nenhuma, essencial, aproximação, corpo, tudo. Devolve o nome dela. Uma combinação avulsa volta a nenhuma. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Debug")
	FText CycleView();

	/** Personagem observado. Nulo = o dono do componente. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Debug")
	void SetCharacter(AActor* NewCharacter);

	/** Osso cuja rotação diz para onde o rosto aponta. Sem ele, só a linha do olhar é desenhada. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Debug")
	FName HeadBone = TEXT("head");

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Bind();
	void Unbind();
	/** Liga e desliga nos componentes a gravação que as camadas atuais exigem. Só desliga o que ele mesmo ligou. */
	void UpdateRecording(int32 Flags);
	/** Depois de toda a pose do quadro, e também em pausa: as primitivas duram um quadro só. */
	void HandleWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds);

	FHMInteractionPointRef GetFocus() const;
	/** Avaliação do alcance em andamento ou, parado, a do alvo em foco, com o referencial dela. Nulo se ele não é alcançável daqui. */
	const FHMBodyReachSolution* FindSolution(FTransform& OutBodyToWorld) const;
	/** Rosto na pose final, no mundo. */
	bool GetFace(FVector& OutLocation, FVector& OutDirection) const;

	void DrawCandidates(const UWorld& World) const;
	void DrawReach(const UWorld& World) const;
	void DrawStances(const UWorld& World) const;
	void DrawPath(const UWorld& World);
	void DrawContact(const UWorld& World) const;
	void DrawArm(const UWorld& World) const;
	void DrawBalance(const UWorld& World) const;
	void DrawGaze(const UWorld& World) const;
	void DrawQueries(const UWorld& World) const;
	/** Fica na tela até ClearTexts, como as linhas ficam até a viewport ser desenhada. */
	void PaintText(const FVector& Location, const FString& Text, const FColor& Color) const;
	void ClearTexts();

	UPROPERTY(EditAnywhere, Category = "HumanMotion|Debug", meta = (AllowPrivateAccess = "true", Bitmask, BitmaskEnum = "/Script/HumanMotion.EHMInteractionDrawFlags"))
	int32 DrawFlags = 0;

	TWeakObjectPtr<AActor> Character;
	TWeakObjectPtr<UHMInteractionComponent> Interaction;
	TWeakObjectPtr<UHMReachComponent> Reach;
	TWeakObjectPtr<UHMSpatialAwarenessComponent> Awareness;
	TWeakObjectPtr<UHMLocomotionComponent> Locomotion;
	TWeakObjectPtr<UHMBodyControlComponent> BodyControl;
	/** Onde os textos estão. */
	TWeakObjectPtr<AHUD> TextHUD;
	FDelegateHandle TickEndHandle;
	bool bRecordingStances = false;
	bool bRecordingQueries = false;
	/** Reaproveitado a cada quadro. */
	TArray<FVector> PathPoints;
};
