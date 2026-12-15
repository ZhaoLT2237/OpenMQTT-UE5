// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"

#include "OpenMQTTTypes.generated.h"

/** MQTT quality of service. */
UENUM(BlueprintType)
enum class EOpenMqttQoS : uint8
{
	AtMostOnce	UMETA(DisplayName = "0 - At Most Once"),
	AtLeastOnce	UMETA(DisplayName = "1 - At Least Once"),
	ExactlyOnce	UMETA(DisplayName = "2 - Exactly Once")
};

/** Connection state machine. All state changes are delivered on the game thread. */
UENUM(BlueprintType)
enum class EOpenMqttState : uint8
{
	Idle			UMETA(DisplayName = "Idle"),
	Connecting		UMETA(DisplayName = "Connecting"),
	Connected		UMETA(DisplayName = "Connected"),
	Disconnecting	UMETA(DisplayName = "Disconnecting"),
	Reconnecting	UMETA(DisplayName = "Reconnecting"),
	Disconnected	UMETA(DisplayName = "Disconnected"),
	Failed			UMETA(DisplayName = "Failed")
};

/** Coarse error category. Code carries the original Paho return code. */
UENUM(BlueprintType)
enum class EOpenMqttError : uint8
{
	None,
	InvalidArgument,
	NotConnected,
	Timeout,
	Network,
	Tls,
	Auth,
	Protocol,
	MessageTooLarge,
	Cancelled,
	Internal
};

/** Result of a single asynchronous operation. */
USTRUCT(BlueprintType)
struct OPENMQTTRUNTIME_API FOpenMqttResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	EOpenMqttError Error = EOpenMqttError::None;

	/** Raw return code from Paho (0 on success). */
	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	int32 Code = 0;

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	FString Message;

	static FOpenMqttResult Ok()
	{
		FOpenMqttResult Result;
		Result.bSuccess = true;
		return Result;
	}

	static FOpenMqttResult Fail(EOpenMqttError InError, int32 InCode, const FString& InMessage)
	{
		FOpenMqttResult Result;
		Result.bSuccess = false;
		Result.Error = InError;
		Result.Code = InCode;
		Result.Message = InMessage;
		return Result;
	}
};

/** An inbound message. Payload is binary safe. */
USTRUCT(BlueprintType)
struct OPENMQTTRUNTIME_API FOpenMqttMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	FString Topic;

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	TArray<uint8> Payload;

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	EOpenMqttQoS QoS = EOpenMqttQoS::AtMostOnce;

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	bool bRetained = false;

	UPROPERTY(BlueprintReadOnly, Category = "OpenMQTT")
	bool bDuplicate = false;

	/** Interprets the payload as UTF-8 text. Binary payloads will be lossy. */
	FString PayloadAsString() const;

	int32 GetPayloadSize() const { return Payload.Num(); }
};

/** Last will and testament. */
USTRUCT(BlueprintType)
struct OPENMQTTRUNTIME_API FOpenMqttWillOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FString Topic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	TArray<uint8> Payload;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bRetained = false;
};

/** TLS configuration. Paths point at PEM files on disk. */
USTRUCT(BlueprintType)
struct OPENMQTTRUNTIME_API FOpenMqttTlsOptions
{
	GENERATED_BODY()

	/** Require a secure URI. ssl://, tls://, mqtts:// and wss:// imply TLS. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bEnabled = false;

	/** CA bundle used to authenticate the broker (PEM). Empty = system default store. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FString TrustStore;

	/** Optional client certificate chain (PEM) for mutual TLS. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FString ClientCert;

	/** Optional client private key (PEM) for mutual TLS. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FString ClientKey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT", meta = (PasswordField = "true"))
	FString KeyPassword;

	/** Verifies the broker certificate and host name. Never turn this off in production. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bVerifyServer = true;

	/** 0 = library default, 1 = TLS 1.0, 2 = TLS 1.1, 3 = TLS 1.2. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	int32 ProtocolVersion = 0;
};

/**
 * Connection settings.
 *
 * Every field has a C++ default so the Blueprint pins show sane values. Leaving the
 * pins at zero (a classic MQTT plugin bug) would otherwise disable the keep-alive and
 * make every connect time out immediately.
 */
USTRUCT(BlueprintType)
struct OPENMQTTRUNTIME_API FOpenMqttConnectOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FString Url = TEXT("tcp://127.0.0.1:1883");

	/** Empty lets the broker assign one (only valid with a clean session). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FString ClientId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FString Username;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT", meta = (PasswordField = "true"))
	FString Password;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT", meta = (ClampMin = "0"))
	int32 KeepAliveSeconds = 60;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT", meta = (ClampMin = "1"))
	int32 ConnectTimeoutSeconds = 10;

	/** Paho outbound buffer setting. Does not limit the incoming UE event queue. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT", meta = (ClampMin = "1"))
	int32 MaxBufferedMessages = 100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bCleanSession = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	bool bAutoReconnect = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT", meta = (ClampMin = "1"))
	int32 MinRetrySeconds = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT", meta = (ClampMin = "1"))
	int32 MaxRetrySeconds = 60;

	/** 3 = MQTT 3.1, 4 = MQTT 3.1.1. MQTT 5 is not wired up yet and returns an error. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	int32 ProtocolVersion = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FOpenMqttWillOptions Will;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OpenMQTT")
	FOpenMqttTlsOptions Tls;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenMqttStateChanged, EOpenMqttState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenMqttConnected, const FString&, Cause);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenMqttConnectionLost, const FString&, Cause);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOpenMqttDisconnected);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenMqttMessageArrived, const FOpenMqttMessage&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenMqttOperationCompleted, const FOpenMqttResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOpenMqttErrorEvent, const FOpenMqttResult&, Error);
