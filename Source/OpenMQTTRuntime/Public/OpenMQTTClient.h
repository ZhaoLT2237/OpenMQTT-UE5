// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OpenMQTTTypes.h"
#include "OpenMQTTOperation.h"

#include "OpenMQTTClient.generated.h"

class FOpenMqttClientImpl;

/** Native (non-reflected) callbacks. Useful from C++ gameplay code and automated tests. */
DECLARE_DELEGATE_OneParam(FOpenMqttStateChangedNative, EOpenMqttState);
DECLARE_DELEGATE_OneParam(FOpenMqttConnectedNative, const FString&);
DECLARE_DELEGATE_OneParam(FOpenMqttConnectionLostNative, const FString&);
DECLARE_DELEGATE_OneParam(FOpenMqttMessageNative, const FOpenMqttMessage&);

/**
 * One MQTT connection.
 *
 * Every network call is asynchronous and returns an operation object; nothing here ever
 * blocks the game thread. All delegates fire on the game thread.
 */
UCLASS(BlueprintType)
class OPENMQTTRUNTIME_API UOpenMqttClient : public UObject
{
	GENERATED_BODY()

public:
	/** Creates a client with a transient-package outer. Prefer UOpenMqttSubsystem in Blueprint. */
	static UOpenMqttClient* Create(UObject* Outer);

	virtual ~UOpenMqttClient() override;

	/** Connects (or reconnects) to the broker. Replaces any existing connection. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Connection")
	UOpenMqttOperation* Connect(const FOpenMqttConnectOptions& Options);

	/** Sends DISCONNECT. Does not block; the client is fully released on the next tick. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Connection")
	void Disconnect(bool bForce = false);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Publish")
	UOpenMqttOperation* Subscribe(const FString& TopicFilter, EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Publish")
	UOpenMqttOperation* Unsubscribe(const FString& TopicFilter);

	/** Publishes a binary payload. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Publish")
	UOpenMqttOperation* Publish(const FString& Topic, const TArray<uint8>& Payload,
		EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce, bool bRetained = false);

	/** Publishes a UTF-8 string. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Publish")
	UOpenMqttOperation* PublishString(const FString& Topic, const FString& Message,
		EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce, bool bRetained = false);

	UFUNCTION(BlueprintPure, Category = "OpenMQTT|State")
	EOpenMqttState GetState() const;

	UFUNCTION(BlueprintPure, Category = "OpenMQTT|State")
	bool IsConnected() const;

	/** Topic filters currently subscribed, in the order they were added. */
	UFUNCTION(BlueprintPure, Category = "OpenMQTT|State")
	TArray<FString> GetSubscriptions() const;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT|Events")
	FOpenMqttStateChanged OnStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT|Events")
	FOpenMqttConnected OnConnected;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT|Events")
	FOpenMqttConnectionLost OnConnectionLost;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT|Events")
	FOpenMqttDisconnected OnDisconnected;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT|Events")
	FOpenMqttMessageArrived OnMessage;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT|Events")
	FOpenMqttErrorEvent OnError;

	/** C++ only: same notifications as the Blueprint delegates, without reflection. */
	FOpenMqttStateChangedNative OnStateChangedNative;
	FOpenMqttConnectedNative OnConnectedNative;
	FOpenMqttConnectionLostNative OnConnectionLostNative;
	FOpenMqttMessageNative OnMessageNative;

protected:
	virtual void BeginDestroy() override;

private:
	void EnsureImpl();
	void CompleteOperation(int32 OperationId, const FOpenMqttResult& Result);
	void FailAllOperations(const FString& Reason);
	int32 RegisterOperation(UOpenMqttOperation* Operation);

	TSharedPtr<FOpenMqttClientImpl, ESPMode::ThreadSafe> Impl;

	TMap<int32, TWeakObjectPtr<UOpenMqttOperation>> Operations;
	int32 NextOperationId = 1;

	EOpenMqttState CachedState = EOpenMqttState::Idle;
};
