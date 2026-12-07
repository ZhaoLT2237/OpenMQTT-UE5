# Paho patches applied by OpenMQTT

The vendored sources are upstream files. The only local edits are the ones listed here,
and they are re-applied automatically by `Scripts/SyncPaho.py` (and hand-mirrored in
`SyncPaho.ps1`), so bumping the Paho version stays a one-command operation.

## 0001 — silence clang `-Wmisleading-indentation`

**Files:** `WebSocket.c`, `Thread.c`

**Why:** UE's Linux toolchain compiles everything with `-Werror`. Two upstream code
blocks are indented such that clang treats them as `-Wmisleading-indentation`, which
fails the build on Linux and LinuxArm64 while being perfectly valid C on MSVC.

**What:** a three-line guard is prepended to each file. No statement is touched:

```c
/* OPENMQTT_PATCH: ... */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wmisleading-indentation"
#endif
```

This is deliberately a warning suppression rather than an indentation edit, so the
upstream logic stays byte-for-byte identical and a future sync cannot silently change
behaviour.

## Re-applying

```powershell
python Scripts/SyncPaho.py --version 1.3.16
```

prints `applied clang warning patch to ...` for each file it touches.
