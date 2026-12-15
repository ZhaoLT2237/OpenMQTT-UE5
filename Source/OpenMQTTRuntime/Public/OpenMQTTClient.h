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
 * Call from the game thread. Results and events are delivered on the game thread.
 * Replacing an existing connection can wait for the old Paho handle to be destroyed.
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

	/** Requests DISCONNECT. Observe OnDisconnected for the state transition. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Connection")
	void Disconnect(bool bForce = false);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Subscription")
	UOpenMqttOperation* Subscribe(const FString& TopicFilter, EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Subscription")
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

	/** Acknowledged topic filters retained for replay. Order is unspecified. */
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
	FSimpleMulticastDelegate OnDisconnectedNative;
	FOpenMqttOperationCompletedNative OnErrorNative;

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
