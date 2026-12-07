// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTSubsystem.h"

#include "OpenMQTTClient.h"
#include "OpenMQTTLog.h"

void UOpenMqttSubsystem::Deinitialize()
{
	for (const TPair<FName, TObjectPtr<UOpenMqttClient>>& Pair : Clients)
	{
		if (UOpenMqttClient* Client = Pair.Value.Get())
		{
			Client->Disconnect(true);
		}
	}

	for (const TObjectPtr<UOpenMqttClient>& Client : AnonymousClients)
	{
		if (UOpenMqttClient* Raw = Client.Get())
		{
			Raw->Disconnect(true);
		}
	}

	Clients.Empty();
	AnonymousClients.Empty();

	Super::Deinitialize();
}

UOpenMqttClient* UOpenMqttSubsystem::CreateClient(FName Name, const FOpenMqttConnectOptions& Options, bool bAutoConnect)
{
	if (!Name.IsNone())
	{
		if (const TObjectPtr<UOpenMqttClient>* Existing = Clients.Find(Name))
		{
			return Existing->Get();
		}
	}

	UOpenMqttClient* Client = UOpenMqttClient::Create(this);
	if (!Client)
	{
		UE_LOG(LogOpenMQTT, Error, TEXT("Failed to create MQTT client '%s'"), *Name.ToString());
		return nullptr;
	}

	if (Name.IsNone())
	{
		AnonymousClients.Add(Client);
	}
	else
	{
		Clients.Add(Name, Client);
	}

	if (bAutoConnect)
	{
		Client->Connect(Options);
	}

	return Client;
}

UOpenMqttClient* UOpenMqttSubsystem::GetClient(FName Name) const
{
	return Clients.FindRef(Name).Get();
}

bool UOpenMqttSubsystem::HasClient(FName Name) const
{
	return Clients.Contains(Name);
}

void UOpenMqttSubsystem::DestroyClient(FName Name)
{
	const TObjectPtr<UOpenMqttClient>* Found = Clients.Find(Name);
	if (!Found)
	{
		return;
	}

	UOpenMqttClient* Client = Found->Get();
	Clients.Remove(Name);

	if (Client)
	{
		Client->Disconnect(true);
	}
}

TArray<FName> UOpenMqttSubsystem::GetClientNames() const
{
	TArray<FName> Names;
	Clients.GetKeys(Names);
	return Names;
}
