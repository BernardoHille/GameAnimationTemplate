// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Animation/HMMotionSet.h"
#include "Animation/TrajectoryTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PoseSearch/MotionMatchingAnimNodeLibrary.h"
#include "HMMotionMatchingLibrary.generated.h"

/**
 * Tempo de mistura ao entrar em cada tipo de animação. Zero ou negativo mantém o tempo do Animation Blueprint.
 * Uma frenagem dura cerca de 0,25 s: com a mistura padrão de 0,5 s, a pose de freio só aparece depois da parada.
 */
USTRUCT(BlueprintType)
struct HUMANMOTION_API FHMMotionMatchingTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (Units = "s"))
	float StopBlendTime = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (Units = "s"))
	float PivotBlendTime = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (Units = "s"))
	float StartBlendTime = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion", meta = (Units = "s"))
	float LoopBlendTime = 0.0f;
};

/** Operações chamadas pelas funções de nó de um Animation Blueprint derivado. Todas podem rodar na thread de animação. */
UCLASS()
class HUMANMOTION_API UHMMotionMatchingLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Bancos do conjunto para o estado. Vazio = o chamador deve usar a seleção original. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|MotionMatching", meta = (BlueprintThreadSafe))
	static void SelectDatabases(const UHMMotionSet* MotionSet, const FHMMotionQuery& Query, TArray<UPoseSearchDatabase*>& Databases, bool& bFound);

	/**
	 * Ajusta o tempo de mistura conforme o banco que acabou de ser escolhido. Só tem efeito se chamada entre a busca e a
	 * mistura, isto é, na função "On Motion Matching State Updated" do nó: antes disso, o pino do nó sobrescreve o valor.
	 */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|MotionMatching", meta = (BlueprintThreadSafe))
	static void ApplyBlendTuning(const FMotionMatchingAnimNodeReference& Node, const UHMMotionSet* MotionSet, const FHMMotionMatchingTuning& Tuning);

	/**
	 * Encurva o futuro da trajetória com o giro medido. A previsão da engine supõe direção constante e sai pela tangente: numa
	 * curva contínua, o corpo aponta para fora e o Motion Matching escolhe passos laterais. O passado não muda.
	 */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|MotionMatching", meta = (BlueprintThreadSafe))
	static FTransformTrajectory BendTrajectory(const FTransformTrajectory& Trajectory, float TurnRate, float MaxAngle = 90.0f);

	/**
	 * Faz o futuro da trajetória terminar numa parada já planejada: o que falta andar e em quanto tempo, com frenagem constante. A previsão
	 * da engine supõe que a entrada continua, e o Motion Matching só veria a parada com o corpo já parado e o pé ainda no meio da passada.
	 * Só encurta. Tempo zero devolve a trajetória como veio.
	 */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|MotionMatching", meta = (BlueprintThreadSafe))
	static FTransformTrajectory StopTrajectory(const FTransformTrajectory& Trajectory, float StopDistance, float StopTime);

	/**
	 * Faz a frente prevista girar Angle graus em Time segundos, sem mexer nas posições. Parado, a engine prevê que a cápsula continua como
	 * está, e o Motion Matching escolheria a virada mais curta para um giro que ainda vai crescer.
	 */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|MotionMatching", meta = (BlueprintThreadSafe))
	static FTransformTrajectory TurnTrajectory(const FTransformTrajectory& Trajectory, float Angle, float Time);

	/**
	 * Etiquetas do banco completadas pela situação que o conjunto lhe dá. O Animation Blueprint do template decide apoio dos pés e
	 * partidas pelas etiquetas Stops e Pivots, e nem todo banco as traz.
	 */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|MotionMatching", meta = (BlueprintThreadSafe))
	static TArray<FName> CompleteTags(const UPoseSearchDatabase* Database, const UHMMotionSet* MotionSet);

	/**
	 * Modo de interrupção da busca. Com bRestart, a animação em curso só continua se o banco dela ainda estiver na lista: sem isso,
	 * trocar de estilo parado deixaria o repouso do estilo anterior até o personagem andar.
	 */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|MotionMatching", meta = (BlueprintThreadSafe))
	static EPoseSearchInterruptMode GetInterruptMode(bool bRestart, EPoseSearchInterruptMode Default);

	/** Situação de um banco: pelo conjunto ou, fora dele, pelas etiquetas Stops, Pivots e TurnInPlace do próprio banco. */
	static EHMMotionSituation ClassifyDatabase(const UPoseSearchDatabase* Database, const UHMMotionSet* MotionSet);
};
