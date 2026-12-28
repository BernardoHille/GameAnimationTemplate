// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "HumanMotionLog.h"
#include "Modules/ModuleManager.h"
#include "Telemetry/HMTelemetryExporter.h"

DEFINE_LOG_CATEGORY(LogHumanMotion);
DEFINE_LOG_CATEGORY(LogHumanMotionTelemetry);
DEFINE_LOG_CATEGORY(LogHumanMotionLab);
DEFINE_LOG_CATEGORY(LogHumanMotionTest);

class FHumanMotionModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogHumanMotion, Log, TEXT("Módulo HumanMotion carregado."));
	}

	virtual void ShutdownModule() override
	{
		// O código das gravações pendentes vive neste módulo.
		FHMTelemetryExporter::Flush();
	}
};

IMPLEMENT_MODULE(FHumanMotionModule, HumanMotion)
