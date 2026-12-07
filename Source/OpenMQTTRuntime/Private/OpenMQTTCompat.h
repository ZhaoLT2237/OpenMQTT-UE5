// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "Runtime/Launch/Resources/Version.h"

// Single place where engine-version differences are allowed to appear.
#define OPENMQTT_UE_AT_LEAST(Major, Minor) \
	(ENGINE_MAJOR_VERSION > (Major) || (ENGINE_MAJOR_VERSION == (Major) && ENGINE_MINOR_VERSION >= (Minor)))

#if OPENMQTT_UE_AT_LEAST(5, 4)
	// UE 5.4+ specific switches go here.
#define OPENMQTT_HAS_54 1
#endif
