// Copyright (c) 2026 OpenMQTT contributors. MIT licensed.

using System.IO;
using UnrealBuildTool;

/// <summary>
/// The runtime module also compiles the vendored Eclipse Paho MQTT C sources.
///
/// Why one module instead of two: in a modular (editor / non-monolithic) build every
/// module becomes its own DLL and UBT only resolves symbols exported by its import
/// library. Paho's C functions carry no export decoration, so a separate Paho module
/// links fine but leaves every MQTTAsync_* call unresolved in the dependent module.
/// Compiling the C sources into the same module sidesteps that entirely.
/// </summary>
public class OpenMQTTRuntime : ModuleRules
{
	private string PahoDir
	{
		get { return Path.Combine(ModuleDirectory, "Private", "paho"); }
	}

	private string OpenSSLDir
	{
		get { return Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", "ThirdParty", "OpenSSL")); }
	}

	public OpenMQTTRuntime(ReadOnlyTargetRules Target) : base(Target)
	{
		// The module mixes plain C (Paho) with UE C++. Neither a shared PCH nor a unity
		// blob works well here: the C files are portable C with their own preprocessor
		// state, and PCH headers are C++ only.
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;

		// Paho reports errors through return codes, never exceptions.
		bEnableExceptions = false;
		bUseRTTI = false;

		// Paho is portable C maintained upstream; its warnings are not ours to fix and
		// UBT promotes undefined-identifier and shadow-variable warnings to errors.
		bEnableUndefinedIdentifierWarnings = false;
		ShadowVariableWarningLevel = WarningLevel.Off;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
		});

		PrivateIncludePaths.Add(PahoDir);

		PrivateDefinitions.AddRange(new string[]
		{
			"PAHO_MQTT_STATIC=1",
			"WIN32_LEAN_AND_MEAN=1",
			"NOMINMAX=1",
			"_CRT_SECURE_NO_WARNINGS=1",

			// Turns off Paho's heap tracking and heavy trace bookkeeping. Without these
			// every API call takes the trace lock and writes a ring-buffer entry.
			"HIGH_PERFORMANCE=1",
			"NO_HEAP_TRACKING=1",
		});

		// TLS is opt-in: enabling it only requires a pinned OpenSSL build under
		// ThirdParty/OpenSSL. Keeping our own copy (instead of the engine's) is what
		// makes the plugin independent of the engine's OpenSSL version.
		bool bWithTls = Directory.Exists(OpenSSLDir);
		PrivateDefinitions.Add("OPENMQTT_WITH_TLS=" + (bWithTls ? "1" : "0"));

		if (bWithTls)
		{
			PrivateDefinitions.Add("OPENSSL=1");

			// OpenSSL generates a platform specific configuration.h, so each platform gets
			// its own include tree: include/<Platform>/openssl/*.h.
			PrivateIncludePaths.Add(Path.Combine(OpenSSLDir, "include", Target.Platform.ToString()));

			string LibDir = Path.Combine(OpenSSLDir, "lib", Target.Platform.ToString());
			if (Target.Platform == UnrealTargetPlatform.Win64)
			{
				PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libssl.lib"));
				PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libcrypto.lib"));
			}
			else if (Target.Platform == UnrealTargetPlatform.Linux
				|| Target.Platform == UnrealTargetPlatform.LinuxArm64)
			{
				PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libssl.a"));
				PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libcrypto.a"));
			}
		}

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.AddRange(new string[]
			{
				"ws2_32.lib",
				"crypt32.lib",
				"rpcrt4.lib",
				"secur32.lib",
			});
		}
	}
}
