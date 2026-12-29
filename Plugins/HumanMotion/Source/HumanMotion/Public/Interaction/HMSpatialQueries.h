// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "Animation/HMBodyMechanicsSolver.h"
#include "Interaction/HMReachMotion.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMStancePlanner.h"

class AActor;
class UPrimitiveComponent;
class UWorld;
struct FCollisionShape;
struct FHitResult;

/** Uma consulta feita, para o debug. Só é guardada quando alguém pede. */
struct HUMANMOTION_API FHMSpatialQueryRecord
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	float Radius = 0.0f;
	bool bBlocked = false;
};

/**
 * Consultas ao mundo com orçamento e contagem. Só na game thread. Vive na pilha: guarda uma referência ao mundo.
 * Uma consulta negada por falta de orçamento responde "não está livre", nunca um palpite otimista, e IsExhausted diz que foi isso.
 *
 * Canal: ECC_Visibility para ver e para o braço, porque o que o braço não pode atravessar é o que se vê (as cápsulas dos personagens e
 * as paredes invisíveis ficam de fora); ECC_Pawn para piso, espaço e caminho, porque é o que detém a cápsula. ECC_Camera não serve:
 * objetos pequenos costumam ignorá-lo para a câmera não saltar. Um BlockAll, como o do laboratório, bloqueia os três.
 * Vale a colisão simples: malha sem ela é invisível às consultas.
 */
class HUMANMOTION_API FHMSpatialQueries
{
public:
	/** Todos os atores em Ignored ficam de fora: o personagem e o que estiver preso a ele. */
	FHMSpatialQueries(const UWorld& InWorld, TConstArrayView<const AActor*> Ignored, ECollisionChannel InChannel, int32 InBudget);

	int32 GetNumQueries() const { return NumQueries; }
	bool HasBudget() const { return NumQueries < Budget; }
	/** Alguma consulta deixou de ser feita: um "não" recebido desde a construção pode ser só falta de orçamento. */
	bool IsExhausted() const { return bExhausted; }

	/** Se dado, cada consulta é registrada. */
	TArray<FHMSpatialQueryRecord>* Records = nullptr;

	/** Quem bloqueou, e quantas vezes. Só com HumanMotion.Interaction.LogBlockers. */
	FString DescribeBlockers() const;

	/**
	 * O ponto pode ser visto de From? O próprio objeto do alvo não o esconde, a não ser que a superfície seja em pé e esteja virada para o
	 * outro lado. Vazio = sem orçamento.
	 */
	TOptional<bool> IsVisible(const FVector& From, const FVector& Point, const FVector& Normal, const AActor* TargetActor);

	/** Piso sob um ponto, entre Above e Below. Falso sem piso, dentro de um obstáculo ou íngreme demais. */
	bool FindFloor(const FVector& Point, float Above, float Below, float MinNormalZ, FVector& OutFloor, FVector& OutNormal);

	/** A cápsula cabe em pé com os pés em Feet? */
	bool HasRoom(const FVector& Feet, float Radius, float HalfHeight);
	static bool IsLoggingBlockers();

	/** A cápsula vai em linha reta de A a B, ambos pés no piso? Sobe e desce o que MaxStep permite. */
	bool IsPathClear(const FVector& FeetA, const FVector& FeetB, float Radius, float HalfHeight, float MaxStep);

	/**
	 * O braço numa pose: antebraço e braço contra a geometria, e a mão se bHand. As juntas no mundo.
	 * TargetActor não bloqueia a mão nem o fim do antebraço, só o resto: passar nulo quando a mão ainda está longe do contato.
	 * Na pose de contato, bHand falso: a palma encosta numa superfície que pode ser de outro ator que não o do alvo.
	 */
	bool IsArmClear(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist, const FVector& HandCenter, bool bHand, const FHMClearanceSettings& Settings,
		const AActor* TargetActor);

	/**
	 * A mão, uma esfera, vai em linha reta de From a To? Com bLeaving, From é onde ela já está: o que a toca ali não bloqueia, a não
	 * ser que esteja no caminho.
	 */
	bool IsHandPathClear(const FVector& From, const FVector& To, float Radius, const AActor* AlsoIgnored, bool bLeaving = false);

private:
	/** Verdadeiro também quando não há orçamento, com OutHit vazio. */
	bool Sweep(const FVector& Start, const FVector& End, const FCollisionShape& Shape, const FQuat& Rotation, const AActor* AlsoIgnored, FHitResult& OutHit);
	bool Overlap(const FVector& Center, const FCollisionShape& Shape, const FQuat& Rotation, const AActor* AlsoIgnored);
	/** Um segmento com espessura. */
	bool OverlapLimb(const FVector& Start, const FVector& End, float Radius, const AActor* AlsoIgnored);
	bool Spend();
	void NoteBlocker(const UPrimitiveComponent* Component);

	const UWorld& World;
	FCollisionQueryParams Params;
	ECollisionChannel Channel;
	int32 Budget = 0;
	int32 NumQueries = 0;
	bool bExhausted = false;
	TMap<FString, int32> Blockers;
};

/** Um alcance completo, do começo ao contato, para ser conferido contra a geometria. Tudo no mundo. */
struct HUMANMOTION_API FHMReachSweep
{
	/** Articulações no começo (pose atual) e no fim (solução). */
	FVector StartShoulder = FVector::ZeroVector;
	FVector StartElbow = FVector::ZeroVector;
	FVector StartWrist = FVector::ZeroVector;
	FVector EndShoulder = FVector::ZeroVector;
	FVector EndElbow = FVector::ZeroVector;
	FVector EndWrist = FVector::ZeroVector;
	/** Direção pedida ao cotovelo, no fim, e a referência em que o giro dele é medido: a mesma da pose, para se conferir o braço que se verá. */
	FVector ElbowDirection = FVector::ZeroVector;
	HumanMotion::BodyMechanics::FElbowFrame ElbowFrame;
	float UpperLength = 0.0f;
	float LowerLength = 0.0f;
	/** Do punho ao centro da mão, no começo e no fim. */
	FVector StartHandOffset = FVector::ZeroVector;
	FVector EndHandOffset = FVector::ZeroVector;
	/** Do centro da mão às pontas dos dedos. Zero = não conferi-los. */
	float FingerLength = 0.0f;
	/** Desvio do caminho, no mundo. */
	HumanMotion::Reach::FHandPath Path;
	/** O objeto tocado não bloqueia a mão, só o braço. */
	const AActor* TargetActor = nullptr;
};

namespace HumanMotion::Reach
{
	/**
	 * Percorre o caminho em amostras: a mão varre de uma à outra e o braço é conferido em cada uma, e também entre elas onde ele anda
	 * depressa. Devolve None, PathObstructed (a mão) ou ArmObstructed (antebraço, cotovelo ou braço). From permite conferir só o que falta
	 * de um alcance em andamento. Dados que não são números dão InvalidData. Se o orçamento acabar no meio, devolve o obstáculo que não
	 * pôde descartar e Queries.IsExhausted() fica verdadeiro. Custa até 4 consultas por amostra, mais 2 onde a mão raspa no alvo e mais 2
	 * por conferência extra do braço: com 7 amostras, de 20 a 38 num caminho livre.
	 *
	 * @param To			Onde parar: quem volta do meio do caminho só passa pelo que já percorreu.
	 * @param bOutFingers	Se dado, os dedos esticados também são conferidos, a uma consulta por pose do braço, e isto diz se eles passam. Dedos
	 *						cedem: baterem em algo não impede o alcance, mas um caminho em que passam é melhor.
	 */
	HUMANMOTION_API EHMReachReason CheckReach(FHMSpatialQueries& Queries, const FHMReachSweep& Sweep, const FHMClearanceSettings& Settings, double From = 0.0,
		bool* bOutFingers = nullptr, double To = 1.0);
}
