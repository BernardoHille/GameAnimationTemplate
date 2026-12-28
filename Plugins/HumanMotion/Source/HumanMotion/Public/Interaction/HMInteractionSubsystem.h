// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/HMInteractionTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "HMInteractionSubsystem.generated.h"

class UHMInteractionTargetComponent;

/**
 * Lista dos alvos do mundo. Cada um se inscreve ao ser registrado, e a percepção pergunta quem está por perto sem percorrer os
 * atores do nível.
 *
 * A busca percorre a lista comparando distâncias: para as centenas de alvos de um nível isso custa menos que manter uma grade, que
 * teria de acompanhar cada objeto móvel.
 */
UCLASS()
class HUMANMOTION_API UHMInteractionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(UHMInteractionTargetComponent& Target);
	void Unregister(UHMInteractionTargetComponent& Target);

	/** Componentes com algum ponto a até Radius de Location. Reaproveita a memória de OutTargets. */
	void FindNear(const FVector& Location, float Radius, TArray<UHMInteractionTargetComponent*, TInlineAllocator<16>>& OutTargets) const;

	UFUNCTION(BlueprintPure, Category = "HumanMotion|Interaction")
	int32 GetNumTargets() const { return Targets.Num(); }

	/** Muda quando um alvo entra ou sai: quem guarda candidatos sabe que precisa refazer a lista. */
	uint32 GetRevision() const { return Revision; }

private:
	TArray<TWeakObjectPtr<UHMInteractionTargetComponent>> Targets;
	uint32 Revision = 0;
};
