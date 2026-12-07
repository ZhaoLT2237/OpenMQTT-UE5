// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

namespace OpenMQTTSelfTest
{
	/**
	 * Starts the headless self test when OPENMQTT_SELFTEST is set.
	 *
	 * This exists because a Windows engine install has no Linux editor binary, so the
	 * editor automation tests cannot run on a Linux box. Instead a packaged game runs
	 * this in-process check and exits with status 0 (pass) or 1 (fail), which makes it
	 * usable from a plain shell/CI script.
	 *
	 * Environment:
	 *   OPENMQTT_SELFTEST=1                 enable
	 *   OPENMQTT_SELFTEST_URL               default tcp://127.0.0.1:18830
	 *   OPENMQTT_SELFTEST_CA                trust store (PEM), enables TLS when set
	 *   OPENMQTT_SELFTEST_CERT / _KEY       client certificate for mTLS
	 *   OPENMQTT_SELFTEST_TOPIC             default ue/selftest
	 *   OPENMQTT_SELFTEST_TIMEOUT           seconds, default 30
	 */
	void Register();
}

#endif // !UE_BUILD_SHIPPING
