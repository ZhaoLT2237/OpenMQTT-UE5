# Eclipse Paho MQTT C

This directory contains the MQTTAsync subset of [v1.3.16](https://github.com/eclipse-paho/paho.mqtt.c/tree/v1.3.16/src). It builds in the OpenMQTTRuntime module so its C symbols stay private. The synchronous client and version utility are omitted. The TLS translation unit is guarded by `OPENSSL`.

**Users do not need to fetch Paho.** Maintainers can verify the pinned archive and checked-in files from the plugin root with `python Scripts/SyncPaho.py --check`. The PowerShell wrapper calls the same Python 3 implementation. Updating a release requires reviewing the version, commit, SHA-256, copyright headers, license files and [patches](../../../../ThirdParty/Paho/patches/README.md) before re-running the script without `--check`.

OpenMQTT uses the [EDL-1.0 redistribution option](../../../../ThirdParty/Paho/edl-v10). See the [upstream notice](../../../../ThirdParty/Paho/NOTICE).
