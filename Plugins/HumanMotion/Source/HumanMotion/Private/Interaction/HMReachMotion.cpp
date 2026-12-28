// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMReachMotion.h"

namespace HumanMotion::ReachMotionPrivate
{
	using HumanMotion::Reach::FHandPath;

	/** Fora desta faixa a metade curta do movimento viraria um tranco. */
	constexpr double MinPeak = 0.2;
	constexpr double MaxPeak = 0.8;

	/** Trecho do caminho em que a mão gira da orientação da animação para a do contato. */
	constexpr double HandTurnStart = 0.04;
	constexpr double HandTurnEnd = 0.76;

	/** Dobra do punho que ninguém estranha no meio de um movimento, e a folga sobre a que o contato pede. graus. */
	constexpr double ComfortableWrist = 40.0;
	constexpr double WristMargin = 3.0;

	/** Tempo em que um braço em movimento para sem parecer que bateu em algo. s. */
	constexpr double ComfortableBrake = 0.15;
	/** Freada mais curta que se admite, quando a mão está quase parada quase no fim. s. */
	constexpr double ShortestBrake = 0.001;

	/** O trecho reto da chegada, em fração do pré-contato. Um pouco menos que 1 suaviza a entrada e custa até 1 mm de desvio lateral. */
	constexpr double StraightArrival = 0.75;
	/** Raio com que a mão entra nesse trecho: fração do tamanho do caminho, até este múltiplo da distância de pré-contato. */
	constexpr double ArrivalRounding = 0.2;
	constexpr double MaxArrivalRounding = 1.5;
	/** A curva passa por dentro do ponto de passagem, a 1/1,6 do afastamento dele: PathArc fala da curva, não do ponto. */
	constexpr double ViaGain = 1.6;
	/** Daqui em diante a curva não cresce mais: num alcance longo o corpo inteiro avança, e a mão segue quase reta. cm. */
	constexpr double LongestArcSpan = 60.0;

	/** Onde a mão mais se afasta da reta quando nada a obriga a subir antes, e quando a superfície obriga. */
	constexpr double NaturalArcPosition = 0.45;
	constexpr double LiftArcPosition = 0.05;
	/** Quanto da altura pedida pela borda resta no caminho direto, que conta com ela perto do alvo, e não rente ao corpo. */
	constexpr double DirectLift = 0.4;
	/** Na volta, os dedos vêm atrás do punho e já pendem ao passar pela quina: a mão se ergue mais do que ao chegar. */
	constexpr double DirectReturnLift = 0.7;

	/** Mão pendente sobre a borda de um tampo: a altura da mão mais a folga e o que a curva corta. Relativa à altura do ombro. */
	constexpr double ReachLiftRatio = 0.185;
	/** O mesmo na volta, relativo à altura do punho em repouso. Mais baixo: a mão já vem espalmada e se abaixa depois da borda. */
	constexpr double RetractLiftRatio = 0.24;
	/**
	 * Quem apoia a mão numa superfície à altura do cotovelo já a traz na horizontal, com o antebraço: nada pende, e basta passar rente. A
	 * folga cai até esta fração entre as duas alturas, dadas em relação ao ombro.
	 */
	constexpr double HighLift = 0.55;
	constexpr double HighLiftStart = 0.6;
	constexpr double HighLiftFull = 0.8;
	/** Recuo da mão enquanto sobe, por cm que ainda falta subir: os dedos se erguem para a frente, em direção à borda. */
	constexpr double LiftRetreat = 1.0;
	/** Recuo máximo. cm. */
	constexpr double MaxLiftRetreat = 26.0;
	/**
	 * Alturas do alvo, em relação ao ombro, em que o recuo começa a diminuir e em que deixa de existir. Quem alcança algo à altura do
	 * ombro sobe a mão pela frente do peito; recuada, ela daria a volta por trás do corpo.
	 */
	constexpr double RetreatFadeStart = 0.85;
	constexpr double RetreatFadeEnd = 1.05;
	/** Quanto a mão que sobe até lá passa à frente do ombro, relativo ao braço. Quem acabou de andar pode tê-la atrás do corpo. */
	constexpr double FrontClearance = 0.5;
	/** Quanto a mão que volta por cima de uma borda fica à frente do ombro, relativo ao braço. Atrás dele, só com o cotovelo na altura do ombro. */
	constexpr double ReturnClearance = 0.2;
	/** A que distância para fora do ombro, em comprimentos de braço, a mão que volta começa a poder desviar para o lado, e desvia de todo. */
	constexpr double AsideStart = 0.29;
	constexpr double AsideFull = 0.39;
	/** Cosseno entre a vertical e a linha ombro-punho em que os dedos começam a pender e em que pendem de todo. */
	constexpr double HangStart = 0.6;
	constexpr double HangFull = 0.95;

	/** Afastamento do corpo por cm de cruzamento, e por cm de desnível. */
	constexpr double CrossingClearance = 0.35;
	constexpr double HeightClearance = 0.15;

	/** Tronco e cabeça com a espessura da mão, relativos à altura do ombro: do eixo do corpo à frente e ao lado, e onde a cabeça acaba. */
	constexpr double BodyDepthRatio = 0.095;
	constexpr double BodyWidthRatio = 0.125;
	constexpr double HeadTopRatio = 1.35;
	constexpr double HeadFadeRatio = 0.1;
	/**
	 * Menor distância entre a mão em movimento e o ombro, em relação ao braço. Mais perto que isso o cotovelo se fecha de todo e gira em
	 * torno do braço mais depressa do que uma pessoa consegue.
	 */
	constexpr double ShoulderClearance = 0.45;
	/** Quanto, no máximo, o ponto de passagem se afasta por causa disso, em relação ao braço: a mão não abre uma volta ao lado do corpo. */
	constexpr double MaxShoulderDetour = 1.1;
	/** Quanto o ponto de passagem fica, no mínimo, à frente de uma superfície rente ao corpo. cm. */
	constexpr double SurfaceMargin = 3.0;

	/** Peso mínimo com que o ponto de passagem move a curva. Perto das pontas ele a move menos, e empurrá-lo mais só a deformaria. */
	constexpr double WeakestInfluence = 0.4;
	/** Afastamentos do corpo: em quantos pontos se confere o caminho, e quantas vezes ele é corrigido. */
	constexpr int32 NumBodySamples = 16;
	constexpr int32 NumBodyPasses = 4;

	/** Afastamento de um caminho alternativo: fração da altura do ombro mais fração do percurso. */
	constexpr double DetourRatio = 0.06;
	constexpr double DetourGain = 0.2;
	constexpr int32 NumDetours = 6;
	constexpr int32 TuckedDetour = 5;

	/** Do ombro ao punho com o braço reto, relativo à altura do ombro (antropometria). */
	constexpr double ArmLengthRatio = 0.37;
	/** Mão recolhida, em frações do braço: à frente do ombro, por fora dele e abaixo dele. */
	const FVector TuckedOffset(0.25, 0.12, -0.4);

	/** Valor de uma curva e as duas primeiras derivadas. */
	struct FCurvePoint
	{
		double Value = 0.0;
		double Slope = 0.0;
		double Bend = 0.0;
	};

	/**
	 * Jerk mínimo com o tempo deformado por W = T(1 + k) / (1 - k + 2kT), que é suave e leva 0 a 0 e 1 a 1. k sai de exigir que a
	 * velocidade do resultado, e não só a da deformação, tenha o máximo em Peak. Em 0,5, k = 0 e a curva é a original.
	 */
	FCurvePoint EvaluateMinimumJerk(double T, double Peak)
	{
		const double Center = FMath::IsFinite(Peak) ? FMath::Clamp(Peak, MinPeak, MaxPeak) : 0.5;
		const double Early = 0.5 - Center;
		const double Ratio = 2.0 * Early / (Center * (1.0 - Center));
		const double Skew = 0.5 * Ratio / (3.0 + Ratio * Early);

		const double Scale = 1.0 - Skew + 2.0 * Skew * T;
		const double W = T * (1.0 + Skew) / Scale;
		const double WarpSlope = (1.0 - Skew * Skew) / (Scale * Scale);
		const double WarpBend = -4.0 * Skew * WarpSlope / Scale;

		const double JerkSlope = 30.0 * FMath::Square(W * (1.0 - W));
		const double JerkBend = 60.0 * W * (1.0 - W) * (1.0 - 2.0 * W);
		FCurvePoint Point;
		Point.Value = W * W * W * (10.0 + W * (6.0 * W - 15.0));
		Point.Slope = JerkSlope * WarpSlope;
		Point.Bend = JerkBend * WarpSlope * WarpSlope + JerkSlope * WarpBend;
		return Point;
	}

	/** Parada mais suave a partir de uma velocidade e uma aceleração, sem lugar marcado para parar: jerk mínimo de ponta livre. */
	FCurvePoint EvaluateBrake(double T, double Velocity, double Acceleration)
	{
		const double Cubic = -Velocity - Acceleration * 2.0 / 3.0;
		const double Quartic = 0.5 * Velocity + 0.25 * Acceleration;
		FCurvePoint Point;
		Point.Value = T * (Velocity + T * (0.5 * Acceleration + T * (Cubic + T * Quartic)));
		Point.Slope = Velocity + T * (Acceleration + T * (3.0 * Cubic + T * 4.0 * Quartic));
		Point.Bend = Acceleration + T * (6.0 * Cubic + T * 12.0 * Quartic);
		return Point;
	}

	/** Maior freada que não passa de um ponto à frente. Velocity >= 0. */
	double GetLongestBrake(double Distance, double Velocity, double Acceleration)
	{
		const double Discriminant = Velocity * Velocity / 4.0 + Acceleration * Distance / 3.0;
		const double Divisor = Velocity / 2.0 + FMath::Sqrt(FMath::Max(Discriminant, 0.0));
		// Desacelerando depressa, a mão para antes do ponto qualquer que seja a duração.
		return Discriminant < 0.0 || Divisor < UE_DOUBLE_SMALL_NUMBER ? UE_DOUBLE_BIG_NUMBER : 2.0 * Distance / Divisor;
	}

	/**
	 * Maior freada que não passa de um ponto atrás, quando a aceleração já inverte o movimento: quem troca de alvo duas vezes seguidas
	 * é pego com a mão quase parada e muita aceleração, e é ela que o levaria longe. Velocity >= 0; Return > 0 é a aceleração contrária.
	 */
	double GetLongestReturn(double Distance, double Velocity, double Return)
	{
		return (3.0 * Velocity + 6.0 * FMath::Sqrt(Velocity * Velocity / 4.0 + Return * FMath::Max(Distance, 0.0) / 3.0)) / Return;
	}

	double FiniteOr(double Value, double Fallback)
	{
		return FMath::IsFinite(Value) ? Value : Fallback;
	}

	/** Linha quebrada do caminho, relativa ao alvo, com o arredondamento de cada canto. */
	struct FPathShape
	{
		explicit FPathShape(const FHandPath& Path)
			: Start(Path.Span)
		{
			const double Distance = Start.Size();
			const double PreContact = GetPreContactDistance(Path, Distance);
			const double Straight = StraightArrival * PreContact;
			const double Rounding = FMath::Min(ArrivalRounding * (Distance + Path.Arc.Size()), MaxArrivalRounding * Path.PreContactDistance);
			const FVector Direction = Path.Normal.GetSafeNormal();
			Gate = Direction * (Straight + FMath::Max(Rounding, 0.0));
			Via = FMath::Lerp(Start, Gate, FMath::Clamp(Path.ArcPosition, 0.0, 1.0)) + Path.Arc;

			(Via - Start).ToDirectionAndLength(Directions[0], First);
			(Gate - Via).ToDirectionAndLength(Directions[1], Middle);
			(-Gate).ToDirectionAndLength(Directions[2], Last);
			Length = First + Middle + Last;
			const double Turning = Direction.IsZero() ? Length : Length - Straight;
			ViaRadius = FMath::Clamp(Turning - First, 0.0, First);
			GateRadius = FMath::Clamp(Turning - First - Middle, 0.0, First + Middle);
		}

		/** Num percurso curto não há espaço para a distância inteira: metade para se alinhar, metade para chegar. */
		static double GetPreContactDistance(const FHandPath& Path, double Distance)
		{
			return FMath::Clamp(Path.PreContactDistance, 0.0, 0.5 * Distance);
		}

		/** Posição relativa ao alvo depois de percorrer Travel cm da linha. */
		FVector GetPosition(double Travel) const
		{
			const FVector Line = Travel < First ? Start + Directions[0] * Travel
				: Travel < First + Middle ? Via + Directions[1] * (Travel - First)
				: Gate + Directions[2] * (Travel - First - Middle);
			return Line + (Directions[1] - Directions[0]) * GetCornerCut(Travel - First, ViaRadius)
				+ (Directions[2] - Directions[1]) * GetCornerCut(Travel - First - Middle, GateRadius);
		}

		FVector Start;
		FVector Via;
		FVector Gate;
		FVector Directions[3];
		double First = 0.0;
		double Middle = 0.0;
		double Last = 0.0;
		double Length = 0.0;
		double ViaRadius = 0.0;
		double GateRadius = 0.0;

	private:
		/** Quanto se corta um canto: a direção passa de uma à outra por smoothstep, e fora do raio a linha é exata. */
		static double GetCornerCut(double FromCorner, double Radius)
		{
			const double Inside = Radius > UE_DOUBLE_KINDA_SMALL_NUMBER ? 0.5 * (1.0 - FMath::Abs(FromCorner) / Radius) : 0.0;
			return Inside > 0.0 ? Radius * Inside * Inside * Inside * (2.0 - Inside) : 0.0;
		}
	};

	FHandPath MakePath(const FHMReachTiming& Timing, const FVector& Start, const FVector& End, const FVector& Normal)
	{
		FHandPath Path;
		Path.Normal = Normal.ContainsNaN() ? FVector::ZeroVector : Normal.GetSafeNormal();
		Path.PreContactDistance = FMath::Max(FiniteOr(Timing.PreContactDistance, 0.0), 0.0);
		Path.ArcPosition = NaturalArcPosition;
		Path.Span = Start - End;
		return Path;
	}

	double GetBulge(const FHMReachTiming& Timing, const FHandPath& Path)
	{
		return ViaGain * FMath::Max(FiniteOr(Timing.PathArc, 0.0), 0.0) * FMath::Min(Path.Span.Size(), LongestArcSpan);
	}

	FVector GetOutward(EHMHand Hand)
	{
		return FVector(0.0, Hand == EHMHand::Left ? -1.0 : 1.0, 0.0);
	}

	/**
	 * Quanto o ponto de passagem se afasta do corpo além da curvatura do perfil. Quem cruza o braço passa à frente do tronco e do rosto;
	 * quem sobe ou desce muito passa à frente do ombro ou dos joelhos, que dobram para a frente quando o corpo abaixa.
	 */
	FVector GetBodyClearance(const FHandPath& Path, const FVector& Outward)
	{
		const double Crossing = FMath::Max(Path.Span | Outward, 0.0);
		const double Descent = FMath::Max(Path.Span.Z, 0.0);
		return FVector::ForwardVector * (CrossingClearance * Crossing + HeightClearance * FMath::Abs(Path.Span.Z)) + Outward * (HeightClearance * Descent);
	}

	/**
	 * Altura do ponto de passagem para os dedos de uma mão pendente passarem por cima da borda de um tampo, que pode estar em qualquer
	 * ponto entre a mão e o alvo. Superfícies que não olham para cima não a pedem. RelativeHeight é a altura do alvo sobre a do ombro.
	 */
	double GetTableLift(const FHandPath& Path, double FullLift, double RelativeHeight)
	{
		const double Lateral = FVector::VectorPlaneProject(Path.Span, Path.Normal).Size();
		const double Needed = FullLift * FMath::Lerp(1.0, HighLift, FMath::SmoothStep(HighLiftStart, HighLiftFull, RelativeHeight));
		return FMath::Max(Path.Normal.Z, 0.0) * FMath::Min(Needed, Lateral);
	}

	/**
	 * Põe o ponto de passagem a pelo menos Height do plano da superfície, e a mais Raise do que o mínimo. Se a mão sai de mais baixo que
	 * isso, bEarly também o antecipa: ela primeiro sobe e só depois avança, com o cotovelo alto. É o preço de uma borda rente ao corpo.
	 * RelativeHeight é a altura do alvo sobre a do ombro.
	 */
	void KeepOffSurface(FHandPath& Path, double Height, double Raise, bool bEarly, double RelativeHeight)
	{
		const double Floor = FMath::Max(Height, FPathShape(Path).Gate.Size()) + Raise;
		if (Path.Normal.IsZero() || Floor < UE_DOUBLE_KINDA_SMALL_NUMBER)
		{
			return;
		}
		if (bEarly)
		{
			const double Urgency = FMath::Clamp((Floor - (Path.Span | Path.Normal)) / (0.5 * Floor), 0.0, 1.0);
			const FVector Advance = -FVector::VectorPlaneProject(Path.Span, Path.Normal).GetSafeNormal();
			Path.Arc -= Advance * (Urgency * FMath::Max(Path.Arc | Advance, 0.0));
			Path.ArcPosition = FMath::Lerp(Path.ArcPosition, FMath::Min(Path.ArcPosition, LiftArcPosition), Urgency);
			const double Retreat = MaxLiftRetreat * (1.0 - FMath::SmoothStep(RetreatFadeStart, RetreatFadeEnd, RelativeHeight));
			Path.Arc -= Advance * FMath::Clamp(LiftRetreat * (Height - (Path.Span | Path.Normal)), 0.0, Retreat);
		}
		Path.Arc += Path.Normal * FMath::Max(Floor - (FPathShape(Path).Via | Path.Normal), 0.0);
	}

	/** Até onde o ponto de passagem pode ir numa direção (unitária) sem atravessar a superfície do alvo. */
	double LimitPush(const FHandPath& Path, const FPathShape& Shape, const FVector& Direction, double Push)
	{
		const double Into = -(Direction | Path.Normal);
		return Into > 0.0 ? FMath::Min(Push, FMath::Max((Shape.Via | Path.Normal) - SurfaceMargin, 0.0) / Into) : Push;
	}

	/** Quem sobe a mão até a altura do ombro, ou a baixa de lá, passa com ela à frente do ombro, mesmo que ela comece ou acabe atrás. */
	void KeepInFront(FHandPath& Path, const FVector& End, const FVector& RestShoulder, double RelativeHeight)
	{
		const FPathShape Shape(Path);
		const double Front = RestShoulder.X + FrontClearance * ArmLengthRatio * RestShoulder.Z;
		const double Missing = FMath::Max(Front - (End.X + Shape.Via.X), 0.0) * FMath::SmoothStep(RetreatFadeStart, RetreatFadeEnd, RelativeHeight);
		Path.Arc += FVector::ForwardVector * LimitPush(Path, Shape, FVector::ForwardVector, Missing);
	}

	/** Quanto a curva anda por cm do ponto de passagem, a Travel cm do começo. */
	double GetInfluence(const FPathShape& Shape, double Travel)
	{
		return FMath::Max(Travel < Shape.First ? Travel / Shape.First : 1.0 - (Travel - Shape.First) / Shape.Middle, WeakestInfluence);
	}

	/**
	 * Leva o caminho para fora do ombro da própria mão. Quem se inclina leva o ombro para a frente, até onde a mão passaria: ele vai de
	 * RestShoulder, com a mão em repouso, a EndShoulder, com a mão no alvo, e na volta o tronco se ergue depois da mão. Sideways, de 0
	 * a 1, é quanto o desvio pode ser para o lado, e não só para a frente.
	 */
	void KeepOffShoulder(FHandPath& Path, const FVector& End, const FVector& RestShoulder, const FVector& EndShoulder, const FVector& Outward,
		double Sideways = 1.0)
	{
		const double ArmLength = ArmLengthRatio * RestShoulder.Z;
		const double Radius = FMath::Min3(ShoulderClearance * ArmLength, FVector::Dist(End, EndShoulder), FVector::Dist(End + Path.Span, RestShoulder));
		double Budget = MaxShoulderDetour * ArmLength;
		for (int32 Pass = 0; Pass < NumBodyPasses; ++Pass)
		{
			const FPathShape Shape(Path);
			FVector Away = FVector::ZeroVector;
			double Push = 0.0;
			for (int32 Index = 1; Index < NumBodySamples; ++Index)
			{
				const double S = static_cast<double>(Index) / NumBodySamples;
				const FVector Position = End + Shape.GetPosition(Shape.Length * S);
				const FVector Apart = Position - FMath::Lerp(RestShoulder, EndShoulder, S * (2.0 - S));
				const double Inside = Radius * Radius - Apart.SizeSquared();
				if (Inside > 0.0)
				{
					// Para fora do corpo, e tanto mais para o lado em que a mão já está do ombro. Nunca para trás: ali o braço não passa.
					const FVector Side = Apart.GetSafeNormal2D();
					const FVector Around = (FVector(FMath::Max(Side.X, 0.0), Side.Y, 0.0) + Outward + FVector::ForwardVector * 0.3).GetSafeNormal();
					const FVector Direction = FMath::Lerp(FVector::ForwardVector, Around, Sideways).GetSafeNormal();
					const double Along = Apart | Direction;
					const double Needed = (FMath::Sqrt(Along * Along + Inside) - Along) / GetInfluence(Shape, Shape.Length * S);
					if (Needed > Push)
					{
						Push = Needed;
						Away = Direction;
					}
				}
			}
			Push = LimitPush(Path, Shape, Away, FMath::Min(Push, Budget));
			if (Push < UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				return;
			}
			Path.Arc += Away * Push;
			Budget -= Push;
		}
	}

	/**
	 * Leva o caminho para a frente do tronco e da cabeça. Uma superfície virada para o outro lado, ou rente ao peito, faz a mão dar a
	 * volta para chegar pela normal, e a volta mais curta passaria por dentro do corpo.
	 */
	void KeepOffBody(FHandPath& Path, const FVector& End, double ShoulderHeight)
	{
		const double Depth = BodyDepthRatio * ShoulderHeight;
		const double Width = BodyWidthRatio * ShoulderHeight;
		if (!(Width > UE_DOUBLE_KINDA_SMALL_NUMBER))
		{
			return;
		}
		for (int32 Pass = 0; Pass < NumBodyPasses; ++Pass)
		{
			const FPathShape Shape(Path);
			double Push = 0.0;
			for (int32 Index = 1; Index < NumBodySamples; ++Index)
			{
				const double Travel = Shape.Length * Index / NumBodySamples;
				const FVector Position = End + Shape.GetPosition(Travel);
				const double Front = Depth * FMath::Sqrt(FMath::Max(1.0 - FMath::Square(Position.Y / Width), 0.0));
				const double Head = FMath::Clamp((HeadTopRatio - Position.Z / ShoulderHeight) / HeadFadeRatio, 0.0, 1.0);
				Push = FMath::Max(Push, (Front - Position.X) * (Front > 0.0 ? Head : 0.0) / GetInfluence(Shape, Travel));
			}
			Push = LimitPush(Path, Shape, FVector::ForwardVector, Push);
			if (Push < UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				return;
			}
			Path.Arc.X += Push;
		}
	}
}

namespace HumanMotion::Reach
{
	double GetMinimumJerk(double T, double Peak)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		return EvaluateMinimumJerk(FMath::Clamp(FiniteOr(T, 0.0), 0.0, 1.0), Peak).Value;
	}

	double GetHandTurn(double S)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		return FMath::SmoothStep(HandTurnStart, HandTurnEnd, S);
	}

	double GetWristRange(const FVector& EndForearm, const FVector& EndFingers)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		return FMath::DegreesToRadians(FMath::Max(ComfortableWrist, FMath::RadiansToDegrees(FQuat::FindBetweenVectors(EndForearm, EndFingers).GetAngle()) + WristMargin));
	}

	// --- Transição ---

	void FTransition::Reset(double InValue)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		Value = FiniteOr(InValue, Value);
		Velocity = 0.0;
		Acceleration = 0.0;
		Target = Value;
		Low = Value;
		High = Value;
		Time = 0.0;
		Duration = 0.0;
	}

	void FTransition::Start(double InTarget, double InDuration, double Peak)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		if (!FMath::IsFinite(InTarget) || !FMath::IsFinite(InDuration))
		{
			return;
		}
		if (InDuration <= UE_DOUBLE_KINDA_SMALL_NUMBER)
		{
			Reset(InTarget);
			return;
		}

		const bool bResting = Velocity == 0.0 && Acceleration == 0.0;
		// Uma freada em curso pode estar a caminho de além do alvo: exigir que parasse nele seria um tranco.
		const double BrakeEnd = Time < BrakeTime ? From + BrakeDistance : Target;
		Low = bResting ? Value : Target < Value ? FMath::Min(Target, BrakeEnd) : Low;
		High = bResting ? Value : Target > Value ? FMath::Max(Target, BrakeEnd) : High;
		BrakeTime = InDuration;
		if (!bResting)
		{
			// Quem volta freia logo, sem passar de onde o movimento anterior já ia parar. Quem segue em frente pode frear por mais tempo,
			// enquanto não passar do alvo nem inverter o sentido no caminho.
			const double Side = Velocity < 0.0 ? -1.0 : 1.0;
			const double Ahead = (InTarget - Value) * Side;
			double Shortest = FMath::Min(ComfortableBrake, GetLongestBrake(Side > 0.0 ? High - Value : Value - Low, Velocity * Side, Acceleration * Side));
			if (Acceleration * Side < 0.0)
			{
				const double Behind = FMath::Max(Side > 0.0 ? Value - Low : High - Value, -Ahead);
				Shortest = FMath::Min(Shortest, GetLongestReturn(Behind, Velocity * Side, -Acceleration * Side));
			}
			double Longest = 0.0;
			if (Ahead > 0.0)
			{
				const double Turnaround = Acceleration * Side < 0.0 ? -3.0 * Velocity / Acceleration : UE_DOUBLE_BIG_NUMBER;
				Longest = FMath::Min(Turnaround, GetLongestBrake(Ahead, Velocity * Side, Acceleration * Side));
			}
			BrakeTime = FMath::Min(InDuration, FMath::Max3(ShortestBrake, Shortest, Longest));
		}

		From = Value;
		Target = InTarget;
		Time = 0.0;
		Duration = InDuration;
		PeakTime = bResting ? Peak : 0.5;
		BrakeVelocity = Velocity * BrakeTime;
		BrakeAcceleration = Acceleration * BrakeTime * BrakeTime;
		BrakeDistance = BrakeVelocity / 2.0 + BrakeAcceleration / 12.0;
		if (!bResting && FMath::IsNearlyEqual(Target, From + BrakeDistance, UE_DOUBLE_SMALL_NUMBER))
		{
			// A própria freada termina no alvo: não há mais nada a esperar.
			Duration = BrakeTime;
		}
	}

	void FTransition::Update(double DeltaTime)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		if (!(DeltaTime > 0.0) || !FMath::IsFinite(DeltaTime) || IsDone())
		{
			return;
		}
		Time += DeltaTime;
		if (IsDone())
		{
			Value = Target;
			Velocity = 0.0;
			Acceleration = 0.0;
			return;
		}
		const double Travel = Target - From - BrakeDistance;
		const FCurvePoint Go = EvaluateMinimumJerk(Time / Duration, PeakTime);
		const FCurvePoint Brake = EvaluateBrake(FMath::Min(Time / BrakeTime, 1.0), BrakeVelocity, BrakeAcceleration);
		Value = From + Brake.Value + Travel * Go.Value;
		Velocity = Brake.Slope / BrakeTime + Travel * Go.Slope / Duration;
		Acceleration = Brake.Bend / (BrakeTime * BrakeTime) + Travel * Go.Bend / (Duration * Duration);
	}

	double GetReachDuration(const FHMReachTiming& Timing, double Distance, double Effort)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		const double Shortest = FMath::Max(FiniteOr(Timing.MinReachTime, 0.0), 0.1);
		const double Longest = FMath::Max(FiniteOr(Timing.MaxReachTime, Shortest), Shortest);
		const double Meters = FMath::Max(FiniteOr(Distance, 0.0), 0.0) / 100.0;
		const double Wanted = Timing.ReachBase + Timing.ReachPerMeter * Meters + Timing.ReachPerEffort * FMath::Clamp(FiniteOr(Effort, 0.0), 0.0, 1.0);
		return FMath::Clamp(FiniteOr(Wanted, Shortest), Shortest, Longest);
	}

	// --- Caminho ---

	FVector FHandPath::GetOffset(double S) const
	{
		using namespace HumanMotion::ReachMotionPrivate;

		if (!(S > 0.0) || S >= 1.0)
		{
			return FVector::ZeroVector;
		}
		const FPathShape Shape(*this);
		const FVector Offset = Shape.GetPosition(S * Shape.Length) - Span * (1.0 - S);
		return Offset.ContainsNaN() ? FVector::ZeroVector : Offset;
	}

	double FHandPath::GetPreContactStart(double Distance) const
	{
		using namespace HumanMotion::ReachMotionPrivate;

		const FPathShape Shape(*this);
		const double Straight = Span.Size();
		const double Actual = FMath::Max(FiniteOr(Distance, Straight), 0.0);
		// O alvo pode ter andado desde que o caminho foi feito: o que muda na reta muda no percurso.
		const double Length = Shape.Length + Actual - Straight;
		const double Start = 1.0 - FPathShape::GetPreContactDistance(*this, Actual) / Length;
		return Length > UE_DOUBLE_KINDA_SMALL_NUMBER && FMath::IsFinite(Start) ? FMath::Clamp(Start, 0.0, 1.0) : 0.0;
	}

	double FHandPath::GetLength() const
	{
		using namespace HumanMotion::ReachMotionPrivate;

		const FPathShape Shape(*this);
		// Por fora dos cantos a linha é exata. Dentro, amostrar basta: serve para escolher uma duração.
		constexpr int32 NumSamples = 16;
		double Length = 0.0;
		FVector Previous = Shape.Start;
		for (int32 Index = 1; Index <= NumSamples; ++Index)
		{
			const FVector Position = Shape.GetPosition(Shape.Length * Index / NumSamples);
			Length += FVector::Dist(Previous, Position);
			Previous = Position;
		}
		return FiniteOr(Length, 0.0);
	}

	FHandPath Transform(const FHandPath& Path, const FTransform& Transform)
	{
		const double Scale = Transform.GetMaximumAxisScale();
		FHandPath Result = Path;
		Result.Arc = Transform.TransformVector(Path.Arc);
		Result.Span = Transform.TransformVector(Path.Span);
		Result.Normal = Transform.TransformVectorNoScale(Path.Normal);
		Result.PreContactDistance = Path.PreContactDistance * Scale;
		return Result;
	}

	bool MakeReachPath(const FHMReachTiming& Timing, EHMHand Hand, const FVector& Shoulder, const FVector& HandStart, const FHMReachGoal& Goal,
		const FVector& WristGoal, const FVector& EndShoulder, int32 Detour, FHandPath& OutPath)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		OutPath = FHandPath();
		if (Detour < 0 || Detour > NumDetours || Shoulder.ContainsNaN() || HandStart.ContainsNaN() || WristGoal.ContainsNaN() || EndShoulder.ContainsNaN())
		{
			return false;
		}
		OutPath = MakePath(Timing, HandStart, WristGoal, Goal.Normal);
		const FVector Outward = GetOutward(Hand);
		const FVector Clearance = GetBodyClearance(OutPath, Outward);
		const double Hang = FMath::SmoothStep(HangStart, HangFull, (Shoulder - HandStart).GetSafeNormal().Z);
		const double RelativeHeight = WristGoal.Z / FMath::Max(Shoulder.Z, UE_DOUBLE_KINDA_SMALL_NUMBER);
		const double Lift = GetTableLift(OutPath, Hang * ReachLiftRatio * Shoulder.Z, RelativeHeight);

		FVector Extra = FVector::ZeroVector;
		switch (Detour)
		{
		case 2:
			Extra = FVector::UpVector;
			break;
		case 3:
			Extra = Outward;
			break;
		case 4:
			Extra = FVector::UpVector + Outward;
			break;
		case 6:
			// Por dentro só há lugar à frente do tronco.
			Extra = FVector::ForwardVector + FVector::UpVector * 0.4 - Outward * 0.8;
			break;
		default:
			break;
		}
		Extra *= DetourRatio * Shoulder.Z + DetourGain * OutPath.Span.Size();

		if (Detour == TuckedDetour)
		{
			// A mão sobe rente ao corpo até a altura da chegada e só então avança.
			const FVector Offset = TuckedOffset * (ArmLengthRatio * Shoulder.Z);
			const double Top = Shoulder.Z + Offset.Z;
			FVector Tucked = Shoulder + FVector::ForwardVector * Offset.X + Outward * Offset.Y;
			Tucked.Z = FMath::Clamp(WristGoal.Z + FPathShape(OutPath).Gate.Z, FMath::Min(HandStart.Z, Top), Top);
			OutPath.ArcPosition = 0.0;
			OutPath.Arc = Tucked - HandStart + Clearance;
		}
		else
		{
			OutPath.Arc = (Outward * 0.8 + FVector::UpVector * 0.6) * GetBulge(Timing, OutPath) + Clearance + Extra;
		}
		const bool bEarly = Detour > 0 || OutPath.Normal.Z <= 0.0;
		KeepOffSurface(OutPath, bEarly ? Lift : DirectLift * Lift, FMath::Max(Extra | OutPath.Normal, 0.0), bEarly, RelativeHeight);
		KeepInFront(OutPath, WristGoal, Shoulder, RelativeHeight);
		KeepOffShoulder(OutPath, WristGoal, Shoulder, EndShoulder, Outward);
		KeepOffBody(OutPath, WristGoal, Shoulder.Z);
		return true;
	}

	FHandPath MakeRetractPath(const FHMReachTiming& Timing, EHMHand Hand, const FVector& ShoulderNow, const FVector& HandNow, const FVector& ShoulderRest,
		const FVector& HandRest, const FVector& Normal, EReturnRoute Route)
	{
		using namespace HumanMotion::ReachMotionPrivate;

		if (ShoulderNow.ContainsNaN() || HandNow.ContainsNaN() || ShoulderRest.ContainsNaN() || HandRest.ContainsNaN())
		{
			return FHandPath();
		}
		// Sem superfície declarada, a mão recua para o corpo antes de baixar: o alvo pode estar no fundo de um vão.
		FHandPath Path = MakePath(Timing, HandRest, HandNow, Normal.IsNearlyZero() ? (ShoulderRest - HandNow).GetSafeNormal2D() : Normal);
		Path.Arc = GetBodyClearance(Path, GetOutward(Hand)) - FVector::UpVector * (0.5 * GetBulge(Timing, Path));
		const double RelativeHeight = HandNow.Z / FMath::Max(ShoulderRest.Z, UE_DOUBLE_KINDA_SMALL_NUMBER);
		const double Lift = GetTableLift(Path, RetractLiftRatio * HandRest.Z, RelativeHeight);
		const bool bEarly = Route != EReturnRoute::Direct || Path.Normal.Z <= 0.0;
		KeepOffSurface(Path, bEarly ? Lift : DirectReturnLift * Lift, 0.0, bEarly, RelativeHeight);
		if (Route == EReturnRoute::InFront)
		{
			const FPathShape Shape(Path);
			const double Front = ShoulderRest.X + ReturnClearance * ArmLengthRatio * ShoulderRest.Z;
			Path.Arc += FVector::ForwardVector * LimitPush(Path, Shape, FVector::ForwardVector, FMath::Max(Front - (HandNow.X + Shape.Via.X), 0.0));
		}
		KeepInFront(Path, HandNow, ShoulderRest, RelativeHeight);
		// Na volta o braço se dobra e se recolhe. Desviada para o lado, a mão o abriria quase esticado, a não ser que já estivesse ali.
		const FVector Outward = GetOutward(Hand);
		const double Aside = ((HandNow - ShoulderNow) | Outward) / FMath::Max(ArmLengthRatio * ShoulderRest.Z, UE_DOUBLE_KINDA_SMALL_NUMBER);
		KeepOffShoulder(Path, HandNow, ShoulderRest, ShoulderNow, Outward, FMath::SmoothStep(AsideStart, AsideFull, Aside));
		KeepOffBody(Path, HandNow, ShoulderRest.Z);
		return Path;
	}
}
