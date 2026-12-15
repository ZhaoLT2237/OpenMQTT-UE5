// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTOperation.h"

#include "UObject/Object.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

UOpenMqttOperation* UOpenMqttOperation::Create(UObject* Outer)
{
	UObject* EffectiveOuter = Outer ? Outer : GetTransientPackage();
	UOpenMqttOperation* Operation = NewObject<UOpenMqttOperation>(EffectiveOuter);
	Operation->AddToRoot();
	return Operation;
}

void UOpenMqttOperation::Complete(const FOpenMqttResult& InResult)
{
	if (bComplete)
	{
		return;
	}

	bComplete = true;
	Result = InResult;

	OnCompleted.Broadcast(Result);
	OnCompletedNative.Broadcast(Result);
	OnCompletedNative.Clear();

	// Safe to unroot here: we are on the game thread and nothing below touches the operation.
	RemoveFromRoot();
}
