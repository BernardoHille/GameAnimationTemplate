// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMTestTypes.h"

class UHMInputProfile;

/** As definições HM_001 a HM_030. */
class HUMANMOTIONTESTS_API FHMTestLibrary
{
public:
	static const TArray<FHMTestDefinition>& GetAll();
	static const FHMTestDefinition* Find(FName Id);
};

/** Verificações reutilizáveis. Velocidades em cm/s, distâncias em cm, tempos em s. */
namespace HumanMotion::Checks
{
	using FCheck = FHMTestDefinition::FCheck;

	/** Mediana da velocidade horizontal no último terço do passo dentro de Reference(perfil) ± Tolerance (fração). */
	FCheck SteadySpeed(FName Step, TFunction<float(const UHMInputProfile&)> Reference, double Tolerance = 0.10);
	FCheck StopsAtEnd(double MaxSpeed = 5.0);
	FCheck StaysStill(double MaxDistance = 5.0);
	FCheck DistanceAtLeast(double Distance);
	/**
	 * Direção média do deslocamento no passo, relativa à frente do marcador, em graus (positivo = direita). O primeiro terço
	 * do passo é descartado: nele o personagem ainda está mudando de direção.
	 */
	FCheck TravelHeading(FName Step, double ExpectedDegrees, double ToleranceDegrees = 12.0);
	FCheck BecomesAirborne(bool bExpected = true);
	FCheck LandsAgain();
	FCheck CrouchesDuring(FName Step);
	FCheck StandsAtEnd();
	/** Diferença de altura entre o início e o fim. Sinal importa. */
	FCheck HeightChange(double Expected, double Tolerance);
	/** Inclinação mediana do piso, sem sinal, enquanto o personagem está sobre a parte inclinada. */
	FCheck SlopeDuring(FName Step, double ExpectedDegrees, double Tolerance = 1.5);
	FCheck PlaysMontage();
	/** Encostado na parede: distância percorrida no passo limitada e velocidade final baixa. */
	FCheck BlockedByWall(FName Step, double MaxDistance);
	/** Nenhum frame inválido após o aquecimento, nenhum valor não finito, nenhuma descontinuidade no meio do teste. */
	FCheck DataIntegrity();

	/** Qualidade: p95 do deslizamento em cada pé. */
	FCheck FootSlideP95(double MaxSpeed);
	/** Qualidade: deslocamento mediano por apoio. */
	FCheck StancePathMedian(double MaxDistance);
	/** Qualidade: p95 da profundidade da sola abaixo do piso. */
	FCheck FootPenetrationP95(double MaxDepth);
}
