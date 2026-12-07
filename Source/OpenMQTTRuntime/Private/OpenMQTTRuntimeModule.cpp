// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "Modules/ModuleManager.h"

#include "OpenMQTTSelfTest.h"

class FOpenMQTTRuntimeModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
#if !UE_BUILD_SHIPPING
		OpenMQTTSelfTest::Register();
#endif
	}
};

IMPLEMENT_MODULE(FOpenMQTTRuntimeModule, OpenMQTTRuntime)
