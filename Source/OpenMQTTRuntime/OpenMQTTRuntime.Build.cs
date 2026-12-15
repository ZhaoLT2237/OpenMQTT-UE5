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
#if UE_5_6_OR_LATER
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
#elif UE_5_5_OR_LATER
		UndefinedIdentifierWarningLevel = WarningLevel.Off;
		ShadowVariableWarningLevel = WarningLevel.Off;
#else
		bEnableUndefinedIdentifierWarnings = false;
		ShadowVariableWarningLevel = WarningLevel.Off;
#endif

		if (!File.Exists(Path.Combine(PahoDir, "MQTTAsync.c")) || !File.Exists(Path.Combine(PahoDir, "VersionInfo.h")))
		{
			throw new BuildException("OpenMQTT: missing bundled Paho source. Restore Source/OpenMQTTRuntime/Private/paho from the release or Git.");
		}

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

		// A clean checkout contains the OpenSSL license and version only.
		// Fail on an incomplete drop instead of silently changing the transport.
		string Platform = Target.Platform.ToString();
		string IncludeDir = Path.Combine(OpenSSLDir, "include", Platform);
		string LibDir = Path.Combine(OpenSSLDir, "lib", Platform);
		bool bWithTls = Directory.Exists(IncludeDir) || Directory.Exists(LibDir);
		PrivateDefinitions.Add("OPENMQTT_WITH_TLS=" + (bWithTls ? "1" : "0"));

		if (bWithTls)
		{
			PrivateDefinitions.Add("OPENSSL=1");
			if (!File.Exists(Path.Combine(PahoDir, "SSLSocket.c")) || !File.Exists(Path.Combine(PahoDir, "SSLSocket.h")))
			{
				throw new BuildException("OpenMQTT: restore the bundled SSLSocket.c/h in Private/paho.");
			}

			string Extension = Target.Platform == UnrealTargetPlatform.Win64 ? ".lib" : ".a";
			string SslLib = Path.Combine(LibDir, "libssl" + Extension);
			string CryptoLib = Path.Combine(LibDir, "libcrypto" + Extension);
			if (!File.Exists(Path.Combine(IncludeDir, "openssl", "ssl.h"))
				|| !File.Exists(Path.Combine(IncludeDir, "openssl", "configuration.h"))
				|| !File.Exists(SslLib) || !File.Exists(CryptoLib))
			{
				throw new BuildException($"OpenMQTT: incomplete OpenSSL files for {Platform}. Install the matching release pack or remove both include/{Platform} and lib/{Platform} under ThirdParty/OpenSSL.");
			}

			// A monolithic Win64 game already links UE's OpenSSL. Use matching headers
			// and libraries together, never two static implementations in one EXE.
			if (Target.Platform == UnrealTargetPlatform.Win64 && Target.LinkType == TargetLinkType.Monolithic)
			{
				PrivateDependencyModuleNames.Add("OpenSSL");
			}
			else
			{
				PrivateIncludePaths.Add(IncludeDir);
				PublicAdditionalLibraries.Add(SslLib);
				PublicAdditionalLibraries.Add(CryptoLib);
			}
		}

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
#if UE_5_9_OR_LATER
			// Keep UE's strict C++ diagnostics. Only the vendored C files need this.
			ForceIncludeFiles.Add(Path.Combine(ModuleDirectory, "Private", "OpenMQTTPahoWindows.h"));
#elif UE_5_6_OR_LATER
			CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Off;
#endif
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
