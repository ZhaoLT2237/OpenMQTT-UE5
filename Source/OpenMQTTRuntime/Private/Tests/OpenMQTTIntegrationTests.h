// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "OpenMQTTClient.h"
#include "OpenMQTTOperation.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/UnrealMemory.h"
#include "UObject/StrongObjectPtr.h"

namespace OpenMQTTTest
{
	/** One test scenario drives the same state machine with different parameters. */
	struct FScenario
	{
		FString Name;
		int32 Port = 18830;
		FString Topic = TEXT("ue/test/qos1");
		TArray<uint8> Payload;
		EOpenMqttQoS QoS = EOpenMqttQoS::AtLeastOnce;
		bool bBinaryCompare = false;
		bool bReconnect = false;
		bool bTls = false;
		bool bExpectFailure = false;
		FString TrustStorePath;
		FString ClientCertPath;
		FString ClientKeyPath;
		double TimeoutSeconds = 15.0;
	};

	inline FString Utf8FromBytes(const TArray<uint8>& Bytes)
	{
		if (Bytes.Num() == 0)
		{
			return FString();
		}

		FUTF8ToTCHAR Converter(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
		return FString(Converter.Length(), Converter.Get());
	}

	inline TArray<uint8> Utf8Bytes(const FString& Text)
	{
		TArray<uint8> Bytes;
		if (!Text.IsEmpty())
		{
			const FTCHARToUTF8 Converter(*Text, Text.Len());
			Bytes.Append(reinterpret_cast<const uint8*>(Converter.Get()), Converter.Length());
		}
		return Bytes;
	}

	struct FContext
	{
		TStrongObjectPtr<UOpenMqttClient> Client;
		TStrongObjectPtr<UOpenMqttOperation> ConnectOperation;
		TStrongObjectPtr<UOpenMqttOperation> SubscribeOperation;
		TStrongObjectPtr<UOpenMqttOperation> PublishOperation;

		int32 ConnectCount = 0;
		int32 MessageCount = 0;
		int32 DisconnectCount = 0;
		int32 SubscribeCompletions = 0;
		bool bConnectionLost = false;
		bool bMessageReceived = false;
		FString ReceivedTopic;
		TArray<uint8> ReceivedPayload;

		double StepStartedAt = 0.0;

		void ResetStepTimer() { StepStartedAt = FPlatformTime::Seconds(); }
		double SecondsInStep() const { return FPlatformTime::Seconds() - StepStartedAt; }
	};

	enum class EStep
	{
		Create,
		WaitConnected,
		Subscribe,
		WaitSubscribed,
		WaitReconnect,
		Publish,
		WaitPublishedAndMessage,
		Disconnect,
		WaitDisconnected,
		Done
	};

	class FIntegrationCommand : public IAutomationLatentCommand
	{
	public:
		FIntegrationCommand(FAutomationTestBase* InTest, TSharedPtr<FContext> InContext, FScenario InScenario)
			: Test(InTest), Context(MoveTemp(InContext)), Scenario(MoveTemp(InScenario))
		{
			Context->ResetStepTimer();
		}

		virtual bool Update() override
		{
			switch (Step)
			{
			case EStep::Create:					return DoCreate();
			case EStep::WaitConnected:			return DoWaitConnected();
			case EStep::Subscribe:				return DoSubscribe();
			case EStep::WaitSubscribed:			return DoWaitSubscribed();
			case EStep::WaitReconnect:			return DoWaitReconnect();
			case EStep::Publish:				return DoPublish();
			case EStep::WaitPublishedAndMessage:return DoWaitPublishedAndMessage();
			case EStep::Disconnect:				return DoDisconnect();
			case EStep::WaitDisconnected:		return DoWaitDisconnected();
			default:							return true;
			}
		}

	private:
		void Fail(const FString& Message)
		{
			bFailed = true;
			Test->AddError(Message);
			UE_LOG(LogTemp, Error, TEXT("OPENMQTT_INTEGRATION_TEST_FAIL[%s]: %s"), *Scenario.Name, *Message);
			Step = EStep::Disconnect;
			Context->ResetStepTimer();
		}

		/** Assertion that also marks the scenario failed, so PASS is never logged after a mismatch. */
		void Check(const FString& What, bool Condition)
		{
			Test->TestTrue(What, Condition);
			if (!Condition)
			{
				bFailed = true;
				UE_LOG(LogTemp, Error, TEXT("OPENMQTT_INTEGRATION_TEST_FAIL[%s]: %s"), *Scenario.Name, *What);
			}
		}

		void Advance(EStep Next)
		{
			Step = Next;
			Context->ResetStepTimer();
		}

		bool DoCreate()
		{
			Context->Client = TStrongObjectPtr<UOpenMqttClient>(NewObject<UOpenMqttClient>());
			UOpenMqttClient* Client = Context->Client.Get();
			if (!Client)
			{
				Fail(TEXT("Failed to create UOpenMqttClient"));
				return false;
			}

			TWeakPtr<FContext> WeakContext = Context;
			Client->OnDisconnectedNative.AddLambda([WeakContext]()
			{
				if (TSharedPtr<FContext> Pinned = WeakContext.Pin())
				{
					++Pinned->DisconnectCount;
				}
			});
			Client->OnConnectedNative.BindLambda([WeakContext](const FString& Cause)
			{
				if (TSharedPtr<FContext> Pinned = WeakContext.Pin())
				{
					++Pinned->ConnectCount;
				}
			});
			Client->OnConnectionLostNative.BindLambda([WeakContext](const FString& Cause)
			{
				if (TSharedPtr<FContext> Pinned = WeakContext.Pin())
				{
					Pinned->bConnectionLost = true;
				}
			});
			Client->OnMessageNative.BindLambda([WeakContext](const FOpenMqttMessage& Message)
			{
				if (TSharedPtr<FContext> Pinned = WeakContext.Pin())
				{
					Pinned->bMessageReceived = true;
					++Pinned->MessageCount;
					Pinned->ReceivedTopic = Message.Topic;
					Pinned->ReceivedPayload = Message.Payload;
				}
			});

			FOpenMqttConnectOptions Options;
			if (Scenario.bTls)
			{
				Options.Url = FString::Printf(TEXT("ssl://127.0.0.1:%d"), Scenario.Port);
				Options.Tls.bEnabled = true;
				Options.Tls.TrustStore = Scenario.TrustStorePath;
				Options.Tls.ClientCert = Scenario.ClientCertPath;
				Options.Tls.ClientKey = Scenario.ClientKeyPath;
				Options.Tls.bVerifyServer = true;
			}
			else
			{
				Options.Url = FString::Printf(TEXT("tcp://127.0.0.1:%d"), Scenario.Port);
			}
			Options.ClientId = FString::Printf(TEXT("ue-%s-%u"), *Scenario.Name, FPlatformProcess::GetCurrentProcessId());
			Options.KeepAliveSeconds = 10;
			Options.ConnectTimeoutSeconds = 5;
			Options.bCleanSession = true;
			Options.bAutoReconnect = Scenario.bReconnect;
			Options.MinRetrySeconds = 1;
			Options.MaxRetrySeconds = 2;

			Context->ConnectOperation = TStrongObjectPtr<UOpenMqttOperation>(Client->Connect(Options));
			Advance(EStep::WaitConnected);
			return false;
		}

		bool DoWaitConnected()
		{
			if (Scenario.bExpectFailure)
			{
				if (UOpenMqttOperation* Operation = Context->ConnectOperation.Get())
				{
					if (Operation->IsComplete())
					{
						const FOpenMqttResult Result = Operation->GetResult();
						if (Result.bSuccess)
						{
							Fail(TEXT("Expected the TLS handshake to fail, but CONNECT succeeded"));
							return false;
						}

						Check(TEXT("Failure is classified as TLS"), Result.Error == EOpenMqttError::Tls);
						Check(TEXT("Handshake did not connect"), Context->ConnectCount == 0);
						Advance(EStep::Disconnect);
						return false;
					}
				}

				if (Context->ConnectCount > 0)
				{
					Fail(TEXT("Expected the handshake to fail, but the client connected"));
					return false;
				}

				if (Context->SecondsInStep() > 10.0)
				{
					Fail(TEXT("Timed out waiting for the expected TLS failure"));
				}
				return false;
			}

			if (Context->ConnectCount > 0)
			{
				Advance(EStep::Subscribe);
				return false;
			}

			if (UOpenMqttOperation* Operation = Context->ConnectOperation.Get())
			{
				if (Operation->IsComplete() && !Operation->GetResult().bSuccess)
				{
					const FOpenMqttResult Result = Operation->GetResult();
					Fail(FString::Printf(TEXT("CONNECT failed: %s (code %d)"), *Result.Message, Result.Code));
					return false;
				}
			}

			if (Context->SecondsInStep() > 10.0)
			{
				Fail(TEXT("Timed out waiting for CONNACK"));
			}
			return false;
		}

		bool DoSubscribe()
		{
			Context->SubscribeOperation = TStrongObjectPtr<UOpenMqttOperation>(
				Context->Client->Subscribe(Scenario.Topic, Scenario.QoS));
			Check(TEXT("No subscription before SUBACK processing"), Context->Client->GetSubscriptions().IsEmpty());
			TWeakPtr<FContext> WeakContext = Context;
			Context->SubscribeOperation->OnCompletedNative.AddLambda([WeakContext](const FOpenMqttResult&)
			{
				if (TSharedPtr<FContext> Pinned = WeakContext.Pin())
				{
					++Pinned->SubscribeCompletions;
				}
			});
			Advance(EStep::WaitSubscribed);
			return false;
		}

		bool DoWaitSubscribed()
		{
			UOpenMqttOperation* Operation = Context->SubscribeOperation.Get();
			if (Operation && Operation->IsComplete())
			{
				const FOpenMqttResult Result = Operation->GetResult();
				if (!Result.bSuccess)
				{
					Fail(FString::Printf(TEXT("SUBSCRIBE failed: %s (%d)"), *Result.Message, Result.Code));
					return false;
				}

				Check(TEXT("One native completion"), Context->SubscribeCompletions == 1);
				Check(TEXT("Subscription confirmed"), Context->Client->GetSubscriptions().Contains(Scenario.Topic));
				Advance(Scenario.bReconnect ? EStep::WaitReconnect : EStep::Publish);
				return false;
			}

			if (Context->SecondsInStep() > 10.0)
			{
				Fail(TEXT("Timed out waiting for SUBACK"));
			}
			return false;
		}

		bool DoWaitReconnect()
		{
			if (Context->bConnectionLost && Context->ConnectCount >= 2)
			{
				// Give the client a moment to replay its subscriptions before publishing.
				if (Context->SecondsInStep() > 1.0)
				{
					Advance(EStep::Publish);
				}
				return false;
			}

			if (Context->SecondsInStep() > 30.0)
			{
				Fail(FString::Printf(TEXT("Reconnect timed out: lost=%d connects=%d"),
					Context->bConnectionLost ? 1 : 0, Context->ConnectCount));
			}
			return false;
		}

		bool DoPublish()
		{
			Context->PublishOperation = TStrongObjectPtr<UOpenMqttOperation>(
				Context->Client->Publish(Scenario.Topic, Scenario.Payload, Scenario.QoS, false));
			Advance(EStep::WaitPublishedAndMessage);
			return false;
		}

		bool DoWaitPublishedAndMessage()
		{
			UOpenMqttOperation* Operation = Context->PublishOperation.Get();
			if (Operation && Operation->IsComplete() && !Operation->GetResult().bSuccess)
			{
				const FOpenMqttResult Result = Operation->GetResult();
				Fail(FString::Printf(TEXT("PUBLISH failed: %s (%d)"), *Result.Message, Result.Code));
				return false;
			}

			const bool bPublished = Operation == nullptr || Operation->IsComplete();
			if (bPublished && Context->bMessageReceived)
			{
				Verify();
				Advance(EStep::Disconnect);
				return false;
			}

			if (Context->SecondsInStep() > Scenario.TimeoutSeconds)
			{
				Fail(FString::Printf(TEXT("Timed out: published=%d messageReceived=%d"),
					bPublished ? 1 : 0, Context->bMessageReceived ? 1 : 0));
			}
			return false;
		}

		void Verify()
		{
			Check(TEXT("Received topic"), Context->ReceivedTopic == Scenario.Topic);
			Check(TEXT("Payload size"), Context->ReceivedPayload.Num() == Scenario.Payload.Num());

			if (Context->ReceivedPayload.Num() == Scenario.Payload.Num() && Scenario.Payload.Num() > 0)
			{
				Check(TEXT("Payload bytes"),
					FMemory::Memcmp(Context->ReceivedPayload.GetData(), Scenario.Payload.GetData(), Scenario.Payload.Num()) == 0);
			}

			if (!Scenario.bBinaryCompare)
			{
				Check(TEXT("Payload text"),
					Utf8FromBytes(Context->ReceivedPayload) == Utf8FromBytes(Scenario.Payload));
			}

			if (Scenario.bReconnect)
			{
				Check(TEXT("Connection was lost and re-established"), Context->bConnectionLost && Context->ConnectCount >= 2);
			}
		}

		bool DoDisconnect()
		{
			if (Context->Client)
			{
				Context->Client->Disconnect(false);
				if (!bFailed)
				{
					Advance(EStep::WaitDisconnected);
					return false;
				}
			}
			return true;
		}

		bool DoWaitDisconnected()
		{
			if (Context->DisconnectCount == 0 && Context->SecondsInStep() < 5.0)
			{
				return false;
			}
			Check(TEXT("Exactly one disconnect event"), Context->DisconnectCount == 1);
			Check(TEXT("Disconnected state"), Context->Client->GetState() == EOpenMqttState::Disconnected);
			if (!Scenario.bExpectFailure)
			{
				Check(TEXT("One message delivered by the test broker"), Context->MessageCount == 1);
			}
			if (!bFailed)
			{
				Test->TestTrue(TEXT("Integration flow completed"), true);
				UE_LOG(LogTemp, Display, TEXT("OPENMQTT_INTEGRATION_TEST_PASS[%s]"), *Scenario.Name);
			}

			Step = EStep::Done;
			return true;
		}

		FAutomationTestBase* Test = nullptr;
		TSharedPtr<FContext> Context;
		FScenario Scenario;
		EStep Step = EStep::Create;
		bool bFailed = false;
	};

	inline bool RunScenario(FAutomationTestBase* Test, const FScenario& Scenario)
	{
		TSharedPtr<FContext> Context = MakeShared<FContext>();
		ADD_LATENT_AUTOMATION_COMMAND(FIntegrationCommand(Test, Context, Scenario));
		return true;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
