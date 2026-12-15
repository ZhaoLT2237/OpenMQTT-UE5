# Optional OpenSSL 3.5.10 files

A Git checkout includes license and version information here. For TLS, use a [release](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/tag/v0.2.0) with the library files included or run `pwsh ./Scripts/DownloadOpenSSL.ps1 -Platform Win64` from the plugin root. For manual installation, extract a platform archive at the plugin root, keeping the `ThirdParty` directory structure.

| Target | Headers | Static libraries |
|---|---|---|
| Win64 | `include/Win64/openssl/` | `lib/Win64/libssl.lib`, `libcrypto.lib` |
| Linux x64 | `include/Linux/openssl/` | `lib/Linux/libssl.a`, `libcrypto.a` |
| Linux ARM64 | `include/LinuxArm64/openssl/` | `lib/LinuxArm64/libssl.a`, `libcrypto.a` |

Use matching headers and libraries. Both directories absent for a target means TCP only. Partial installs fail the build. Rebuild after changing files. Win64 monolithic TLS targets link the engine OpenSSL module to avoid duplicate symbols. The dependency pack enables TLS for both the editor and game. Linux libraries require hidden symbol visibility to isolate the bundled OpenSSL from other versions in the editor.

These are project-built static libraries, not official OpenSSL binaries. [Upstream source](https://github.com/openssl/openssl/releases/tag/openssl-3.5.10) SHA-256 is `809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03`. The Win64 build uses VC-WIN64A, no shared libraries and no assembly. The Linux builds use the UE 5.3 v22 toolchain and `-fvisibility=hidden`. See the build scripts under `Scripts/` for maintainer tooling. No OpenSSL command-line tool or certificates are included.

Read the [Apache 2.0 license](LICENSE.txt) and [distribution notes](../../NOTICE).
