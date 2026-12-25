// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#pragma once

#include "ChartCreation.h"
#include "CoreMinimal.h"

/** Tempos de um frame, em ms. */
struct FHMPerfFrame
{
	int32 Arm = INDEX_NONE;
	int32 Block = INDEX_NONE;
	double Frame = 0.0;
	double GameThread = 0.0;
	double RenderThread = 0.0;
	double RHIThread = 0.0;
	double GPU = 0.0;
	bool bGarbageCollected = false;
};

/** Consumidor dos dados de desempenho da engine. Só acumula em memória; quem o usa decide quando gravar. */
class HUMANMOTIONTESTS_API FHMPerformanceRecorder : public IPerformanceDataConsumer
{
public:
	virtual void StartCharting() override {}
	virtual void ProcessFrame(const FFrameData& FrameData) override;
	virtual void StopCharting() override {}

	/** Marca os próximos frames. INDEX_NONE em Arm descarta (transição). */
	void SetLabel(int32 InArm, int32 InBlock) { Arm = InArm; Block = InBlock; }
	const TArray<FHMPerfFrame>& GetFrames() const { return Frames; }
	void Reserve(int32 Count) { Frames.Reserve(Count); }

private:
	TArray<FHMPerfFrame> Frames;
	int32 Arm = INDEX_NONE;
	int32 Block = INDEX_NONE;
	/** Marca vigente quando o frame ainda em andamento começou. ProcessFrame descreve sempre o frame anterior. */
	int32 StartArm = INDEX_NONE;
	int32 StartBlock = INDEX_NONE;
	uint64 LastGCFrame = 0;
};
