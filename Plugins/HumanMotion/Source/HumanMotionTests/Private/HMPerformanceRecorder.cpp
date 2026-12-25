// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HMPerformanceRecorder.h"

#include "CoreGlobals.h"
#include "UObject/UObjectGlobals.h"

void FHMPerformanceRecorder::ProcessFrame(const FFrameData& FrameData)
{
	// A coleta pode terminar em um frame e a destruição dos objetos continuar nos seguintes: os dois custos contaminam.
	const bool bCollected = GLastGCFrame != LastGCFrame || IsIncrementalPurgePending();
	LastGCFrame = GLastGCFrame;

	const int32 FrameArm = StartArm;
	const int32 FrameBlock = StartBlock;
	StartArm = Arm;
	StartBlock = Block;

	// Se a marca mudou no meio do frame, ele mistura as duas configurações e o custo da própria troca.
	if (FrameArm == INDEX_NONE || FrameArm != Arm || FrameBlock != Block)
	{
		return;
	}

	FHMPerfFrame& Frame = Frames.AddDefaulted_GetRef();
	Frame.Arm = FrameArm;
	Frame.Block = FrameBlock;
	// TrueDeltaSeconds: DeltaSeconds depende de t.FPSChart.ExcludeIdleTime.
	Frame.Frame = FrameData.TrueDeltaSeconds * 1000.0;
	Frame.GameThread = FrameData.GameThreadTimeSeconds * 1000.0;
	Frame.RenderThread = FrameData.RenderThreadTimeSeconds * 1000.0;
	Frame.RHIThread = FrameData.RHIThreadTimeSeconds * 1000.0;
	Frame.GPU = FrameData.GPUTimeSeconds * 1000.0;
	Frame.bGarbageCollected = bCollected;
}
