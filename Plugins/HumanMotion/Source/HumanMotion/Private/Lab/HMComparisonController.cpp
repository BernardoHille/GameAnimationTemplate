// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Lab/HMComparisonController.h"

#include "Components/ActorComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PawnMovementComponent.h"
#include "HumanMotionLog.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMComparisonController)

namespace HumanMotion::ComparisonControllerPrivate
{
	struct FPropertyPair
	{
		const FProperty* Source = nullptr;
		const FProperty* Target = nullptr;
	};

	/** Propriedades de mesmo nome e tipo nas duas classes. Vazio se faltar em uma delas ou se os tipos diferirem. */
	FPropertyPair FindPair(const APawn& Source, const APawn& Target, FName Name)
	{
		FPropertyPair Pair;
		Pair.Source = FindFProperty<FProperty>(Source.GetClass(), Name);
		Pair.Target = FindFProperty<FProperty>(Target.GetClass(), Name);
		const bool bCompatible = Pair.Source && Pair.Target && Pair.Source->ArrayDim == Pair.Target->ArrayDim && Pair.Source->SameType(Pair.Target);
		return bCompatible ? Pair : FPropertyPair();
	}
}

void AHMComparisonController::OnPossess(APawn* InPawn)
{
	APawn* Previous = GetPawn();
	if (Previous && Previous != InPawn)
	{
		UnPossess();
	}
	if (!InPawn)
	{
		return;
	}
	if (AController* Other = InPawn->GetController())
	{
		Other->UnPossess();
	}

	// Sem PossessedBy: é no evento de posse que um personagem jogável prepara câmera e entrada, e este tomaria a visão do jogador.
	InPawn->SetController(this);
	SetPawn(InPawn);
	SetControlRotation(InPawn->GetActorRotation());
	InPawn->DispatchRestart(false);
}

void AHMComparisonController::Follow(APawn& InLeader, const TArray<FName>& Variables)
{
	using namespace HumanMotion::ComparisonControllerPrivate;

	Leader = &InLeader;
	MirroredVariables = Variables;
	const ACharacter* LeaderCharacter = Cast<ACharacter>(&InLeader);
	bLeaderWasJumping = LeaderCharacter && LeaderCharacter->bWasJumping;

	APawn* Follower = GetPawn();
	if (!Follower)
	{
		return;
	}
	for (const FName Name : MirroredVariables)
	{
		if (!FindPair(InLeader, *Follower, Name).Source)
		{
			UE_LOG(LogHumanMotionLab, Warning, TEXT("A variável %s não existe com o mesmo tipo em %s e %s: não será copiada para o personagem de comparação."),
				*Name.ToString(), *InLeader.GetClass()->GetName(), *Follower->GetClass()->GetName());
		}
	}

	// O personagem pode ler a entrada antes do movimento, em um componente próprio: todos precisam esperar por este controlador.
	AddTickPrerequisiteActor(&InLeader);
	AddTickPrerequisiteComponent(InLeader.GetMovementComponent());
	Follower->AddTickPrerequisiteActor(this);
	for (UActorComponent* Component : Follower->GetComponents())
	{
		if (Component)
		{
			Component->AddTickPrerequisiteActor(this);
		}
	}
}

void AHMComparisonController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const APawn* Source = Leader.Get();
	APawn* Follower = GetPawn();
	if (!Source || !Follower)
	{
		return;
	}

	CopyVariables(*Source, *Follower, MirroredVariables);
	if (const AController* SourceController = Source->GetController())
	{
		SetControlRotation(SourceController->GetControlRotation());
		// APlayerController faz isto pelo personagem do jogador; AController, não.
		Follower->FaceRotation(GetControlRotation(), DeltaSeconds);
	}

	// O vetor que o movimento do jogador consumiu neste mesmo quadro, e não o pendente, que já foi zerado.
	const FVector MovementInput = Source->GetLastMovementInputVector();
	if (!MovementInput.ContainsNaN())
	{
		Follower->AddMovementInput(MovementInput);
	}
	MirrorJumpAndCrouch(*Source, *Follower);
}

void AHMComparisonController::GetPlayerViewPoint(FVector& Location, FRotator& Rotation) const
{
	Super::GetPlayerViewPoint(Location, Rotation);
	const APawn* Source = Leader.Get();
	const AController* SourceController = Source ? Source->GetController() : nullptr;
	if (SourceController && SourceController != this)
	{
		FVector SourceLocation;
		SourceController->GetPlayerViewPoint(SourceLocation, Rotation);
	}
}

void AHMComparisonController::CopyVariables(const APawn& Source, APawn& Target, const TConstArrayView<FName> Names)
{
	using namespace HumanMotion::ComparisonControllerPrivate;

	// Procuradas pelo nome todo quadro: recompilar um dos Blueprints durante o jogo invalidaria ponteiros guardados.
	for (const FName Name : Names)
	{
		const FPropertyPair Pair = FindPair(Source, Target, Name);
		if (Pair.Source)
		{
			Pair.Target->CopyCompleteValue(Pair.Target->ContainerPtrToValuePtr<void>(&Target), Pair.Source->ContainerPtrToValuePtr<void>(&Source));
		}
	}
}

void AHMComparisonController::MirrorJumpAndCrouch(const APawn& Source, APawn& Target)
{
	const ACharacter* SourceCharacter = Cast<ACharacter>(&Source);
	ACharacter* TargetCharacter = Cast<ACharacter>(&Target);
	if (!SourceCharacter || !TargetCharacter)
	{
		return;
	}

	// bWasJumping é verdadeiro no quadro em que o pulo do jogador de fato aconteceu; o pedido em si já foi limpo pelo movimento.
	const bool bJumping = SourceCharacter->bWasJumping;
	if (bJumping != bLeaderWasJumping)
	{
		bLeaderWasJumping = bJumping;
		if (bJumping)
		{
			TargetCharacter->Jump();
		}
		else
		{
			TargetCharacter->StopJumping();
		}
	}

	const UCharacterMovementComponent* SourceMovement = SourceCharacter->GetCharacterMovement();
	const UCharacterMovementComponent* TargetMovement = TargetCharacter->GetCharacterMovement();
	if (SourceMovement && TargetMovement && TargetMovement->CanEverCrouch() && SourceMovement->bWantsToCrouch != TargetMovement->bWantsToCrouch)
	{
		if (SourceMovement->bWantsToCrouch)
		{
			TargetCharacter->Crouch();
		}
		else
		{
			TargetCharacter->UnCrouch();
		}
	}
}
