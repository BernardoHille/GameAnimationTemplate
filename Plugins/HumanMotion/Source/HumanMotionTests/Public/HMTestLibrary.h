// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "HMTestTypes.h"

class UHMInputProfile;

/** As definições HM_001 a HM_119. */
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
	/**
	 * Com Reference, a distância é a exigida do personagem original, e uma configuração que declara outra velocidade
	 * responde por ela na mesma proporção. Sem Reference é um comprimento do mapa e vale para todas.
	 */
	FCheck DistanceAtLeast(double Distance, TFunction<float(const UHMInputProfile&)> Reference = nullptr);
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

/** Peças com que os HMTestLibrary*.cpp montam as definições. Não são para uso fora deles. */
namespace HumanMotion::TestLibraryPrivate
{
	using FCheck = FHMTestDefinition::FCheck;
	using FSampleList = TArray<const FHMFrameSample*>;

	enum class EGait : uint8
	{
		Walk,
		Run,
		Sprint,
		Crouch
	};

	// --- Resultados ---
	FHMCheckResult MakeCheck(const FString& Name, bool bFunctional, const FString& Expected);
	/** Metric é o nome da propriedade em FHMOriginalReference. Uma medida sem referência ali nunca vira KnownLimitation. */
	FHMCheckResult MakeQualityCheck(const FString& Name, FName Metric, const FString& Expected);
	FHMCheckResult Decide(FHMCheckResult Out, bool bPassed, const FString& Observed);
	FHMCheckResult Skip(FHMCheckResult Out, const FString& Reason);
	FHMCheckResult SkipStep(const FHMCheckResult& Out, FName Step);

	// --- Leitura das amostras ---
	FSampleList ValidSamples(const FHMTestObservation& Observation);
	FSampleList SamplesSince(const FSampleList& Samples, double Time);
	/** Parte final do intervalo coberto pelas amostras, em fração do tempo. */
	FSampleList TailFraction(const FSampleList& Samples, double Fraction);
	double MedianOf(const FSampleList& Samples, TFunctionRef<double(const FHMFrameSample&)> Read);
	/** O executor coloca o personagem voltado para a frente do marcador, e todo teste começa parado. */
	double MarkerYaw(const FSampleList& Valid);

	// --- Verificações ---
	/** Confirma que o corpo seguiu o modo de orientação pedido (câmera ou movimento). */
	FCheck BodyYaw(FName Step, double ExpectedDegrees, double ToleranceDegrees = 15.0);
	/** Tempo e distância entre soltar a entrada e parar. O limite é funcional e folgado: só acusa quem não freia. */
	FCheck StopsWithin(double MaxSeconds);
	/** Giro acumulado da direção da velocidade. Positivo = direita. */
	FCheck TurnsThrough(FName Step, double ExpectedDegrees, double ToleranceDegrees);

	// --- Construção das definições ---
	TFunction<float(const UHMInputProfile&)> ForwardSpeed(EGait Gait);
	EHMTestCapability CapabilityOf(EGait Gait);
	FHMTestStep Wait(const TCHAR* Label, float Duration, bool bCrouch = false);
	/** Solta a direção sem mexer na marcha: quem anda com o modo andar ligado para com ele ligado. */
	FHMTestStep StopFrom(const TCHAR* Label, float Duration, EGait Gait);
	/** Direção em graus em relação ao controle: 0 = frente, 90 = direita, 180 = trás. */
	FHMTestStep Move(const TCHAR* Label, float Duration, double Heading = 0.0, EGait Gait = EGait::Run);
	FHMTestStep MoveTurning(const TCHAR* Label, float Duration, float ControlYawRate);
	FHMTestStep WithJump(FHMTestStep Out);
	FHMTestDefinition Define(const TCHAR* Id, const TCHAR* Title, const TCHAR* Marker, bool bStrafe, const TCHAR* Description, const TCHAR* Expected);
	/**
	 * Integridade e qualidade, comuns a todos os testes. O deslocamento por apoio fica de fora quando o personagem passa o
	 * teste parado: um único apoio de vários segundos acumula ruído e não é comparável a uma passada.
	 */
	void AddCommonChecks(FHMTestDefinition& Test, bool bHasSteps = true);

	/** HM_031 a HM_045, HM_049 e HM_050. */
	void AddLocomotionPhase2Tests(TArray<FHMTestDefinition>& Tests);
	/** HM_046 a HM_048. */
	void AddBodyControlTests(TArray<FHMTestDefinition>& Tests);
	/** HM_051 a HM_086. */
	void AddLocomotionPhase21Tests(TArray<FHMTestDefinition>& Tests);
	/** HM_087 a HM_119. */
	void AddInteractionTests(TArray<FHMTestDefinition>& Tests);
}

/** Peças de HMTestLibraryPhase2.cpp que servem também a HMTestLibraryPhase21.cpp. */
namespace HumanMotion::TestLibraryPhase2Private
{
	using FCheck = FHMTestDefinition::FCheck;

	/** Mediana da velocidade no décimo final do passo entre duas frações da velocidade de referência. */
	FCheck EndsAtSpeed(FName Step, TFunction<float(const UHMInputProfile&)> Reference, double MinFraction, double MaxFraction);
	FCheck KeepsMoving(FName From, FName To, double MinSpeed);
	/** Direção da velocidade no quarto final do passo. */
	FCheck EndsHeading(FName Step, double ExpectedDegrees, double ToleranceDegrees);
	FCheck HoldsPosition(FName Step, double After, double MaxDrift);
	/** Altura em relação ao começo do teste. */
	FCheck RestsAtHeight(FName Step, double Min, double Max);
	FCheck PelvisMovesSmoothly(FName Step, double MaxVerticalSpeed);
	FHMTestStep WithInput(FHMTestStep Out, double From, double To);
	FHMTestStep WithTurn(FHMTestStep Out, float ControlYawRate);
}
