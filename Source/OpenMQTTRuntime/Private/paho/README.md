# Paho sources live here

This directory is populated by the sync script and is not committed to git:

```powershell
pwsh ./Scripts/SyncPaho.ps1          # or: python Scripts/SyncPaho.py
```

The script downloads Eclipse Paho MQTT C v1.3.16, copies its `src/*.c` and `src/*.h`
here (minus `MQTTClient.c`, which implements the synchronous API we do not use, and
minus `SSLSocket.*` unless `-WithTls` is passed), generates `VersionInfo.h`, and drops
the upstream `LICENSE` into `ThirdParty/Paho/`.

The sources are compiled as part of the OpenMQTTRuntime module rather than a separate
module: Paho's C functions are not export-decorated, so a separate DLL module would
leave every `MQTTAsync_*` symbol unresolved in modular (editor) builds.

Do not hand-edit anything in this directory. All local changes belong in
`ThirdParty/Paho/patches/` so an upstream bump stays a one-command operation.
