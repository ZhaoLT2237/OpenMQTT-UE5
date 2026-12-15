// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#pragma once

#if defined(_MSC_VER) && !defined(__cplusplus)
// Win64 is little-endian. Paho WebSocket.c expects POSIX byte order macros.
#ifndef LITTLE_ENDIAN
#define LITTLE_ENDIAN 1234
#endif
#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif

// OpenSSL 3 core_dispatch.h casts generic dispatch entries to typed functions.
#pragma warning(disable : 4191)
// Paho MQTTAsyncUtils.c returns after ExitThread on both worker paths.
#pragma warning(disable : 4702)
#endif
