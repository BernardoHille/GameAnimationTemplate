// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Interaction/HMInteractionTypes.h"
#include "Interaction/HMPerception.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMSpatialQueries.h"
#include "HMSpatialAwarenessComponent.generated.h"

class UHMInteractionTargetComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHMSelectionChangedSignature, const FHMInteractionPointRef&, Previous, const FHMInteractionPointRef&, Current);

/** Custo da percepção, medido e não estimado. */
struct HUMANMOTION_API FHMPerceptionStats
{
	/** Consultas ao mundo e avaliações de alcance da última atualização. */
	int32 Queries = 0;
	int32 Solves = 0;
	/** Da última atualização inteira. ms. */
	float UpdateTime = 0.0f;
	/** Contada no último segundo. */
	float UpdatesPerSecond = 0.0f;
	int64 TotalUpdates = 0;
	int64 TotalQueries = 0;
};

/**
 * Percepção: que alvos estão por perto, o que é preciso para tocar cada um e qual deles o jogador quer. Não toca em nada: quem age é o
 * componente de interação, que também mede o corpo e o entrega aqui (SetBody). Sem corpo, não há candidatos.
 *
 * Atualiza menos quando não há nada por perto e mais durante uma interação, com um limite de consultas por vez. Personagens criados
 * juntos atualizam em quadros diferentes. Entre atualizações só guarda referências fracas: um alvo destruído nunca é acessado.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Spatial Awareness"))
class HUMANMOTION_API UHMSpatialAwarenessComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMSpatialAwarenessComponent();

	/** O que tapa a visão e o que o braço não atravessa. Personagens e paredes invisíveis ignoram Visibility. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Interaction")
	TEnumAsByte<ECollisionChannel> SightChannel = ECC_Visibility;

	/** O que detém a cápsula: piso, espaço para o corpo e caminho. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HumanMotion|Interaction")
	TEnumAsByte<ECollisionChannel> BodyChannel = ECC_Pawn;

	/** Também adota a mão dominante do perfil. Nulo = os valores padrão. */
	void SetProfile(const UHMReachProfile* NewProfile);
	/**
	 * Corpo em pé, no referencial de GetBodyFrame. Pode ser chamado a cada quadro. Forward: frente do corpo no mundo, para quem o mede pela
	 * animação, que numa virada chega depois da cápsula. Zero = a frente do ator.
	 */
	void SetBody(const FHMBodyGeometry& Body, const FVector& Forward = FVector::ZeroVector);
	/** Limites do corpo neste momento, se não são os do perfil: outro sistema pode ocupar o tronco. */
	void SetLimits(const FHMReachLimits& NewLimits);
	void SetHandChoice(const HumanMotion::Reach::FHandChoice& Choice) { Perception.SetHandChoice(Choice); }

	/** Com um UHMInteractionComponent no mesmo ator, o modo é o dele, copiado para cá a cada quadro: use SetMode lá. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void SetApproachMode(EHMApproachMode NewMode);

	/** Desligada, não custa nada, e o alvo escolhido é solto. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void SetPerceptionEnabled(bool bNewEnabled);

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	bool IsPerceptionEnabled() const { return bPerceptionEnabled; }

	/** Uma interação em preparo ou em andamento pede a taxa maior. A escolha continua a ser feita: quem age guarda o próprio alvo. */
	void SetInteracting(bool bNewInteracting) { bInteracting = bNewInteracting; }

	/** Atualiza no próximo tick, conferindo de novo a visão. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Interaction")
	void RequestRefresh();

	/** Os da última atualização. A vista vale até a próxima: não guardar. */
	TConstArrayView<FHMInteractionCandidate> GetCandidates() const { return Perception.GetCandidates(); }
	/** Nulo se o ponto não está entre os candidatos ou se o alvo foi destruído. */
	const FHMInteractionCandidate* FindCandidate(const FHMInteractionPointRef& Ref) const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	FHMInteractionPointRef GetSelected() const { return Perception.GetSelected(); }

	/**
	 * É o último ato de uma atualização: quem o recebe pode desligar a percepção ou destruir o personagem. Previous pode ser de um alvo já
	 * destruído. Não é disparado quando o próprio personagem sai do jogo.
	 */
	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Interaction")
	FHMSelectionChangedSignature OnSelectionChanged;

	/** Referencial do corpo no mundo: origem nos pés, X = frente dada em SetBody ou a do ator, sempre na horizontal, escala 1. */
	FTransform GetBodyFrame() const;
	/** Consultas que ignoram o personagem e tudo o que está preso a ele. Só chamar com o componente num mundo. */
	FHMSpatialQueries MakeQueries(ECollisionChannel Channel, int32 Budget) const;

	const FHMPerceptionStats& GetStats() const { return Stats; }
	/** Para o debug: guarda as consultas de visão da última atualização. */
	void SetRecordQueries(bool bNewRecord);
	TConstArrayView<FHMSpatialQueryRecord> GetQueryRecords() const { return QueryRecords; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	const UHMReachProfile& GetProfile() const;
	/** Algum candidato deixou de existir desde a última atualização. */
	bool HasLostTarget() const;
	void CopyPoints(const FTransform& Frame, float Radius);
	FVector GetEyes(const FTransform& Frame) const;
	void UpdatePerception(double Elapsed);

	UPROPERTY(Transient)
	TObjectPtr<const UHMReachProfile> Profile;
	TOptional<FHMReachLimits> Limits;

	UPROPERTY(EditAnywhere, Category = "HumanMotion|Interaction")
	bool bPerceptionEnabled = true;

	bool bInteracting = false;
	bool bRecordQueries = false;
	EHMApproachMode Mode = EHMApproachMode::Assisted;
	/** Horizontal e unitária, ou zero. */
	FVector BodyForward = FVector::ZeroVector;

	HumanMotion::Perception::FPerception Perception;
	HumanMotion::Perception::FUpdateClock Clock;
	/** Reaproveitados a cada atualização, e esvaziados no fim dela: apontam para objetos que podem ser destruídos depois. */
	TArray<UHMInteractionTargetComponent*, TInlineAllocator<16>> NearTargets;
	TArray<HumanMotion::Perception::FPoint> Points;

	TArray<FHMSpatialQueryRecord> QueryRecords;
	FHMPerceptionStats Stats;
	double RateWindow = 0.0;
	int32 UpdatesInWindow = 0;
	uint32 SeenRevision = 0;
};
