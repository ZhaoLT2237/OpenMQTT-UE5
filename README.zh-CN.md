# OpenMQTT · 虚幻引擎 5 MQTT 客户端

[English](README.md) · **简体中文** · [下载 v0.2.0](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/tag/v0.2.0) · [更新记录](CHANGELOG.md)

在蓝图或 C++ 中连接 MQTT 服务器（Broker）、订阅主题、收发文本或二进制消息。支持 MQTT 3.1 和 3.1.1、QoS 0/1/2、保留消息、遗嘱、自动重连以及可选的 TLS 和双向 TLS。插件处于 Beta 阶段，**暂不支持 MQTT 5.0**。

## 先选下载包

| 使用场景 | 下载 | 需要准备 |
|---|---|---|
| Windows 蓝图项目 | [UE 5.9.0](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-UE5.9.0-Win64-TLS.zip) · [UE 5.3.2](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-UE5.3.2-Win64-TLS.zip) | 与预编译包匹配的 Win64 编辑器。已含 TLS。 |
| C++ 项目，普通 TCP | [源码 ZIP](https://github.com/ZhaoLT2237/OpenMQTT-UE5/archive/refs/tags/v0.2.0.zip) | UE C++ 编译环境。已含 Paho。 |
| C++ 项目，需要 TLS 或离线编译 | [完整源码包 Source-Full](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-Source-Full.zip) | UE C++ 编译环境。已含三个目标平台的 OpenSSL 头文件和静态库。 |
| 想先看一个完整例子 | [UE 5.9 Win64 C++ 示例工程](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/OpenMQTT-v0.2.0-CppExample-UE5.9-Win64.zip) | 按工程中的 `START_HERE.md` 编译并放置示例 Actor。 |

GitHub 自动生成的 Source code 包不含预编译插件和 OpenSSL 二进制文件。可执行 `Get-FileHash <压缩包路径> -Algorithm SHA256`，与 [SHA256SUMS.txt](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/SHA256SUMS.txt) 中的对应值核对。

## 安装

1. 关闭编辑器。把解压出的插件目录放到项目中，最终路径应为 `你的项目/Plugins/OpenMQTT/OpenMQTT.uplugin`。如果从 GitHub 下载源代码，可将带版本号的目录改名为 `OpenMQTT`。只保留一份插件，避免在引擎和项目中重复安装。
2. **预编译包**。保留包内的 `Binaries`、`Intermediate` 目录。打开项目，进入「编辑 → 插件」，搜索 OpenMQTT，启用并重启。若提示模块版本不匹配，核对引擎版本和构建号，或改用源码重新编译。
3. **源码包**。安装与 UE 版本匹配的编译器和 SDK。Windows 可在 Visual Studio 中安装「使用 C++ 的游戏开发」工作负载。需要 TLS 时先安装依赖，再生成项目文件、编译 Development Editor 目标并启用插件。没有编译工具链的纯蓝图项目优先选预编译包。

也可以在包含 `.uproject` 的项目根目录执行以下命令下载源码。

```shell
git clone --branch v0.2.0 --depth 1 https://github.com/ZhaoLT2237/OpenMQTT-UE5.git Plugins/OpenMQTT
```

### 源码用户如何开启 TLS

普通 TCP 无需准备第三方依赖，也无需运行脚本。使用预编译包或 Source-Full 可以跳过这一步。使用 Git 源码时，在插件根目录执行以下命令，再编译插件。

```powershell
pwsh ./Scripts/DownloadOpenSSL.ps1 -Platform Win64
```

脚本会核对预设的 SHA-256。也可选择 `Linux`、`LinuxArm64`，或通过 `-Archive` 指定本地下载的 ZIP。手动安装请把对应的 [OpenSSL 平台包](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/tag/v0.2.0) 解压到插件根目录，检查[目录结构](ThirdParty/OpenSSL/README.md)。增加或移除依赖后要重新编译。

## 蓝图第一次收发

先准备一台正在运行的 Broker，确认账号可以发布和订阅 `ue/demo`。下面假定服务器位于本机 `tcp://127.0.0.1:1883`。如果游戏运行在另一台机器，请改成该机器能访问的服务器地址。每个同时在线的客户端都要使用不同的 Client ID，包括多个 PIE 窗口。

1. 给关卡中的 Actor 添加 **Open MQTT Client Component**。在 **Connect Options** 中填写 URL、Client ID 和必要的登录信息，勾选 **Auto Connect**。
2. 在组件事件 **On Connected** 中调用 **Subscribe**，主题填 `ue/demo`。把返回值接到 **Wait for MQTT Operation**。在 **Success** 分支调用 **Publish String**，主题仍为 `ue/demo`，正文为 `Hello UE`。在 **Failure** 分支拆开 Result，查看 Error、Code、Message。
3. 连接 **On Message → MQTT Payload as String → Print String**。运行后应看到 `Hello UE`。二进制消息请直接读取 Payload 字节数组。
4. 通过 **On Error**、**On Connection Lost**、**On Disconnected** 观察错误和断开状态。自动重连会重放已确认订阅，可在 Subscribe 前接 **Do Once** 避免重复操作。主动重新 Connect 会清空订阅，此时需重置 Do Once。

跨关卡共享连接可使用 **Open MQTT Subsystem → Create Client**。同名客户端会复用原有配置。要取得首次连接结果，可以先关闭 Auto Connect，绑定事件后再调用客户端的 Connect。

## C++ 快速开始

在业务模块的 `.Build.cs` 中加入 `PrivateDependencyModuleNames.Add("OpenMQTTRuntime");`。如果公开头文件直接包含插件头，请将依赖放入 `PublicDependencyModuleNames`。下例中每个 Actor 持有一个客户端，编译后将它放入关卡再运行。

<details>
<summary>展开完整 Actor 示例，查看订阅、发布、接收和退出清理</summary>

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

发起请求后立即绑定 `OnCompletedNative`，已完成的请求可用 `IsComplete()` 和 `GetResult()` 查询。原生消息、状态、连接成功和连接丢失委托是单播，重复 Bind 会覆盖原回调。操作完成、错误和断开事件支持多播。

## 实现方式

插件将 [Eclipse Paho MQTT C 1.3.16](https://github.com/eclipse-paho/paho.mqtt.c/tree/v1.3.16) 的异步客户端源码直接编译进运行时模块。[公开接口](Source/OpenMQTTRuntime/Public) 使用 UE 类型。[内部实现](Source/OpenMQTTRuntime/Private/OpenMQTTClientImpl.cpp) 在 Paho 工作线程复制消息并写入多生产者队列，由 Ticker 在游戏线程派发事件。公开方法也应从游戏线程调用。

| 使用入口 | 适用场景 | 生命周期 |
|---|---|---|
| Actor 组件 | 单个设备或显示屏 | 按设置在 BeginPlay 自动连接，EndPlay 断开 |
| GameInstance 子系统 | 多关卡共享连接 | 具名客户端由 Destroy Client 或游戏实例关闭时释放 |
| 客户端对象 | 自行编写 C++ 管理逻辑 | 用 UPROPERTY 等方式保持强引用，退出时断开 |

## TLS 配置和使用风险

```cpp
FOpenMqttConnectOptions Options;
Options.Url = TEXT("ssl://broker.example.com:8883");
Options.Tls.bVerifyServer = true;
Options.Tls.TrustStore = TEXT("D:/certs/ca.pem");
```

- 使用小写的 `ssl://` 或 `mqtts://` 等安全地址和对应端口。勾选 TLS 后仍传入 `tcp://` 会返回 InvalidArgument。保持证书和主机名校验开启。双向 TLS 还需将 `Options.Tls.ClientCert` 与 `Options.Tls.ClientKey` 设为运行机器能读取的 PEM 文件路径。
- 普通 TCP 会明文传输账号和消息，建议仅用于可信测试环境。密码框遮罩无法保护序列化到资产中的秘密。凭据请在运行时提供，证书与私钥应按部署环境单独配置，避免提交到源码仓库或封入游戏资源。
- Win64 模块化编辑器使用插件自带的 OpenSSL 3.5.10。Win64 单体游戏开启 TLS 时使用引擎的 OpenSSL 模块，避免重复链接。两者的版本及信任链行为可能不同，应在实际打包游戏中再次验证。
- QoS 0 成功只表示进入本地发送队列。连接成功不代表订阅已确认。自动重订阅暂时没有汇总完成事件。手动订阅、取消订阅经确认后才更新本地列表。
- 主动替换连接可能等待旧句柄销毁，请勿逐帧 Connect。每个客户端每帧最多处理 256 个事件，接收队列尚无硬上限。`MaxBufferedMessages` 是 Paho 发送侧参数。高频数据项目要监控内存和回调延迟。

## 构建与验证

在干净的插件源码目录执行，按安装位置调整引擎路径。选择插件目录外的新输出目录，UAT 可能清空目标目录。

```powershell
$UE = "C:\Program Files\Epic Games\UE_5.9"
& "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin `
    "-Plugin=$PWD\OpenMQTT.uplugin" "-Package=$PWD\..\Win64-UE59\OpenMQTT" `
    -TargetPlatforms=Win64 -Rocket
```

| 范围 | 验证情况 |
|---|---|
| Win64 UE 5.3.2、5.9.0 | 纯 TCP 与 TLS 插件均通过 Editor、Development、Shipping 构建。两版 TLS 编辑器各通过 14 项测试。 |
| UE 5.9 Win64 Development | 在适配测试中，打包游戏完成 TCP、TLS 和双向 TLS 回环。 |
| UE 5.4–5.8、Linux x64、Linux ARM64 | 当前版本未做运行验证。Linux 需按引擎版本选择交叉工具链。 |

编辑器控制台执行 `Automation RunTests OpenMQTT.API` 可运行独立测试。另有 13 项集成用例依赖未分发的本地测试 Broker 和测试证书，覆盖发布 QoS、二进制与 1 MiB 消息、断线重连、TLS、双向 TLS 以及证书异常。这些测试不能代表实际吞吐能力或所有 Broker 行为。

维护者可以用 `python Scripts/SyncPaho.py --check` 核对固定版本的源码。详见 [Paho 补丁说明](ThirdParty/Paho/patches/README.md) 和 [OpenSSL 构建说明](ThirdParty/OpenSSL/README.md)。

## 许可证

插件自研代码采用 [MIT](LICENSE)。Paho 按 [EDL-1.0（BSD-3-Clause）](ThirdParty/Paho/edl-v10) 选项分发。随包提供的 OpenSSL 3 使用 [Apache 2.0](ThirdParty/OpenSSL/LICENSE.txt)。分发下游应用时请附上相应许可声明，并核对引擎所用第三方库的许可。详见 [NOTICE](NOTICE)。
