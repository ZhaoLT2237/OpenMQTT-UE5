// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTClientImpl.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "OpenMQTTLog.h"

#include <cstring>

DEFINE_LOG_CATEGORY_STATIC(LogOpenMqttImpl, Log, All);

namespace
{
	constexpr int32 MaxEventsPerTick = 256;
	constexpr double DefaultOperationTimeoutSeconds = 30.0;

	enum class EOperationKind : uint8
	{
		Connect,
		Disconnect,
		Subscribe,
		Unsubscribe,
		Publish
	};

	struct FOperationContext
	{
		TWeakPtr<FOpenMqttClientImpl, ESPMode::ThreadSafe> Impl;
		int32 OperationId = 0;
		EOperationKind Kind = EOperationKind::Publish;
	};

	std::string ToUtf8(const FString& Value)
	{
		return std::string(TCHAR_TO_UTF8(*Value));
	}

	const char* Optional(const std::string& Value)
	{
		return Value.empty() ? nullptr : Value.c_str();
	}

	FString FromUtf8(const char* Text)
	{
		return Text ? FString(UTF8_TO_TCHAR(Text)) : FString();
	}

	EOpenMqttError MapError(int32 Code)
	{
		switch (Code)
		{
		case MQTTASYNC_SUCCESS: return EOpenMqttError::None;
		case -3:  return EOpenMqttError::NotConnected;    // MQTTASYNC_DISCONNECTED
		case -6:  return EOpenMqttError::InvalidArgument; // MQTTASYNC_NULL_PARAMETER
		case -9:  return EOpenMqttError::InvalidArgument; // MQTTASYNC_BAD_QOS
		case -13: return EOpenMqttError::Tls;             // MQTTASYNC_SSL_NOT_SUPPORTED
		case -14: return EOpenMqttError::Protocol;        // MQTTASYNC_BAD_PROTOCOL
		default:  return EOpenMqttError::Network;
		}
	}

	FOpenMqttResult MakeFailure(int32 Code, const char* Detail = nullptr)
	{
		const char* Message = (Detail && *Detail) ? Detail : MQTTAsync_strerror(Code);

		// Paho reports TLS handshake failures as a generic MQTTASYNC_FAILURE with an
		// OpenSSL-derived message, so classify by text before falling back to Network.
		EOpenMqttError Error = MapError(Code);
		if (Error == EOpenMqttError::Network && Message != nullptr
			&& (std::strstr(Message, "SSL") || std::strstr(Message, "ssl")
				|| std::strstr(Message, "TLS") || std::strstr(Message, "certificate")))
		{
			Error = EOpenMqttError::Tls;
		}

		return FOpenMqttResult::Fail(Error, Code, FromUtf8(Message));
	}
}

FOpenMqttClientImpl::~FOpenMqttClientImpl()
{
	// Shutdown() normally hands the handle to a background task. This is only a safety
	// net for the case where the owner was destroyed without calling Shutdown().
	if (Handle)
	{
		MQTTAsync Local = Handle;
		Handle = nullptr;
		MQTTAsync_destroy(&Local);
	}
}

void FOpenMqttClientImpl::Initialize()
{
	if (TickerHandle.IsValid())
	{
		return;
	}

	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateThreadSafeSP(AsShared(), &FOpenMqttClientImpl::Tick));
}

void FOpenMqttClientImpl::Shutdown()
{
	if (bShuttingDown.exchange(true))
	{
		return;
	}

	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	EventQueue.Empty();

	if (!Handle)
	{
		return;
	}

	MQTTAsync Local = Handle;
	Handle = nullptr;

	MQTTAsync_disconnectOptions DisconnectOptions = MQTTAsync_disconnectOptions_initializer;
	DisconnectOptions.timeout = 0;
	MQTTAsync_disconnect(Local, &DisconnectOptions);

	// MQTTAsync_destroy can block for several seconds while it waits for Paho's threads
	// to exit. Never do that on the game thread, and keep the impl alive until it returns.
	TSharedPtr<FOpenMqttClientImpl, ESPMode::ThreadSafe> Self = AsShared();
	Async(EAsyncExecution::ThreadPool, [Self, Local]()
	{
		for (int32 Index = 0; Index < 100 && MQTTAsync_isConnected(Local); ++Index)
		{
			FPlatformProcess::Sleep(0.02f);
		}

		MQTTAsync HandleToDestroy = Local;
		MQTTAsync_destroy(&HandleToDestroy);
	});
}

bool FOpenMqttClientImpl::Tick(float DeltaSeconds)
{
	if (bShuttingDown.load(std::memory_order_relaxed))
	{
		return false;
	}

	FEvent Event;
	int32 Processed = 0;
	while (Processed < MaxEventsPerTick && EventQueue.Dequeue(Event))
	{
		HandleEvent(Event);
		++Processed;
	}

	const double Now = FPlatformTime::Seconds();
	TArray<int32> Expired;
	for (auto It = PendingOperations.CreateIterator(); It; ++It)
	{
		if (Now >= It.Value())
		{
			Expired.Add(It.Key());
			PendingSubscriptions.Remove(It.Key());
			It.RemoveCurrent();
		}
	}
	// User callbacks may immediately submit another operation and reallocate the map.
	for (int32 OperationId : Expired)
	{
		OnOperationDone.ExecuteIfBound(OperationId,
			FOpenMqttResult::Fail(EOpenMqttError::Timeout, -1, TEXT("Operation timed out")));
	}

	return true;
}

void FOpenMqttClientImpl::HandleEvent(FEvent& Event)
{
	switch (Event.Type)
	{
	case EEventType::Connected:
		if (GetState() != EOpenMqttState::Connected)
		{
			if (GetState() == EOpenMqttState::Reconnecting)
			{
				ResubscribeAll();
			}
			SetState(EOpenMqttState::Connected);
			OnConnected.ExecuteIfBound(Event.Text);
		}
		break;

	case EEventType::ConnectionLost:
		OnConnectionLost.ExecuteIfBound(Event.Text);
		SetState(bAutoReconnect ? EOpenMqttState::Reconnecting : EOpenMqttState::Disconnected);
		break;

	case EEventType::ConnectFailed:
		SetState(EOpenMqttState::Failed);
		break;

	case EEventType::Disconnected:
		SetState(EOpenMqttState::Disconnected);
		break;

	case EEventType::MessageArrived:
		if (Event.Message.IsValid())
		{
			OnMessageArrived.ExecuteIfBound(*Event.Message);
		}
		break;

	case EEventType::OperationDone:
	{
		PendingOperations.Remove(Event.OperationId);
		FSubscriptionChange Change;
		if (PendingSubscriptions.RemoveAndCopyValue(Event.OperationId, Change) && Event.Result.bSuccess)
		{
			if (Change.bSubscribe)
			{
				Subscriptions.Add(Change.TopicFilter, Change.QoS);
			}
			else
			{
				Subscriptions.Remove(Change.TopicFilter);
			}
		}
		OnOperationDone.ExecuteIfBound(Event.OperationId, Event.Result);
		break;
	}

	default:
		break;
	}
}

void FOpenMqttClientImpl::PostEvent(FEvent&& Event)
{
	EventQueue.Enqueue(MoveTemp(Event));
}

void FOpenMqttClientImpl::SetState(EOpenMqttState NewState)
{
	if (State.load(std::memory_order_relaxed) == NewState)
	{
		return;
	}

	State.store(NewState, std::memory_order_relaxed);
	OnStateChanged.ExecuteIfBound(NewState);
}

void FOpenMqttClientImpl::PostResult(int32 OperationId, const FOpenMqttResult& Result)
{
	if (OperationId <= 0)
	{
		return;
	}

	FEvent Event;
	Event.Type = EEventType::OperationDone;
	Event.OperationId = OperationId;
	Event.Result = Result;
	PostEvent(MoveTemp(Event));
}

void FOpenMqttClientImpl::TrackOperation(int32 OperationId, double TimeoutSeconds)
{
	if (OperationId > 0)
	{
		PendingOperations.Add(OperationId, FPlatformTime::Seconds() + TimeoutSeconds);
	}
}

bool FOpenMqttClientImpl::IsConnected() const
{
	return Handle != nullptr && MQTTAsync_isConnected(Handle) != 0;
}

TArray<FString> FOpenMqttClientImpl::GetSubscriptions() const
{
	TArray<FString> Result;
	Subscriptions.GetKeys(Result);
	return Result;
}

void FOpenMqttClientImpl::Connect(int32 OperationId, const FOpenMqttConnectOptions& Options)
{
	if (bShuttingDown.load(std::memory_order_relaxed))
	{
		PostResult(OperationId, FOpenMqttResult::Fail(EOpenMqttError::Cancelled, -1, TEXT("Client is shutting down")));
		return;
	}

	DestroyHandleNow();
	PendingSubscriptions.Empty();
	Subscriptions.Empty();

	UrlUtf8 = ToUtf8(Options.Url);
	ClientIdUtf8 = ToUtf8(Options.ClientId);
	UsernameUtf8 = ToUtf8(Options.Username);
	PasswordUtf8 = ToUtf8(Options.Password);
	bAutoReconnect = Options.bAutoReconnect;

	// Paho selects the transport from the URI, independently of the SSL options.
	const bool bUseTls = Options.Url.StartsWith(TEXT("ssl://"), ESearchCase::CaseSensitive)
		|| Options.Url.StartsWith(TEXT("tls://"), ESearchCase::CaseSensitive)
		|| Options.Url.StartsWith(TEXT("mqtts://"), ESearchCase::CaseSensitive)
		|| Options.Url.StartsWith(TEXT("wss://"), ESearchCase::CaseSensitive);
	if (Options.Tls.bEnabled && !bUseTls)
	{
		PostResult(OperationId, FOpenMqttResult::Fail(EOpenMqttError::InvalidArgument, MQTTASYNC_BAD_PROTOCOL,
			TEXT("TLS requires an ssl://, tls://, mqtts:// or wss:// URL.")));
		SetState(EOpenMqttState::Failed);
		return;
	}
	bConnectUsesTls.store(bUseTls);

	// A stale error from a previous attempt must not leak into this one.
	TakeSslError();

	// MQTT 5 needs the v5 callback variants (onSuccess5/onFailure5) for publish and
	// subscribe; those are not wired up yet, so fail loudly instead of silently
	// producing an invalid client.
	if (Options.ProtocolVersion == 5)
	{
		PostResult(OperationId, FOpenMqttResult::Fail(EOpenMqttError::Protocol, -15,
			TEXT("MQTT 5.0 is not supported yet; use ProtocolVersion 3 or 4.")));
		SetState(EOpenMqttState::Failed);
		return;
	}

#if !OPENMQTT_WITH_TLS
	if (bUseTls)
	{
		PostResult(OperationId, FOpenMqttResult::Fail(EOpenMqttError::Tls, -1,
			TEXT("TLS is not available in this build. Add ThirdParty/OpenSSL and rebuild.")));
		SetState(EOpenMqttState::Failed);
		return;
	}
#endif

	MQTTAsync_createOptions CreateOptions = MQTTAsync_createOptions_initializer;
	CreateOptions.maxBufferedMessages = FMath::Max(1, Options.MaxBufferedMessages);
	CreateOptions.MQTTVersion = Options.ProtocolVersion;

	int32 Rc = MQTTAsync_createWithOptions(&Handle, UrlUtf8.c_str(), ClientIdUtf8.c_str(),
		MQTTCLIENT_PERSISTENCE_NONE, nullptr, &CreateOptions);
	if (Rc != MQTTASYNC_SUCCESS)
	{
		Handle = nullptr;
		UE_LOG(LogOpenMqttImpl, Error, TEXT("MQTTAsync_createWithOptions failed: rc=%d (%s)"),
			Rc, *FString(UTF8_TO_TCHAR(MQTTAsync_strerror(Rc))));
		PostResult(OperationId, MakeFailure(Rc));
		SetState(EOpenMqttState::Failed);
		return;
	}

	MQTTAsync_setConnectionLostCallback(Handle, this, &FOpenMqttClientImpl::OnConnectionLostCallback);
	MQTTAsync_setMessageArrivedCallback(Handle, this, &FOpenMqttClientImpl::OnMessageArrivedCallback);
	MQTTAsync_setConnected(Handle, this, &FOpenMqttClientImpl::OnConnectedCallback);

	MQTTAsync_connectOptions ConnectOptions = MQTTAsync_connectOptions_initializer;
	ConnectOptions.keepAliveInterval = FMath::Max(0, Options.KeepAliveSeconds);
	ConnectOptions.cleansession = Options.bCleanSession ? 1 : 0;
	ConnectOptions.cleanstart = 0;
	ConnectOptions.automaticReconnect = Options.bAutoReconnect ? 1 : 0;
	ConnectOptions.minRetryInterval = FMath::Max(1, Options.MinRetrySeconds);
	ConnectOptions.maxRetryInterval = FMath::Max(ConnectOptions.minRetryInterval, Options.MaxRetrySeconds);
	ConnectOptions.connectTimeout = FMath::Max(1, Options.ConnectTimeoutSeconds);
	ConnectOptions.MQTTVersion = Options.ProtocolVersion;
	ConnectOptions.username = Optional(UsernameUtf8);
	ConnectOptions.password = Optional(PasswordUtf8);
	ConnectOptions.ssl = nullptr;
	ConnectOptions.will = nullptr;

	if (bUseTls)
	{
		TrustStoreUtf8 = ToUtf8(Options.Tls.TrustStore);
		ClientCertUtf8 = ToUtf8(Options.Tls.ClientCert);
		ClientKeyUtf8 = ToUtf8(Options.Tls.ClientKey);
		KeyPasswordUtf8 = ToUtf8(Options.Tls.KeyPassword);

		SslOptions = MQTTAsync_SSLOptions_initializer;
		SslOptions.trustStore = Optional(TrustStoreUtf8);
		SslOptions.keyStore = Optional(ClientCertUtf8);
		SslOptions.privateKey = Optional(ClientKeyUtf8);
		SslOptions.privateKeyPassword = Optional(KeyPasswordUtf8);
		SslOptions.enableServerCertAuth = Options.Tls.bVerifyServer ? 1 : 0;
		SslOptions.verify = Options.Tls.bVerifyServer ? 1 : 0;
		SslOptions.sslVersion = Options.Tls.ProtocolVersion;
		SslOptions.ssl_error_cb = &FOpenMqttClientImpl::OnSslErrorCallback;
		SslOptions.ssl_error_context = this;
		ConnectOptions.ssl = &SslOptions;
	}

	if (Options.Will.bEnabled && !Options.Will.Topic.IsEmpty())
	{
		WillPayload = Options.Will.Payload;
		WillTopicUtf8 = ToUtf8(Options.Will.Topic);

		WillOptions = MQTTAsync_willOptions_initializer;
		WillOptions.topicName = WillTopicUtf8.c_str();
		WillOptions.message = nullptr;
		WillOptions.payload.len = WillPayload.Num();
		WillOptions.payload.data = WillPayload.Num() > 0 ? static_cast<const void*>(WillPayload.GetData()) : nullptr;
		WillOptions.qos = static_cast<int>(Options.Will.QoS);
		WillOptions.retained = Options.Will.bRetained ? 1 : 0;
		ConnectOptions.will = &WillOptions;
	}

	FOperationContext* Context = new FOperationContext{ AsWeak(), OperationId, EOperationKind::Connect };
	ConnectOptions.context = Context;
	ConnectOptions.onSuccess = &FOpenMqttClientImpl::OnOperationSuccess;
	ConnectOptions.onFailure = &FOpenMqttClientImpl::OnOperationFailure;

	SetState(EOpenMqttState::Connecting);
	TrackOperation(OperationId, static_cast<double>(FMath::Max(1, Options.ConnectTimeoutSeconds)) + DefaultOperationTimeoutSeconds);

	Rc = MQTTAsync_connect(Handle, &ConnectOptions);
	if (Rc != MQTTASYNC_SUCCESS)
	{
		delete Context;
		PendingOperations.Remove(OperationId);
		UE_LOG(LogOpenMqttImpl, Error, TEXT("MQTTAsync_connect failed: rc=%d (%s)"),
			Rc, *FString(UTF8_TO_TCHAR(MQTTAsync_strerror(Rc))));
		PostResult(OperationId, MakeFailure(Rc));
		SetState(EOpenMqttState::Failed);
	}
}

void FOpenMqttClientImpl::Disconnect(bool bForce)
{
	if (!Handle)
	{
		SetState(EOpenMqttState::Disconnected);
		return;
	}

	SetState(EOpenMqttState::Disconnecting);

	FOperationContext* Context = new FOperationContext{ AsWeak(), 0, EOperationKind::Disconnect };
	MQTTAsync_disconnectOptions DisconnectOptions = MQTTAsync_disconnectOptions_initializer;
	DisconnectOptions.timeout = bForce ? 0 : 1000;
	DisconnectOptions.context = Context;
	DisconnectOptions.onSuccess = &FOpenMqttClientImpl::OnOperationSuccess;
	DisconnectOptions.onFailure = &FOpenMqttClientImpl::OnOperationFailure;

	const int32 Rc = MQTTAsync_disconnect(Handle, &DisconnectOptions);
	if (Rc != MQTTASYNC_SUCCESS)
	{
		delete Context;
		SetState(EOpenMqttState::Disconnected);
	}
}

void FOpenMqttClientImpl::Subscribe(int32 OperationId, const FString& TopicFilter, int32 QoS)
{
	if (!IsConnected())
	{
		PostResult(OperationId, FOpenMqttResult::Fail(EOpenMqttError::NotConnected, -3, TEXT("Not connected")));
		return;
	}

	const std::string Filter = ToUtf8(TopicFilter);

	FOperationContext* Context = new FOperationContext{ AsWeak(), OperationId, EOperationKind::Subscribe };
	MQTTAsync_responseOptions ResponseOptions = MQTTAsync_responseOptions_initializer;
	ResponseOptions.context = Context;
	ResponseOptions.onSuccess = &FOpenMqttClientImpl::OnOperationSuccess;
	ResponseOptions.onFailure = &FOpenMqttClientImpl::OnOperationFailure;

	const int32 Rc = MQTTAsync_subscribe(Handle, Filter.c_str(), QoS, &ResponseOptions);
	if (Rc != MQTTASYNC_SUCCESS)
	{
		delete Context;
		PostResult(OperationId, MakeFailure(Rc));
		return;
	}

	PendingSubscriptions.Add(OperationId, FSubscriptionChange{ TopicFilter, QoS, true });
	TrackOperation(OperationId, DefaultOperationTimeoutSeconds);
}

void FOpenMqttClientImpl::Unsubscribe(int32 OperationId, const FString& TopicFilter)
{
	if (!IsConnected())
	{
		PostResult(OperationId, FOpenMqttResult::Fail(EOpenMqttError::NotConnected, -3, TEXT("Not connected")));
		return;
	}

	const std::string Filter = ToUtf8(TopicFilter);

	FOperationContext* Context = new FOperationContext{ AsWeak(), OperationId, EOperationKind::Unsubscribe };
	MQTTAsync_responseOptions ResponseOptions = MQTTAsync_responseOptions_initializer;
	ResponseOptions.context = Context;
	ResponseOptions.onSuccess = &FOpenMqttClientImpl::OnOperationSuccess;
	ResponseOptions.onFailure = &FOpenMqttClientImpl::OnOperationFailure;

	const int32 Rc = MQTTAsync_unsubscribe(Handle, Filter.c_str(), &ResponseOptions);
	if (Rc != MQTTASYNC_SUCCESS)
	{
		delete Context;
		PostResult(OperationId, MakeFailure(Rc));
		return;
	}

	PendingSubscriptions.Add(OperationId, FSubscriptionChange{ TopicFilter, 0, false });
	TrackOperation(OperationId, DefaultOperationTimeoutSeconds);
}

void FOpenMqttClientImpl::Publish(int32 OperationId, const FString& Topic, const TArray<uint8>& Payload, int32 QoS, bool bRetained)
{
	if (!IsConnected())
	{
		PostResult(OperationId, FOpenMqttResult::Fail(EOpenMqttError::NotConnected, -3, TEXT("Not connected")));
		return;
	}

	const std::string TopicUtf8 = ToUtf8(Topic);

	// Paho copies the payload while MQTTAsync_sendMessage is on the stack, so a local
	// buffer is safe here, but never pass nullptr with a zero length.
	static uint8 EmptyPayload = 0;

	MQTTAsync_message Message = MQTTAsync_message_initializer;
	Message.payload = Payload.Num() > 0 ? const_cast<uint8*>(Payload.GetData()) : &EmptyPayload;
	Message.payloadlen = Payload.Num();
	Message.qos = FMath::Clamp(QoS, 0, 2);
	Message.retained = bRetained ? 1 : 0;

	MQTTAsync_responseOptions ResponseOptions = MQTTAsync_responseOptions_initializer;
	FOperationContext* Context = nullptr;
	if (Message.qos > 0)
	{
		Context = new FOperationContext{ AsWeak(), OperationId, EOperationKind::Publish };
		ResponseOptions.context = Context;
		ResponseOptions.onSuccess = &FOpenMqttClientImpl::OnOperationSuccess;
		ResponseOptions.onFailure = &FOpenMqttClientImpl::OnOperationFailure;
	}

	const int32 Rc = MQTTAsync_sendMessage(Handle, TopicUtf8.c_str(), &Message, &ResponseOptions);
	if (Rc != MQTTASYNC_SUCCESS)
	{
		delete Context;
		PostResult(OperationId, MakeFailure(Rc));
		return;
	}

	if (Message.qos > 0)
	{
		TrackOperation(OperationId, DefaultOperationTimeoutSeconds);
	}
	else
	{
		// QoS 0 has no acknowledgement; report success as soon as it is queued.
		PostResult(OperationId, FOpenMqttResult::Ok());
	}
}

void FOpenMqttClientImpl::ResubscribeAll()
{
	if (!Handle || Subscriptions.Num() == 0)
	{
		return;
	}

	for (const TPair<FString, int32>& Pair : Subscriptions)
	{
		const std::string Filter = ToUtf8(Pair.Key);
		MQTTAsync_responseOptions ResponseOptions = MQTTAsync_responseOptions_initializer;
		ResponseOptions.context = nullptr;
		MQTTAsync_subscribe(Handle, Filter.c_str(), Pair.Value, &ResponseOptions);
	}

	UE_LOG(LogOpenMqttImpl, Log, TEXT("Re-subscribed %d topic filter(s) after reconnect"), Subscriptions.Num());
}

void FOpenMqttClientImpl::DestroyHandleNow()
{
	if (!Handle)
	{
		return;
	}

	MQTTAsync Local = Handle;
	Handle = nullptr;
	MQTTAsync_destroy(&Local);
}

// ---------------------------------------------------------------------------
// Paho callbacks. These run on Paho's send/receive threads while Paho holds its
// global mutex. They must not touch UObjects and must not call back into Paho.
// ---------------------------------------------------------------------------

int FOpenMqttClientImpl::OnSslErrorCallback(const char* Str, size_t Len, void* Context)
{
	FOpenMqttClientImpl* Impl = static_cast<FOpenMqttClientImpl*>(Context);
	if (Impl && Str)
	{
		std::lock_guard<std::mutex> Guard(Impl->SslErrorMutex);
		Impl->LastSslError.assign(Str, Len);
	}
	return 0;
}

std::string FOpenMqttClientImpl::TakeSslError()
{
	std::lock_guard<std::mutex> Guard(SslErrorMutex);
	std::string Result;
	Result.swap(LastSslError);
	return Result;
}

void FOpenMqttClientImpl::OnOperationSuccess(void* Context, MQTTAsync_successData* Response)
{
	FOperationContext* OperationContext = static_cast<FOperationContext*>(Context);
	if (!OperationContext)
	{
		return;
	}

	TSharedPtr<FOpenMqttClientImpl, ESPMode::ThreadSafe> Impl = OperationContext->Impl.Pin();
	const int32 OperationId = OperationContext->OperationId;
	const EOperationKind Kind = OperationContext->Kind;
	delete OperationContext;

	if (!Impl.IsValid())
	{
		return;
	}

	Impl->PostResult(OperationId, FOpenMqttResult::Ok());

	if (Kind == EOperationKind::Connect)
	{
		FOpenMqttClientImpl::FEvent Event;
		Event.Type = FOpenMqttClientImpl::EEventType::Connected;
		Impl->PostEvent(MoveTemp(Event));
	}
	else if (Kind == EOperationKind::Disconnect)
	{
		FOpenMqttClientImpl::FEvent Event;
		Event.Type = FOpenMqttClientImpl::EEventType::Disconnected;
		Impl->PostEvent(MoveTemp(Event));
	}
}

void FOpenMqttClientImpl::OnOperationFailure(void* Context, MQTTAsync_failureData* Response)
{
	FOperationContext* OperationContext = static_cast<FOperationContext*>(Context);
	if (!OperationContext)
	{
		return;
	}

	TSharedPtr<FOpenMqttClientImpl, ESPMode::ThreadSafe> Impl = OperationContext->Impl.Pin();
	const int32 OperationId = OperationContext->OperationId;
	const EOperationKind Kind = OperationContext->Kind;
	delete OperationContext;

	if (!Impl.IsValid())
	{
		return;
	}

	const int32 Code = Response ? Response->code : MQTTASYNC_FAILURE;

	// On a TLS handshake failure Paho only reports a generic connect error; the real
	// reason was captured from OpenSSL through ssl_error_cb.
	std::string SslError;
	if (Kind == EOperationKind::Connect)
	{
		SslError = Impl->TakeSslError();
		if (SslError.empty() && Impl->bConnectUsesTls.load())
		{
			// e.g. a TLS 1.3 server rejecting the client certificate after the handshake
			// only surfaces as a plain connect failure. The URL scheme tells us it was TLS.
			SslError = "TLS connection failed: ";
			SslError += (Response && Response->message) ? Response->message : "handshake failure";
		}
	}
	const char* Detail = !SslError.empty() ? SslError.c_str() : (Response ? Response->message : nullptr);

	UE_LOG(LogOpenMqttImpl, Warning, TEXT("MQTT operation failed: kind=%d rc=%d (%s)"),
		static_cast<int32>(Kind), Code, *FString(UTF8_TO_TCHAR(Detail ? Detail : MQTTAsync_strerror(Code))));
	Impl->PostResult(OperationId, MakeFailure(Code, Detail));

	if (Kind == EOperationKind::Connect)
	{
		FOpenMqttClientImpl::FEvent Event;
		Event.Type = FOpenMqttClientImpl::EEventType::ConnectFailed;
		Impl->PostEvent(MoveTemp(Event));
	}
	else if (Kind == EOperationKind::Disconnect)
	{
		FOpenMqttClientImpl::FEvent Event;
		Event.Type = FOpenMqttClientImpl::EEventType::Disconnected;
		Impl->PostEvent(MoveTemp(Event));
	}
}

void FOpenMqttClientImpl::OnConnectedCallback(void* Context, char* Cause)
{
	FOpenMqttClientImpl* Impl = static_cast<FOpenMqttClientImpl*>(Context);
	if (!Impl)
	{
		return;
	}

	FEvent Event;
	Event.Type = EEventType::Connected;
	Event.Text = FromUtf8(Cause);
	Impl->PostEvent(MoveTemp(Event));
}

void FOpenMqttClientImpl::OnConnectionLostCallback(void* Context, char* Cause)
{
	FOpenMqttClientImpl* Impl = static_cast<FOpenMqttClientImpl*>(Context);
	if (!Impl)
	{
		return;
	}

	FEvent Event;
	Event.Type = EEventType::ConnectionLost;
	Event.Text = FromUtf8(Cause);
	Impl->PostEvent(MoveTemp(Event));
}

int FOpenMqttClientImpl::OnMessageArrivedCallback(void* Context, char* TopicName, int TopicLen, MQTTAsync_message* Message)
{
	FOpenMqttClientImpl* Impl = static_cast<FOpenMqttClientImpl*>(Context);

	if (Impl && Message)
	{
		TSharedPtr<FOpenMqttMessage> Incoming = MakeShared<FOpenMqttMessage>();

		const int32 TopicBytes = TopicLen > 0
			? TopicLen
			: (TopicName ? static_cast<int32>(std::strlen(TopicName)) : 0);

		if (TopicName && TopicBytes > 0)
		{
			FUTF8ToTCHAR Converter(TopicName, TopicBytes);
			Incoming->Topic = FString(Converter.Length(), Converter.Get());
		}

		if (Message->payload && Message->payloadlen > 0)
		{
			Incoming->Payload.Append(static_cast<const uint8*>(Message->payload), Message->payloadlen);
		}

		Incoming->QoS = static_cast<EOpenMqttQoS>(FMath::Clamp(Message->qos, 0, 2));
		Incoming->bRetained = Message->retained != 0;
		Incoming->bDuplicate = Message->dup != 0;

		FEvent Event;
		Event.Type = EEventType::MessageArrived;
		Event.Message = MoveTemp(Incoming);
		Impl->PostEvent(MoveTemp(Event));
	}

	// Paho hands ownership to the callback.
	MQTTAsync_freeMessage(&Message);
	MQTTAsync_free(TopicName);

	return 1;
}
