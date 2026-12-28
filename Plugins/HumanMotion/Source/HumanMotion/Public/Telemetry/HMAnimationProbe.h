// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Telemetry/HMTelemetryTypes.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class UAnimInstance;
class UEnum;
class UHMSkeletonProfile;
class USkeletalMeshComponent;

/**
 * Lê o estado da animação sem alterar nada e sem conhecer o ABP: percorre os nós Motion Matching / Blend Stack da
 * instância principal e das vinculadas. Chamar no máximo uma vez por frame, na game thread, depois que a pose do frame
 * terminou. Tudo que não puder ser lido fica fora de FHMAnimationState::Available.
 */
class HUMANMOTION_API FHMAnimationProbe
{
public:
	void Reset();

	/** Owner é onde a variável de marcha é procurada primeiro; depois, no AnimInstance. */
	void Read(const USkeletalMeshComponent& Mesh, const AActor* Owner, const UHMSkeletonProfile& Profile, EHMTelemetryLevel Level, FHMAnimationState& Out);

private:
	/** Assinatura do player mais novo de um nó. Se não mudou, o nó não foi atualizado e seu estado é antigo. */
	struct FNodeStamp
	{
		const void* Asset = nullptr;
		float Time = -1.0f;
		float BlendInTime = -1.0f;
		float ActivationDelay = -1.0f;
		bool operator==(const FNodeStamp& Other) const = default;
	};

	bool ReadBlendStacks(const UAnimInstance& Instance, EHMTelemetryLevel Level, float& InOutBestWeight, FHMAnimationState& Out);
	bool ReadNamedValue(const UObject& Object, FName Variable, FName& OutValue);

	/** A chave é o endereço do nó e nunca é desreferenciada. */
	TMap<const void*, FNodeStamp> Stamps;

	/** Último valor de enum convertido em nome: a conversão aloca texto e a marcha raramente muda. */
	TWeakObjectPtr<const UEnum> CachedEnum;
	int64 CachedEnumValue = 0;
	FName CachedEnumName;
};
