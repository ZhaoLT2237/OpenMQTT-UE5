// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTClient.h"

#include "OpenMQTTClientImpl.h"
#include "OpenMQTTLog.h"
#include "OpenMQTTOperation.h"
#include "UObject/Object.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

UOpenMqttClient* UOpenMqttClient::Create(UObject* Outer)
{
	return NewObject<UOpenMqttClient>(Outer ? Outer : GetTransientPackage());
}

UOpenMqttClient::~UOpenMqttClient() = default;

void UOpenMqttClient::EnsureImpl()
{
	if (Impl.IsValid())
	{
		return;
	}

	Impl = MakeShared<FOpenMqttClientImpl, ESPMode::ThreadSafe>();

	// Every delegate is bound through a weak object pointer: the impl may outlive this
	// UObject by a few milliseconds while its handle is destroyed on a worker thread.
	const TWeakObjectPtr<UOpenMqttClient> WeakThis(this);

	Impl->OnOperationDone.BindLambda([WeakThis](int32 OperationId, const FOpenMqttResult& Result)
	{
		if (UOpenMqttClient* Self = WeakThis.Get())
		{
			Self->CompleteOperation(OperationId, Result);
		}
	});

	Impl->OnStateChanged.BindLambda([WeakThis](EOpenMqttState NewState)
	{
		if (UOpenMqttClient* Self = WeakThis.Get())
		{
			Self->CachedState = NewState;
			Self->OnStateChanged.Broadcast(NewState);
			Self->OnStateChangedNative.ExecuteIfBound(NewState);
			if (NewState == EOpenMqttState::Disconnected)
			{
				Self->OnDisconnected.Broadcast();
				Self->OnDisconnectedNative.Broadcast();
			}
		}
	});

	Impl->OnConnected.BindLambda([WeakThis](const FString& Cause)
	{
		if (UOpenMqttClient* Self = WeakThis.Get())
		{
			Self->OnConnected.Broadcast(Cause);
			Self->OnConnectedNative.ExecuteIfBound(Cause);
		}
	});

	Impl->OnConnectionLost.BindLambda([WeakThis](const FString& Cause)
	{
		if (UOpenMqttClient* Self = WeakThis.Get())
		{
			Self->OnConnectionLost.Broadcast(Cause);
			Self->OnConnectionLostNative.ExecuteIfBound(Cause);
		}
	});

	Impl->OnMessageArrived.BindLambda([WeakThis](const FOpenMqttMessage& Message)
	{
		if (UOpenMqttClient* Self = WeakThis.Get())
		{
			Self->OnMessage.Broadcast(Message);
			Self->OnMessageNative.ExecuteIfBound(Message);
		}
	});

	Impl->Initialize();
}

int32 UOpenMqttClient::RegisterOperation(UOpenMqttOperation* Operation)
{
	const int32 OperationId = NextOperationId++;
	Operations.Add(OperationId, Operation);
	return OperationId;
}

void UOpenMqttClient::CompleteOperation(int32 OperationId, const FOpenMqttResult& Result)
{
	TWeakObjectPtr<UOpenMqttOperation> Operation;
	if (!Operations.RemoveAndCopyValue(OperationId, Operation))
	{
		return;
	}

	if (UOpenMqttOperation* OperationObject = Operation.Get())
	{
		if (!Result.bSuccess)
		{
			UE_LOG(LogOpenMQTT, Warning, TEXT("OpenMQTT operation %d failed: error=%d code=%d %s"),
				OperationId, static_cast<int32>(Result.Error), Result.Code, *Result.Message);
			OnError.Broadcast(Result);
			OnErrorNative.Broadcast(Result);
		}
		OperationObject->Complete(Result);
	}
}

void UOpenMqttClient::FailAllOperations(const FString& Reason)
{
	TArray<TWeakObjectPtr<UOpenMqttOperation>> Pending;
	Operations.GenerateValueArray(Pending);
	Operations.Empty();

	const FOpenMqttResult Result = FOpenMqttResult::Fail(EOpenMqttError::Cancelled, -1, Reason);
	for (const TWeakObjectPtr<UOpenMqttOperation>& Entry : Pending)
	{
		if (UOpenMqttOperation* Operation = Entry.Get())
		{
			Operation->Complete(Result);
		}
	}
}

UOpenMqttOperation* UOpenMqttClient::Connect(const FOpenMqttConnectOptions& Options)
{
	EnsureImpl();

	UOpenMqttOperation* Operation = UOpenMqttOperation::Create(this);
	Impl->Connect(RegisterOperation(Operation), Options);
	return Operation;
}

void UOpenMqttClient::Disconnect(bool bForce)
{
	if (Impl.IsValid())
	{
		Impl->Disconnect(bForce);
	}
}

UOpenMqttOperation* UOpenMqttClient::Subscribe(const FString& TopicFilter, EOpenMqttQoS QoS)
{
	EnsureImpl();

	UOpenMqttOperation* Operation = UOpenMqttOperation::Create(this);
	Impl->Subscribe(RegisterOperation(Operation), TopicFilter, static_cast<int32>(QoS));
	return Operation;
}

UOpenMqttOperation* UOpenMqttClient::Unsubscribe(const FString& TopicFilter)
{
	EnsureImpl();

	UOpenMqttOperation* Operation = UOpenMqttOperation::Create(this);
	Impl->Unsubscribe(RegisterOperation(Operation), TopicFilter);
	return Operation;
}

UOpenMqttOperation* UOpenMqttClient::Publish(const FString& Topic, const TArray<uint8>& Payload,
	EOpenMqttQoS QoS, bool bRetained)
{
	EnsureImpl();

	UOpenMqttOperation* Operation = UOpenMqttOperation::Create(this);
	Impl->Publish(RegisterOperation(Operation), Topic, Payload, static_cast<int32>(QoS), bRetained);
	return Operation;
}

UOpenMqttOperation* UOpenMqttClient::PublishString(const FString& Topic, const FString& Message,
	EOpenMqttQoS QoS, bool bRetained)
{
	TArray<uint8> Bytes;
	if (!Message.IsEmpty())
	{
		const FTCHARToUTF8 Converter(*Message, Message.Len());
		Bytes.Append(reinterpret_cast<const uint8*>(Converter.Get()), Converter.Length());
	}

	return Publish(Topic, Bytes, QoS, bRetained);
}

EOpenMqttState UOpenMqttClient::GetState() const
{
	return CachedState;
}

bool UOpenMqttClient::IsConnected() const
{
	return Impl.IsValid() && Impl->IsConnected();
}

TArray<FString> UOpenMqttClient::GetSubscriptions() const
{
	return Impl.IsValid() ? Impl->GetSubscriptions() : TArray<FString>();
}

void UOpenMqttClient::BeginDestroy()
{
	if (Impl.IsValid())
	{
		Impl->OnOperationDone.Unbind();
		Impl->OnStateChanged.Unbind();
		Impl->OnConnected.Unbind();
		Impl->OnConnectionLost.Unbind();
		Impl->OnMessageArrived.Unbind();

		Impl->Shutdown();
		Impl.Reset();
	}

	FailAllOperations(TEXT("Client destroyed"));

	Super::BeginDestroy();
}
