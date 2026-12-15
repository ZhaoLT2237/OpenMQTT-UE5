// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OpenMQTTTypes.h"

#include "OpenMQTTOperation.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOpenMqttOperationCompletedNative, const FOpenMqttResult&);

/**
 * Handle for one asynchronous MQTT request.
 *
 * Operations are rooted on creation and unrooted once they complete, so a Blueprint
 * that forgets to store the return value still gets its OnCompleted callback. All
 * delegates fire on the game thread.
 */
UCLASS(BlueprintType)
class OPENMQTTRUNTIME_API UOpenMqttOperation : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT")
	FOpenMqttOperationCompleted OnCompleted;

	/** C++ listeners can use AddUObject or AddWeakLambda immediately after issuing a request. */
	FOpenMqttOperationCompletedNative OnCompletedNative;

	/** Creates a rooted operation. The caller must not assume ownership. */
	static UOpenMqttOperation* Create(UObject* Outer);

	/** Fires OnCompleted once and releases the GC root. */
	void Complete(const FOpenMqttResult& InResult);

	UFUNCTION(BlueprintPure, Category = "OpenMQTT")
	bool IsComplete() const { return bComplete; }

	UFUNCTION(BlueprintPure, Category = "OpenMQTT")
	FOpenMqttResult GetResult() const { return Result; }

private:
	bool bComplete = false;
	FOpenMqttResult Result;
};
