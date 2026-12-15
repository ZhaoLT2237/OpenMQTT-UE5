# OpenMQTT for Unreal Engine 5

**English** · [简体中文](README.zh-CN.md) · [Download v0.2.0](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/tag/v0.2.0) · [Changelog](CHANGELOG.md)

Connect a Blueprint or C++ project to an MQTT broker. OpenMQTT supports MQTT 3.1 and 3.1.1, QoS 0/1/2, UTF-8 and binary payloads, retained messages, last wills, automatic reconnect and optional TLS/mTLS. **MQTT 5.0 is not supported.** The plugin is in beta.

## Pick a download

| I want to… | Get this | Requirements |
|---|---|---|
| Use Blueprints on Windows | [UE 5.9.0](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-UE5.9.0-Win64-TLS.zip) · [UE 5.3.2](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-UE5.3.2-Win64-TLS.zip) | Matching Win64 editor build. TLS included. |
| Build a C++ project with plain TCP | [Source code](https://github.com/ZhaoLT2237/OpenMQTT-UE5/archive/refs/tags/v0.2.0.zip) | UE C++ toolchain. Paho is included. |
| Build with TLS or work offline | [Source-Full](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-Source-Full.zip) | UE C++ toolchain. OpenSSL headers and static libraries for all three targets included. |
| Try the C++ example | [UE 5.9 Win64 project](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-CppExample-UE5.9-Win64.zip) | Build the project and follow `START_HERE.md`. |

The automatic GitHub source archives contain no precompiled plugin or OpenSSL binaries. Check release downloads against [SHA256SUMS.txt](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/SHA256SUMS.txt) using `Get-FileHash <archive> -Algorithm SHA256`.

## Install

1. Close the editor. Extract **one** plugin folder so the descriptor is at `YourProject/Plugins/OpenMQTT/OpenMQTT.uplugin`. Rename the GitHub source folder to `OpenMQTT` if necessary. Keep the precompiled package's `Binaries` and `Intermediate` folders. Avoid a second installation under Engine/Plugins.
2. **Precompiled:** reopen your project, enable **Edit → Plugins → OpenMQTT** and restart. If UE reports incompatible modules, check the engine build or rebuild from source.
3. **Source:** install the compiler and SDK required by your UE version (Visual Studio with Game development with C++ on Windows). Install TLS files first if needed. Regenerate project files, build the Development Editor target, then enable the plugin. For a Blueprint-only project without a compiler, choose a matching precompiled package.

To clone the source instead, run this from the folder containing your `.uproject`.

```shell
git clone --branch v0.2.0 --depth 1 https://github.com/ZhaoLT2237/OpenMQTT-UE5.git Plugins/OpenMQTT
```

### Optional TLS for a source checkout

From the plugin root, run the following command **before building**. Plain TCP needs no setup scripts. Skip this step for Source-Full or the precompiled packages.

```powershell
pwsh ./Scripts/DownloadOpenSSL.ps1 -Platform Win64
```

The script verifies the archive against its pinned SHA-256. It also accepts `Linux`, `LinuxArm64`, or a local ZIP via `-Archive`. For manual installation, extract the corresponding [OpenSSL pack](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/tag/v0.2.0) at the plugin root. Check [the expected layout](ThirdParty/OpenSSL/README.md). Rebuild after adding or removing dependencies.

## First message with Blueprints

You need a running MQTT broker and permission to subscribe and publish to `ue/demo`. For this local example, start a broker at `tcp://127.0.0.1:1883`. On another computer or device, use the broker's reachable address. Set a unique client ID for each running client, including multiple PIE windows.

1. Add **Open MQTT Client Component** to an Actor in the level. Set **Connect Options** (URL, client ID and credentials if required). Leave **Auto Connect** on.
2. In **On Connected**, call **Subscribe** with `ue/demo`. Connect the returned operation to **Wait for MQTT Operation**. On **Success**, call **Publish String** on the same topic with `Hello UE`. On **Failure**, break the Result and inspect Error, Code and Message.
3. Wire **On Message → MQTT Payload as String → Print String**. Press Play. You should see `Hello UE`. Use the Payload byte array directly for binary data.
4. Observe **On Error**, **On Connection Lost** and **On Disconnected**. Automatic reconnect replays acknowledged subscriptions. Use **Do Once** before Subscribe to avoid duplicate work on reconnect. Reset it before a new explicit Connect, which clears the subscription list.

For a connection shared across levels, use **Open MQTT Subsystem → Create Client** with a name. Reusing a name returns the existing client with its original settings. To capture the initial connection result, disable Auto Connect, bind events, then call Connect on the client.

## C++ quick start

Add `PrivateDependencyModuleNames.Add("OpenMQTTRuntime");` to your game module's `.Build.cs`. Use a public dependency if your public headers include plugin headers. The example below owns one client per Actor. Add the Actor to a level before pressing Play.

<details>
<summary>Complete Actor example · subscribe, publish, receive and disconnect</summary>

`MqttExample.h`

```cpp
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MqttExample.generated.h"

class UOpenMqttClient;

UCLASS()
class AMqttExample : public AActor
{
    GENERATED_BODY()

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UPROPERTY(Transient)
    TObjectPtr<UOpenMqttClient> Client;
};
```

`MqttExample.cpp`

```cpp
#include "MqttExample.h"
#include "OpenMQTTClient.h"

void AMqttExample::BeginPlay()
{
    Super::BeginPlay();
    Client = UOpenMqttClient::Create(this);
    Client->OnMessageNative.BindWeakLambda(this, [](const FOpenMqttMessage& Message)
    {
        UE_LOG(LogTemp, Log, TEXT("%s: %s"), *Message.Topic, *Message.PayloadAsString());
    });
    Client->OnErrorNative.AddWeakLambda(this, [](const FOpenMqttResult& Result)
    {
        UE_LOG(LogTemp, Warning, TEXT("MQTT (%d) %s"), Result.Code, *Result.Message);
    });

    FOpenMqttConnectOptions Options;
    Options.ClientId = FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(22);
    Client->Connect(Options)->OnCompletedNative.AddWeakLambda(this, [this](const FOpenMqttResult& Connected)
    {
        if (!Client || !Connected.bSuccess) return;
        Client->Subscribe(TEXT("ue/demo"))->OnCompletedNative.AddWeakLambda(this, [this](const FOpenMqttResult& Subscribed)
        {
            if (Client && Subscribed.bSuccess)
            {
                Client->PublishString(TEXT("ue/demo"), TEXT("Hello UE"));
            }
        });
    });
}

void AMqttExample::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Client)
    {
        Client->OnMessageNative.Unbind();
        Client->OnErrorNative.RemoveAll(this);
        Client->Disconnect();
        Client = nullptr;
    }
    Super::EndPlay(Reason);
}
```

</details>

Bind `OnCompletedNative` immediately after submitting a request. For a completed operation, read `IsComplete()` and `GetResult()`. The native message, state, connected and connection-lost delegates are single-cast. A second Bind replaces the first. Completion, error and disconnect delegates support multiple listeners.

## How it works

OpenMQTT compiles the asynchronous subset of [Eclipse Paho MQTT C 1.3.16](https://github.com/eclipse-paho/paho.mqtt.c/tree/v1.3.16) inside the runtime module. [Public interfaces](Source/OpenMQTTRuntime/Public) expose UE types. The [private implementation](Source/OpenMQTTRuntime/Private/OpenMQTTClientImpl.cpp) copies data on Paho worker threads into a multi-producer queue. A ticker delivers events on the game thread. Call the public API on that thread.

| Ownership | Use | Lifetime |
|---|---|---|
| Actor component | One device or screen | Connects at BeginPlay if enabled, disconnects at EndPlay |
| Game instance subsystem | One connection shared by multiple levels | Named clients live until Destroy Client or game instance shutdown |
| Client object | Custom C++ management | Hold a reflected strong reference and disconnect on teardown |

## TLS and operational limits

```cpp
FOpenMqttConnectOptions Options;
Options.Url = TEXT("ssl://broker.example.com:8883");
Options.Tls.bVerifyServer = true;
Options.Tls.TrustStore = TEXT("D:/certs/ca.pem");
```

- Use a lowercase secure scheme such as `ssl://` or `mqtts://` and the correct broker port. Enabling TLS with `tcp://` returns InvalidArgument. Keep certificate and host verification on. For mutual TLS, also set `Options.Tls.ClientCert` and `Options.Tls.ClientKey` to readable PEM files.
- Plain TCP exposes credentials and payloads to the network. Use it only in a trusted test environment. Supply secrets at runtime. Password masking does not protect serialized assets. Deploy PEM files separately, outside packed assets and source control.
- Win64 modular editor builds use bundled OpenSSL 3.5.10. Monolithic Win64 TLS games use UE's matching OpenSSL module to avoid duplicate static symbols. Test the packaged game against your broker. Libraries and trust behavior may differ.
- QoS 0 success means queued locally. Connect success does not guarantee that subscriptions have been acknowledged. Reconnect replay has no aggregate completion event. Subscribe/Unsubscribe update the local list on acknowledgement.
- Explicitly replacing a connection can block while the old handle is destroyed. Avoid calling Connect every frame. Each client processes up to 256 events per tick. The inbound queue has no hard limit. `MaxBufferedMessages` applies to Paho's outbound buffering. Monitor memory and latency at your target traffic rate.

## Building and testing

Run from a clean source folder. Adjust the engine path and choose a new output folder outside the plugin. UAT may clear the output directory.

```powershell
$UE = "C:\Program Files\Epic Games\UE_5.9"
& "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin `
    "-Plugin=$PWD\OpenMQTT.uplugin" "-Package=$PWD\..\Win64-UE59\OpenMQTT" `
    -TargetPlatforms=Win64 -Rocket
```

| Scope | Evidence |
|---|---|
| Win64 UE 5.3.2 and 5.9.0 | TCP and TLS plugin builds for Editor, Development and Shipping. 14 editor tests per TLS build. |
| UE 5.9 Win64 Development | A packaged test game completed TCP, TLS and mTLS loopbacks during compatibility testing. |
| UE 5.4–5.8, Linux x64 and Linux ARM64 | Source targets only for this release. No current runtime validation. Use the cross-toolchain matching your engine. |

Run `Automation RunTests OpenMQTT.API` from the editor console for the standalone test. The 13 integration cases use a local test broker and test PKI that are not distributed. They cover publish QoS, binary and 1 MiB messages, reconnect, TLS/mTLS and certificate failures. They do not establish performance limits or verify every broker feature.

Maintainers can run `python Scripts/SyncPaho.py --check` to verify the pinned source files. See [Paho changes](ThirdParty/Paho/patches/README.md) and [OpenSSL builds](ThirdParty/OpenSSL/README.md).

## Licenses

OpenMQTT code is [MIT](LICENSE). Paho is redistributed under the [Eclipse Distribution License 1.0 (BSD-3-Clause)](ThirdParty/Paho/edl-v10). Bundled OpenSSL 3 uses [Apache 2.0](ThirdParty/OpenSSL/LICENSE.txt). Retain relevant notices in downstream distributions and review your engine's third-party licenses. See [NOTICE](NOTICE).
