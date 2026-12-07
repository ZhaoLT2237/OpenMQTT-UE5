// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "OpenMQTTTypes.h"
#include "OpenMQTTClient.h"

#include "OpenMQTTSubsystem.generated.h"

class UOpenMqttClient;

/**
 * Owns a named set of MQTT clients for the lifetime of the game instance and tears
 * them down on Deinitialize, so nothing survives a level transition or PIE session.
 */
UCLASS()
class OPENMQTTRUNTIME_API UOpenMqttSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	/** Creates (or returns the existing) client under Name. Empty Name creates an anonymous client. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Subsystem")
	UOpenMqttClient* CreateClient(FName Name, const FOpenMqttConnectOptions& Options, bool bAutoConnect = true);

	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Subsystem")
	UOpenMqttClient* GetClient(FName Name) const;

	UFUNCTION(BlueprintPure, Category = "OpenMQTT|Subsystem")
	bool HasClient(FName Name) const;

	/** Disconnects and drops the named client. */
	UFUNCTION(BlueprintCallable, Category = "OpenMQTT|Subsystem")
	void DestroyClient(FName Name);

	UFUNCTION(BlueprintPure, Category = "OpenMQTT|Subsystem")
	TArray<FName> GetClientNames() const;

private:
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UOpenMqttClient>> Clients;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOpenMqttClient>> AnonymousClients;
};
