// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "Containers/Ticker.h"

#include "OpenMQTTTypes.h"

// Paho is a private implementation detail: this header never leaves the module.
#include "MQTTAsync.h"

#include <atomic>
#include <cstddef>
#include <mutex>
#include <string>

/**
 * Owns one MQTTAsync handle.
 *
 * Threading contract:
 *  - Every public method is called from the game thread only.
 *  - Paho's callbacks run on Paho's own threads. They never touch UObjects and never
 *    call back into Paho (a callback holds Paho's global mutex, so re-entering would
 *    deadlock). They only copy the payload and push an event onto a lock-free queue.
 *  - A core ticker drains that queue on the game thread, applies a per-frame budget and
 *    invokes the delegates.
 */
class FOpenMqttClientImpl : public TSharedFromThis<FOpenMqttClientImpl, ESPMode::ThreadSafe>
{
public:
	DECLARE_DELEGATE_TwoParams(FOnOperationDone, int32, const FOpenMqttResult&);
	DECLARE_DELEGATE_OneParam(FOnStateChanged, EOpenMqttState);
	DECLARE_DELEGATE_OneParam(FOnConnected, const FString&);
	DECLARE_DELEGATE_OneParam(FOnConnectionLost, const FString&);
	DECLARE_DELEGATE_OneParam(FOnMessageArrived, const FOpenMqttMessage&);

	FOnOperationDone OnOperationDone;
	FOnStateChanged OnStateChanged;
	FOnConnected OnConnected;
	FOnConnectionLost OnConnectionLost;
	FOnMessageArrived OnMessageArrived;

	virtual ~FOpenMqttClientImpl();

	/** Registers the game-thread ticker. Must be called once, right after MakeShared. */
	void Initialize();

	/** Idempotent. Unbinds the ticker and hands the handle to a background destroy task. */
	void Shutdown();

	void Connect(int32 OperationId, const FOpenMqttConnectOptions& Options);
	void Disconnect(bool bForce);
	void Subscribe(int32 OperationId, const FString& TopicFilter, int32 QoS);
	void Unsubscribe(int32 OperationId, const FString& TopicFilter);
	void Publish(int32 OperationId, const FString& Topic, const TArray<uint8>& Payload, int32 QoS, bool bRetained);

	EOpenMqttState GetState() const { return State.load(std::memory_order_relaxed); }
	bool IsConnected() const;
	TArray<FString> GetSubscriptions() const;

private:
	enum class EEventType : uint8
	{
		Connected,
		ConnectFailed,
		ConnectionLost,
		Disconnected,
		MessageArrived,
		OperationDone
	};

	struct FEvent
	{
		EEventType Type = EEventType::Connected;
		FOpenMqttResult Result;
		TSharedPtr<FOpenMqttMessage> Message;
		int32 OperationId = 0;
		FString Text;
	};

	bool Tick(float DeltaSeconds);
	void HandleEvent(FEvent& Event);
	void PostEvent(FEvent&& Event);
	void SetState(EOpenMqttState NewState);
	void PostResult(int32 OperationId, const FOpenMqttResult& Result);
	void TrackOperation(int32 OperationId, double TimeoutSeconds);
	void ResubscribeAll();
	void DestroyHandleNow();

	// --- Paho callbacks. Signature must match the C function pointer typedefs. ---
	static void OnOperationSuccess(void* Context, MQTTAsync_successData* Response);
	static void OnOperationFailure(void* Context, MQTTAsync_failureData* Response);
	static void OnConnectedCallback(void* Context, char* Cause);
	static void OnConnectionLostCallback(void* Context, char* Cause);
	static int  OnMessageArrivedCallback(void* Context, char* TopicName, int TopicLen, MQTTAsync_message* Message);

	/** OpenSSL error sink (MQTTAsync_SSLOptions::ssl_error_cb). */
	static int OnSslErrorCallback(const char* Str, size_t Len, void* Context);
	std::string TakeSslError();

	MQTTAsync Handle = nullptr;
	std::atomic<bool> bShuttingDown{ false };
	std::atomic<EOpenMqttState> State{ EOpenMqttState::Idle };

	/** Last OpenSSL error text captured during a TLS handshake. */
	mutable std::mutex SslErrorMutex;
	std::string LastSslError;

	/** True while the in-flight connect attempt used TLS (for failure classification). */
	std::atomic<bool> bConnectUsesTls{ false };

	TQueue<FEvent, EQueueMode::Mpsc> EventQueue;
	FTSTicker::FDelegateHandle TickerHandle;

	/** Operation id -> absolute deadline (seconds). Game thread only. */
	TMap<int32, double> PendingOperations;

	struct FSubscriptionChange
	{
		FString TopicFilter;
		int32 QoS;
		bool bSubscribe;
	};

	/** Apply only successful SUBACK/UNSUBACK results. Game thread only. */
	TMap<int32, FSubscriptionChange> PendingSubscriptions;
	TMap<FString, int32> Subscriptions;

	// Backing storage for pointers handed to Paho. These must outlive the call/connection.
	std::string UrlUtf8;
	std::string ClientIdUtf8;
	std::string UsernameUtf8;
	std::string PasswordUtf8;
	std::string TrustStoreUtf8;
	std::string ClientCertUtf8;
	std::string ClientKeyUtf8;
	std::string KeyPasswordUtf8;
	std::string CaPathUtf8;
	std::string WillTopicUtf8;

	TArray<uint8> WillPayload;
	MQTTAsync_willOptions WillOptions;
	MQTTAsync_SSLOptions SslOptions;

	bool bAutoReconnect = true;
};
