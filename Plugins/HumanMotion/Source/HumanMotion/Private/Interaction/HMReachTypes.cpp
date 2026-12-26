// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMReachTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HMReachTypes)

namespace HumanMotion::Reach
{
	FString ToString(EHMReachClass Class)
	{
		switch (Class)
		{
		case EHMReachClass::DirectReach:
			return TEXT("só o braço");
		case EHMReachClass::UpperBodyReach:
			return TEXT("braço e tronco");
		case EHMReachClass::FullBodyReach:
			return TEXT("corpo inteiro");
		case EHMReachClass::RequiresTurn:
			return TEXT("precisa virar o corpo");
		case EHMReachClass::RequiresStep:
			return TEXT("precisa de um passo");
		case EHMReachClass::RequiresApproach:
			return TEXT("precisa se aproximar");
		case EHMReachClass::Blocked:
			return TEXT("obstruído");
		case EHMReachClass::OutOfReach:
			return TEXT("fora de alcance");
		case EHMReachClass::InvalidTarget:
			return TEXT("alvo inválido");
		}
		return TEXT("?");
	}

	FString ToString(EHMReachReason Reason)
	{
		switch (Reason)
		{
		case EHMReachReason::None:
			return TEXT("-");
		case EHMReachReason::InvalidData:
			return TEXT("dados inválidos");
		case EHMReachReason::TargetDisabled:
			return TEXT("alvo desativado");
		case EHMReachReason::TargetReserved:
			return TEXT("alvo em uso por outro personagem");
		case EHMReachReason::TargetDestroyed:
			return TEXT("alvo destruído");
		case EHMReachReason::HandNotAllowed:
			return TEXT("mão não permitida");
		case EHMReachReason::HandBusy:
			return TEXT("mão ocupada");
		case EHMReachReason::TooFar:
			return TEXT("longe demais");
		case EHMReachReason::TooClose:
			return TEXT("perto demais");
		case EHMReachReason::TooHigh:
			return TEXT("alto demais");
		case EHMReachReason::TooLow:
			return TEXT("baixo demais");
		case EHMReachReason::BehindBody:
			return TEXT("fora do giro confortável do tronco");
		case EHMReachReason::WrongSide:
			return TEXT("lado errado da superfície");
		case EHMReachReason::WristLimit:
			return TEXT("o punho não chega à orientação");
		case EHMReachReason::Unbalanced:
			return TEXT("perderia o equilíbrio");
		case EHMReachReason::Occluded:
			return TEXT("alvo encoberto");
		case EHMReachReason::PathObstructed:
			return TEXT("caminho obstruído");
		case EHMReachReason::ArmObstructed:
			return TEXT("sem espaço para o braço");
		case EHMReachReason::BodyObstructed:
			return TEXT("a cabeça bateria em algo");
		case EHMReachReason::NoStance:
			return TEXT("nenhuma posição de onde alcançar");
		case EHMReachReason::ApproachFailed:
			return TEXT("a aproximação falhou");
		case EHMReachReason::TargetMoved:
			return TEXT("o alvo se moveu");
		case EHMReachReason::PlayerMoved:
			return TEXT("o jogador se moveu");
		case EHMReachReason::PlayerCancelled:
			return TEXT("cancelado pelo jogador");
		case EHMReachReason::Interrupted:
			return TEXT("interrompido por outro sistema");
		case EHMReachReason::Falling:
			return TEXT("em queda");
		case EHMReachReason::TimedOut:
			return TEXT("tempo esgotado");
		case EHMReachReason::MissingRequirement:
			return TEXT("falta um requisito do alvo");
		case EHMReachReason::OutOfView:
			return TEXT("fora do campo de visão");
		}
		return TEXT("?");
	}

	FString ToString(EHMInteractionState State)
	{
		switch (State)
		{
		case EHMInteractionState::Idle:
			return TEXT("parado");
		case EHMInteractionState::Evaluating:
			return TEXT("avaliando");
		case EHMInteractionState::Approaching:
			return TEXT("aproximando");
		case EHMInteractionState::Aligning:
			return TEXT("alinhando");
		case EHMInteractionState::Preparing:
			return TEXT("preparando");
		case EHMInteractionState::Reaching:
			return TEXT("alcançando");
		case EHMInteractionState::PreContact:
			return TEXT("chegando");
		case EHMInteractionState::Contact:
			return TEXT("contato");
		case EHMInteractionState::Holding:
			return TEXT("mantendo");
		case EHMInteractionState::Retracting:
			return TEXT("recolhendo");
		case EHMInteractionState::Recovering:
			return TEXT("recuperando");
		}
		return TEXT("?");
	}

	FString ToString(EHMInteractionOutcome Outcome)
	{
		switch (Outcome)
		{
		case EHMInteractionOutcome::None:
			return TEXT("-");
		case EHMInteractionOutcome::InProgress:
			return TEXT("em andamento");
		case EHMInteractionOutcome::Completed:
			return TEXT("concluída");
		case EHMInteractionOutcome::Cancelled:
			return TEXT("cancelada");
		case EHMInteractionOutcome::Failed:
			return TEXT("falhou");
		case EHMInteractionOutcome::Refused:
			return TEXT("recusada");
		}
		return TEXT("?");
	}

	FString ToString(EHMHand Hand)
	{
		switch (Hand)
		{
		case EHMHand::None:
			return TEXT("nenhuma");
		case EHMHand::Left:
			return TEXT("esquerda");
		case EHMHand::Right:
			return TEXT("direita");
		}
		return TEXT("?");
	}

	EHMHand GetOtherHand(EHMHand Hand)
	{
		switch (Hand)
		{
		case EHMHand::Left:
			return EHMHand::Right;
		case EHMHand::Right:
			return EHMHand::Left;
		default:
			return EHMHand::None;
		}
	}

	bool IsHandAllowed(EHMHandRule Rule, EHMHand Hand)
	{
		switch (Rule)
		{
		case EHMHandRule::OnlyLeft:
			return Hand == EHMHand::Left;
		case EHMHandRule::OnlyRight:
			return Hand == EHMHand::Right;
		default:
			return Hand != EHMHand::None;
		}
	}
}
