// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Interaction/HMSpatialQueries.h"

#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "TwoBoneIK.h"

namespace HumanMotion::SpatialQueriesPrivate
{
	/** Para descobrir por que um alvo real é recusado. Custa uma consulta a mais por bloqueio. */
	bool bLogBlockers = false;
	FAutoConsoleVariableRef CVarLogBlockers(TEXT("HumanMotion.Interaction.LogBlockers"), bLogBlockers, TEXT("Registra que objetos bloquearam o braço e o corpo."));

	/** A linha de visão termina a esta distância da superfície: o alvo pode ser um botão, e a parede atrás dele não o esconde. cm. */
	constexpr double SightGap = 2.0;
	/** Cosseno a partir do qual a superfície conta como virada para o outro lado. Uns 6° de tolerância: os olhos são uma estimativa. */
	constexpr double FacingAway = -0.1;
	/**
	 * Superfície mais deitada que isto (45°, como para o planejador de posição) não tem lado: a mão chega em cima de uma prateleira mais alta
	 * que os olhos, ou embaixo de um tampo, por qualquer um deles. Ali só esconde o que estiver no caminho. Parte horizontal da normal.
	 */
	constexpr double MinSideNormal = 0.7071;

	/** Piso mais inclinado que isto não é caminho. É o limite padrão do CharacterMovement. */
	constexpr float WalkableNormalZ = 0.71f;
	/**
	 * Uma cápsula em pé num piso inclinado entra nele em R·(1/cos - 1). Erguer a base essa fração do raio, no pior piso em que se anda,
	 * separa o piso do obstáculo. O que for mais baixo que isso é um degrau.
	 */
	constexpr double SlopeLift = 1.0 / WalkableNormalZ - 1.0;
	constexpr double FloorGap = 1.0;
	/**
	 * Entre amostras de piso, em raios. O maior: um vão mais largo que isto engoliria a cápsula, e é sempre encontrado. Abaixo dele vale a
	 * altura do degrau, para a rampa mais íngreme em que se anda não subir mais que um degrau entre duas amostras.
	 */
	constexpr double MinFloorSpacing = 0.5;
	constexpr double MaxFloorSpacing = 1.5;

	/** Começo do braço que não é conferido, em raios: ali está o próprio tronco, e o que o tocasse tocaria o corpo antes. */
	constexpr double ShoulderSkip = 2.0;
	/** Fim do antebraço que pode encostar no objeto tocado, em fração dele, e a espessura dele em relação ao resto. */
	constexpr double WristShare = 0.35;
	constexpr float WristThickness = 0.7f;

	/** A esta distância do contato, em raios da mão, o objeto tocado deixa de bloqueá-la: a mão entra em alças e nichos dele. */
	constexpr double ContactRange = 2.0;
	/** Perto do contato a esfera anda acima da superfície, em vez de entrar nela. Sem efeito a partir desta distância, em raios. */
	constexpr double LiftRange = 4.0;
	constexpr double LiftGap = 1.0;
	/** Mais que isto da esfera dentro do objeto tocado, longe do contato, é atravessá-lo; menos é raspar nele. Fração do raio. */
	constexpr float CoreRadius = 0.5f;
	/**
	 * Entre duas conferências do braço, o cotovelo e o punho não andam mais que isto, em raios do antebraço: a mão varre o caminho, o braço só
	 * é visto parado, e uma barra passaria entre duas poses. Com um limite, para um dado estranho não gastar o orçamento num só trecho.
	 */
	constexpr double MaxArmStep = 3.0;
	constexpr int32 MaxArmChecks = 4;
	/** Dos dedos esticados. cm. */
	constexpr float FingerRadius = 1.0f;
	/** Parte do caminho em que o braço ainda pode estar saindo de um objeto em que a animação já o punha. */
	constexpr double LeavingShare = 0.35;

	/** Cápsula vertical dos pés ao topo, com a base erguida em Lift. */
	FCollisionShape MakeBodyShape(float Radius, float HalfHeight, double Lift, double& OutCenterHeight)
	{
		const double Top = 2.0 * HalfHeight;
		const double Half = FMath::Max((Top - Lift) * 0.5, static_cast<double>(Radius));
		OutCenterHeight = Top - Half;
		return FCollisionShape::MakeCapsule(Radius, static_cast<float>(Half));
	}

	/**
	 * Uma varredura de volta até Start tocou em algo. É só o que já encostava em Start, ou está no caminho? Encosta se o centro da forma
	 * em Start continua do lado livre da superfície tocada; o que está no caminho fica entre os dois e deixa Start do lado de trás. Tocado
	 * a mais de um diâmetro dali, já é outro objeto, em que a forma só raspa.
	 */
	bool IsTouchingStart(const FHitResult& Hit, const FVector& Start, double Radius)
	{
		const FVector Remaining = Start - Hit.Location;
		return Hit.bBlockingHit && !Hit.bStartPenetrating && Remaining.Size() <= 2.0 * Radius && (Remaining | Hit.Normal) + Radius > 0.0;
	}

	struct FArmPose
	{
		FVector Shoulder = FVector::ZeroVector;
		FVector Elbow = FVector::ZeroVector;
		FVector Wrist = FVector::ZeroVector;
		FVector Hand = FVector::ZeroVector;
	};

	/** Gira de uma direção à outra pelo caminho mais curto, com o tamanho interpolado. Sem uma delas, vale a reta. */
	FVector TurnTowards(const FVector& From, const FVector& To, double Alpha)
	{
		const double FromSize = From.Size();
		const double ToSize = To.Size();
		if (FromSize < UE_KINDA_SMALL_NUMBER || ToSize < UE_KINDA_SMALL_NUMBER)
		{
			return FMath::Lerp(From, To, Alpha);
		}
		const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(From, To), Alpha);
		return Turn.RotateVector(From / FromSize) * FMath::Lerp(FromSize, ToSize, Alpha);
	}

	/** Para onde o cotovelo se afasta da linha ombro-punho. */
	FVector GetBend(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist)
	{
		return FVector::VectorPlaneProject(Elbow - Shoulder, (Wrist - Shoulder).GetSafeNormal()).GetSafeNormal();
	}

	FArmPose GetArmPose(const FHMReachSweep& Sweep, double S)
	{
		FArmPose Pose;
		Pose.Shoulder = FMath::Lerp(Sweep.StartShoulder, Sweep.EndShoulder, S);
		Pose.Wrist = FMath::Lerp(Sweep.StartWrist, Sweep.EndWrist, S) + Sweep.Path.GetOffset(S);

		FVector EndBend = Sweep.ElbowDirection.GetSafeNormal();
		if (EndBend.IsZero())
		{
			EndBend = GetBend(Sweep.EndShoulder, Sweep.EndElbow, Sweep.EndWrist);
		}
		FVector StartBend = GetBend(Sweep.StartShoulder, Sweep.StartElbow, Sweep.StartWrist);
		if (StartBend.IsZero())
		{
			// Braço reto no começo: o plano da dobra ainda não existe, vale o do fim.
			StartBend = EndBend;
		}
		// Como na pose: o lado do cotovelo parte do que a animação deu e chega ao da solução, medido em torno da linha ombro-punho.
		const FVector StartAxis = (Sweep.StartWrist - Sweep.StartShoulder).GetSafeNormal();
		const FVector EndAxis = (Sweep.EndWrist - Sweep.EndShoulder).GetSafeNormal();
		const FVector Axis = (Pose.Wrist - Pose.Shoulder).GetSafeNormal();
		const double StartSwivel = Sweep.ElbowFrame.GetSwivel(StartAxis, StartBend);
		const FVector Bend = Sweep.ElbowFrame.GetBend(Axis, FMath::Lerp(StartSwivel, Sweep.ElbowFrame.GetSwivel(EndAxis, EndBend), S));
		// O punho que sair do alcance no meio do caminho fica com o braço reto, como na pose.
		const FVector Wanted = Pose.Wrist;
		AnimationCore::SolveTwoBoneIK(Pose.Shoulder, Sweep.StartElbow, Sweep.StartWrist, Pose.Shoulder + Bend * Sweep.UpperLength, Wanted, Pose.Elbow, Pose.Wrist,
			Sweep.UpperLength, Sweep.LowerLength, false, 1.0, 1.0);
		// A mão vai com o antebraço, e gira a partir daí para a orientação do contato.
		const FVector Carried = FQuat::FindBetweenVectors(Sweep.StartWrist - Sweep.StartElbow, Pose.Wrist - Pose.Elbow).RotateVector(Sweep.StartHandOffset);
		const FVector Turned = TurnTowards(Carried, Sweep.EndHandOffset, HumanMotion::Reach::GetHandTurn(S));
		const FVector Forearm = Pose.Wrist - Pose.Elbow;
		const double Range = HumanMotion::Reach::GetWristRange(Sweep.EndWrist - Sweep.EndElbow, Sweep.EndHandOffset);
		const double Received = FQuat::FindBetweenVectors(Forearm, Carried).GetAngle();
		Pose.Hand = Pose.Wrist + HumanMotion::BodyMechanics::GetWristRelief(Forearm, Turned, FMath::Max(Range, Received)).RotateVector(Turned);
		return Pose;
	}

	bool IsFinite(const FHMReachSweep& Sweep)
	{
		const FVector Sum = Sweep.StartShoulder + Sweep.StartElbow + Sweep.StartWrist + Sweep.EndShoulder + Sweep.EndElbow + Sweep.EndWrist + Sweep.ElbowDirection
			+ Sweep.StartHandOffset + Sweep.EndHandOffset + Sweep.Path.Arc + Sweep.Path.Normal;
		// A soma de um valor não finito com qualquer outro nunca volta a ser finita.
		return !Sum.ContainsNaN() && FMath::IsFinite(Sweep.UpperLength + Sweep.LowerLength + Sweep.FingerLength) && FMath::IsFinite(Sweep.Path.PreContactDistance);
	}
}

FHMSpatialQueries::FHMSpatialQueries(const UWorld& InWorld, TConstArrayView<const AActor*> Ignored, ECollisionChannel InChannel, int32 InBudget)
	: World(InWorld)
	, Params(SCENE_QUERY_STAT(HMSpatialQueries), false)
	, Channel(InChannel)
	, Budget(InBudget)
{
	// Só o que bloqueia interessa: sem isto cada volume de gatilho no caminho seria testado e descartado depois.
	Params.bIgnoreTouches = true;
	for (const AActor* Actor : Ignored)
	{
		if (Actor)
		{
			Params.AddIgnoredActor(Actor);
		}
	}
}

void FHMSpatialQueries::NoteBlocker(const UPrimitiveComponent* Component)
{
	if (Component)
	{
		const AActor* Owner = Component->GetOwner();
		// A primeira etiqueta diz mais que o nome gerado de um ator de cenário.
		++Blockers.FindOrAdd(Owner && !Owner->Tags.IsEmpty() ? Owner->Tags[0].ToString() : GetNameSafe(Owner) + TEXT(".") + Component->GetName());
	}
}

FString FHMSpatialQueries::DescribeBlockers() const
{
	FString Text;
	for (const TPair<FString, int32>& Entry : Blockers)
	{
		Text += FString::Printf(TEXT("%s%s x%d"), Text.IsEmpty() ? TEXT("") : TEXT(", "), *Entry.Key, Entry.Value);
	}
	return Text;
}

bool FHMSpatialQueries::Spend()
{
	if (!HasBudget())
	{
		bExhausted = true;
		return false;
	}
	++NumQueries;
	return true;
}

bool FHMSpatialQueries::Sweep(const FVector& Start, const FVector& End, const FCollisionShape& Shape, const FQuat& Rotation, const AActor* AlsoIgnored, FHitResult& OutHit)
{
	OutHit = FHitResult();
	if (!Spend())
	{
		return true;
	}
	bool bBlocked = false;
	const auto Run = [&](const FCollisionQueryParams& Query)
	{
		bBlocked = Shape.IsLine()
			? World.LineTraceSingleByChannel(OutHit, Start, End, Channel, Query)
			: World.SweepSingleByChannel(OutHit, Start, End, Rotation, Channel, Shape, Query);
	};
	if (AlsoIgnored)
	{
		FCollisionQueryParams Query = Params;
		Query.AddIgnoredActor(AlsoIgnored);
		Run(Query);
	}
	else
	{
		Run(Params);
	}
	if (bBlocked && HumanMotion::SpatialQueriesPrivate::bLogBlockers)
	{
		NoteBlocker(OutHit.GetComponent());
	}
	if (Records)
	{
		Records->Add({ Start, End, Shape.IsLine() ? 0.0f : Shape.GetSphereRadius(), bBlocked });
	}
	return bBlocked;
}

bool FHMSpatialQueries::Overlap(const FVector& Center, const FCollisionShape& Shape, const FQuat& Rotation, const AActor* AlsoIgnored)
{
	if (!Spend())
	{
		return true;
	}
	FCollisionQueryParams Query = Params;
	if (AlsoIgnored)
	{
		Query.AddIgnoredActor(AlsoIgnored);
	}
	const bool bBlocked = World.OverlapBlockingTestByChannel(Center, Rotation, Channel, Shape, Query);
	if (bBlocked && HumanMotion::SpatialQueriesPrivate::bLogBlockers)
	{
		TArray<FOverlapResult> Found;
		World.OverlapMultiByChannel(Found, Center, Rotation, Channel, Shape, Query);
		for (const FOverlapResult& Result : Found)
		{
			if (Result.bBlockingHit)
			{
				NoteBlocker(Result.GetComponent());
			}
		}
	}
	if (Records)
	{
		const FVector Axis = Shape.IsCapsule() ? Rotation.GetUpVector() * Shape.GetCapsuleAxisHalfLength() : FVector::ZeroVector;
		Records->Add({ Center - Axis, Center + Axis, Shape.GetSphereRadius(), bBlocked });
	}
	return bBlocked;
}

bool FHMSpatialQueries::OverlapLimb(const FVector& Start, const FVector& End, float Radius, const AActor* AlsoIgnored)
{
	const double Length = FVector::Dist(Start, End);
	const FQuat Rotation = Length > UE_KINDA_SMALL_NUMBER ? FQuat::FindBetweenNormals(FVector::UpVector, (End - Start) / Length) : FQuat::Identity;
	return Overlap((Start + End) * 0.5, FCollisionShape::MakeCapsule(Radius, static_cast<float>(Length * 0.5) + Radius), Rotation, AlsoIgnored);
}

TOptional<bool> FHMSpatialQueries::IsVisible(const FVector& From, const FVector& Point, const FVector& Normal, const AActor* TargetActor)
{
	using namespace HumanMotion::SpatialQueriesPrivate;

	const FVector ToEyes = From - Point;
	const double Distance = ToEyes.Size();
	if (!FMath::IsFinite(Distance) || Normal.ContainsNaN())
	{
		return false;
	}
	if (Distance <= 2.0 * SightGap)
	{
		return true;
	}
	const FVector Direction = ToEyes / Distance;
	if (Normal.Size2D() > MinSideNormal && (Direction | Normal) < FacingAway)
	{
		return false;
	}
	if (!HasBudget())
	{
		bExhausted = true;
		return {};
	}
	// O próprio alvo é ignorado, então começar dentro de algo quer dizer que os olhos estão em outra geometria: dali nada se vê.
	FHitResult Hit;
	return !Sweep(From, Point + (Normal + Direction) * SightGap, FCollisionShape(), FQuat::Identity, TargetActor, Hit);
}

bool FHMSpatialQueries::FindFloor(const FVector& Point, float Above, float Below, float MinNormalZ, FVector& OutFloor, FVector& OutNormal)
{
	const FVector Start = Point + FVector(0.0, 0.0, Above);
	const FVector End = Point - FVector(0.0, 0.0, Below);
	if (Start.ContainsNaN() || End.ContainsNaN() || Start.Z - End.Z < UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	FHitResult Hit;
	if (!Sweep(Start, End, FCollisionShape(), FQuat::Identity, nullptr, Hit) || !Hit.bBlockingHit || Hit.bStartPenetrating || Hit.ImpactNormal.Z < MinNormalZ)
	{
		return false;
	}
	OutFloor = Hit.ImpactPoint;
	OutNormal = Hit.ImpactNormal;
	return true;
}

bool FHMSpatialQueries::IsLoggingBlockers()
{
	return HumanMotion::SpatialQueriesPrivate::bLogBlockers;
}

bool FHMSpatialQueries::HasRoom(const FVector& Feet, float Radius, float HalfHeight)
{
	using namespace HumanMotion::SpatialQueriesPrivate;

	if (Feet.ContainsNaN() || !(Radius > 0.0f) || !(HalfHeight > 0.0f))
	{
		return false;
	}
	double CenterHeight = 0.0;
	const FCollisionShape Shape = MakeBodyShape(Radius, HalfHeight, SlopeLift * Radius + FloorGap, CenterHeight);
	return !Overlap(Feet + FVector(0.0, 0.0, CenterHeight), Shape, FQuat::Identity, nullptr);
}

bool FHMSpatialQueries::IsPathClear(const FVector& FeetA, const FVector& FeetB, float Radius, float HalfHeight, float MaxStep)
{
	using namespace HumanMotion::SpatialQueriesPrivate;

	const double Distance = FVector::Dist2D(FeetA, FeetB);
	if (!FMath::IsFinite(Distance) || !FMath::IsFinite(FeetB.Z - FeetA.Z) || !(Radius > 0.0f) || !(HalfHeight > 0.0f))
	{
		return false;
	}
	if (Distance < 1.0)
	{
		return FMath::Abs(FeetB.Z - FeetA.Z) <= MaxStep;
	}

	// De B para A: quem parte encostado num móvel começaria a varredura dentro dele, e sair dali é permitido.
	double CenterHeight = 0.0;
	const FCollisionShape Shape = MakeBodyShape(Radius, HalfHeight, FMath::Max(static_cast<double>(MaxStep), SlopeLift * Radius) + FloorGap, CenterHeight);
	const FVector Center(0.0, 0.0, CenterHeight);
	FHitResult Hit;
	if (Sweep(FeetB + Center, FeetA + Center, Shape, FQuat::Identity, nullptr, Hit) && !IsTouchingStart(Hit, FeetA + Center, Radius))
	{
		return false;
	}

	const int32 NumSteps = FMath::CeilToInt32(Distance / FMath::Clamp(static_cast<double>(MaxStep), MinFloorSpacing * Radius, MaxFloorSpacing * Radius));
	double Height = FeetA.Z;
	for (int32 Step = 1; Step < NumSteps; ++Step)
	{
		FVector Floor;
		FVector Normal;
		const FVector Along = FMath::Lerp(FeetA, FeetB, static_cast<double>(Step) / NumSteps);
		// Um centímetro além do degrau, dos dois lados, para um de altura exata não depender do arredondamento.
		if (!FindFloor(FVector(Along.X, Along.Y, Height), MaxStep + 1.0f, MaxStep + 1.0f, WalkableNormalZ, Floor, Normal))
		{
			return false;
		}
		Height = Floor.Z;
	}
	return FMath::Abs(FeetB.Z - Height) <= MaxStep + 1.0;
}

bool FHMSpatialQueries::IsArmClear(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist, const FVector& HandCenter, bool bHand,
	const FHMClearanceSettings& Settings, const AActor* TargetActor)
{
	using namespace HumanMotion::SpatialQueriesPrivate;

	if ((Shoulder + Elbow + Wrist).ContainsNaN() || (bHand && HandCenter.ContainsNaN()))
	{
		return false;
	}

	// O antebraço primeiro: é o que mais bate, e uma recusa encerra a conta.
	const FVector Forearm = Wrist - Elbow;
	const double ForearmLength = Forearm.Size();
	const FVector ForearmAxis = Forearm.GetSafeNormal();
	const auto AlongForearm = [&](double Distance) { return Elbow + ForearmAxis * FMath::Clamp(Distance, 0.0, ForearmLength); };
	if (TargetActor)
	{
		// O resto do antebraço é conferido também contra o alvo: tocar o tampo de uma mesa não dá direito a atravessá-lo.
		const double WristStart = ForearmLength * (1.0 - WristShare);
		const float WristRadius = Settings.ForearmRadius * WristThickness;
		if (OverlapLimb(Elbow, AlongForearm(WristStart - Settings.ForearmRadius), Settings.ForearmRadius, nullptr)
			|| OverlapLimb(AlongForearm(WristStart), AlongForearm(ForearmLength - WristRadius), WristRadius, TargetActor))
		{
			return false;
		}
	}
	else if (OverlapLimb(Elbow, AlongForearm(ForearmLength - Settings.ForearmRadius), Settings.ForearmRadius, nullptr))
	{
		return false;
	}

	if (bHand && Overlap(HandCenter, FCollisionShape::MakeSphere(Settings.HandRadius), FQuat::Identity, TargetActor))
	{
		return false;
	}

	const FVector UpperArm = Elbow - Shoulder;
	const double Skip = FMath::Min(ShoulderSkip * Settings.UpperArmRadius, UpperArm.Size() * 0.5);
	return !OverlapLimb(Shoulder + UpperArm.GetSafeNormal() * Skip, Elbow, Settings.UpperArmRadius, nullptr);
}

bool FHMSpatialQueries::IsHandPathClear(const FVector& From, const FVector& To, float Radius, const AActor* AlsoIgnored, bool bLeaving)
{
	using namespace HumanMotion::SpatialQueriesPrivate;

	const FCollisionShape Shape = FCollisionShape::MakeSphere(Radius);
	const double Distance = FVector::Dist(From, To);
	if (!FMath::IsFinite(Distance))
	{
		return false;
	}
	if (Distance < UE_KINDA_SMALL_NUMBER)
	{
		// Quem não anda não esbarra em nada novo. E uma varredura sem comprimento divide por zero no motor.
		return bLeaving || !Overlap(To, Shape, FQuat::Identity, AlsoIgnored);
	}
	FHitResult Hit;
	if (bLeaving)
	{
		return !Sweep(To, From, Shape, FQuat::Identity, AlsoIgnored, Hit) || IsTouchingStart(Hit, From, Radius);
	}
	return !Sweep(From, To, Shape, FQuat::Identity, AlsoIgnored, Hit);
}

EHMReachReason HumanMotion::Reach::CheckReach(FHMSpatialQueries& Queries, const FHMReachSweep& Sweep, const FHMClearanceSettings& Settings, double From, bool* bOutFingers, double To)
{
	using namespace HumanMotion::SpatialQueriesPrivate;

	if (bOutFingers)
	{
		*bOutFingers = true;
	}
	if (!IsFinite(Sweep) || !FMath::IsFinite(From + To))
	{
		return EHMReachReason::InvalidData;
	}

	const double First = FMath::Clamp(From, 0.0, 1.0);
	// As amostras ficam sempre nos mesmos pontos do caminho: conferir o que falta de um alcance não pode achar, só por cortar a curva em
	// outros lugares, um obstáculo que o caminho inteiro não achou.
	const int32 NumSegments = FMath::Max(Settings.PathSamples, 2) - 1;
	const int32 FirstSegment = FMath::Min(FMath::FloorToInt32(First * NumSegments) + 1, NumSegments);
	const FArmPose Start = GetArmPose(Sweep, First);
	const FVector Contact = GetArmPose(Sweep, 1.0).Hand;
	const double HandRadius = Settings.HandRadius;

	// Sem normal, a mão chega pela direção em que vinha.
	FVector Away = Sweep.Path.Normal.GetSafeNormal();
	if (Away.IsZero())
	{
		Away = (GetArmPose(Sweep, 1.0 - 1.0 / (NumSegments + 1)).Hand - Contact).GetSafeNormal();
	}
	// Perto do contato a esfera passa por cima da superfície, que pode ser da parede em volta do alvo, e não dele. A palma encosta; a
	// esfera é que é mais grossa que a mão.
	const auto GetHandCenter = [&](const FVector& Hand)
	{
		const double Height = (Hand - Contact) | Away;
		const double Weight = 1.0 - FMath::SmoothStep(ContactRange * HandRadius, LiftRange * HandRadius, FVector::Dist(Hand, Contact));
		return Hand + Away * (Weight * FMath::Clamp(HandRadius + LiftGap - Height, 0.0, HandRadius + LiftGap));
	};

	FVector Previous = First > 0.0 ? GetHandCenter(Start.Hand) : Start.Hand;
	FArmPose PreviousPose = Start;
	double PreviousS = First;
	bool bArmLeft = false;
	bool bFingersLeft = false;
	const auto AreFingersClear = [&Queries, &Sweep](const FArmPose& Pose)
	{
		return Queries.IsHandPathClear(Pose.Hand, Pose.Hand + (Pose.Hand - Pose.Wrist).GetSafeNormal() * Sweep.FingerLength, FingerRadius, nullptr);
	};
	for (int32 Segment = FirstSegment; Segment <= NumSegments && (Segment == FirstSegment || PreviousS < To); ++Segment)
	{
		const double S = static_cast<double>(Segment) / NumSegments;
		const FArmPose Pose = GetArmPose(Sweep, S);
		const FVector Hand = GetHandCenter(Pose.Hand);
		const bool bNearContact = FVector::Dist(Pose.Hand, Contact) <= ContactRange * HandRadius;
		const bool bLeaving = Segment == FirstSegment;

		bool bHandClear = Queries.IsHandPathClear(Previous, Hand, Settings.HandRadius, bNearContact ? Sweep.TargetActor : nullptr, bLeaving);
		if (!bHandClear && !bNearContact && Sweep.TargetActor)
		{
			// Pode ter só raspado no objeto que vai tocar, como quem corre a mão por cima da mesa. Atravessá-lo continua proibido.
			bHandClear = Queries.IsHandPathClear(Previous, Hand, Settings.HandRadius, Sweep.TargetActor, bLeaving)
				&& Queries.IsHandPathClear(Previous, Hand, Settings.HandRadius * CoreRadius, nullptr, bLeaving);
		}
		if (!bHandClear)
		{
			return EHMReachReason::PathObstructed;
		}

		const double ArmTravel = FMath::Max(FVector::Dist(Pose.Elbow, PreviousPose.Elbow), FVector::Dist(Pose.Wrist, PreviousPose.Wrist));
		const int32 NumChecks = FMath::Clamp(FMath::CeilToInt32(ArmTravel / FMath::Max(MaxArmStep * Settings.ForearmRadius, UE_DOUBLE_KINDA_SMALL_NUMBER)), 1, MaxArmChecks);
		for (int32 Check = 1; Check <= NumChecks; ++Check)
		{
			const bool bLast = Check == NumChecks;
			const double ArmS = bLast ? S : FMath::Lerp(PreviousS, S, static_cast<double>(Check) / NumChecks);
			const FArmPose Arm = bLast ? Pose : GetArmPose(Sweep, ArmS);
			if (Queries.IsArmClear(Arm.Shoulder, Arm.Elbow, Arm.Wrist, Hand, false, Settings, bNearContact ? Sweep.TargetActor : nullptr))
			{
				bArmLeft = true;
			}
			else if (bArmLeft || ArmS - First > LeavingShare || Queries.IsArmClear(Start.Shoulder, Start.Elbow, Start.Wrist, Start.Hand, false, Settings, nullptr))
			{
				return EHMReachReason::ArmObstructed;
			}
			if (bOutFingers && *bOutFingers && FVector::Dist(Arm.Hand, Contact) > ContactRange * HandRadius)
			{
				// Como o braço: só não conta aquilo em que a animação já punha os dedos, enquanto eles saem dali.
				const bool bClear = AreFingersClear(Arm);
				bFingersLeft |= bClear;
				*bOutFingers = bClear || (!bFingersLeft && ArmS - First <= LeavingShare && !AreFingersClear(Start));
			}
		}
		PreviousPose = Pose;
		PreviousS = S;
		Previous = Hand;
	}
	return EHMReachReason::None;
}
