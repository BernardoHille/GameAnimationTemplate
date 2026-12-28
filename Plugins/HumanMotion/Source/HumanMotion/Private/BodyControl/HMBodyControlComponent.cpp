// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "BodyControl/HMBodyControlComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HumanMotionLog.h"
#include "UObject/UObjectIterator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMBodyControlComponent)

namespace HumanMotion::BodyControlComponentPrivate
{
	/** Punho à frente do peito, com o cotovelo dobrado. Medido para o UE Mannequin, cujo ombro fica a 18 cm do centro e a 134 cm do chão. */
	const FVector DemoHandLocation(38.0, 18.0, 122.0);
	const FVector DemoElbowDirection(0.0, 0.45, -0.9);
	/**
	 * Dedos para a frente, palma para dentro e um pouco para baixo, polegar para cima. Na mão direita do UE Mannequin o osso
	 * aponta o eixo X do lado oposto ao dos dedos, o Y para onde a palma olha e o Z para o polegar.
	 */
	const FRotator DemoHandRotation(-5.0, 174.0, 20.0);

	FHMBodyControlRequest MakeDemoRequest(UObject* Requester)
	{
		FHMBodyControlRequest Request;
		Request.Region = EHMBodyRegion::RightArm;
		Request.Mode = EHMBodyControlMode::Override;
		Request.Priority = 10;
		Request.BlendInTime = 0.4f;
		Request.BlendOutTime = 0.45f;
		Request.Requester = Requester;
		Request.Label = TEXT("Lanterna");
		Request.Target.bUseEffector = true;
		Request.Target.EffectorLocation = DemoHandLocation;
		Request.Target.bUseEffectorRotation = true;
		Request.Target.EffectorRotation = DemoHandRotation;
		Request.Target.ElbowDirection = DemoElbowDirection;
		return Request;
	}

	void ToggleDemoInWorld(UWorld* World)
	{
		int32 NumCharacters = 0;
		for (TObjectIterator<UHMBodyControlComponent> It; It; ++It)
		{
			// Os modelos de classe também são objetos: só interessam os componentes que estão em jogo neste mundo.
			if (World && It->GetWorld() == World && It->HasBegunPlay())
			{
				It->ToggleRightArmDemo();
				++NumCharacters;
			}
		}
		UE_LOG(LogHumanMotion, Display, TEXT("hm.BodyControl.Demo: %d personagens com controle corporal."), NumCharacters);
	}

	static FAutoConsoleCommandWithWorld DemoCommand(
		TEXT("hm.BodyControl.Demo"),
		TEXT("Ergue ou devolve o braço direito de todos os personagens com HM Body Control, como quem segura uma lanterna."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&ToggleDemoInWorld));
}

UHMBodyControlComponent::UHMBodyControlComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Só há o que atualizar com um pedido vivo.
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// Antes da locomoção, que lê os pesos no mesmo quadro e se declara dependente deste componente.
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

EHMBodyControlResult UHMBodyControlComponent::RequestControl(const FHMBodyControlRequest& Request, FHMBodyControlHandle& Handle)
{
	const EHMBodyControlResult Result = Arbiter.Request(Request, Handle);
	const bool bAccepted = Handle.IsValid();
	if (bAccepted)
	{
		KnownControls.Add(Handle, Request.Label);
		SetComponentTickEnabled(true);
	}
	FlushLog(!bAccepted);
	return Result;
}

bool UHMBodyControlComponent::ReleaseControl(FHMBodyControlHandle Handle, float BlendOutTime)
{
	const bool bReleased = Arbiter.Release(Handle, BlendOutTime);
	FlushLog();
	return bReleased;
}

bool UHMBodyControlComponent::CancelControl(FHMBodyControlHandle Handle)
{
	const bool bCancelled = Arbiter.Cancel(Handle);
	FlushLog();
	return bCancelled;
}

int32 UHMBodyControlComponent::ReleaseAllFrom(const UObject* Requester)
{
	const int32 NumReleased = Arbiter.ReleaseAll(Requester);
	FlushLog();
	return NumReleased;
}

void UHMBodyControlComponent::CancelAll()
{
	Arbiter.CancelAll();
	FlushLog();
}

bool UHMBodyControlComponent::SetControlPriority(FHMBodyControlHandle Handle, int32 Priority)
{
	const bool bChanged = Arbiter.SetPriority(Handle, Priority);
	FlushLog();
	return bChanged;
}

bool UHMBodyControlComponent::SetControlTarget(FHMBodyControlHandle Handle, const FHMBodyControlTarget& Target)
{
	return Arbiter.SetTarget(Handle, Target);
}

bool UHMBodyControlComponent::IsControlAlive(FHMBodyControlHandle Handle) const
{
	return Arbiter.IsAlive(Handle);
}

bool UHMBodyControlComponent::GetControlStatus(FHMBodyControlHandle Handle, FHMBodyControlStatus& Status) const
{
	return Arbiter.GetStatus(Handle, Status);
}

TArray<FHMBodyControlStatus> UHMBodyControlComponent::GetAllControls() const
{
	TArray<FHMBodyControlStatus> Status;
	Arbiter.GetAllStatus(Status);
	return Status;
}

bool UHMBodyControlComponent::IsRegionFree(EHMBodyRegion Region, EHMBodyControlMode Mode, int32 Priority, FHMBodyControlHandle Except) const
{
	return Arbiter.IsFree(Region, Mode, Priority, Except);
}

float UHMBodyControlComponent::GetRegionWeight(EHMBodyRegion Region) const
{
	return Arbiter.GetRegionWeight(Region);
}

void UHMBodyControlComponent::ToggleRightArmDemo()
{
	// Release falha se o braço já estava sendo devolvido por outro motivo; nesse caso, chamar de novo volta a erguê-lo.
	if (ReleaseControl(DemoHandle))
	{
		DemoHandle = FHMBodyControlHandle();
		return;
	}
	RequestControl(HumanMotion::BodyControlComponentPrivate::MakeDemoRequest(this), DemoHandle);
}

bool UHMBodyControlComponent::IsRightArmDemoActive() const
{
	return Arbiter.IsAlive(DemoHandle);
}

void UHMBodyControlComponent::BuildSnapshot(const USkeletalMeshComponent& Mesh, FHMBodyControlSnapshot& Out, const FVector& BodyForward) const
{
	Out.Reset();
	const AActor* Owner = GetOwner();
	if (!Owner || Arbiter.IsEmpty())
	{
		return;
	}
	// A origem da malha é o ponto entre os pés. A base da cápsula flutua sobre o piso, e some quando a colisão é desligada.
	const FQuat Facing = BodyForward.IsNearlyZero() ? Owner->GetActorQuat() : FRotationMatrix::MakeFromXZ(BodyForward, Owner->GetActorUpVector()).ToQuat();
	const FTransform ActorFeet(Facing, Mesh.GetComponentLocation(), Owner->GetActorScale3D());
	Arbiter.BuildSnapshot(ActorFeet, Mesh.GetComponentTransform(), Out);
}

void UHMBodyControlComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	Arbiter.Tick(DeltaTime);
	FlushLog();
	NotifyEnded();
	if (KnownControls.IsEmpty())
	{
		SetComponentTickEnabled(false);
	}
}

void UHMBodyControlComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Não haverá outro quadro: a saída mínima é percorrida de uma vez, para quem espera o término ser avisado.
	Arbiter.CancelAll();
	Arbiter.Tick(FHMBodyControlArbiter::CancelBlendTime);
	FlushLog();
	NotifyEnded();
	DemoHandle = FHMBodyControlHandle();

	Super::EndPlay(EndPlayReason);
}

void UHMBodyControlComponent::FlushLog(bool bRefused)
{
	const TArray<FString> Lines = Arbiter.TakeLog();
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		if (bRefused && Index == Lines.Num() - 1)
		{
			UE_LOG(LogHumanMotion, Log, TEXT("Controle corporal de %s: %s"), *GetNameSafe(GetOwner()), *Lines[Index]);
		}
		else
		{
			UE_LOG(LogHumanMotion, Verbose, TEXT("Controle corporal de %s: %s"), *GetNameSafe(GetOwner()), *Lines[Index]);
		}
	}
}

void UHMBodyControlComponent::NotifyEnded()
{
	// A lista é fechada antes do primeiro aviso: quem o recebe pode fazer outro pedido na hora.
	TArray<TPair<FHMBodyControlHandle, FName>, TInlineAllocator<4>> Ended;
	for (auto It = KnownControls.CreateIterator(); It; ++It)
	{
		if (!Arbiter.IsAlive(It.Key()))
		{
			Ended.Emplace(It.Key(), It.Value());
			It.RemoveCurrent();
		}
	}
	Ended.Sort([](const TPair<FHMBodyControlHandle, FName>& A, const TPair<FHMBodyControlHandle, FName>& B) { return A.Key.Id < B.Key.Id; });
	for (const TPair<FHMBodyControlHandle, FName>& Control : Ended)
	{
		OnControlEnded.Broadcast(Control.Key, Control.Value);
	}
}
