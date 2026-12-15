// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "OpenMQTTTypes.h"
#include "OpenMQTTClient.h"

#include "OpenMQTTClientComponent.generated.h"

class UOpenMqttClient;

/**
 * Actor-scoped convenience wrapper: connects on BeginPlay and disconnects on EndPlay,
 * forwarding the client's events to the owning actor's Blueprint graph.
 */
UCLASS(ClassGroup = (OpenMQTT), meta = (BlueprintSpawnableComponent))
class OPENMQTTRUNTIME_API UOpenMqttClientComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOpenMqttClientComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FOpenMqttConnectOptions ConnectOptions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bAutoConnect = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bAutoReconnectOnEndPlay = false;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT")
	FOpenMqttStateChanged OnStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT")
	FOpenMqttConnected OnConnected;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT")
	FOpenMqttConnectionLost OnConnectionLost;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT")
	FOpenMqttMessageArrived OnMessage;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT")
	FOpenMqttErrorEvent OnError;

	UPROPERTY(BlueprintAssignable, Category = "OpenMQTT")
	FOpenMqttDisconnected OnDisconnected;

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT")
	void Connect();

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT")
	void Disconnect();

	UFUNCTION(BlueprintPure, Category = "OpenMQTT")
	UOpenMqttClient* GetClient() const { return Client; }

	UFUNCTION(BlueprintPure, Category = "OpenMQTT")
	bool IsConnected() const;

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT")
	UOpenMqttOperation* Subscribe(const FString& TopicFilter, EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT")
	UOpenMqttOperation* Unsubscribe(const FString& TopicFilter);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT")
	UOpenMqttOperation* PublishString(const FString& Topic, const FString& Message,
		EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce, bool bRetained = false);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT")
	UOpenMqttOperation* Publish(const FString& Topic, const TArray<uint8>& Payload,
		EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce, bool bRetained = false);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleStateChanged(EOpenMqttState NewState);

	UFUNCTION()
	void HandleConnected(const FString& Cause);

	UFUNCTION()
	void HandleConnectionLost(const FString& Cause);

	UFUNCTION()
	void HandleMessage(const FOpenMqttMessage& Message);

	UFUNCTION()
	void HandleError(const FOpenMqttResult& Error);

	UFUNCTION()
	void HandleDisconnected();

	UPROPERTY(Transient)
	TObjectPtr<UOpenMqttClient> Client;
};
