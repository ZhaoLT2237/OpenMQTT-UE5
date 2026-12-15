# Changelog

## [0.2.0](https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/tag/v0.2.0) · 2026-12-15

- Added UE 5.9 Win64 build support while keeping UE 5.3.2 compatibility.
- Included Paho C 1.3.16 and upstream notices. A clean checkout builds without a dependency download.
- Added optional OpenSSL 3.5.10 static packs per platform. Win64 monolithic TLS targets use UE's OpenSSL module to prevent duplicate symbols.
- Added the Blueprint nodes **Wait for MQTT Operation** and **MQTT Payload as String**, component text publishing, unsubscribe, error and disconnect events.
- Added native completion, error and disconnect multicast delegates. Updated subscriptions after acknowledgements and fixed timeout callback re-entry.
- Corrected the protocol description. MQTT 5.0 remains unsupported. TLS enabled with a plaintext URI now returns an error.

## 0.1.0

Initial source version with a game instance subsystem, an actor component, asynchronous Paho client, QoS 0/1/2, reconnect and TLS support.
