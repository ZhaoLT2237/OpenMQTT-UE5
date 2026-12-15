// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTBlueprintLibrary.h"

UOpenMqttWaitForOperation* UOpenMqttWaitForOperation::WaitForOperation(
	UObject* WorldContextObject, UOpenMqttOperation* Operation)
{
	UOpenMqttWaitForOperation* Action = NewObject<UOpenMqttWaitForOperation>();
	Action->Pending = Operation;
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

void UOpenMqttWaitForOperation::Activate()
{
	if (!IsValid(Pending.Get()))
	{
		Finish(FOpenMqttResult::Fail(EOpenMqttError::InvalidArgument, -1, TEXT("Missing MQTT operation")));
	}
	else if (Pending->IsComplete())
	{
		Finish(Pending->GetResult());
	}
	else
	{
		Pending->OnCompletedNative.AddUObject(this, &UOpenMqttWaitForOperation::Finish);
	}
}

void UOpenMqttWaitForOperation::Finish(const FOpenMqttResult& Result)
{
	if (Result.bSuccess)
	{
		Success.Broadcast(Result);
	}
	else
	{
		Failure.Broadcast(Result);
	}
	Pending = nullptr;
	SetReadyToDestroy();
}
