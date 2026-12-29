// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Interaction/HMMechanismMotion.h"
#include "HMMechanismComponent.generated.h"

class APawn;
class UHMInteractionTargetComponent;
class UHMMechanismComponent;
class UPrimitiveComponent;

/** Por que uma peça não aceita ser movida, ou por que parou. */
UENUM(BlueprintType)
enum class EHMMechanismBlock : uint8
{
	None,
	/** Trancada, até Unlock. */
	Locked,
	/** Alguma coisa a segura para sempre, e o jogador pode vê-la. */
	Jammed,
	/** Um personagem está no caminho. */
	Character,
	/** Outra peça móvel ou objeto está no caminho. */
	Object
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHMMechanismSignature, UHMMechanismComponent*, Mechanism, AActor*, User);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FHMMechanismRefusedSignature, UHMMechanismComponent*, Mechanism, AActor*, User, EHMMechanismBlock, Block);

/**
 * Uma peça com um grau de liberdade que a mão conduz: porta, gaveta, tampa, alavanca ou trava. Movimento determinístico, com massa
 * aparente, atrito, batente e obstrução; nenhuma simulação física.
 *
 * Quem toca chama BeginDrive, Drive a cada quadro em contato e EndDrive. A peça só anda dentro de Drive enquanto é conduzida, então o
 * ponto tocado e a mão são lidos no mesmo quadro. Solta, ela segue com a velocidade que tinha.
 */
UCLASS(ClassGroup = (HumanMotion), meta = (BlueprintSpawnableComponent, DisplayName = "HM Mechanism"))
class HUMANMOTION_API UHMMechanismComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHMMechanismComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Mechanism")
	EHMMechanismKind Kind = EHMMechanismKind::Hinge;

	/** Eixo do giro, ou direção em que desliza, no referencial da peça em repouso. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Mechanism")
	FVector Axis = FVector::UpVector;

	/** Curso, do repouso ao outro extremo. graus ou cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Mechanism", meta = (ClampMin = "0"))
	float Range = 90.0f;

	/** O repouso é a peça aberta, e o fim do curso a fecha. Só muda os nomes das ações. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Mechanism")
	bool bRestIsOpen = false;

	/** Vaivém: a partir do repouso, abre para o lado oposto ao de quem a toca, e cede a quem anda contra ela. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Mechanism")
	bool bSwingsBothWays = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Mechanism")
	FHMMechanismSettings Settings;

	/** Locked e Jammed impedem a mão de movê-la. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HumanMotion|Mechanism")
	EHMMechanismBlock Hold = EHMMechanismBlock::None;

	/**
	 * Lê o repouso de onde a peça está e passa a conduzi-la. Chamado no BeginPlay; de novo por quem mudou o eixo ou o curso.
	 * @param Moved	O que se move. Vazio = a raiz do ator.
	 */
	void Setup(USceneComponent* Moved = nullptr);
	/** O mesmo, com o curso descrito pelo giro e pelo deslocamento finais, no referencial da peça. */
	void SetupFromDelta(const FRotator& Rotation, const FVector& Translation, USceneComponent* Moved = nullptr);

	/**
	 * Põe um ponto de contato em cada face da peça que se possa tocar, medido na própria colisão: na borda oposta ao eixo numa porta, no meio
	 * da frente numa gaveta. Substitui os do alvo. Devolve quantos encontrou.
	 * @param Hint	Para a peça que a forma não resolve: uma tampa pesada que se pega pela borda, por exemplo.
	 */
	int32 BuildContactPoints(UHMInteractionTargetComponent& Target, double Height = 105.0, const FHMContactHint& Hint = FHMContactHint()) const;

	// --- Mão ---

	/** Para onde a próxima manipulação a leva: o extremo mais longe de onde está. */
	double GetGoal() const { return Motion.Position < 0.5 * Range ? Range : 0.0; }
	/** Uma porta de vaivém em repouso escolhe o lado conforme de onde vem quem a empurra. Antes de planejar onde ficar. */
	void FaceUser(const FVector& UserLocation, const FVector& Contact);
	/** Falso se está presa; avisa OnRefused. */
	bool BeginDrive(AActor* User);
	/**
	 * Um quadro na mão. Grip = 0..1: quanto da força passa, conforme a mão esteja mesmo no ponto. Devolve por que não andou.
	 * @param Contact	Ponto tocado, no mundo.
	 */
	EHMMechanismBlock Drive(const FVector& Contact, double Grip, double DeltaTime);
	/** Solta: segue com a velocidade que tinha. bPush: larga dando o impulso que a leva até PushFraction. Falso = a mão só a perdeu. */
	void EndDrive(bool bPush = false);
	bool IsDriven() const { return bDriven; }
	/** Meta da manipulação em andamento, ou da última. */
	double GetDriveGoal() const { return DriveGoal; }
	/** 0 = onde esta manipulação começou, 1 = na meta. */
	double GetDriveProgress() const;
	/** A mão já pode largar: o resto a peça faz sozinha. */
	bool ShouldRelease() const;

	// --- Estado ---

	double GetPosition() const { return Motion.Position; }
	/** Na unidade do curso, por segundo. */
	double GetVelocity() const { return Motion.Velocity; }
	double GetFraction() const { return Range > 0.0f ? Motion.Position / Range : 0.0; }
	/** 0 = fechada, 1 = aberta, seja qual for o repouso. */
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Mechanism")
	float GetOpenFraction() const { return static_cast<float>(bRestIsOpen ? 1.0 - GetFraction() : GetFraction()); }
	UFUNCTION(BlueprintPure, Category = "HumanMotion|Mechanism")
	bool IsMoving() const { return bDriven || Motion.IsMoving(); }
	/** Sem transição, para carregar um jogo salvo ou reiniciar. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Mechanism")
	void SetFraction(float NewFraction);
	/** Vai sozinha até ali, com a própria inércia: um mecanismo com motor, ou uma trava que perdeu a energia. */
	UFUNCTION(BlueprintCallable, Category = "HumanMotion|Mechanism")
	void MoveTo(float NewFraction);

	/** Leva um transform preso à peça de onde ele estava com ela em From para onde fica com ela em To. */
	FTransform Carry(const FTransform& World, double From, double To) const;
	/** De agora para onde estará com ela em Position. */
	FTransform Predict(const FTransform& World, double Position) const;
	/** Velocidade que um ponto da peça tem pelo movimento dela. cm/s. */
	FVector GetPointVelocity(const FVector& World) const;
	/** O lugar está no caminho da peça, de agora até a meta? Radius é o do corpo. */
	bool IsInSweep(const FVector& Feet, double Radius, double HalfHeight, double Goal) const;
	/** O que ela atinge em Position. Ignored não conta, nem o que ela já tocava em repouso. */
	EHMMechanismBlock FindBlock(double Position, const AActor* Ignored = nullptr, AActor** OutOther = nullptr) const;
	/** Quem a parou por último. */
	AActor* GetBlocker() const { return Blocker.Get(); }
	EHMMechanismBlock GetLastBlock() const { return LastBlock; }
	const FTransform& GetRest() const { return Rest; }
	USceneComponent* GetMoved() const { return Moved.Get(); }
	bool IsReady() const { return bReady; }

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Mechanism")
	FHMMechanismSignature OnDriven;

	/** Parou de andar, solta. */
	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Mechanism")
	FHMMechanismSignature OnSettled;

	UPROPERTY(BlueprintAssignable, Category = "HumanMotion|Mechanism")
	FHMMechanismRefusedSignature OnRefused;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	FTransform GetTransformAt(double Position) const;
	/** Aplica Motion, a menos que haja alguma coisa no caminho: então volta para Previous e para. */
	EHMMechanismBlock Apply(const FHMMechanismMotion& Previous);
	UFUNCTION()
	void HandleBodyHit(UPrimitiveComponent* Solid, AActor* Other, UPrimitiveComponent* OtherComponent, FVector Impulse, const FHitResult& Hit);
	void GetSolids(TArray<UPrimitiveComponent*, TInlineAllocator<4>>& OutSolids) const;

	TWeakObjectPtr<USceneComponent> Moved;
	TWeakObjectPtr<AActor> Driver;
	TWeakObjectPtr<AActor> Blocker;
	/** Peças móveis e objetos que ela já tocava em repouso: o batente não é um obstáculo. */
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Neighbours;
	/** As que a folga deixa separadas em repouso, e onde estavam. */
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FTransform> CloseNeighbours;
	FTransform Rest = FTransform::Identity;
	FHMMechanismMotion Motion;
	EHMMechanismBlock LastBlock = EHMMechanismBlock::None;
	double DriveStart = 0.0;
	double DriveGoal = 0.0;
	/** Pedido de MoveTo em andamento. Negativo = nenhum. */
	double SelfGoal = -1.0;
	double PushGoal = -1.0;
	/** Há quanto tempo alguém está no caminho do impulso. */
	double HeldUpTime = 0.0;
	/** Corpo que anda contra uma folha de vaivém: para onde, a que velocidade, e por quanto tempo ainda. */
	double BodyGoal = 0.0;
	double BodySpeed = 0.0;
	double BodyTime = 0.0;
	bool bDriven = false;
	bool bReady = false;
};
