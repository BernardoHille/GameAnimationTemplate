// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Locomotion/HMCharacterLocomotionProfile.h"

class UAnimInstance;

/**
 * Aplica os FHMAnimPropertyOverride de um perfil a uma instância e devolve os valores originais. Só na game thread, antes de
 * a malha atualizar a animação do quadro.
 */
class HUMANMOTION_API FHMAnimPropertyOverrides
{
public:
	/** Restaura o que estava aplicado e aplica os pedidos cuja funcionalidade passa no filtro. Devolve quantos falharam. */
	int32 Apply(UAnimInstance* Instance, TConstArrayView<FHMAnimPropertyOverride> Overrides, TFunctionRef<bool(EHMLocomotionFeature)> IsEnabled);

	/** Devolve os valores originais à instância em que foram aplicados, se ela ainda existir. */
	void Restore();

	/** Instância em que os valores estão aplicados. */
	UAnimInstance* GetInstance() const { return Target.Get(); }
	int32 Num() const { return Saved.Num(); }

	/**
	 * Escreve um valor em texto numa variável do AnimInstance ou em todos os nós do tipo pedido. Falso se ela não existir ou o
	 * texto não servir; nesse caso nada é alterado. OutPrevious recebe o valor anterior do primeiro nó.
	 */
	static bool WriteText(UAnimInstance& Instance, FName NodeStruct, const FString& Property, const FString& Value, FString* OutPrevious = nullptr);
	/** Lê o valor atual em texto. Usado para conferir em execução que o ajuste chegou. */
	static bool ReadText(const UAnimInstance& Instance, FName NodeStruct, const FString& Property, FString& OutValue);

private:
	struct FSavedValue
	{
		FName NodeStruct;
		/** Ordem do nó entre os do mesmo tipo: cada um pode ter um valor original diferente. */
		int32 NodeIndex = 0;
		FString Property;
		FString Value;
	};

	TWeakObjectPtr<UAnimInstance> Target;
	TArray<FSavedValue> Saved;
	/** Falhas já relatadas. O perfil é reaplicado a cada troca, e o mesmo aviso se repetiria. */
	TSet<FString> Reported;
};
