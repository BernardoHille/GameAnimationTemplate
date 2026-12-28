// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/** O que o microdeslocamento está fazendo. */
enum class EHMPrecisePhase : uint8
{
	Idle,
	/** Virando no lugar, antes de andar ou em vez de andar. */
	Turning,
	Starting,
	Moving,
	Braking,
	/** Entrada já solta: espera o corpo parar e terminar de virar. */
	Settling,
	Done,
	Failed
};

/** Tamanho do deslocamento em termos do corpo. Descreve a distância; não muda as contas. */
enum class EHMStepScale : uint8
{
	/** A postura absorve: a cápsula não anda. */
	PosturalAdjustment,
	/** O peso passa de um pé ao outro, sem uma passada. */
	WeightShift,
	SmallStep,
	ShortWalk,
	Reposition
};

enum class EHMPreciseOutcome : uint8
{
	/** Ainda em andamento. */
	None,
	/** Parado dentro das duas tolerâncias. */
	Arrived,
	/** Parado perto o bastante para a postura absorver Residual. */
	Postural,
	/** Sem progresso: obstáculo, ou alguém desfazendo a entrada ou o giro. */
	Blocked,
	TimedOut,
	Cancelled,
	/** Parou longe demais e esgotou as correções. */
	Missed,
	/** Pedido com valor não finito ou limite impossível. */
	Invalid
};

HUMANMOTION_API const TCHAR* LexToString(EHMPrecisePhase Phase);
HUMANMOTION_API const TCHAR* LexToString(EHMStepScale Scale);
HUMANMOTION_API const TCHAR* LexToString(EHMPreciseOutcome Outcome);

/** Posições no plano do mundo. cm, s, graus. */
struct HUMANMOTION_API FHMPreciseMoveRequest
{
	FVector2D Location = FVector2D::ZeroVector;
	/** Frente do corpo ao terminar. Sem valor, fica a que o caminho deixar. */
	TOptional<double> Yaw;

	double LocationTolerance = 1.5;
	double YawTolerance = 3.0;
	double MaxSpeed = 165.0;
	double TimeLimit = 6.0;

	/** Até esta distância a cápsula não anda. */
	double PosturalDistance = 7.0;
	/** Até aqui o corpo vai de lado ou de costas; além, vira-se para onde anda e volta à orientação pedida perto do fim. */
	double StepDistance = 60.0;

	double MaxYawRate = 180.0;
	double YawAcceleration = 600.0;
	/** Torção entre o corpo e a cápsula, parados, a partir da qual o corpo dá passos para acompanhá-la. Abaixo, a postura absorve. */
	double BodyTurnAngle = 25.0;
};

/** O que se mede a cada quadro, antes de o movimento dele ser feito. */
struct HUMANMOTION_API FHMPreciseMoveSample
{
	FVector2D Location = FVector2D::ZeroVector;
	FVector2D Velocity = FVector2D::ZeroVector;
	double Yaw = 0.0;
	/** Velocidade que a entrada cheia daria agora, na direção do deslocamento. */
	double MaxSpeed = 0.0;
	/** Aceleração com a entrada cheia. cm/s². */
	double Acceleration = 0.0;
	/** Perda de velocidade quando a entrada diminui sem ser solta. cm/s². */
	double Braking = 0.0;
};

struct HUMANMOTION_API FHMPreciseMoveOutput
{
	/** Vetor de entrada no mundo, magnitude 0..1. Vale para o movimento do quadro que começa. */
	FVector2D Input = FVector2D::ZeroVector;
	/** Frente do corpo no fim do quadro. Já respeita os limites de velocidade e aceleração. */
	double Yaw = 0.0;
	double YawRate = 0.0;
	/** Orientação buscada agora: a pedida ou a do caminho. Sem bHasYawGoal, nenhuma. */
	double YawGoal = 0.0;
	bool bHasYawGoal = false;
	/** Freando, o que o corpo ainda vai andar até parar. Zero fora da frenagem. */
	double StopDistance = 0.0;
	EHMPrecisePhase Phase = EHMPrecisePhase::Idle;
	EHMStepScale Scale = EHMStepScale::PosturalAdjustment;
};

/** Válido também durante o movimento, com Outcome = None. */
struct HUMANMOTION_API FHMPreciseMoveResult
{
	EHMPreciseOutcome Outcome = EHMPreciseOutcome::None;
	/** Do corpo até o ponto pedido, no mundo: o que a postura ou outra tentativa precisa cobrir. */
	FVector2D Residual = FVector2D::ZeroVector;
	/** Giro que falta, com sinal. */
	double YawError = 0.0;
	/** Quanto o corpo passou do ponto, na direção em que ia. */
	double Overshoot = 0.0;
	double Time = 0.0;
	/** Vezes em que o corpo saiu andando. Mais de uma = houve correção. */
	int32 NumLegs = 0;
};

/**
 * Leva o personagem a um ponto e a uma orientação próximos só com a entrada de movimento e um giro limitado: quem move a cápsula continua
 * sendo o CharacterMovement, com colisão, aceleração e frenagem.
 *
 * Supõe a resposta do CharacterMovement à entrada: a magnitude multiplica ao mesmo tempo a velocidade máxima e a aceleração. Por isso
 * MinAnalogWalkSpeed precisa ser zero: com ele, a menor velocidade possível seria a dele, qualquer que fosse a entrada.
 *
 * A entrada é reduzida ao longo do caminho e só é solta perto do passo mais lento da animação. O ponto de parada então quase não depende
 * da frenagem real nem de quando ela começa.
 */
class HUMANMOTION_API FHMPreciseMove
{
public:
	/** Falso se o pedido não servir. Durante outro deslocamento, continua do movimento atual; o tempo limite recomeça. */
	bool Start(const FHMPreciseMoveRequest& InRequest);

	/** Chamado uma vez por quadro, antes do CharacterMovement, com a duração do quadro que ele vai simular. */
	const FHMPreciseMoveOutput& Update(const FHMPreciseMoveSample& Sample, double DeltaSeconds);

	/**
	 * Desiste. A entrada e o giro ainda levam alguns quadros para chegar a zero sem tranco: continue chamando Update enquanto IsActive.
	 * Com bImmediate termina aqui: é para quando outro já comanda o personagem neste quadro, como o jogador que retoma o movimento. Parar
	 * de chamar Update sem isso deixaria o deslocamento aberto, e o próximo continuaria do giro dele.
	 */
	void Cancel(bool bImmediate = false);

	bool IsActive() const { return Output.Phase != EHMPrecisePhase::Idle && Output.Phase < EHMPrecisePhase::Done; }
	EHMPrecisePhase GetState() const { return Output.Phase; }
	const FHMPreciseMoveOutput& GetOutput() const { return Output; }
	/** O último pedido aceito. */
	const FHMPreciseMoveRequest& GetRequest() const { return Request; }
	const FHMPreciseMoveResult& GetResult() const { return Result; }

	static EHMStepScale GetStepScale(double Distance, double PosturalDistance);

private:
	void BeginLeg(const FHMPreciseMoveSample& Sample);
	/** Encerra com Outcome assim que a entrada e o giro chegarem a zero. */
	void End(EHMPreciseOutcome Outcome);
	void Finish(EHMPreciseOutcome Outcome);
	/** Velocidade para o fim deste quadro. Zero = sem entrada. */
	double PlanSpeed(const FHMPreciseMoveSample& Sample, double DeltaSeconds);
	/** Depois de solta a entrada: espera o corpo parar e decide se a posição serve. */
	void Settle(const FHMPreciseMoveSample& Sample);
	/** Falso se não houver orientação a buscar. */
	bool GetYawGoal(double& OutYaw) const;
	void Turn(const FHMPreciseMoveSample& Sample, double DeltaSeconds);

	FHMPreciseMoveRequest Request;
	FHMPreciseMoveOutput Output;
	FHMPreciseMoveResult Result;

	/** Motivo do encerramento em curso. */
	EHMPreciseOutcome Ending = EHMPreciseOutcome::None;
	bool bNewRequest = false;
	bool bReleased = false;
	/** Neste trecho o corpo se vira para onde anda. */
	bool bFacesPath = false;
	/** E ainda não virou o bastante para sair andando. */
	bool bAwaitsTurn = false;

	/** Direção do deslocamento. Congela perto do ponto, onde o ruído da medida a faria girar. */
	FVector2D Direction = FVector2D::ZeroVector;
	double LegDistance = 0.0;
	/** O que falta ao longo de Direction. Negativo = passou. */
	double Remaining = 0.0;
	/** Velocidade pedida para o fim do quadro anterior. */
	double Speed = 0.0;

	/** Último ponto em que houve progresso, e há quanto tempo. */
	double BestRemaining = 0.0;
	double TravelStall = 0.0;
	double TurnMark = 0.0;
	double TurnStall = 0.0;
};
