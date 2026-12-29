// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/** Em que uma mão se apoia. */
enum class EHMClimbHold : uint8
{
	/** Barra: a mão fecha em volta. */
	Bar,
	/** Borda horizontal: a palma em cima. */
	Edge,
	/** Parede: a palma contra ela, onde os degraus deixam um vão. */
	Wall
};

/**
 * A escada vista por quem sobe nela. cm, no referencial da própria escada: X sai da parede para o lado de quem escala, Y corre ao longo dos
 * degraus, Z para cima.
 */
struct HUMANMOTION_API FHMLadderShape
{
	/** Centro de cada degrau, de cima para baixo. */
	TArray<FVector> Rungs;
	double RungRadius = 1.3;
	double RungHalfWidth = 19.0;
	/** Mureta em volta do topo: faces de fora e de dentro, em X, e altura do tampo. Sem ela, bEdge é falso. */
	bool bEdge = false;
	double EdgeOuter = -17.0;
	double EdgeInner = -9.0;
	double EdgeTop = 40.0;
	/** A parede atrás dos degraus. */
	double WallX = -14.0;
	/** Onde se fica em pé antes de entrar por cima, e o piso de baixo. */
	FVector TopStand = FVector(-52.0, 0.0, 0.0);
	double BottomFloor = -400.0;

	bool IsValid() const { return Rungs.Num() >= 3; }
	/** Distância típica entre degraus. */
	double GetSpacing() const;
};

/** Medidas do corpo que o plano usa. cm. */
struct HUMANMOTION_API FHMClimberBody
{
	/** Do osso da pelve à sola, em pé. */
	double PelvisHeight = 92.0;
	/** Da pelve ao degrau do pé mais baixo. */
	double LegReach = 84.0;
	/** Da pelve ao centro dos degraus. */
	double BodyDistance = 43.0;
	/** Altura da mão recém-posta, acima da pelve, e o máximo antes de o braço esticar. */
	double HandHeight = 32.0;
	double MaxHandHeight = 80.0;
	double HandSide = 14.0;
	double FootSide = 10.0;
};

struct HUMANMOTION_API FHMClimbLimb
{
	/** Sola debaixo da bola do pé, ou centro da palma. */
	FVector Location = FVector::ZeroVector;
	/** Pé: X = ponta, Z = para cima. Mão: X = dedos, Z = para onde a palma olha. */
	FQuat Rotation = FQuat::Identity;
	double Grip = 0.0;
	/** Falso = está no ar ou como a animação a deixar: não conta como apoio. */
	bool bHeld = false;
	/** Trecho da passagem em que ela se move até aqui, 0..1, e quanto se afasta da reta no meio do caminho. */
	double Begin = 0.0;
	double End = 1.0;
	FVector Arc = FVector::ZeroVector;
};

enum class EHMClimbLimb : uint8 { LeftHand, RightHand, LeftFoot, RightFoot, Count };

struct HUMANMOTION_API FHMClimbPose
{
	FVector Pelvis = FVector::ZeroVector;
	/** Frente do corpo: 0 = para longe da parede, 180 = para ela. */
	double Yaw = 180.0;
	/** Tronco para a frente. */
	double Pitch = 0.0;
	FHMClimbLimb Limbs[static_cast<int32>(EHMClimbLimb::Count)];
	/** Tempo para chegar aqui vindo da pose vizinha, em ritmo normal. s. */
	double Duration = 0.5;
	/** Dá para parar aqui: quatro apoios nos degraus. */
	bool bRest = false;

	const FHMClimbLimb& Get(EHMClimbLimb Limb) const { return Limbs[static_cast<int32>(Limb)]; }
	FHMClimbLimb& Get(EHMClimbLimb Limb) { return Limbs[static_cast<int32>(Limb)]; }
};

namespace HumanMotion::Climb
{
	/**
	 * Todas as poses, do piso de cima ao de baixo. Andar pela lista é descer; de trás para a frente, subir. Entre duas poses de repouso
	 * vizinhas mudam um pé e a mão do outro lado. Vazio se a escada não serve.
	 */
	HUMANMOTION_API TArray<FHMClimbPose> MakePlan(const FHMLadderShape& Shape, const FHMClimberBody& Body);
	/** Entre duas poses vizinhas. bForward: From vem antes de To na lista. */
	HUMANMOTION_API FHMClimbPose Blend(const FHMClimbPose& From, const FHMClimbPose& To, double Alpha, bool bForward);
	/** Onde ficar em pé para começar por baixo. */
	HUMANMOTION_API FVector GetBottomStand(const FHMLadderShape& Shape, const FHMClimberBody& Body);
}
