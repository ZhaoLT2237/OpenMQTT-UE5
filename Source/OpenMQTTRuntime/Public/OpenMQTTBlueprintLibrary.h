// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OpenMQTTOperation.h"
#include "OpenMQTTBlueprintLibrary.generated.h"

UCLASS()
class OPENMQTTRUNTIME_API UOpenMqttBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Decode a UTF-8 message. For binary data use the Payload byte array instead. */
	UFUNCTION(BlueprintPure, Category = "OpenMQTT", meta = (DisplayName = "MQTT Payload as String"))
	static FString PayloadAsString(const FOpenMqttMessage& Message) { return Message.PayloadAsString(); }
};

/** One completion node for Connect, Subscribe, Unsubscribe and Publish operations. */
UCLASS()
class OPENMQTTRUNTIME_API UOpenMqttWaitForOperation : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable)
	FOpenMqttOperationCompleted Success;

	UPROPERTY(BlueprintAssignable)
	FOpenMqttOperationCompleted Failure;

	/** Branch on completion, including operations that have already finished. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT", meta = (BlueprintInternalUseOnly = "true",
		WorldContext = "WorldContextObject", DisplayName = "Wait for MQTT Operation"))
	static UOpenMqttWaitForOperation* WaitForOperation(UObject* WorldContextObject, UOpenMqttOperation* Operation);

	virtual void Activate() override;

private:
	void Finish(const FOpenMqttResult& Result);

	UPROPERTY(Transient)
	TObjectPtr<UOpenMqttOperation> Pending;
};
