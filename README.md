# OpenMQTT

Unreal Engine 5 的开源 MQTT 客户端插件，基于 [Eclipse Paho MQTT C](https://github.com/eclipse-paho/paho.mqtt.c)。

- **异步优先**：所有网络操作返回 `UOpenMqttOperation`，任何接口都不会阻塞游戏线程。
- **蓝图友好**：连接、订阅、发布、收消息、错误全部可在纯蓝图完成，且默认参数合理。
- **二进制安全**：payload 使用 `TArray<uint8>`，不经过 `FString`。
- **线程安全**：Paho 回调只把事件塞进无锁队列，统一在游戏线程消费。
- **开源合规**：Paho 原始版权头完整保留，插件本体 MIT。

> 状态：**v0.1 骨架**。
> 已验证：
> - **UE 5.3.2 / Win64 编译通过（0 error / 0 warning）**
> - **13 个集成用例全部通过**：QoS0/1/2、二进制 payload、1 MB 大包、断线重连、TLS、错误 CA、主机名不匹配、证书过期、证书链不完整、mTLS、mTLS 缺证书
> - **三平台交叉编译通过**：Win64、Linux x64、LinuxArm64（clang 16.0.6 + lld，含带 TLS 的 `SSLSocket.c`）
> - **Linux x64 运行时验证通过**：银河麒麟 V10 SP1（glibc 2.31）上 13/13 用例通过
> 尚未验证：UE 5.9；LinuxArm64 运行时。

## 文档

- [Docs/Decisions.md](Docs/Decisions.md)：技术决策记录（TLS 策略、平台、版本、OpenSSL 布局）
- [Docs/HANDOVER.md](Docs/HANDOVER.md)：**完整交接文档**（环境、架构、构建、测试、全部踩坑与修复、UE 5.9 指引）

## 支持范围

| 项 | 范围 |
|---|---|
| 引擎 | UE 5.3.2（主）、UE 5.9（跟进，当前为 Preview） |
| 平台 | Win64、Linux、LinuxArm64 |
| 协议 | MQTT 3.1 / 3.1.1 / 5.0 |
| TLS | 可选（自带 OpenSSL 3.x） |

## 安装

### 1. 拉取 Paho 源码

第三方源码不入库，需要先同步一次（需要能访问 GitHub）：

```powershell
pwsh ./Scripts/SyncPaho.ps1
# 需要 TLS 时：
pwsh ./Scripts/SyncPaho.ps1 -WithTls
```

### 2. 放进工程

```
YourProject/
└─ Plugins/
   └─ OpenMQTT/          ← 整个仓库目录
```

重新生成工程文件并编译。首次编译约 20–40 秒（Paho 约 26 个 C 文件）。

## 构建

插件自带 `Source`，把它放进工程的 `Plugins/` 后直接编译即可。也可以单独验证插件本身：

```powershell
& "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin `
    -Plugin="<repo>\OpenMQTT\OpenMQTT.uplugin" `
    -Package="<out>\OpenMQTT" `
    -TargetPlatforms=Win64 -Rocket
```

## 快速开始（C++）

```cpp
#include "OpenMQTTSubsystem.h"
#include "OpenMQTTClient.h"

void AMyActor::BeginPlay()
{
    Super::BeginPlay();

    UOpenMqttSubsystem* Mqtt = GetGameInstance()->GetSubsystem<UOpenMqttSubsystem>();

    FOpenMqttConnectOptions Options;
    Options.Url = TEXT("tcp://127.0.0.1:1883");
    Options.ClientId = TEXT("ue-client-01");
    Options.Username = TEXT("user");
    Options.Password = TEXT("secret");

    UOpenMqttClient* Client = Mqtt->CreateClient(TEXT("Main"), Options, /*bAutoConnect*/ true);

    Client->OnMessage.AddDynamic(this, &AMyActor::HandleMessage);
    Client->OnStateChanged.AddDynamic(this, &AMyActor::HandleState);
}

void AMyActor::HandleMessage(const FOpenMqttMessage& Message)
{
    UE_LOG(LogTemp, Log, TEXT("%s: %s"), *Message.Topic, *Message.PayloadAsString());
}
```

## 快速开始（蓝图）

1. `Get Game Instance` → `Get OpenMQTT Subsystem`
2. `Create Client`（Name = `Main`，Options 里填 URL/账号，`Auto Connect` 勾选）
3. 从返回的 Client 拖出 `On Message` 事件
4. 连上后调用 `Subscribe` / `PublishString`

## 测试

集成测试自带一个零依赖的 Python 最小 Broker（不是通用 Broker，只实现测试所需子集）。
运行脚本会自动拉起两个 Broker：`18830` 正常、`18831` with `--drop-once`（用于重连用例）。

```powershell
pwsh Tests/run_integration_test.ps1 -Project <工程>\<工程>.uproject
```

通过时每个用例打印 `OPENMQTT_INTEGRATION_TEST_PASS[<用例名>]`；失败时打印
`OPENMQTT_INTEGRATION_TEST_FAIL[<用例名>]: <原因>`，脚本同时给出 UE 自动化错误行。

| 用例 | 验证点 |
|---|---|
| `OpenMQTT.Integration.QoS0` | 发布即完成、回环收到 |
| `OpenMQTT.Integration.QoS1` | PUBACK |
| `OpenMQTT.Integration.QoS2` | PUBREC / PUBREL / PUBCOMP |
| `OpenMQTT.Integration.BinaryPayload` | 含 `0x00`/`0xFF` 的二进制不截断 |
| `OpenMQTT.Integration.LargePayload` | 1 MB 报文往返 |
| `OpenMQTT.Integration.AutoReconnect` | 断线 → 自动重连 → 重订阅 → 恢复收发 |
| `OpenMQTT.Integration.Tls` | `ssl://` 握手 + 证书链/主机名校验 + 完整收发 |
| `OpenMQTT.Integration.TlsWrongCa` | 信任了错误的 CA → 握手失败，错误归类为 `Tls` |
| `OpenMQTT.Integration.TlsHostnameMismatch` | 证书 SAN 不含 `127.0.0.1` → 校验失败 |
| `OpenMQTT.Integration.TlsMutualAuth` | 客户端证书 + 私钥，Broker 强制校验 → 成功 |
| `OpenMQTT.Integration.TlsMutualAuthMissing` | Broker 要求客户端证书但客户端没提供 → 失败 |
| `OpenMQTT.Integration.TlsExpiredCert` | 证书已过期（2020 年有效期）→ 校验失败 |
| `OpenMQTT.Integration.TlsIncompleteChain` | 服务端只发叶子证书、不发中间 CA → 链不完整，校验失败 |

## Linux 交叉编译

安装 UE 5.3 对应的工具链 `v22_clang-16.0.6-centos7`（默认装到 `C:\UnrealToolchains`），然后：

```powershell
$env:LINUX_MULTIARCH_ROOT = "C:\UnrealToolchains\v22_clang-16.0.6-centos7"
& "<Engine>\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin `
    -Plugin="<repo>\OpenMQTT\OpenMQTT.uplugin" `
    -Package="<out>\OpenMQTT_Linux" `
    -TargetPlatforms=Linux -Rocket
```

`-TargetPlatforms=Linux+LinuxArm64` 一次编两个架构。

> **Linux 上必须用 `-fvisibility=hidden` 构建 OpenSSL**：引擎自己也加载 OpenSSL（1.1.1），
> 如果静态链接的 3.5 导出了 `SSL_*`/`X509_*` 全局符号，动态链接器会把调用解析到引擎那份上，
> 结构体布局不同会直接段错误。`Scripts/BuildOpenSSLLinux.ps1` 已内置该参数。

### 在 Linux 上跑测试

```bash
./Tests/run_linux_tests.sh /path/to/UnrealEngine /path/to/Project.uproject
```

脚本会拉起 7 个测试 Broker（普通 / drop-once / TLS / 错误主机名 / mTLS / 过期 / 不完整链），
用 `xvfb-run` 启动无头编辑器跑 13 个用例，并汇总 PASS/FAIL。

> Paho 上游有两处会让 clang 报 `-Wmisleading-indentation`（Linux 用 `-Werror`）。
> `Scripts/SyncPaho.*` 会在同步后自动补一个 `#pragma clang diagnostic ignored`，
> 详见 [ThirdParty/Paho/patches/README.md](ThirdParty/Paho/patches/README.md)。

## TLS

插件**自带 OpenSSL**，不复用引擎自带的版本（UE 5.3 与 5.9 的 OpenSSL 版本不同，复用会把插件绑死在某个引擎版本上）。

```powershell
pwsh ./Scripts/BuildOpenSSL.ps1          # Win64，默认 3.5.10 LTS，静态、无 asm
pwsh ./Scripts/BuildOpenSSLLinux.ps1     # Linux x64 + LinuxArm64（需要 UE Linux 工具链）
```

脚本会产出按平台拆分的头文件与库（OpenSSL 的 `configuration.h` 是平台生成的，不能混用）：

```
ThirdParty/OpenSSL/
├─ include/{Win64,Linux,LinuxArm64}/openssl/*.h
├─ lib/Win64/libssl.lib, libcrypto.lib
├─ lib/Linux/libssl.a, libcrypto.a
├─ lib/LinuxArm64/libssl.a, libcrypto.a
├─ bin/openssl.exe
└─ VERSION
```

`OpenMQTTRuntime.Build.cs` 检测到该目录后自动定义 `OPENSSL` 与 `OPENMQTT_WITH_TLS=1`，
并把 Paho 的 `SSLSocket.c` 纳入编译。没有该目录时是纯 TCP 构建，不链接 OpenSSL。

配置方式：

```cpp
FOpenMqttConnectOptions Options;
Options.Url = TEXT("ssl://broker.example.com:8883");
Options.Tls.bEnabled = true;          // ssl:// 也会自动开启
Options.Tls.TrustStore = TEXT("D:/certs/ca.pem");
Options.Tls.bVerifyServer = true;     // 生产环境不要关
Options.Tls.ClientCert = TEXT("D:/certs/client.crt");   // mTLS（可选）
Options.Tls.ClientKey  = TEXT("D:/certs/client.key");
```

TLS 失败时 `FOpenMqttResult::Error` 为 `EOpenMqttError::Tls`，`Message` 里带 OpenSSL 的原始原因
（例如 `certificate verify failed`）。实现上通过 `MQTTAsync_SSLOptions::ssl_error_cb` 捕获
OpenSSL 错误队列；对于 TLS 1.3 下"服务端在握手后拒绝客户端证书"这类只报通用连接失败的情况，
会按 URL scheme 兜底归类为 `Tls`。

测试用 PKI 由 `Tests/gen_certs.ps1` 生成（CA1、不受信的 CA2、服务端 / 错误主机名 / 客户端证书），
`Tests/run_integration_test.ps1` 会自动调用它。

## 线程模型

```
Paho send/receive 线程
        │  回调里只做：拷贝 payload → 入无锁队列
        ▼
TQueue<FEvent, Mpsc>
        │
        ▼
游戏线程 + FTSTicker：每帧最多 256 条，再广播委托
```

- 回调里**绝不**调用 Paho API（Paho 回调持有全局锁，重入会死锁）。
- 委托只在游戏线程触发，蓝图侧无需关心线程。
- 队列满时不丢弃、不阻塞；显式上限由 `MaxBufferedMessages` 控制（Paho 侧）。

## 目录结构

```
OpenMQTT/
├─ Source/
│  └─ OpenMQTTRuntime/       # 插件主体 + Paho C 源码（同步生成，不提交）
│     ├─ Public/             # 公开 API（不含任何 Paho 类型）
│     └─ Private/            # 实现、事件泵、Paho 桥接、paho/ 源码树
├─ ThirdParty/Paho/          # LICENSE / VERSION
├─ Scripts/SyncPaho.ps1
└─ Docs/Decisions.md
```

## 与 DTMqtt 的关系

**不要在同一工程里同时启用 DTMqtt 和 OpenMQTT**：两者都静态链接了 Paho，单体（Shipping）打包时会出现 `LNK2005` 重复符号。

## 许可证

- 插件本体：MIT（见 `LICENSE`）
- 第三方 Paho：EPL-2.0 / EDL-1.0 双许可（见 `ThirdParty/Paho/LICENSE` 与 `NOTICE`）

## 路线图

| 版本 | 内容 |
|---|---|
| v0.1 | 骨架 + 连接/订阅/发布/收消息 + 自动重连 |
| v0.3 | 投递确认、超时策略、统计、编辑器测试面板 |
| v0.5 | TLS（Win64 + Linux） |
| v0.9 | TLS（LinuxArm64）、压力测试、5.9 适配 |
| v1.0 | 文档、示例工程、CI 矩阵 |
