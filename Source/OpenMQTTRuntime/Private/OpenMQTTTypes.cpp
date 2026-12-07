// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

#include "OpenMQTTTypes.h"

#include "Containers/StringConv.h"

FString FOpenMqttMessage::PayloadAsString() const
{
	if (Payload.Num() == 0)
	{
		return FString();
	}

	FUTF8ToTCHAR Converter(reinterpret_cast<const ANSICHAR*>(Payload.GetData()), Payload.Num());
	return FString(Converter.Length(), Converter.Get());
}
