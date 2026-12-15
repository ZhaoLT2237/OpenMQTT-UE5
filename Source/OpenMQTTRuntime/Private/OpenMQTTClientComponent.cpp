// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTClientComponent.h"

#include "OpenMQTTClient.h"
#include "OpenMQTTOperation.h"

UOpenMqttClientComponent::UOpenMqttClientComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOpenMqttClientComponent::BeginPlay()
{
	Super::BeginPlay();

	Client = UOpenMqttClient::Create(this);
	if (!Client)
	{
		return;
	}

	Client->OnStateChanged.AddDynamic(this, &UOpenMqttClientComponent::HandleStateChanged);
	Client->OnConnected.AddDynamic(this, &UOpenMqttClientComponent::HandleConnected);
	Client->OnConnectionLost.AddDynamic(this, &UOpenMqttClientComponent::HandleConnectionLost);
	Client->OnMessage.AddDynamic(this, &UOpenMqttClientComponent::HandleMessage);
	Client->OnError.AddDynamic(this, &UOpenMqttClientComponent::HandleError);
	Client->OnDisconnected.AddDynamic(this, &UOpenMqttClientComponent::HandleDisconnected);

	if (bAutoConnect)
	{
		Connect();
	}
}

void UOpenMqttClientComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Client)
	{
		Client->OnStateChanged.RemoveAll(this);
		Client->OnConnected.RemoveAll(this);
		Client->OnConnectionLost.RemoveAll(this);
		Client->OnMessage.RemoveAll(this);
		Client->OnError.RemoveAll(this);
		Client->OnDisconnected.RemoveAll(this);
		Client->Disconnect(true);
	}

	Client = nullptr;

	Super::EndPlay(EndPlayReason);
}

void UOpenMqttClientComponent::Connect()
{
	if (Client)
	{
		Client->Connect(ConnectOptions);
	}
}

void UOpenMqttClientComponent::Disconnect()
{
	if (Client)
	{
		Client->Disconnect(true);
	}
}

bool UOpenMqttClientComponent::IsConnected() const
{
	return Client && Client->IsConnected();
}

UOpenMqttOperation* UOpenMqttClientComponent::Subscribe(const FString& TopicFilter, EOpenMqttQoS QoS)
{
	return Client ? Client->Subscribe(TopicFilter, QoS) : nullptr;
}

UOpenMqttOperation* UOpenMqttClientComponent::Unsubscribe(const FString& TopicFilter)
{
	return Client ? Client->Unsubscribe(TopicFilter) : nullptr;
}

UOpenMqttOperation* UOpenMqttClientComponent::PublishString(const FString& Topic, const FString& Message,
	EOpenMqttQoS QoS, bool bRetained)
{
	return Client ? Client->PublishString(Topic, Message, QoS, bRetained) : nullptr;
}

UOpenMqttOperation* UOpenMqttClientComponent::Publish(const FString& Topic, const TArray<uint8>& Payload,
	EOpenMqttQoS QoS, bool bRetained)
{
	return Client ? Client->Publish(Topic, Payload, QoS, bRetained) : nullptr;
}

void UOpenMqttClientComponent::HandleStateChanged(EOpenMqttState NewState)
{
	OnStateChanged.Broadcast(NewState);
}

void UOpenMqttClientComponent::HandleConnected(const FString& Cause)
{
	OnConnected.Broadcast(Cause);
}

void UOpenMqttClientComponent::HandleConnectionLost(const FString& Cause)
{
	OnConnectionLost.Broadcast(Cause);
}

void UOpenMqttClientComponent::HandleMessage(const FOpenMqttMessage& Message)
{
	OnMessage.Broadcast(Message);
}

void UOpenMqttClientComponent::HandleError(const FOpenMqttResult& Error)
{
	OnError.Broadcast(Error);
}

void UOpenMqttClientComponent::HandleDisconnected()
{
	OnDisconnected.Broadcast();
}
