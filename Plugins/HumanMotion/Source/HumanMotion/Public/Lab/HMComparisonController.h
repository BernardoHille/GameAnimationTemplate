// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "HMComparisonController.generated.h"

/**
 * Conduz o personagem de comparação do laboratório: repete nele, no mesmo quadro, as entradas que o jogador acabou de dar ao seu.
 *
 * Ordem no quadro: movimento do jogador -> este controlador -> tudo o que atualiza no personagem conduzido.
 * Repete o que todo personagem tem: rotação de controle, vetor de movimento, pulo e agachamento. O resto do estado de entrada
 * (correr, mirar) vem das variáveis indicadas em Follow. Ações próprias do jogo, como a transposição de obstáculos, não são repetidas.
 */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class HUMANMOTION_API AHMComparisonController : public AController
{
	GENERATED_BODY()

public:
	/** Passa a repetir InLeader. Chamar depois de Possess. Variables são copiadas todo quadro, se existirem nas duas classes. */
	void Follow(APawn& InLeader, const TArray<FName>& Variables);

	/** Copia de Source para Target as variáveis de Names que existem com o mesmo tipo nos dois. */
	static void CopyVariables(const APawn& Source, APawn& Target, TConstArrayView<FName> Names);

	virtual void Tick(float DeltaSeconds) override;
	/** A rotação é a da câmera do jogador: há personagens que miram por ela, e não pela rotação de controle. */
	virtual void GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const override;

protected:
	virtual void OnPossess(APawn* InPawn) override;

private:
	void MirrorJumpAndCrouch(const APawn& Source, APawn& Target);

	TWeakObjectPtr<APawn> Leader;
	TArray<FName> MirroredVariables;
	bool bLeaderWasJumping = false;
};
