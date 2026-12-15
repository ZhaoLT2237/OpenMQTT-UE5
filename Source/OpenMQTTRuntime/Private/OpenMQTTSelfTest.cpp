// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTSelfTest.h"

#if !UE_BUILD_SHIPPING

#include "OpenMQTTClient.h"
#include "OpenMQTTOperation.h"

#include "Containers/Ticker.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogOpenMQTTSelfTest, Log, All);

namespace OpenMQTTSelfTest
{
	namespace
	{
		enum class EStep
		{
			Idle,
			Connecting,
			Subscribing,
			Publishing,
			WaitingForMessage,
			Done
		};

		FString Env(const TCHAR* Name, const TCHAR* Default = TEXT(""))
		{
			const FString Value = FPlatformMisc::GetEnvironmentVariable(Name);
			return Value.IsEmpty() ? FString(Default) : Value;
		}

		class FRunner : public TSharedFromThis<FRunner, ESPMode::ThreadSafe>
		{
		public:
			virtual ~FRunner() = default;

			void Start()
			{
				Url = Env(TEXT("OPENMQTT_SELFTEST_URL"), TEXT("tcp://127.0.0.1:18830"));
				Topic = Env(TEXT("OPENMQTT_SELFTEST_TOPIC"), TEXT("ue/selftest"));
				PayloadText = Env(TEXT("OPENMQTT_SELFTEST_PAYLOAD"), TEXT("openmqtt-linux-selftest"));
				TrustStore = Env(TEXT("OPENMQTT_SELFTEST_CA"));
				ClientCert = Env(TEXT("OPENMQTT_SELFTEST_CERT"));
				ClientKey = Env(TEXT("OPENMQTT_SELFTEST_KEY"));
				TimeoutSeconds = FCString::Atof(*Env(TEXT("OPENMQTT_SELFTEST_TIMEOUT"), TEXT("30")));

				Client.Reset(NewObject<UOpenMqttClient>());

				const TWeakPtr<FRunner, ESPMode::ThreadSafe> WeakThis = AsShared();
				Client->OnConnectedNative.BindLambda([WeakThis](const FString&)
				{
					if (TSharedPtr<FRunner, ESPMode::ThreadSafe> Self = WeakThis.Pin())
					{
						Self->OnConnected();
					}
				});
				Client->OnMessageNative.BindLambda([WeakThis](const FOpenMqttMessage& Message)
				{
					if (TSharedPtr<FRunner, ESPMode::ThreadSafe> Self = WeakThis.Pin())
					{
						Self->OnMessage(Message);
					}
				});

				// The startup lambda releases its reference immediately after Start().
				// Keep the runner alive until Tick returns false.
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
					[Self = AsShared()](float DeltaSeconds) { return Self->Tick(DeltaSeconds); }));

				StartedAt = FPlatformTime::Seconds();
				Step = EStep::Connecting;

				UE_LOG(LogOpenMQTTSelfTest, Display, TEXT("SELFTEST connecting to %s topic=%s"), *Url, *Topic);

				FOpenMqttConnectOptions Options;
				Options.Url = Url;
				Options.ClientId = FString::Printf(TEXT("ue-selftest-%u"), FPlatformProcess::GetCurrentProcessId());
				Options.KeepAliveSeconds = 10;
				Options.ConnectTimeoutSeconds = 10;
				Options.bCleanSession = true;
				Options.bAutoReconnect = false;

				if (!TrustStore.IsEmpty())
				{
					Options.Tls.bEnabled = true;
					Options.Tls.TrustStore = TrustStore;
					Options.Tls.ClientCert = ClientCert;
					Options.Tls.ClientKey = ClientKey;
					Options.Tls.bVerifyServer = true;
				}

				ConnectOperation.Reset(Client->Connect(Options));
			}

		private:
			bool Tick(float DeltaSeconds)
			{
				if (Step == EStep::Done)
				{
					return false;
				}

				const double Elapsed = FPlatformTime::Seconds() - StartedAt;
				if (Elapsed > TimeoutSeconds)
				{
					Finish(false, FString::Printf(TEXT("timeout after %.1fs in step %d"),
						Elapsed, static_cast<int32>(Step)));
					return false;
				}

				if (Step == EStep::Connecting && ConnectOperation && ConnectOperation->IsComplete())
				{
					if (!ConnectOperation->GetResult().bSuccess)
					{
						const FOpenMqttResult Result = ConnectOperation->GetResult();
						Finish(false, FString::Printf(TEXT("connect failed: %s (%d)"), *Result.Message, Result.Code));
						return false;
					}
				}

				if (Step == EStep::Subscribing && SubscribeOperation && SubscribeOperation->IsComplete())
				{
					if (!SubscribeOperation->GetResult().bSuccess)
					{
						const FOpenMqttResult Result = SubscribeOperation->GetResult();
						Finish(false, FString::Printf(TEXT("subscribe failed: %s (%d)"), *Result.Message, Result.Code));
						return false;
					}

					Step = EStep::Publishing;
					PublishOperation.Reset(Client->PublishString(Topic, PayloadText, EOpenMqttQoS::AtLeastOnce, false));
				}

				if (Step == EStep::Publishing && PublishOperation && PublishOperation->IsComplete())
				{
					if (!PublishOperation->GetResult().bSuccess)
					{
						const FOpenMqttResult Result = PublishOperation->GetResult();
						Finish(false, FString::Printf(TEXT("publish failed: %s (%d)"), *Result.Message, Result.Code));
						return false;
					}
					Step = EStep::WaitingForMessage;
				}

				if (Step == EStep::WaitingForMessage && bReceived)
				{
					Finish(true, TEXT("ok"));
					return false;
				}
				return true;
			}

			void OnConnected()
			{
				if (Step != EStep::Connecting)
				{
					return;
				}

				Step = EStep::Subscribing;
				SubscribeOperation.Reset(Client->Subscribe(Topic, EOpenMqttQoS::AtLeastOnce));
			}

			void OnMessage(const FOpenMqttMessage& Message)
			{
				if (Step != EStep::WaitingForMessage && Step != EStep::Publishing)
				{
					return;
				}

				const FString Received = Message.PayloadAsString();
				if (Message.Topic != Topic || Received != PayloadText)
				{
					Finish(false, FString::Printf(TEXT("payload mismatch: topic=%s payload=%s"),
						*Message.Topic, *Received));
					return;
				}

				bReceived = true;
			}

			void Finish(bool bSuccess, const FString& Detail)
			{
				if (Step == EStep::Done)
				{
					return;
				}
				Step = EStep::Done;

				if (Client)
				{
					Client->Disconnect(false);
				}

				if (bSuccess)
				{
					UE_LOG(LogOpenMQTTSelfTest, Display, TEXT("OPENMQTT_SELFTEST_PASS"));
				}
				else
				{
					UE_LOG(LogOpenMQTTSelfTest, Error, TEXT("OPENMQTT_SELFTEST_FAIL: %s"), *Detail);
				}

				FPlatformMisc::RequestExitWithStatus(false, bSuccess ? 0 : 1);
			}

			TStrongObjectPtr<UOpenMqttClient> Client;
			TStrongObjectPtr<UOpenMqttOperation> ConnectOperation;
			TStrongObjectPtr<UOpenMqttOperation> SubscribeOperation;
			TStrongObjectPtr<UOpenMqttOperation> PublishOperation;

			bool bReceived = false;
			EStep Step = EStep::Idle;
			double StartedAt = 0.0;
			double TimeoutSeconds = 30.0;

			FString Url;
			FString Topic;
			FString PayloadText;
			FString TrustStore;
			FString ClientCert;
			FString ClientKey;
		};
	}

	void Register()
	{
		if (!FPlatformMisc::GetEnvironmentVariable(TEXT("OPENMQTT_SELFTEST")).Equals(TEXT("1")))
		{
			return;
		}

		// Let the engine finish initialising before touching the task graph.
		FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([](float)
			{
				TSharedRef<FRunner, ESPMode::ThreadSafe> Runner = MakeShared<FRunner, ESPMode::ThreadSafe>();
				Runner->Start();
				return false;
			}),
			2.0f);
	}
}

#endif // !UE_BUILD_SHIPPING
