// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMBodyControlTypes.generated.h"

/**
 * Regiões do corpo que podem ser controladas. Quem contém quem (HumanMotion::BodyControl):
 *
 *	Root
 *	  Pelvis
 *	  LowerBody -> LeftLeg -> LeftFoot, RightLeg -> RightFoot
 *	  Spine -> Chest -> Head, LeftArm -> LeftHand, RightArm -> RightHand
 *
 * É uma hierarquia de disputa, não a dos ossos: a pelve move o corpo todo, mas quem a controla só quer deslocar o quadril.
 * Por isso ela não contém nada, e pernas, coluna e braços continuam livres para outros pedidos.
 */
UENUM(BlueprintType)
enum class EHMBodyRegion : uint8
{
	Root,
	Pelvis,
	LowerBody,
	Spine,
	Chest,
	Head,
	LeftArm,
	RightArm,
	LeftHand,
	RightHand,
	LeftLeg,
	RightLeg,
	LeftFoot,
	RightFoot,
	Count UMETA(Hidden)
};

/** Como um pedido convive com a pose de locomoção e com os outros pedidos da mesma região. */
UENUM(BlueprintType)
enum class EHMBodyControlMode : uint8
{
	/** Soma à pose. Vários podem coexistir na mesma região. */
	Additive,
	/** Substitui a pose pelo peso. Só o de maior prioridade vale. */
	Override,
	/** Como Override, e ainda recusa qualquer outro de prioridade igual ou menor na região e nas contidas nela. */
	Exclusive
};

/** Resposta a um pedido de controle. */
UENUM(BlueprintType)
enum class EHMBodyControlResult : uint8
{
	Accepted,
	/** Aceito, mas espera: outro pedido tem precedência na região. Assume quando ele sair. */
	Queued,
	InvalidRequester,
	InvalidRegion,
	/** Peso, tempo ou alvo não numérico ou fora da faixa. */
	InvalidParameters,
	/** Um controle exclusivo de prioridade igual ou maior ocupa a região ou uma região que se sobrepõe a ela. */
	BlockedByExclusive,
	TooManyRequests
};

/** Em que fase da vida está um pedido. */
UENUM(BlueprintType)
enum class EHMBodyControlPhase : uint8
{
	/** Aceito e sem efeito, porque outro tem precedência. */
	Waiting,
	BlendingIn,
	Active,
	BlendingOut,
	Finished
};

/** Rotação pedida para um osso. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBoneRotation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FName Bone;

	/** Giro no referencial do ator: Roll em torno da frente, Pitch para cima, Yaw para a direita. Soma-se à pose do osso. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FRotator Rotation = FRotator::ZeroRotator;
};

/** O que a região deve fazer. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBodyControlTarget
{
	GENERATED_BODY()

	/** Giros somados à pose. Valem em qualquer região. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	TArray<FHMBoneRotation> BoneRotations;

	/**
	 * Leva a mão (regiões de braço e mão) ou o pé (regiões de perna e pé) até EffectorLocation com cinemática inversa. No pé, o que chega
	 * ali é a sola debaixo da bola, e EffectorRotation diz como ela fica: X = para onde a ponta aponta, Z = para cima. ElbowDirection é
	 * para onde o joelho dobra. Um pé conduzido assim ignora o piso.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	bool bUseEffector = false;

	/** Se verdadeiro, o alvo está no mundo; senão, no referencial do ator (X = frente, Y = direita, Z = cima), com origem nos pés. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	bool bWorldSpace = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FVector EffectorLocation = FVector::ZeroVector;

	/** Também impõe a orientação da mão. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	bool bUseEffectorRotation = false;

	/** Orientação do próprio osso da mão, no mesmo referencial da posição: depende de como o esqueleto define os eixos dele. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FRotator EffectorRotation = FRotator::ZeroRotator;

	/** Para onde o cotovelo aponta, no referencial do ator. Zero = manter o plano atual do braço. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FVector ElbowDirection = FVector::ZeroVector;

	/**
	 * Onde a mão está entre o lugar que a animação lhe dá (0) e EffectorLocation (1). Quem conduz um alcance move a mão por aqui; o peso
	 * do pedido fica para a disputa com outros sistemas.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", ClampMax = "1"))
	float EffectorAlpha = 1.0f;

	/** O mesmo para a orientação, que pode chegar antes ou depois da posição. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", ClampMax = "1"))
	float EffectorRotationAlpha = 1.0f;

	/**
	 * Quanto o punho pode dobrar em relação ao antebraço antes de a mão ceder e ir com ele. Zero = sem limite. É para o caminho: na
	 * chegada, a orientação pedida só é cumprida se couber aqui.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float WristRange = 0.0f;

	/** Direção dos dedos nos eixos do osso da mão. Só importa com WristRange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FVector FingerAxis = FVector::ForwardVector;

	/** Desvio da reta entre os dois lugares, no referencial de EffectorLocation. Dá a curva do caminho. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (Units = "cm"))
	FVector EffectorOffset = FVector::ZeroVector;

	/** Usa ShoulderOffset em vez da ajuda automática da clavícula. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	bool bUseShoulderOffset = false;

	/** Quanto a clavícula leva o ombro, a partir de onde o tronco o põe, no referencial do ator. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (Units = "cm"))
	FVector ShoulderOffset = FVector::ZeroVector;

	/**
	 * Giro do tronco inteiro, repartido entre pelve e coluna, no referencial do ator: X = inclinar para a direita, Y = para a frente,
	 * Z = virar para a direita. Os braços livres continuam pendurados. Só nas regiões Root, Spine e Chest. graus.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FVector TrunkTurn = FVector::ZeroVector;

	/** Deslocamento da pelve com os pés no lugar, no referencial do ator. Só nas regiões Root e Pelvis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (Units = "cm"))
	FVector PelvisOffset = FVector::ZeroVector;

	/**
	 * Põe a pelve em PelvisLocation, no mundo ou no referencial do ator conforme bWorldSpace, em vez de deslocá-la. Para quem conduz o corpo
	 * inteiro, como numa escada de mão: a pose recebida pode estar atrasada em relação à cápsula. Só nas regiões Root e Pelvis.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	bool bUsePelvisLocation = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (Units = "cm"))
	FVector PelvisLocation = FVector::ZeroVector;

	/**
	 * Vira o corpo inteiro, em torno da vertical, para esta direção (no mundo ou no referencial do ator, conforme bWorldSpace). Zero = como a
	 * animação o deixou. Só nas regiões Root e Pelvis, junto de quem também conduz os pés.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FVector BodyFacing = FVector::ZeroVector;

	/** Prende os pés onde estão no mundo, mesmo que o clipe de repouso troque. Só nas regiões Root e Pelvis, e com o personagem parado. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	bool bPlantFeet = false;

	/** Fecha os dedos somando à pose: 0 = como a animação os deixou, 1 = em volta de uma barra. Só com efetor, nas regiões de braço e mão. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", ClampMax = "1"))
	float FingerCurl = 0.0f;

	/** Volta o rosto para GazeLocation. Só na região Head. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	bool bUseGaze = false;

	/** No mundo ou no referencial do ator, conforme bWorldSpace. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FVector GazeLocation = FVector::ZeroVector;

	/** Até onde a cabeça se volta em relação ao tórax: para os lados, para cima e para baixo. graus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FVector GazeLimits = FVector(60.0, 38.0, 48.0);
};

/** Pedido de controle de uma região. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBodyControlRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	EHMBodyRegion Region = EHMBodyRegion::RightArm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	EHMBodyControlMode Mode = EHMBodyControlMode::Override;

	/** Maior vence. Empate: vence o pedido mais antigo, para o resultado não depender da ordem de atualização. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", ClampMax = "1"))
	float Weight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", Units = "s"))
	float BlendInTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", Units = "s"))
	float BlendOutTime = 0.3f;

	/** Tempo de vida, contado da aceitação. Zero = até ser liberado. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl", meta = (ClampMin = "0", Units = "s"))
	float Duration = 0.0f;

	/** Quem pede. Se for destruído, o controle é devolvido sozinho. Obrigatório. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	TWeakObjectPtr<UObject> Requester;

	/** Nome curto para o HUD e o log. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FName Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyControl")
	FHMBodyControlTarget Target;
};

/** Identifica um pedido aceito. Nunca é reutilizado. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBodyControlHandle
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	int64 Id = 0;

	bool IsValid() const { return Id > 0; }
	friend bool operator==(const FHMBodyControlHandle& A, const FHMBodyControlHandle& B) { return A.Id == B.Id; }
	friend uint32 GetTypeHash(const FHMBodyControlHandle& Handle) { return GetTypeHash(Handle.Id); }
};

/** Estado de um pedido, para o HUD, os testes e a depuração. */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMBodyControlStatus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	FHMBodyControlHandle Handle;

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	FName Label;

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	EHMBodyRegion Region = EHMBodyRegion::Root;

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	EHMBodyControlMode Mode = EHMBodyControlMode::Override;

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	EHMBodyControlPhase Phase = EHMBodyControlPhase::Waiting;

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	int32 Priority = 0;

	/** Peso aplicado neste instante, já com a transição. */
	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	float AppliedWeight = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "BodyControl")
	float Age = 0.0f;
};

/** Um controle já resolvido, pronto para a thread de animação: só valores, sem ponteiros. */
struct HUMANMOTION_API FHMResolvedBodyControl
{
	EHMBodyRegion Region = EHMBodyRegion::Root;
	EHMBodyControlMode Mode = EHMBodyControlMode::Override;
	float Weight = 0.0f;
	/** Alvo no referencial do componente da malha. */
	bool bUseEffector = false;
	FVector EffectorLocation = FVector::ZeroVector;
	bool bUseEffectorRotation = false;
	FQuat EffectorRotation = FQuat::Identity;
	FVector ElbowDirection = FVector::ZeroVector;
	float EffectorAlpha = 1.0f;
	float EffectorRotationAlpha = 1.0f;
	float WristRange = 0.0f;
	FVector FingerAxis = FVector::ForwardVector;
	FVector EffectorOffset = FVector::ZeroVector;
	bool bUseShoulderOffset = false;
	FVector ShoulderOffset = FVector::ZeroVector;
	/** No referencial do corpo, e não no da malha: é o de FBodyFrame::MakeTurn. */
	FVector TrunkTurn = FVector::ZeroVector;
	/** No referencial do componente da malha. */
	FVector PelvisOffset = FVector::ZeroVector;
	bool bUsePelvisLocation = false;
	FVector PelvisLocation = FVector::ZeroVector;
	FVector BodyFacing = FVector::ZeroVector;
	bool bPlantFeet = false;
	float FingerCurl = 0.0f;
	bool bUseGaze = false;
	FVector GazeLocation = FVector::ZeroVector;
	FVector GazeLimits = FVector::ZeroVector;
	/** Giros no referencial do componente da malha. */
	TArray<TPair<FName, FQuat>, TInlineAllocator<4>> BoneRotations;
};

using FHMBodyControlSnapshot = TArray<FHMResolvedBodyControl, TInlineAllocator<4>>;

namespace HumanMotion::BodyControl
{
	/** Verdadeiro se Outer contém Inner, direta ou indiretamente, ou se são a mesma região. */
	HUMANMOTION_API bool Contains(EHMBodyRegion Outer, EHMBodyRegion Inner);
	/** Verdadeiro se uma contém a outra: controlar uma interfere na outra. */
	HUMANMOTION_API bool Overlaps(EHMBodyRegion A, EHMBodyRegion B);
	/** Região imediatamente acima. Root devolve Root. */
	HUMANMOTION_API EHMBodyRegion GetParent(EHMBodyRegion Region);
	HUMANMOTION_API FString ToString(EHMBodyRegion Region);
	HUMANMOTION_API FString ToString(EHMBodyControlResult Result);
}
