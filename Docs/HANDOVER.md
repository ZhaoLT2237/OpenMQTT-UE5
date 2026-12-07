# OpenMQTT 项目交接文档

> 最后更新：2026-12-04
> 代码位置：`E:\WorkSpace\MqttClient\OpenMQTT`
> 本文档覆盖：项目来源、架构、构建、测试、踩坑与修复、验证证据、UE 5.9 适配指引。

---

## 目录

1. [项目背景](#1-项目背景)
2. [最终交付物](#2-最终交付物)
3. [环境清单](#3-环境清单)
4. [关键决策记录](#4-关键决策记录)
5. [仓库结构与代码地图](#5-仓库结构与代码地图)
6. [架构设计](#6-架构设计)
7. [构建系统详解](#7-构建系统详解)
8. [测试体系](#8-测试体系)
9. [缺陷与修复记录](#9-缺陷与修复记录)
10. [验证矩阵与证据](#10-验证矩阵与证据)
11. [已知限制与未完成项](#11-已知限制与未完成项)
12. [UE 5.9 适配指引](#12-ue-59-适配指引)
13. [常用命令速查](#13-常用命令速查)
14. [故障排查 FAQ](#14-故障排查-faq)
15. [安全与合规](#15-安全与合规)
16. [附录](#16-附录)

---

## 1. 项目背景

### 1.1 起点：DTMqtt 插件分析

本项目最初的任务是分析 `E:\WorkSpace\MqttClient\Source\DTMqtt`（一个 UE5.3 的 MQTT 插件）。分析结论：

- 该插件底层内嵌 **Eclipse Paho MQTT C（约 1.3.13）** 与 **Paho C++（1.2.0）**，自研代码仅约 460 行。
- 所有 Paho 文件的原始版权头被替换为 `Copyright 2023 Dexter.Wan`，存在许可证合规风险。
- 存在若干实质缺陷：`start_consuming()` 创建的无界队列无人消费（内存泄漏）、蓝图参数默认 0 导致连接超时、回调捕获裸 `this`、无 TLS、无自动重连等。
- 完整分析见 `E:\WorkSpace\MqttClient\DTMqtt_Code_Analysis.md`。

### 1.2 新插件目标

在此基础上重写一套开源、跨版本、可长期维护的插件，命名 **OpenMQTT**。

已确认范围：

| 项 | 决定 |
|---|---|
| 覆盖平台 | Win64、Linux x64、LinuxArm64 |
| 引擎版本 | UE 5.3.2（主）、UE 5.9（后续） |
| 分发 | 先 GitHub 源码分发，后续考虑 Fab |
| 移动端 | 不做 |
| TLS | 自带 OpenSSL，v1.0 三平台可用 |

---

## 2. 最终交付物

### 2.1 代码

| 部分 | 文件数 | 行数 | 说明 |
|---|---|---|---|
| 插件运行时（含测试代码） | 21 | 2,965 | `Source/OpenMQTTRuntime`，不含 Paho |
| Paho C（vendored） | 63 | 27,822 | `Private/paho/`，由同步脚本生成，不入 git |
| 脚本 | 4 | 531 | 同步 Paho、构建 OpenSSL |
| 测试工具 | 4 | 676 | Broker、证书生成、Win/Linux Runner |

### 2.2 构建产物

| 产物 | 路径 | 大小 |
|---|---|---|
| **最终可分发包（Win64 + 三平台 OpenSSL）** | `E:\WorkSpace\MqttClient\_build\OpenMQTT_final` | 125.2 MB（已剔除 Intermediate） |
| Win64 编辑器 DLL | `<final>\Binaries\Win64\UnrealEditor-OpenMQTTRuntime.dll` | ~5 MB（静态链接 OpenSSL） |
| Linux 模块 | 麒麟 `TestProject5_3_2/Binaries/Linux/libUnrealEditor-OpenMQTTRuntime.so` | 构建成功 |
| LinuxArm64 模块 | 交叉编译验证（无运行时机器） | — |

> 包内 `ThirdParty/OpenSSL` 是三平台完整的 include + lib（约 89 MB）。只做 Win64 发行时，
> 可删除 `lib/{Linux,LinuxArm64}` 与 `include/{Linux,LinuxArm64}`，包体积可降到约 60 MB。
>
> **打包注意**：`BuildPlugin` 默认不复制 `ThirdParty/`，必须靠 `Config/FilterPlugin.ini`
> 里的 `/ThirdParty/...`（见 9.17），否则打出来的包 TLS 会静默失效。

### 2.3 测试

13 个集成用例，Win64 与 Linux x64（银河麒麟）均全部通过，见第 8、10 节。

---

## 3. 环境清单

### 3.1 Windows 开发机

| 项 | 值 |
|---|---|
| 工作区 | `E:\WorkSpace\MqttClient` |
| 操作系统 | Windows 10/11 x64 |
| CPU/内存 | 24 物理核 / 32 线程，约 13 GB 可用 |
| 直连网卡（到麒麟） | `192.168.13.165` |

### 3.2 Unreal Engine

| 项 | 值 |
|---|---|
| 版本 | UE 5.3.2（Changelist 29314046） |
| 安装路径 | `C:\Users\<you>\Epic Games\UE_5.3` |
| UAT | `<Engine>\Engine\Build\BatchFiles\RunUAT.bat` |
| UBT | `<Engine>\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe` |
| 注意 | **Windows 安装版不含 Linux 编辑器**（`Engine/Binaries/Linux` 无 `UnrealEditor`），只能交叉编译游戏包，不能跑 Linux 编辑器自动化 |

### 3.3 Linux 交叉工具链

| 项 | 值 |
|---|---|
| 版本 | `v22_clang-16.0.6-centos7` |
| 路径 | `C:\UnrealToolchains\v22_clang-16.0.6-centos7` |
| 架构 | `x86_64-unknown-linux-gnu`、`aarch64-unknown-linux-gnueabi` |
| 环境变量 | **必须手动设置** `$env:LINUX_MULTIARCH_ROOT = "C:\UnrealToolchains\v22_clang-16.0.6-centos7"`（安装器不会自动设置） |

### 3.4 辅助构建工具（均在插件 `.cache/` 下，已 gitignore）

| 工具 | 路径 | 用途 |
|---|---|---|
| Strawberry Perl（便携版） | `.cache\strawberry\perl\perl\bin\perl.exe` | OpenSSL Win64 构建 |
| gmake | `.cache\strawberry\perl\c\bin\gmake.exe` | OpenSSL Linux 交叉构建 |
| busybox-w32 | `.cache\busybox\busybox.exe` + `.cache\busybox\bin\*.exe` | 替代 MSYS `sh`（沙箱下 MSYS 创建内核对象被拒） |
| PERL5LIB 补充 | `.cache\perl5lib`（ExtUtils/Pod/Getopt/Text/Locale/Params） | 补 Git 自带 cygwin Perl 缺失的模块 |
| plink | `E:\WorkSpace\MqttClient\_tools\plink.exe` | SSH 备用工具（最终未使用） |

### 3.5 麒麟测试机

| 项 | 值 |
|---|---|
| 系统 | 银河麒麟桌面操作系统 V10 SP1（2503），x86_64 |
| 内核 | 5.15.0-80-generic |
| glibc | 2.31 |
| Python | 3.8.10 |
| 硬件 | 32 线程 / 15 GB 内存 / 442 GB 可用 |
| IP | <kylin-ip>（直连，`enp5s0`） |
| 用户名 | `<user>` |
| 密码 | 不写入仓库；请向项目负责人线下获取 |
| UE 引擎 | `/home/<user>/UnrealEngine`，UE 5.3.2 源码编译版，`Engine/Binaries/Linux/UnrealEditor-Cmd` 存在 |
| 测试包 | `/home/<user>/openmqtt-test`（72 MB，可删） |
| 可用工具 | `xvfb-run`、`python3`、mono、dotnet 6.0.302 |

### 3.6 网络

- 代理：`127.0.0.1:7897`（Clash 类，时开时关）。GitHub 直连常失败；**走代理的 Python 下载最可靠**。
- Windows 自带 `ssh.exe` / `scp.exe`（OpenSSH 9.5p2）。
- 本机 `ssh` 非交互传密码方案：`SSH_ASKPASS` + `SSH_ASKPASS_REQUIRE=force`（见 13.3）。

---

## 4. 关键决策记录

完整版见 `Docs/Decisions.md`，摘要：

| 编号 | 决策 | 理由 |
|---|---|---|
| D1 | **TLS 放 v1.0，自带 OpenSSL 3.5.10 LTS** | 数字孪生项目基本都要接云端 Broker；平台只剩 3 个桌面/服务器；复用引擎 OpenSSL 会绑定引擎版本 |
| D2 | 平台 Win64 / Linux / LinuxArm64 | 砍掉移动端，降低维护成本 |
| D3 | UE 5.3.2 为主，5.9 跟进 | 只用稳定 API，版本差异收敛到 `OpenMQTTCompat.h` |
| D4 | 单模块 `OpenMQTTRuntime` | Paho 不能做独立模块（C 符号不导出，见 9.2） |
| D5 | 先 GitHub 源码分发 | 每个引擎版本现场编译，避免二进制矩阵 |
| D6 | 不做兼容层、不内置 Broker、不做移动端 | 控制范围 |
| D7 | **MQTT 5.0 暂不支持**，显式报错 | Paho 的 v5 发布/订阅需要 `onSuccess5/onFailure5`，当前未接 |

---

## 5. 仓库结构与代码地图

```
OpenMQTT/
├─ OpenMQTT.uplugin
├─ README.md
├─ LICENSE                      (MIT)
├─ NOTICE                       (Paho EPL/EDL 声明)
├─ .gitignore
├─ Config/FilterPlugin.ini
├─ Docs/
│  ├─ Decisions.md
│  └─ HANDOVER.md               (本文档)
├─ Scripts/
│  ├─ SyncPaho.py               下载并铺 Paho 源码（推荐）
│  ├─ SyncPaho.ps1              同上，PowerShell 版
│  ├─ BuildOpenSSL.ps1          Win64 OpenSSL 静态构建
│  └─ BuildOpenSSLLinux.ps1     Linux x64/ARM64 交叉构建
├─ Tests/
│  ├─ mini_broker.py            最小 MQTT Broker（含 TLS/mTLS/drop-once）
│  ├─ gen_certs.ps1             测试 PKI
│  ├─ run_integration_test.ps1  Windows 无头编辑器 Runner
│  ├─ run_linux_tests.sh        Linux 无头编辑器 Runner
│  └─ certs/                    生成的证书（gitignore）
├─ ThirdParty/OpenSSL/          自建 OpenSSL（gitignore，89.4 MB）
│  ├─ include/{Win64,Linux,LinuxArm64}/openssl/*.h
│  ├─ lib/{Win64,Linux,LinuxArm64}/
│  ├─ bin/openssl.exe
│  └─ VERSION
└─ Source/OpenMQTTRuntime/
   ├─ OpenMQTTRuntime.Build.cs
   ├─ Public/
   │  ├─ OpenMQTTTypes.h         枚举、结构体、委托
   │  ├─ OpenMQTTOperation.h     异步操作对象
   │  ├─ OpenMQTTClient.h        客户端 API
   │  ├─ OpenMQTTSubsystem.h     GameInstance 子系统
   │  └─ OpenMQTTClientComponent.h  Actor 组件
   └─ Private/
      ├─ OpenMQTTClientImpl.h/.cpp    Paho 桥接 + 事件泵 + 生命周期
      ├─ OpenMQTTClient.cpp
      ├─ OpenMQTTOperation.cpp
      ├─ OpenMQTTSubsystem.cpp
      ├─ OpenMQTTClientComponent.cpp
      ├─ OpenMQTTTypes.cpp
      ├─ OpenMQTTLog.h/.cpp
      ├─ OpenMQTTCompat.h
      ├─ OpenMQTTSelfTest.h/.cpp      无头自检钩子（打包游戏用）
      ├─ OpenMQTTRuntimeModule.cpp
      ├─ Tests/OpenMQTTIntegrationTests.h/.cpp
      └─ paho/                        同步生成，不入 git
```

### 5.1 自研文件职责

| 文件 | 行数 | 职责 |
|---|---|---|
| `OpenMQTTTypes.h` | 231 | QoS/状态/错误枚举、消息/连接/遗嘱/TLS 选项、动态委托 |
| `OpenMQTTClient.h` | 111 | 蓝图 API、事件、C++ 原生委托 |
| `OpenMQTTClientImpl.h/.cpp` | 140 + 759 | Paho 句柄、事件队列、Ticker、回调、TLS 错误捕获 |
| `OpenMQTTClient.cpp` | 213 | UObject 生命周期、操作映射、委托绑定 |
| `OpenMQTTOperation.h/.cpp` | 43 + 31 | 异步操作、GC root、完成广播 |
| `OpenMQTTSubsystem.h/.cpp` | 50 + 98 | 命名客户端池、GameInstance 生命周期 |
| `OpenMQTTClientComponent.h/.cpp` | 86 + 100 | Actor 级封装，BeginPlay/EndPlay 自动连接 |
| `OpenMQTTSelfTest.h/.cpp` | 30 + 267 | 打包游戏内的无头自检（环境变量触发） |
| `OpenMQTTRuntime.Build.cs` | 105 | 模块配置、Paho 编译、TLS 开关 |

---

## 6. 架构设计

### 6.1 分层

```
Blueprint / C++ Gameplay
        │
        ▼
UOpenMqttClient (UObject, GC 边界)
        │  TSharedPtr<FOpenMqttClientImpl>
        ▼
FOpenMqttClientImpl (纯 C++，无 UObject)
        │  MQTTAsync handle
        ▼
Eclipse Paho MQTT C (vendored)
        │
        ▼
Socket / WebSocket / OpenSSL（可选）
```

### 6.2 线程模型

| 线程 | 职责 |
|---|---|
| GameThread | 所有公开 API 调用；Ticker 消费事件；广播委托 |
| Paho send/receive 线程 | 协议收发；回调只做"拷贝 payload → 入队" |
| ThreadPool | `Shutdown()` 时后台销毁 Paho 句柄（避免阻塞 GC） |

关键约束：

- Paho 回调**绝不**调用 Paho API（Paho 回调持有全局锁，重入会死锁），也不碰 UObject。
- 事件通过 `TQueue<FEvent, EQueueMode::Mpsc>` 传递（Paho 的 send/receive 两个线程都是生产者）。
- `FTSTicker` 每帧最多处理 256 条事件，避免单帧卡顿。
- 状态变更只在游戏线程发生。

### 6.3 生命周期

- `UOpenMqttClient::BeginDestroy()` → 解绑全部委托 → `Impl->Shutdown()`（置停止标志、移除 Ticker、后台销毁句柄）→ 取消所有未完成操作（`Cancelled`）。
- `FOpenMqttClientImpl::Shutdown()` 用 `shared_ptr` 保活，`Async(ThreadPool)` 中最多等 2 秒再 `MQTTAsync_destroy`。
- 每条 Paho 连接的上下文都持有 `TWeakPtr` 到 impl，避免回调期间对象已销毁。

### 6.4 错误模型

`FOpenMqttResult`：

```cpp
bool bSuccess;
EOpenMqttError Error;   // None/InvalidArgument/NotConnected/Timeout/Network/Tls/...
int32 Code;             // Paho 原始返回码
FString Message;        // 可读原因（TLS 时含 OpenSSL 原始错误）
```

TLS 错误处理：

- 通过 `MQTTAsync_SSLOptions::ssl_error_cb` 捕获 OpenSSL 错误队列，`Message` 带 `certificate verify failed` 等原文。
- TLS 1.3 下服务端在握手后拒绝客户端证书时，Paho 只报通用连接失败；按 URL scheme 兜底归类为 `Tls`。

### 6.5 公开 API（摘要）

```cpp
UOpenMqttClient* Client = UOpenMqttClient::Create(Outer);

// 全部异步，返回 UOpenMqttOperation
Client->Connect(Options);
Client->Subscribe(Topic, QoS);
Client->Publish(Topic, Bytes, QoS, bRetained);
Client->PublishString(Topic, Text, QoS, bRetained);
Client->Disconnect(bForce);

// 状态
Client->GetState(); Client->IsConnected(); Client->GetSubscriptions();

// 蓝图事件
OnStateChanged / OnConnected / OnConnectionLost / OnDisconnected / OnMessage / OnError

// C++ 原生委托（测试与原生代码用）
OnStateChangedNative / OnConnectedNative / OnConnectionLostNative / OnMessageNative
```

`FOpenMqttConnectOptions` 每个字段都有 C++ 默认值（keepalive 60、连接超时 10、自动重连 true 等），避免 DTMqtt 的"蓝图默认 0"问题。

---

## 7. 构建系统详解

### 7.1 为什么只有一个模块

`OpenMQTTRuntime.Build.cs` 直接编译 Paho 的 `.c` 与自己的 `.cpp`。原因：

- 编辑器的模块是独立 DLL/SO。Paho 的 C 函数没有导出修饰，做成独立模块时依赖方链接会全部 `LNK2019`。
- 合并后 UBT 会编译并链接到同一模块，问题消失。
- 代价：整个模块 `bUseUnity=false`、`PCHUsage=NoPCHs`，编译稍慢（约 12~30 秒）。

### 7.2 Build.cs 关键配置

```csharp
PCHUsage = PCHUsageMode.NoPCHs;
bUseUnity = false;
bEnableExceptions = false;
bUseRTTI = false;
bEnableUndefinedIdentifierWarnings = false;   // Paho 触发 C4668
ShadowVariableWarningLevel = WarningLevel.Off; // Paho 触发 C4456

PrivateDefinitions:
  PAHO_MQTT_STATIC, WIN32_LEAN_AND_MEAN, NOMINMAX, _CRT_SECURE_NO_WARNINGS,
  HIGH_PERFORMANCE, NO_HEAP_TRACKING,
  OPENMQTT_WITH_TLS=0/1
  若 ThirdParty/OpenSSL 存在：OPENSSL=1
```

- TLS 开关 = `ThirdParty/OpenSSL` 目录是否存在。
- 头文件按平台：`include/<Target.Platform>/openssl`。
- 库按平台：`lib/<Target.Platform>/libssl.*`、`libcrypto.*`。
- Win64 额外系统库：`ws2_32.lib`、`crypt32.lib`、`rpcrt4.lib`、`secur32.lib`。

### 7.3 Paho 源码管理

- 不入 git，由 `Scripts/SyncPaho.py` 拉取固定版本（默认 1.3.16）并铺到 `Source/OpenMQTTRuntime/Private/paho/`。
- 跳过文件：`MQTTClient.c`（同步 API 不用）、`MQTTVersion.c`（带 `main` 的工具）、未启用 TLS 时跳过 `SSLSocket.c/.h`。
- 自动生成 `VersionInfo.h`（避免 `@CLIENT_VERSION@` 占位符）。
- 自动应用一个补丁：给 `WebSocket.c`、`Thread.c` 加 `#pragma clang diagnostic ignored "-Wmisleading-indentation"`（Linux 的 `-Werror` 会拦截）。
- 补丁说明：`ThirdParty/Paho/patches/README.md`。

### 7.4 OpenSSL 集成

| 平台 | 产物 | 构建脚本 |
|---|---|---|
| Win64 | `libssl.lib`/`libcrypto.lib`（VC-WIN64A，静态，无 asm） | `Scripts/BuildOpenSSL.ps1` |
| Linux x64 | `libssl.a`/`libcrypto.a`（linux-x86_64，`-fvisibility=hidden`） | `Scripts/BuildOpenSSLLinux.ps1` |
| LinuxArm64 | 同上（linux-aarch64） | 同上 |

**必读注意点：**

1. **每个平台必须有独立的 include 目录**：OpenSSL 的 `configuration.h` 是平台生成的，混用会导致错误定义。
2. **Linux 必须 `-fvisibility=hidden`**：否则静态 OpenSSL 的符号会被引擎自带的 OpenSSL 1.1.1 抢占，TLS 时直接段错误（详见 9.13）。
3. **Windows 上交叉构建 OpenSSL 的环境**：Git 的 `sh`/`perl` + busybox-w32 + Strawberry `gmake` + 补齐的 `PERL5LIB`。脚本已封装。

---

## 8. 测试体系

> 注：`Tests/` 目录自首次公开发布起不再随仓库分发，以下脚本路径仅作本地开发参考。

### 8.1 最小 Broker（`Tests/mini_broker.py`）

零依赖 Python 实现，支持：

- `CONNECT/CONNACK`、`SUBSCRIBE/SUBACK`、`UNSUBSCRIBE/UNSUBACK`、`PINGREQ/PINGRESP`、`DISCONNECT`
- `PUBLISH` QoS 0/1/2（含 PUBACK/PUBREC/PUBREL/PUBCOMP）
- 主题通配符 `+` / `#` 路由
- `--tls-cert/--tls-key`（TLS）
- `--tls-ca`（强制客户端证书，mTLS）
- `--drop-once`（首个 SUBACK 后主动断开，用于重连测试）
- `--max-packet`（默认 32 MB）

### 8.2 测试 PKI（`Tests/gen_certs.ps1`）

| 文件 | 用途 |
|---|---|
| `ca.crt/key` | 受信任的测试 CA |
| `ca2.crt/key` | 不受信任的第二个 CA（错误 CA 用例） |
| `root.crt/key` → `intermediate.crt/key` | 两级链（不完整链用例） |
| `server.crt/key` | SAN `IP:127.0.0.1,DNS:localhost`，由 ca 签发 |
| `wronghost.crt/key` | SAN 只有 `wronghost.example`（主机名不匹配用例） |
| `client.crt/key` | `extendedKeyUsage=clientAuth`（mTLS 用例） |
| `expired.crt/key` | 由 `openssl ca` 指定 2020 年有效期（过期用例） |
| `incomplete.crt/key` | 由 intermediate 签发、Broker 只发叶子（链不完整用例） |

### 8.3 13 个用例

| 用例 | 端口 | 验证点 |
|---|---|---|
| `QoS0` | 18830 | 发送即完成、回环收到 |
| `QoS1` | 18830 | PUBACK |
| `QoS2` | 18830 | 完整 QoS2 握手 |
| `Binary` | 18830 | 含 `0x00/0xFF` 的二进制不截断 |
| `Large` | 18830 | 1 MB 报文往返 |
| `Reconnect` | 18831 | Broker 主动断链 → 自动重连 → 自动重订阅 → 恢复收发 |
| `Tls` | 18883 | `ssl://` 握手 + 证书链/主机名校验 + 收发 |
| `TlsWrongCa` | 18883 | 信任错误 CA → 失败，错误为 `Tls` |
| `TlsHostnameMismatch` | 18885 | SAN 不含 `127.0.0.1` → 失败 |
| `TlsExpiredCert` | 18887 | 证书已过期 → 失败 |
| `TlsIncompleteChain` | 18888 | 缺中间 CA → 失败 |
| `TlsMutualAuth` | 18886 | 客户端证书 + mTLS → 成功 |
| `TlsMutualAuthMissing` | 18886 | 要求客户端证书但未提供 → 失败 |

测试通过 `FScenario` 参数化，共用一套 latent 状态机：

- `bExpectFailure` 分支：断言"必须失败 + 错误为 `Tls` + 未进入 Connected"。
- `bReconnect` 分支：等待连接丢失 + 第二次 Connected + 1 秒重订阅窗口。
- 所有断言走 `Check()`，失败会同时置 `bFailed` 并输出 `OPENMQTT_INTEGRATION_TEST_FAIL[...]`，避免"断言失败仍打印 PASS"。

### 8.4 结果判读

- 成功：`OPENMQTT_INTEGRATION_TEST_PASS[<用例名>]`
- 失败：`OPENMQTT_INTEGRATION_TEST_FAIL[<用例名>]: <原因>`
- 每个用例的标记会出现两次（游戏线程日志 + 自动化控制器转发），统计时按唯一用例名去重。

### 8.5 Runner

**Windows**：`Tests/run_integration_test.ps1`
- 自动生成 PKI（`gen_certs.ps1`）
- 启动 7 个 Broker（18830/18831/18883/18885/18886/18887/18888）
- `UnrealEditor-Cmd <project> -ExecCmds="Automation RunTests OpenMQTT" -TestExit="Automation Test Queue Empty" -nullrhi -unattended -nosplash -stdout`
- 轮询标记、超时强杀

**Linux**：`Tests/run_linux_tests.sh`
- 同样的 Broker 拓扑
- `xvfb-run -a <Engine>/Engine/Binaries/Linux/UnrealEditor-Cmd ...`
- 环境变量 `OPENMQTT_TLS_DIR=<certs 目录>`

---

## 9. 缺陷与修复记录

按发现顺序，每条都包含现象、根因、修复。

### 9.1 `USTRUCT` 里不能有 `UFUNCTION`

- **现象**：UHT 报 `Invalid use of keyword 'UFUNCTION'`。
- **根因**：`FOpenMqttMessage::PayloadAsString`/`GetPayloadSize` 被标了 `UFUNCTION`，但 USTRUCT 不支持。
- **修复**：改为普通 C++ 成员函数；蓝图侧直接读 `Payload` 数组。

### 9.2 Paho 独立模块导致链接失败

- **现象**：`LNK2019` 一堆 `MQTTAsync_*` 未解析。
- **根因**：编辑器模块是独立 DLL，Paho 的 C 函数没有 `__declspec(dllexport)`，不会进入导入库。
- **修复**：删除 `OpenMQTTPaho` 模块，把 Paho 源码并入 `OpenMQTTRuntime`。

### 9.3 `FTSTicker` 句柄类型

- **现象**：`no operator= for FTSTicker::FDelegateHandle`。
- **根因**：`AddTicker` 返回的是 `FTSTicker::FDelegateHandle`（`TWeakPtr`），不是全局 `FDelegateHandle`。
- **修复**：成员类型改为 `FTSTicker::FDelegateHandle`。

### 9.4 Paho 的编译警告被 UBT 当错误

- **现象**：`C4668`（未定义标识符）、`C4456`（变量遮蔽）。
- **修复**：模块级 `bEnableUndefinedIdentifierWarnings=false`、`ShadowVariableWarningLevel=Off`。

### 9.5 `UPackage` 类型不完整

- **现象**：`没有从 UPackage* 到 UObject* 的转换`。
- **根因**：`GetTransientPackage()` 返回 `UPackage*`，仅前置声明不够。
- **修复**：`#include "UObject/Package.h"`。

### 9.6 MQTT 3.1.1 下设置 `cleanstart`

- **现象**：连接失败 `rc=-15`（`Options for wrong MQTT version`）。
- **根因**：Paho 要求 MQTT 3.x 用 `cleansession`、MQTT 5 用 `cleanstart`，两者互斥。
- **修复**：按 `ProtocolVersion` 分别赋值。

### 9.7 MQTT 5 静默不可用

- **现象**：设置 `ProtocolVersion=5` 后发布/订阅会失败。
- **根因**：Paho v5 要求 `onSuccess5/onFailure5`，当前只接了 v3 回调。
- **修复**：`Connect` 显式拒绝 v5 并返回 `Protocol` 错误（D7）。

### 9.8 OpenSSL Windows 构建：`nmake` 找不到

- **现象**：`'nmake' is not recognized`。
- **根因**：`vcvars64.bat` 未用 `call`，环境变量没有留在当前 cmd 会话。
- **修复**：生成 `.bat` 并 `call "vcvars64.bat"`。

### 9.9 Git 自带 cygwin Perl 缺模块

- **现象**：`Can't locate Params/Check.pm`、`ExtUtils/MakeMaker.pm`、`Pod/Usage.pm`。
- **修复**：从 Strawberry 只拷贝纯 Perl 模块到 `.cache/perl5lib`，用 `PERL5LIB` 加载。

### 9.10 MSWin32 Perl 被 OpenSSL 拒绝

- **现象**：`This perl implementation doesn't produce Unix like paths`。
- **根因**：OpenSSL 的 `unix-checker.pm` 检查 `rel2abs('.')` 是否含 `/`。
- **修复**：Linux 交叉构建使用 Git 的 cygwin Perl（Unix 路径），Windows 构建用 Strawberry。

### 9.11 MSYS `sh` 在 make 子进程中被沙箱拒绝

- **现象**：`NtCreateDirectoryObject(\BaseNamedObjects\msys-2.0...) 0xC0000022`，`Error -1073741502`。
- **根因**：MSYS 运行时需要创建内核对象，被沙箱拒绝；并行和单线程都复现。
- **修复**：改用 **busybox-w32**（纯 Win32，无 MSYS 运行时）作为 `SHELL`，`.SHELLFLAGS=-c`。
- **注意**：busybox 把 `\` 当转义符，所有路径必须用正斜杠。

### 9.12 `openssl ca` 的 index.txt 必须是 0 字节

- **现象**：`Problem with index file ... (could not load/parse file)`。
- **根因**：`Set-Content ""` 写入了 2 字节 CRLF，TXT_DB 解析失败。
- **修复**：`[System.IO.File]::WriteAllBytes(path, [byte[]]@())`。

### 9.13 Linux 符号冲突导致 TLS 段错误（最关键）

- **现象**：Linux 编辑器跑 `Tls` 用例时 SIGSEGV，地址 `0x68`。
- **崩溃栈**：
  ```
  libUnrealEditor-DerivedDataCache.so!X509_get_ext_d2i()
  libUnrealEditor-DerivedDataCache.so!do_x509_check()
  libUnrealEditor-OpenMQTTRuntime.so!SSLSocket_connect (SSLSocket.c:820)
  ```
- **根因**：Linux 全局符号解析扁平。插件静态链接 OpenSSL 3.5 并导出 `X509_check_host`，运行时该调用被解析到引擎先加载的 OpenSSL 1.1.1（`DerivedDataCache.so`），但传入的 `X509*` 是 3.5 的结构体 → 结构体布局不匹配。
- **修复**：Linux 版 OpenSSL 用 **`-fvisibility=hidden`** 重建。验证 `readelf`：
  ```
  修复前：GLOBAL DEFAULT  X509_check_host
  修复后：GLOBAL HIDDEN   X509_check_host
  ```
- **结果**：TLS 用例全部通过，引擎与插件两个 OpenSSL 版本可共存。

### 9.14 Paho `MQTTVersion.c` 带 `main`

- **现象**：Linux 链接 `duplicate symbol: main`、`SHA1_*`。
- **根因**：`MQTTVersion.c` 是命令行工具，不属于库；`SHA1_*` 与引擎 OpenSSL 冲突（当时 TLS 未启用）。
- **修复**：同步脚本与模块排除 `MQTTVersion.c`；启用 TLS 后 Paho 的 `SHA1.c` 被 `#if !defined(OPENSSL)` 编译为空，冲突消失。

### 9.15 断言失败仍打印 PASS

- **现象**：13 个 PASS 标记中混有断言失败。
- **根因**：`TestTrue` 只记 UE error，不置 `bFailed`。
- **修复**：统一的 `Check()` 助手，失败同时置位并输出 `FAIL` 标记。

### 9.16 `BuildCookRun` 缺 `-build`

- **现象**：`Stage Failed. Missing receipt .../Binaries/Linux/*.target`。
- **修复**：加 `-build`（本次最终未采用打包路线，改跑编辑器自动化）。

### 9.17 `BuildPlugin` 不复制 `ThirdParty/`，打包后 TLS 静默失效

- **现象**：`BuildPlugin` 产出的插件包里没有 `ThirdParty/OpenSSL`，包体积很小；工程使用该包时 `Build.cs` 检测不到 OpenSSL，TLS 被关闭（`SSLSocket.c` 有 `#if defined(OPENSSL)` 守卫，所以不会编译失败，只会静默降级）。
- **根因**：`BuildPlugin` 默认只复制 `Source/Config/Content/Resources/Binaries` 及根文件，不复制自定义的 `ThirdParty/`。
- **修复**：在 `Config/FilterPlugin.ini` 中加入 `/ThirdParty/...`。重建后包内包含三平台 OpenSSL 库与头文件（约 190 MB）。
- **验证**：用最终包替换工程插件后，13 个用例（含全部 TLS）在 Win64 上通过。
- **建议**：若只需要 Win64，可以删掉 `ThirdParty/OpenSSL/lib/{Linux,LinuxArm64}` 与 `include/{Linux,LinuxArm64}` 把包缩小到约 60 MB。

### 9.18 插件副本不一致（收尾发现）

- **现象**：磁盘上存在 4 份 OpenMQTT：源码、`_build` 旧包、`_test` 工程副本、`TestProject5_3_2` 工程副本；后两者仍带已删除的 `MQTTVersion.c`，且不含最新构建。
- **修复**：以 `E:\WorkSpace\MqttClient\OpenMQTT` 为唯一源码真相，重建 `_build\OpenMQTT_final`，并替换两个工程副本；旧 `_build\OpenMQTT` 已删除。

---

## 10. 验证矩阵与证据

### 10.1 编译

| 目标 | 工具链 | 结果 | 证据 |
|---|---|---|---|
| Win64 编辑器 | MSVC 14.36 | ✅ 0 error / 0 warning | `_build/build-tls.log` |
| Linux x64 | clang 16.0.6 + lld | ✅ BUILD SUCCESSFUL | `_build/build-Linux.log` |
| LinuxArm64 | clang 16.0.6 + lld | ✅ BUILD SUCCESSFUL | `_build/build-LinuxArm64.log` |
| Kylin 编辑器模块 | 引擎自带 clang 16.0.6 | ✅ `libUnrealEditor-OpenMQTTRuntime.so` 链接成功 | Kylin `build.log` |

### 10.2 运行时

| 平台 | 用例数 | 结果 | 证据 |
|---|---|---|---|
| Win64（TestProject5_3_2） | 13 | ✅ 13/13 | `Saved/Logs/automation-stdout.log` |
| Linux x64（Kylin） | 13 | ✅ 13/13，无崩溃 | `~/openmqtt-test/automation.log`，`Automation Test Queue Empty 13 tests performed` |
| LinuxArm64 | — | 未验证（无 ARM64 机器） | — |

Kylin 最终日志关键行：

```
LogAutomationCommandLine: Display: ...Automation Test Queue Empty 13 tests performed.
LogExit: Display: **** TestExit: Automation Test Queue Empty ****
```

---

## 11. 已知限制与未完成项

| 项 | 状态 | 说明 |
|---|---|---|
| MQTT 5.0 | ❌ | 需要 v5 回调与属性支持；当前显式报错 |
| LinuxArm64 运行时 | ❌ | 只有交叉编译验证，没有 ARM64 硬件 |
| UE 5.9 | ❌ | 见第 12 节 |
| 打包游戏自检钩子 | ⚠️ 已实现未使用 | `OpenMQTTSelfTest` 可被环境变量触发，但最终走了编辑器自动化 |
| `BuildCookRun` 打包 | ⚠️ 放弃 | 因缺少 OpenSSL 与 `main` 冲突失败，后改走编辑器路线；如需打包游戏需重新验证 |
| QoS 失败重试/离线队列 | ❌ | 未做持久化，clean session |
| 消息压缩、共享订阅 | ❌ | 未做 |
| 多客户端压力测试 | ❌ | 只有单客户端场景 |

---

## 12. UE 5.9 适配指引

### 12.1 需要哪些引擎？

| 目的 | 需要的引擎 | 说明 |
|---|---|---|
| 编译校验（Win64） | **Windows 5.9 源码版**（你已有） | 提供 5.9 的头文件、UBT、工具链 |
| Win64 运行时测试 | 同上 | 直接用 `TestProject5_3_2` 跑 13 个用例 |
| Linux 5.9 **编译** | Windows 5.9 + 其对应的 Linux 交叉工具链 | 5.9 的工具链版本与 5.3 的 `v22_clang-16.0.6` 不同，需要另行安装 |
| Linux 5.9 **运行时** | **Linux 5.9 引擎构建**（必须在 Linux 上编） | 编辑器自动化需要 Linux 版 `UnrealEditor-Cmd` |

**结论：**

- 只做"5.9 适配 + Win64 验证"：**Windows 5.9 源码版就够了**。
- 还要做"Linux 5.9 运行时验证"：**需要在麒麟（或其它 Linux 机器）上再编译一份 5.9 源码引擎**。这是重活：源码 + Setup + 编译约 150–250 GB、数小时（32 核可明显加速）。
- 不建议把 Windows 5.9 的二进制拷到 Linux 用——平台不兼容。

### 12.2 建议路线

1. **阶段一（Windows 5.9）**
   - 用 5.9 的 `BuildPlugin` 编插件，修 API/构建差异。
   - 在 `TestProject5_3_2` 里跑 13 个用例（Win64）。
   - 预计改动点：
     - `EAutomationTestFlags` → 5.5+ 改名为 `EAutomationTestFlags_ApplicationContextMask`（测试代码需要兼容宏）。
     - `DefaultBuildSettings` / `IncludeOrderVersion` 可能需调整。
     - C++ 标准（5.9 可能默认 C++20/23）。
     - 任何被弃用的 API（编译错误会直接指出）。
2. **阶段二（Linux 5.9，可选）**
   - 在麒麟上编译 5.9 源码引擎（或用 CI Linux runner）。
   - 复制 `~/openmqtt-test` 的测试包，替换插件源码后用 5.9 引擎重建，跑同一套脚本。
3. **阶段三**
   - 5.9 正式版发布后复测（当前 5.9 是 Preview，API 可能变）。

### 12.3 跨版本兼容设计

- 版本差异集中在 `OpenMQTTCompat.h`（`OPENMQTT_UE_AT_LEAST` 宏）。
- 公开头只依赖 Core/CoreUObject/Engine 的稳定 API，不用 Slate、不用 Editor API。
- 测试代码用 `EAutomationTestFlags` 的地方需要按版本加宏（5.5 前后的枚举名不同）。

---

## 13. 常用命令速查

### 13.1 同步 Paho

```powershell
python OpenMQTT\Scripts\SyncPaho.py --version 1.3.16
# 或
pwsh OpenMQTT\Scripts\SyncPaho.ps1 -Version 1.3.16
```

### 13.2 构建插件（Win64）

```powershell
& "C:\Users\<you>\Epic Games\UE_5.3\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin `
  "-Plugin=E:\WorkSpace\MqttClient\OpenMQTT\OpenMQTT.uplugin" `
  "-Package=E:\WorkSpace\MqttClient\_build\OpenMQTT" `
  -TargetPlatforms=Win64 -Rocket
```

### 13.3 构建 Linux / LinuxArm64

```powershell
$env:LINUX_MULTIARCH_ROOT = "C:\UnrealToolchains\v22_clang-16.0.6-centos7"
& "C:\Users\<you>\Epic Games\UE_5.3\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin `
  "-Plugin=E:\WorkSpace\MqttClient\OpenMQTT\OpenMQTT.uplugin" `
  "-Package=E:\WorkSpace\MqttClient\_build\OpenMQTT_Linux" `
  "-TargetPlatforms=Linux" -Rocket
```

### 13.4 构建 OpenSSL

```powershell
pwsh OpenMQTT\Scripts\BuildOpenSSL.ps1        # Win64
pwsh OpenMQTT\Scripts\BuildOpenSSLLinux.ps1   # Linux + ARM64（需工具链）
```

### 13.5 跑测试

```powershell
# Windows
pwsh OpenMQTT\Tests\run_integration_test.ps1 -Project "E:\WorkSpace\TestProject5_3_2\TestProject5_3_2.uproject"
```

```bash
# Linux
./Tests/run_linux_tests.sh /home/<user>/UnrealEngine /path/to/Project.uproject
```

### 13.6 SSH 到麒麟（非交互）

```powershell
$askpass = "$env:TEMP\openmqtt_askpass.bat"
"@echo off`r`necho <密码>" | Set-Content $askpass -Encoding ASCII
$env:SSH_ASKPASS = $askpass
$env:SSH_ASKPASS_REQUIRE = "force"
$env:DISPLAY = "localhost:0"
ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL `
    -o PreferredAuthentications=password -o PubkeyAuthentication=no `
    <user>@<kylin-ip> "命令"
```

> 注意：远程脚本务必用 LF 换行。PowerShell here-string 直接通过管道传给 `ssh` 会带 CRLF，
> 导致 `$'\r'` 错误；可靠做法是写成本地 `.sh` 文件（`WriteAllText` 转 LF）再 `scp` 过去执行。

---

## 14. 故障排查 FAQ

**Q1：编译报 `MQTTAsync_*` 未解析？**
A：Paho 被拆成独立模块了。必须与 `OpenMQTTRuntime` 同模块编译。

**Q2：Linux 上 TLS 一跑就段错误？**
A：OpenSSL 没有用 `-fvisibility=hidden` 构建。检查 `readelf -s libcrypto.a | grep X509_check_host` 是否为 `HIDDEN`。

**Q3：Linux 链接报 `duplicate symbol: main`？**
A：`MQTTVersion.c` 被编进去了。同步脚本应跳过它，并确认 `Private/paho/MQTTVersion.c` 不存在。

**Q4：OpenSSL 交叉构建卡在 `nmake not found` / `sh: 0xC0000022`？**
A：前者是 `vcvars64.bat` 没 `call`；后者是 MSYS shell 被沙箱限制，改用 busybox。两者都已封装在脚本里。

**Q5：`openssl ca` 报 index file 解析失败？**
A：`index.txt` 必须 0 字节。用 `[System.IO.File]::WriteAllBytes`。

**Q6：测试打印了 PASS 但 UE 报 assertion 失败？**
A：旧代码的 `TestTrue` 不置 `bFailed`。当前已改为 `Check()`；若复现，检查是否有新加的裸 `TestTrue`。

**Q7：麒麟上编辑器启动很慢 / 卡住？**
A：首次启动会做 DerivedDataCache 维护（曾删除 1.3 GB），之后会快。用 `tail -f automation.log` 观察。

**Q8：`BuildCookRun` 报缺少 `.target`？**
A：加 `-build`；另外项目插件目录必须带 `ThirdParty/OpenSSL`，否则 TLS 关闭且可能触发 SHA1 符号冲突。

---

## 15. 安全与合规

### 15.1 凭据

- 麒麟的登录密码已在对话中出现，**交接后请立即修改**；更稳妥的做法是创建一次性账号。
- 不要把手写密码提交到仓库；`Tests/certs` 与 `.cache` 已 gitignore。

### 15.2 许可证

- 插件本体 MIT。
- Paho：EPL-2.0 / EDL-1.0 双许可，**原始版权头必须保留**，`NOTICE` 已声明。
- OpenSSL：Apache-2.0，`ThirdParty/OpenSSL/VERSION` 记录版本。
- 不要重蹈 DTMqtt 覆盖版权头的覆辙。

### 15.3 分发注意

- `ThirdParty/OpenSSL` 与 `Private/paho` 都不入 git，用户需运行同步/构建脚本。
- 若上 Fab，需要附带这些脚本与许可证文件，并确认二进制分发的合规要求。

---

## 16. 附录

### 16.1 关键路径

| 内容 | 路径 |
|---|---|
| 插件源码 | `E:\WorkSpace\MqttClient\OpenMQTT` |
| DTMqtt 分析报告 | `E:\WorkSpace\MqttClient\DTMqtt_Code_Analysis.md` |
| 框架设计文档 | `E:\WorkSpace\MqttClient\UE5_Mqtt_Plugin_Framework.md` |
| Win64 构建产物 | `E:\WorkSpace\MqttClient\_build\OpenMQTT` |
| Linux 构建日志 | `E:\WorkSpace\MqttClient\_build\build-Linux.log` |
| LinuxArm64 构建日志 | `E:\WorkSpace\MqttClient\_build\build-LinuxArm64.log` |
| 测试工程 | `E:\WorkSpace\TestProject5_3_2` |
| 麒麟测试包 | `/home/<user>/openmqtt-test` |
| 麒麟引擎 | `/home/<user>/UnrealEngine` |

### 16.2 关键日志位置

- Windows 测试：`E:\WorkSpace\TestProject5_3_2\Saved\Logs\automation-stdout.log`
- 麒麟测试：`/home/<user>/openmqtt-test/automation.log`
- UBT 日志（Win）：`C:\Users\<you>\AppData\Local\UnrealBuildTool\Log.txt`
- UAT 日志：`C:\Users\<you>\AppData\Roaming\Unreal Engine\AutomationTool\Logs\...`

### 16.3 版本信息

| 组件 | 版本 |
|---|---|
| UE | 5.3.2 |
| Paho C | 1.3.16 |
| OpenSSL | 3.5.10 LTS |
| MSVC | 14.36 |
| Linux clang | 16.0.6 |
| Strawberry Perl | 5.42.3 |
| busybox-w32 | 1.39.0-FRP |

---

**交接完成。** 如有疑问，优先阅读：`README.md` → `Docs/Decisions.md` → 本文档第 9 节（踩坑记录）。
