# OpenMQTT 决策记录

> 本文件锁定已确认的范围与技术决策。后续变更走 ADR 流程（新增一节，不删除历史）。

## D1 — TLS 放进 v1.0，且自带 OpenSSL

**决定**：TLS 从 v0.1 起就存在于代码路径（选项结构、桥接、错误码），**v1.0 交付三个平台全部可用**。

**理由**：

1. **数字孪生项目的真实形态**：这类项目最终基本都要接云端 Broker（EMQX Cloud、HiveMQ、AWS IoT Core、Azure IoT Hub）或企业内网的 TLS 网关，用户名密码明文传输在验收环节过不了。没有 TLS 的版本实际上只能停在演示阶段。
2. **工作量比想象中小**：平台从 5 个砍到 3 个（Win64 / Linux / LinuxArm64），且都不涉及移动端证书链问题——Android/iOS 才是 OpenSSL 最麻烦的部分。三个平台的静态库一次编好即可长期复用。
3. **后补比先做更贵**：补 TLS 要同时改选项结构、连接流程、错误映射、打包配置、CI 和文档，还要重测所有已有场景；一开始就留好接口，增量只是"填库 + 开测试"。
4. **避开引擎的 OpenSSL 反而是版本兼容的关键**：UE 5.3 与 5.9 自带的 OpenSSL 版本不同（1.1.1 / 3.x），直接复用引擎的库会让插件和引擎版本强绑定。自带固定版本的 OpenSSL，插件对 UE 版本的依赖就只剩下 UObject/容器这类稳定 API——这正是"未来更好兼容新版本"的要求。

**代价**：仓库/发布包需要携带约 5–15 MB 的预编译库；因此做成 `OPENMQTT_WITH_TLS` 编译开关（由 `ThirdParty/OpenSSL` 是否存在自动决定），无 TLS 需求的项目可以关掉。

**分期**：

| 版本 | TLS 状态 |
|---|---|
| v0.1 | ✅ **Win64 已交付**：OpenSSL 3.5.10 LTS 静态库 + TLS 集成用例通过 |
| v0.5 | ✅ **Linux x64 编译/链接通过**（`Scripts/BuildOpenSSLLinux.ps1`） |
| v0.9 | ✅ **LinuxArm64 编译/链接通过**；运行时验证待有 Linux 环境 |
| v1.0 | ✅ **mTLS + 负向用例**（错误 CA / 主机名不匹配 / 过期 / 链不完整 / 缺客户端证书）；证书链与文档完备 |
| v1.1 | ✅ **Linux x64 运行时验证通过**：银河麒麟 V10 SP1（glibc 2.31）上 13/13 集成用例通过 |

**实现细节（已落地）**：

- 版本：**OpenSSL 3.5.10 LTS**（支持到 2030），`no-shared no-tests no-asm`，静态链接。
- **Linux 必须加 `-fvisibility=hidden`**：引擎自身加载 OpenSSL 1.1.1，静态链接的 3.5 若导出
  `SSL_*`/`X509_*` 全局符号会被全局符号解析抢占（实测 `X509_check_host` 解析到
  `DerivedDataCache.so` 的 1.1.1 实现，结构体布局不同直接 SIGSEGV）。隐藏后符号本地绑定，
  两个 OpenSSL 可共存。`Scripts/BuildOpenSSLLinux.ps1` 已内置该参数。
- 每个平台一份头文件：`ThirdParty/OpenSSL/include/<Platform>/openssl/`。
  OpenSSL 的 `configuration.h` 是平台生成的，**不能三平台共用一份 include**。
- 目录：`lib/{Win64,Linux,LinuxArm64}`，`Build.cs` 以"目录是否存在"作为 TLS 开关。
- 构建：`Scripts/BuildOpenSSL.ps1`（Win64）、`Scripts/BuildOpenSSLLinux.ps1`（交叉编译）。
- 交叉构建环境（Windows 上）：Git 的 `sh`/`perl` + busybox-w32 + Strawberry `gmake`。
  MSYS 的 `sh` 在 make 子进程里创建内核对象会被沙箱拒绝，busybox（纯 Win32）可绕开。
- Paho 的 `MQTTVersion.c` 是带 `main` 的命令行工具，不能编进库（Linux 链接会报 `main` 重复），
  同步脚本已排除。
- 校验：Paho 在 `verify=1` 时先 `X509_check_host`，失败再 `X509_check_ip_asc`，
  因此测试证书必须带 `IP:127.0.0.1` 的 SAN；已验证该路径可用。
- 错误诊断：通过 `MQTTAsync_SSLOptions::ssl_error_cb` 捕获 OpenSSL 错误队列，
  TLS 失败时 `Message` 带原始原因（如 `certificate verify failed`）。
  TLS 1.3 下服务端在握手后拒绝客户端证书时 Paho 只报通用连接失败，
  按 URL scheme 兜底归类为 `EOpenMqttError::Tls`。
- 测试 PKI：`Tests/gen_certs.ps1` 生成 CA1 / 不受信 CA2 / root→intermediate 两级链 /
  服务端 / 错误主机名 / 客户端 / 过期（`openssl ca` 指定 2020 年有效期）/ 不完整链证书，
  由 `Tests/run_integration_test.ps1` 自动调用。
- 测试：`OpenMQTT.Integration.Tls` 使用自签 CA、`ssl://127.0.0.1:18883`、`bVerifyServer=true`；
  负向用例覆盖错误 CA、主机名不匹配、过期证书、不完整链、mTLS 缺证书。

## D2 — 平台：Win64 / Linux / LinuxArm64

- UE 目标名：`UnrealTargetPlatform.Win64`、`UnrealTargetPlatform.Linux`、`UnrealTargetPlatform.LinuxArm64`。
- 不做 Android / iOS / Mac。
- Linux 两个架构都通过 UE 自带的交叉编译工具链出包；ARM64 的 OpenSSL 需要单独交叉编译。

## D3 — 引擎版本：UE 5.3.2（主） + UE 5.9（跟进）

- **5.3.2**：当前稳定基线，日常开发与 CI 主目标。
- **5.9**：截至目前仍为 **Preview**（2026-11-09 发布预览版，正式版预计 2027 年）。策略是"代码只用稳定 API，等 5.9 转正后 2 周内出适配 tag"，期间用 Preview 做编译验证。
- 两个版本都只依赖 `Core / CoreUObject / Engine`，不用 Slate、不用 Editor API。
- 版本差异全部收敛在 `Source/OpenMQTTRuntime/Private/OpenMQTTCompat.h`。

## D4 — 命名与模块

- 插件名：**OpenMQTT**（不带 "Paho" 字样，避免商标问题）。
- 模块：**单个 `OpenMQTTRuntime`**（Paho C 源码直接编进该模块，避免分 DLL 时 C 符号无法导出的链接问题）。
- 类前缀：`UOpenMqttClient`、`UOpenMqttOperation`、`UOpenMqttSubsystem`、`UOpenMqttClientComponent`。

## D5 — 分发：先 GitHub，后 Fab

- 现阶段只发 GitHub，源码分发（每个引擎版本在项目内现场编译）。
- 上 Fab 时再补预编译二进制与审核材料；届时按引擎 minor 分别出包。

## D6 — 明确不做

- 与 DTMqtt 的 API 兼容层（文档给出迁移映射即可）。
- MQTT-SN、内置 Broker、消息落盘持久化（v1 之前）。
- 移动端。

## D7 — MQTT 5.0 暂不支持（v1 之前）

Paho 对 MQTT5 的发布/订阅要求使用 `onSuccess5/onFailure5` 回调变体，而当前实现只接了
v3 回调。为避免"配置了 5 却静默失败"，`Connect` 在 `ProtocolVersion == 5` 时直接返回
`EOpenMqttError::Protocol` 并给出明确文案。后续要做 MQTT5 时，需要：

1. 为 publish/subscribe 增加 v5 回调与 `MQTTAsync_responseOptions.struct_version >= 1`；
2. 处理 `MQTTProperties`（用户属性、内容类型、响应主题等）；
3. 连接侧保持 `cleanstart` / `cleansession` 互斥（已在 v0.1 修好）。

## 附：OpenSSL 目录约定

启用 TLS 时，`ThirdParty/OpenSSL/` 需满足：

```
ThirdParty/OpenSSL/
├─ include/openssl/*.h
└─ lib/
   ├─ Win64/libssl.lib, libcrypto.lib
   ├─ Linux/libssl.a,  libcrypto.a
   └─ LinuxArm64/libssl.a, libcrypto.a
```

`OpenMQTTRuntime.Build.cs` 通过"目录是否存在"自动启用 TLS；构建脚本固定 OpenSSL 3.x（`no-shared no-tests`），版本号记录在 `ThirdParty/OpenSSL/VERSION`。

## 附：已知风险

| 风险 | 处理 |
|---|---|
| 与 DTMqtt 同时启用 → 单体打包重复符号 | README 明确二选一；后续在模块启动时检测 |
| 5.9 API 变动 | 只依赖稳定 API + Preview 期提前验证 |
| LinuxArm64 交叉编译 OpenSSL | 单独脚本 + CI 缓存 |
| Paho 升级破坏 ABI | 只使用 C API，且版本在 `ThirdParty/Paho/VERSION` 锁定 |
