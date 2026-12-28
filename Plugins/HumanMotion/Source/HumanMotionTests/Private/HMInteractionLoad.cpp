// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMInteractionLoad.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "HMPerformanceRecorder.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMReachProfile.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Lab/HMTouchTarget.h"
#include "Telemetry/HMStatistics.h"
#include "Telemetry/HMTelemetryExporter.h"

namespace HumanMotion::InteractionLoadPrivate
{
	/** Fora do alcance de quem está parado e a um passo dele: cada configuração que toca começa por um planejamento, que também se mede. cm. */
	constexpr double TargetDistance = 80.0;
	/** De bancada: nem abaixar nem erguer o braço acima do ombro entram na conta. cm. */
	constexpr double TargetHeight = 100.0;

	/** Um toque completo levou de 2,5 a 3,2 s em jogo. Só serve para espalhar os pedidos: os personagens repetem no ritmo deles. s. */
	constexpr double CycleSeconds = 3.0;
	/** Vários ciclos completos, com a aproximação: quem não tocou até aqui não vai tocar. s. */
	constexpr double MaxReadySeconds = 20.0;
	/** Uma falha pode ser do instante. Repetida, a configuração não tem a carga que o nome dela diz. */
	constexpr int32 MaxMisses = 3;

	TSharedPtr<FJsonValue> ToJson(const TArray<double>& Values)
	{
		const FHMDistribution Summary = HumanMotion::Statistics::Summarize(Values);
		if (!Summary.IsValid())
		{
			return MakeShared<FJsonValueNull>();
		}
		return MakeShared<FJsonValueObject>(HumanMotion::Json::ToJson(Summary));
	}
}

bool FHMInteractionLoad::FCharacter::IsBusy() const
{
	return Interaction->IsBusy() || Reach->IsActive();
}

bool FHMInteractionLoad::FCharacter::IsFalling() const
{
	const UPawnMovementComponent* Movement = Pawn.IsValid() ? Pawn->GetMovementComponent() : nullptr;
	return Movement && Movement->IsFalling();
}

bool FHMInteractionLoad::Apply(UWorld& World, const TConstArrayView<APawn*> Pawns, const FTransform& Start, const FHMBenchmarkArm& NewArm, const int32 ArmIndex,
	const double NewPhase, FString& OutError)
{
	Load = NewArm.InteractionLoad;
	StyleName = NewArm.ReachStyle;
	Arm = ArmIndex;
	Phase = NewPhase;
	bEstablished = false;
	Time = 0.0;
	ReadyTime = -1.0;

	bool bSame = Characters.Num() == Pawns.Num();
	for (int32 Index = 0; bSame && Index < Pawns.Num(); ++Index)
	{
		bSame = Characters[Index].Pawn.Get() == Pawns[Index];
	}
	if (!bSame)
	{
		End();
		if (!Acquire(World, Pawns, Start))
		{
			OutError = TEXT("os alvos dos personagens não puderam ser criados");
			return false;
		}
	}

	FArmTotals& Total = Totals.FindOrAdd(Arm);
	Total.Load = Load;
	for (FCharacter& Character : Characters)
	{
		if (!Character.IsComplete())
		{
			if (Load == EHMInteractionLoad::Idle || Load == EHMInteractionLoad::Reaching || !StyleName.IsNone())
			{
				OutError = FString::Printf(TEXT("%s não tem os componentes de percepção, interação e alcance"), *GetNameSafe(Character.Pawn.Get()));
				return false;
			}
			continue;
		}
		const UHMReachProfile* Style = FindStyle(Character);
		if (!StyleName.IsNone() && !Style)
		{
			OutError = FString::Printf(TEXT("%s não tem o estilo de alcance \"%s\""), *GetNameSafe(Character.Pawn.Get()), *StyleName.ToString());
			return false;
		}
		Total.Style = Style ? Style->ProfileName : NAME_None;
		// Desligados no meio de um toque, os componentes deixariam o corpo preso na pose dele.
		Character.Interaction->Cancel();
		Character.Request = 0;
		Character.bTouched = false;
		Character.bEverTouched = false;
		Character.MissesInARow = 0;
	}
	return true;
}

bool FHMInteractionLoad::Acquire(UWorld& World, const TConstArrayView<APawn*> Pawns, const FTransform& Start)
{
	using namespace HumanMotion::InteractionLoadPrivate;

	const FVector Forward = Start.GetUnitAxis(EAxis::X);
	for (APawn* Pawn : Pawns)
	{
		if (!Pawn)
		{
			return false;
		}
		FCharacter& Character = Characters.AddDefaulted_GetRef();
		Character.Pawn = Pawn;
		Character.Interaction = Pawn->FindComponentByClass<UHMInteractionComponent>();
		Character.Reach = Pawn->FindComponentByClass<UHMReachComponent>();
		Character.Awareness = Pawn->FindComponentByClass<UHMSpatialAwarenessComponent>();
		if (Character.IsComplete())
		{
			Character.Style = Character.Reach->Profile;
			Character.bInteractionTick = Character.Interaction->IsComponentTickEnabled();
			Character.bReachTick = Character.Reach->IsComponentTickEnabled();
			Character.bPerception = Character.Awareness->IsPerceptionEnabled();
			Character.Updates = Character.Awareness->GetStats().TotalUpdates;
			Character.Queries = Character.Awareness->GetStats().TotalQueries;
			Character.PlanCost = Character.Interaction->GetLastPlanCostMs();
			Character.PlanQueries = Character.Interaction->GetLastPlanQueries();
		}

		// Todos estão no mesmo piso. A altura do personagem não serve: ele nasce um pouco acima dele.
		FVector Location = Pawn->GetActorLocation() + Forward * TargetDistance;
		Location.Z = Start.GetLocation().Z + TargetHeight;
		FActorSpawnParameters Parameters;
		Parameters.ObjectFlags |= RF_Transient;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// Sem malha: nada a desenhar nem em que esbarrar entra no custo.
		AHMTouchTarget* Target = World.SpawnActor<AHMTouchTarget>(AHMTouchTarget::StaticClass(), FTransform(Start.GetRotation(), Location), Parameters);
		if (!Target || Target->Target->Points.IsEmpty())
		{
			return false;
		}
		Target->TargetId = FName(*FString::Printf(TEXT("Benchmark_%02d"), Characters.Num()));
		Character.Target = Target;
	}
	return true;
}

UHMReachProfile* FHMInteractionLoad::FindStyle(const FCharacter& Character) const
{
	if (StyleName.IsNone())
	{
		return Character.Style.Get();
	}
	const TObjectPtr<UHMReachProfile>* Found = Character.Reach->Profiles.FindByPredicate([this](const TObjectPtr<UHMReachProfile>& Candidate)
	{
		return Candidate && Candidate->ProfileName == StyleName;
	});
	return Found ? Found->Get() : nullptr;
}

bool FHMInteractionLoad::WantsTick(const bool bOriginal) const
{
	return Load == EHMInteractionLoad::Unchanged ? bOriginal : Load != EHMInteractionLoad::None;
}

bool FHMInteractionLoad::Advance(const double DeltaTime, FString& OutError)
{
	using namespace HumanMotion::InteractionLoadPrivate;

	Time += DeltaTime;
	ReadCounters();
	if (!bEstablished)
	{
		for (const FCharacter& Character : Characters)
		{
			if (Character.IsComplete() && Character.IsBusy())
			{
				if (Time > MaxReadySeconds)
				{
					OutError = FString::Printf(TEXT("%s não devolveu o corpo em %.0f s"), *GetNameSafe(Character.Pawn.Get()), MaxReadySeconds);
				}
				return false;
			}
		}
		for (const FCharacter& Character : Characters)
		{
			if (Character.IsComplete())
			{
				Character.Reach->SetProfile(FindStyle(Character));
				Character.Interaction->SetComponentTickEnabled(WantsTick(Character.bInteractionTick));
				Character.Reach->SetComponentTickEnabled(WantsTick(Character.bReachTick));
				// Para o tick dela e solta o alvo escolhido.
				Character.Awareness->SetPerceptionEnabled(WantsTick(Character.bPerception));
			}
		}
		bEstablished = true;
		Time = 0.0;
	}
	if (Load != EHMInteractionLoad::Idle && Load != EHMInteractionLoad::Reaching)
	{
		return true;
	}
	for (const FCharacter& Character : Characters)
	{
		// Sem a medida do corpo a percepção não procura nada, e um pedido seria recusado.
		if (Character.IsComplete() && !Character.Reach->HasBody())
		{
			if (Time > MaxReadySeconds)
			{
				OutError = FString::Printf(TEXT("o corpo de %s não foi medido em %.0f s"), *GetNameSafe(Character.Pawn.Get()), MaxReadySeconds);
			}
			return false;
		}
	}
	return Load == EHMInteractionLoad::Idle || KeepReaching(OutError);
}

bool FHMInteractionLoad::KeepReaching(FString& OutError)
{
	using namespace HumanMotion::InteractionLoadPrivate;

	FArmTotals& Total = Totals.FindOrAdd(Arm);
	bool bAllTouched = true;
	for (int32 Index = 0; Index < Characters.Num(); ++Index)
	{
		FCharacter& Character = Characters[Index];
		if (!Character.IsComplete() || !Character.Target.IsValid())
		{
			// IsApplied acusa.
			return false;
		}
		if (Character.Request != 0 && !Character.bTouched && Character.Interaction->GetRecord().Id == Character.Request && Character.Interaction->GetRecord().bTouched)
		{
			Character.bTouched = true;
			Character.bEverTouched = true;
			Character.MissesInARow = 0;
			++Total.Touches;
		}
		// Espalhados pelo ciclo: juntos, um quadro teria o custo de todos os braços e o seguinte o de nenhum.
		// Recém-posto no marcador, o corpo ainda cai alguns quadros: sem esperar o pouso, três recusas seguidas derrubariam o benchmark.
		if (Time >= CycleSeconds * Index / Characters.Num() && !Character.IsBusy() && !Character.IsFalling())
		{
			if (Character.Request != 0 && !Character.bTouched)
			{
				++Total.Misses;
				if (++Character.MissesInARow >= MaxMisses)
				{
					OutError = FString::Printf(TEXT("%s não toca o alvo dele: %d pedidos seguidos sem contato, o último por %s"), *GetNameSafe(Character.Pawn.Get()), MaxMisses,
						*StaticEnum<EHMReachReason>()->GetNameStringByValue(static_cast<int64>(Character.Interaction->GetRecord().Reason)));
					return false;
				}
			}
			FHMInteractionPointRef Point;
			Point.Target = Character.Target->Target;
			Point.Point = Character.Target->Target->Points[0].Id;
			Character.Interaction->InteractWith(Point, FHMInteractionOptions());
			Character.Request = Character.Interaction->GetRecord().Id;
			Character.bTouched = false;
		}
		bAllTouched &= Character.bEverTouched;
	}
	if (!bAllTouched)
	{
		if (Time > MaxReadySeconds)
		{
			OutError = FString::Printf(TEXT("nem todos os personagens tocaram o alvo em %.0f s"), MaxReadySeconds);
		}
		return false;
	}
	if (ReadyTime < 0.0)
	{
		// A janela medida é menor que um ciclo. Sempre na mesma parte dele, os blocos repetiriam uma etapa só.
		ReadyTime = Time + Phase * CycleSeconds;
	}
	return Time >= ReadyTime;
}

bool FHMInteractionLoad::IsApplied() const
{
	for (const FCharacter& Character : Characters)
	{
		if (!Character.Pawn.IsValid() || !Character.Target.IsValid())
		{
			return false;
		}
		if (bEstablished && Character.IsComplete()
			&& (Character.Reach->Profile != FindStyle(Character)
				|| Character.Interaction->IsComponentTickEnabled() != WantsTick(Character.bInteractionTick)
				|| Character.Reach->IsComponentTickEnabled() != WantsTick(Character.bReachTick)
				|| Character.Awareness->IsPerceptionEnabled() != WantsTick(Character.bPerception)))
		{
			return false;
		}
	}
	return true;
}

void FHMInteractionLoad::ReadCounters()
{
	Costs = FHMInteractionCosts();
	FArmTotals& Total = Totals.FindOrAdd(Arm);
	FHMInteractionCosts Sum{ 0.0, 0.0, 0.0, 0.0, 0.0 };
	int32 NumActing = 0;
	int32 NumPerceiving = 0;
	for (FCharacter& Character : Characters)
	{
		if (!Character.IsComplete())
		{
			continue;
		}
		// Sem tick o contador guarda o valor de antes, que não é deste quadro.
		if (Character.Interaction->IsComponentTickEnabled() && Character.Reach->IsComponentTickEnabled())
		{
			++NumActing;
			Sum.Interaction += Character.Interaction->GetLastTickCostMs();
			Sum.Reach += Character.Reach->GetLastTickCostMs();
			Sum.Busy += Character.IsBusy() ? 1.0 : 0.0;
		}
		const FHMPerceptionStats& Stats = Character.Awareness->GetStats();
		if (Character.Awareness->IsPerceptionEnabled())
		{
			++NumPerceiving;
			Sum.Perception += Stats.TotalUpdates > Character.Updates ? Stats.UpdateTime : 0.0;
			Sum.Queries += static_cast<double>(Stats.TotalQueries - Character.Queries);
		}
		Character.Updates = Stats.TotalUpdates;
		Character.Queries = Stats.TotalQueries;

		// O componente só guarda o último planejamento. Dois seguidos com o mesmo tempo, até o último bit, contariam como um.
		const float PlanCost = Character.Interaction->GetLastPlanCostMs();
		const int32 PlanQueries = Character.Interaction->GetLastPlanQueries();
		if (PlanCost != Character.PlanCost || PlanQueries != Character.PlanQueries)
		{
			Character.PlanCost = PlanCost;
			Character.PlanQueries = PlanQueries;
			Total.PlanCosts.Add(PlanCost);
			Total.PlanQueries.Add(PlanQueries);
		}
	}
	if (NumActing > 0)
	{
		Costs.Interaction = Sum.Interaction / NumActing;
		Costs.Reach = Sum.Reach / NumActing;
		Costs.Busy = Sum.Busy / NumActing;
	}
	if (NumPerceiving > 0)
	{
		Costs.Perception = Sum.Perception / NumPerceiving;
		Costs.Queries = Sum.Queries / NumPerceiving;
	}
}

void FHMInteractionLoad::RecordFrame(const int32 NumFrames)
{
	while (Frames.Num() < NumFrames)
	{
		const bool bNewest = Frames.Num() == NumFrames - 1;
		Frames.Add(bNewest ? Costs : FHMInteractionCosts());
	}
}

void FHMInteractionLoad::WriteArm(const int32 ArmIndex, const TConstArrayView<FHMPerfFrame> PerfFrames, FJsonObject& Json) const
{
	using namespace HumanMotion::InteractionLoadPrivate;

	const FArmTotals* Total = Totals.Find(ArmIndex);
	if (!Total)
	{
		return;
	}
	const auto Collect = [this, ArmIndex, PerfFrames](double FHMInteractionCosts::* Member)
	{
		TArray<double> Values;
		for (int32 Index = 0; Index < FMath::Min(Frames.Num(), PerfFrames.Num()); ++Index)
		{
			if (PerfFrames[Index].Arm == ArmIndex && Frames[Index].*Member >= 0.0)
			{
				Values.Add(Frames[Index].*Member);
			}
		}
		return ToJson(Values);
	};

	const TSharedRef<FJsonObject> Counters = MakeShared<FJsonObject>();
	Counters->SetStringField(TEXT("source"), TEXT("Medido por contador interno dos componentes, em média por personagem. Não é a diferença de custo do quadro."));
	Counters->SetField(TEXT("interactionMs"), Collect(&FHMInteractionCosts::Interaction));
	Counters->SetField(TEXT("reachMs"), Collect(&FHMInteractionCosts::Reach));
	Counters->SetField(TEXT("perceptionMs"), Collect(&FHMInteractionCosts::Perception));
	Counters->SetField(TEXT("perceptionQueries"), Collect(&FHMInteractionCosts::Queries));
	Counters->SetField(TEXT("busyShare"), Collect(&FHMInteractionCosts::Busy));
	// Por planejamento, e não por quadro; inclui os da preparação, que é onde quase todos acontecem.
	Counters->SetField(TEXT("planMs"), ToJson(Total->PlanCosts));
	Counters->SetField(TEXT("planQueries"), ToJson(Total->PlanQueries));

	const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
	Item->SetStringField(TEXT("load"), StaticEnum<EHMInteractionLoad>()->GetNameStringByValue(static_cast<int64>(Total->Load)));
	Item->SetStringField(TEXT("reachStyle"), Total->Style.IsNone() ? FString() : Total->Style.ToString());
	Item->SetNumberField(TEXT("touchesWithPreparation"), Total->Touches);
	Item->SetNumberField(TEXT("requestsWithoutTouch"), Total->Misses);
	Item->SetObjectField(TEXT("internalCounters"), Counters);
	Json.SetObjectField(TEXT("interaction"), Item);
}

void FHMInteractionLoad::End()
{
	for (const FCharacter& Character : Characters)
	{
		const AHMTouchTarget* Target = Character.Target.Get();
		const UWorld* World = Target ? Target->GetWorld() : nullptr;
		if (World && World->bIsTearingDown)
		{
			// Tudo que resta desfazer acaba junto com o mundo.
			break;
		}
		if (Character.IsComplete() && Character.Interaction->HasBegunPlay())
		{
			Character.Interaction->Cancel();
			Character.Reach->Abort();
			Character.Reach->SetProfile(Character.Style.Get());
			Character.Interaction->SetComponentTickEnabled(Character.bInteractionTick);
			Character.Reach->SetComponentTickEnabled(Character.bReachTick);
			Character.Awareness->SetPerceptionEnabled(Character.bPerception);
		}
		if (Character.Target.IsValid())
		{
			Character.Target->Destroy();
		}
	}
	Characters.Reset();
}
