// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "Tests/OpenMQTTIntegrationTests.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "OpenMQTTBlueprintLibrary.h"
#include "OpenMQTTClientComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttApiTest, "OpenMQTT.API.TextAndCompletion", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttApiTest::RunTest(const FString& Parameters)
{
	FOpenMqttMessage Message;
	TestTrue(TEXT("Empty payload"), UOpenMqttBlueprintLibrary::PayloadAsString(Message).IsEmpty());
	const FString Text = TEXT("温度 23 °C");
	Message.Payload = OpenMQTTTest::Utf8Bytes(Text);
	TestEqual(TEXT("Blueprint UTF-8 conversion"), UOpenMqttBlueprintLibrary::PayloadAsString(Message), Text);

	UOpenMqttOperation* Operation = UOpenMqttOperation::Create(nullptr);
	int32 Calls = 0;
	Operation->OnCompletedNative.AddLambda([&Calls](const FOpenMqttResult& Result) { ++Calls; });
	Operation->Complete(FOpenMqttResult::Ok());
	Operation->Complete(FOpenMqttResult::Fail(EOpenMqttError::Cancelled, -1, TEXT("Late result")));
	TestEqual(TEXT("Result delivered once"), Calls, 1);
	TestTrue(TEXT("Original result retained"), Operation->GetResult().bSuccess);
	TestFalse(TEXT("Operation GC root released"), Operation->IsRooted());

	const UClass* Component = UOpenMqttClientComponent::StaticClass();
	TestNotNull(TEXT("PublishString reflected"), Component->FindFunctionByName(TEXT("PublishString")));
	TestNotNull(TEXT("Unsubscribe reflected"), Component->FindFunctionByName(TEXT("Unsubscribe")));
	TestNotNull(TEXT("WaitForOperation reflected"), UOpenMqttWaitForOperation::StaticClass()->FindFunctionByName(TEXT("WaitForOperation")));
	return true;
}

namespace
{
	OpenMQTTTest::FScenario MakeTextScenario(const TCHAR* Name, const TCHAR* Topic, EOpenMqttQoS QoS, const TCHAR* Payload)
	{
		OpenMQTTTest::FScenario Scenario;
		Scenario.Name = Name;
		Scenario.Topic = Topic;
		Scenario.QoS = QoS;
		Scenario.Payload = OpenMQTTTest::Utf8Bytes(Payload);
		return Scenario;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttQoS1Test, "OpenMQTT.Integration.QoS1", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttQoS1Test::RunTest(const FString& Parameters)
{
	return OpenMQTTTest::RunScenario(this,
		MakeTextScenario(TEXT("QoS1"), TEXT("ue/test/qos1"), EOpenMqttQoS::AtLeastOnce, TEXT("hello-openmqtt")));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttQoS0Test, "OpenMQTT.Integration.QoS0", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttQoS0Test::RunTest(const FString& Parameters)
{
	return OpenMQTTTest::RunScenario(this,
		MakeTextScenario(TEXT("QoS0"), TEXT("ue/test/qos0"), EOpenMqttQoS::AtMostOnce, TEXT("qos0-payload")));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttQoS2Test, "OpenMQTT.Integration.QoS2", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttQoS2Test::RunTest(const FString& Parameters)
{
	return OpenMQTTTest::RunScenario(this,
		MakeTextScenario(TEXT("QoS2"), TEXT("ue/test/qos2"), EOpenMqttQoS::ExactlyOnce, TEXT("qos2-payload")));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttBinaryPayloadTest, "OpenMQTT.Integration.BinaryPayload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttBinaryPayloadTest::RunTest(const FString& Parameters)
{
	OpenMQTTTest::FScenario Scenario;
	Scenario.Name = TEXT("Binary");
	Scenario.Topic = TEXT("ue/test/binary");
	Scenario.QoS = EOpenMqttQoS::AtLeastOnce;
	Scenario.bBinaryCompare = true;

	const uint8 Bytes[] = { 0x00, 0x01, 0x02, 0xFF, 0x7F, 0x00, 0x41 };
	Scenario.Payload.Append(Bytes, UE_ARRAY_COUNT(Bytes));

	return OpenMQTTTest::RunScenario(this, Scenario);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttLargePayloadTest, "OpenMQTT.Integration.LargePayload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttLargePayloadTest::RunTest(const FString& Parameters)
{
	OpenMQTTTest::FScenario Scenario;
	Scenario.Name = TEXT("Large");
	Scenario.Topic = TEXT("ue/test/large");
	Scenario.QoS = EOpenMqttQoS::AtLeastOnce;
	Scenario.bBinaryCompare = true;
	Scenario.TimeoutSeconds = 30.0;

	constexpr int32 PayloadSize = 1024 * 1024;
	Scenario.Payload.SetNumUninitialized(PayloadSize);
	for (int32 Index = 0; Index < PayloadSize; ++Index)
	{
		Scenario.Payload[Index] = static_cast<uint8>((Index * 31 + 7) & 0xFF);
	}

	return OpenMQTTTest::RunScenario(this, Scenario);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttAutoReconnectTest, "OpenMQTT.Integration.AutoReconnect", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttAutoReconnectTest::RunTest(const FString& Parameters)
{
	OpenMQTTTest::FScenario Scenario;
	Scenario.Name = TEXT("Reconnect");
	Scenario.Port = 18831;  // broker started with --drop-once
	Scenario.Topic = TEXT("ue/test/reconnect");
	Scenario.QoS = EOpenMqttQoS::AtLeastOnce;
	Scenario.Payload = OpenMQTTTest::Utf8Bytes(TEXT("after-reconnect"));
	Scenario.bReconnect = true;
	Scenario.TimeoutSeconds = 20.0;

	return OpenMQTTTest::RunScenario(this, Scenario);
}

namespace
{
	FString TlsTestDir()
	{
		return FPlatformMisc::GetEnvironmentVariable(TEXT("OPENMQTT_TLS_DIR"));
	}

	bool RequireTlsFile(FAutomationTestBase* Test, const TCHAR* Name, FString& OutPath)
	{
		const FString Dir = TlsTestDir();
		if (Dir.IsEmpty())
		{
			Test->AddError(TEXT("OPENMQTT_TLS_DIR is not set. Run Tests/run_integration_test.ps1, which generates the test PKI."));
			return false;
		}

		OutPath = FPaths::Combine(Dir, Name);
		if (!FPaths::FileExists(OutPath))
		{
			Test->AddError(FString::Printf(TEXT("Missing TLS test file: %s"), *OutPath));
			return false;
		}

		return true;
	}

	OpenMQTTTest::FScenario MakeTlsScenario(const TCHAR* Name, int32 Port, const FString& TrustStore)
	{
		OpenMQTTTest::FScenario Scenario;
		Scenario.Name = Name;
		Scenario.Port = Port;
		Scenario.Topic = FString::Printf(TEXT("ue/test/%s"), Name);
		Scenario.QoS = EOpenMqttQoS::AtLeastOnce;
		Scenario.Payload = OpenMQTTTest::Utf8Bytes(TEXT("tls-payload"));
		Scenario.bTls = true;
		Scenario.TrustStorePath = TrustStore;
		Scenario.TimeoutSeconds = 20.0;
		return Scenario;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttTlsTest, "OpenMQTT.Integration.Tls", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttTlsTest::RunTest(const FString& Parameters)
{
	FString Ca;
	if (!RequireTlsFile(this, TEXT("ca.crt"), Ca))
	{
		return false;
	}

	return OpenMQTTTest::RunScenario(this, MakeTlsScenario(TEXT("Tls"), 18883, Ca));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttTlsWrongCaTest, "OpenMQTT.Integration.TlsWrongCa", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttTlsWrongCaTest::RunTest(const FString& Parameters)
{
	FString OtherCa;
	if (!RequireTlsFile(this, TEXT("ca2.crt"), OtherCa))
	{
		return false;
	}

	OpenMQTTTest::FScenario Scenario = MakeTlsScenario(TEXT("TlsWrongCa"), 18883, OtherCa);
	Scenario.bExpectFailure = true;
	return OpenMQTTTest::RunScenario(this, Scenario);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttTlsHostnameMismatchTest, "OpenMQTT.Integration.TlsHostnameMismatch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttTlsHostnameMismatchTest::RunTest(const FString& Parameters)
{
	FString Ca;
	if (!RequireTlsFile(this, TEXT("ca.crt"), Ca))
	{
		return false;
	}

	// Broker 18885 presents a certificate valid only for wronghost.example.
	OpenMQTTTest::FScenario Scenario = MakeTlsScenario(TEXT("TlsHostnameMismatch"), 18885, Ca);
	Scenario.bExpectFailure = true;
	return OpenMQTTTest::RunScenario(this, Scenario);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttTlsMutualAuthTest, "OpenMQTT.Integration.TlsMutualAuth", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttTlsMutualAuthTest::RunTest(const FString& Parameters)
{
	FString Ca, Cert, Key;
	if (!RequireTlsFile(this, TEXT("ca.crt"), Ca)) { return false; }
	if (!RequireTlsFile(this, TEXT("client.crt"), Cert)) { return false; }
	if (!RequireTlsFile(this, TEXT("client.key"), Key)) { return false; }

	OpenMQTTTest::FScenario Scenario = MakeTlsScenario(TEXT("TlsMutualAuth"), 18886, Ca);
	Scenario.ClientCertPath = Cert;
	Scenario.ClientKeyPath = Key;
	return OpenMQTTTest::RunScenario(this, Scenario);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttTlsMutualAuthMissingTest, "OpenMQTT.Integration.TlsMutualAuthMissing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttTlsMutualAuthMissingTest::RunTest(const FString& Parameters)
{
	FString Ca;
	if (!RequireTlsFile(this, TEXT("ca.crt"), Ca))
	{
		return false;
	}

	// Broker 18886 requires a client certificate; connect without one.
	OpenMQTTTest::FScenario Scenario = MakeTlsScenario(TEXT("TlsMutualAuthMissing"), 18886, Ca);
	Scenario.bExpectFailure = true;
	return OpenMQTTTest::RunScenario(this, Scenario);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttTlsExpiredTest, "OpenMQTT.Integration.TlsExpiredCert", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttTlsExpiredTest::RunTest(const FString& Parameters)
{
	FString Ca;
	if (!RequireTlsFile(this, TEXT("ca.crt"), Ca))
	{
		return false;
	}

	// Broker 18887 presents a correctly signed certificate whose validity window is 2020.
	OpenMQTTTest::FScenario Scenario = MakeTlsScenario(TEXT("TlsExpiredCert"), 18887, Ca);
	Scenario.bExpectFailure = true;
	return OpenMQTTTest::RunScenario(this, Scenario);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenMqttTlsIncompleteChainTest, "OpenMQTT.Integration.TlsIncompleteChain", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FOpenMqttTlsIncompleteChainTest::RunTest(const FString& Parameters)
{
	FString Root;
	if (!RequireTlsFile(this, TEXT("root.crt"), Root))
	{
		return false;
	}

	// Broker 18888 serves a leaf signed by an intermediate CA but does not send the
	// intermediate, so trusting only the root cannot complete the chain.
	OpenMQTTTest::FScenario Scenario = MakeTlsScenario(TEXT("TlsIncompleteChain"), 18888, Root);
	Scenario.bExpectFailure = true;
	return OpenMQTTTest::RunScenario(this, Scenario);
}

#endif // WITH_DEV_AUTOMATION_TESTS
