#requires -Version 5.1
<#
.SYNOPSIS
    Install a pinned OpenMQTT TLS dependency pack in a source checkout.
.EXAMPLE
    pwsh ./Scripts/DownloadOpenSSL.ps1 -Platform Win64
.EXAMPLE
    pwsh ./Scripts/DownloadOpenSSL.ps1 -Platform Linux -Archive ./OpenSSL-3.5.10-Linux.zip
#>
[CmdletBinding()]
param(
    [ValidateSet("Win64", "Linux", "LinuxArm64")]
    [string]$Platform = "Win64",
    [string]$Archive
)
$ErrorActionPreference = "Stop"
$Hashes = @{
    Win64      = "8a7dc99716e0a025bd5d9d691b58b325f06b9322d1dc5f05c2946afa8d052a83"
    Linux      = "547b06b914efbd36c929eb55a98133491925868984c3c630007dedac6c41df30"
    LinuxArm64 = "8a61c79855b90ef6cd68aa622e202405d628b001019febf75906e65dc2fdefe0"
}
$Platform = $Hashes.Keys | Where-Object { $_ -eq $Platform }
$Root = Split-Path -Parent $PSScriptRoot
$Destination = Join-Path $Root "ThirdParty/OpenSSL"
$Version = (Get-Content -LiteralPath (Join-Path $Destination "VERSION") -Raw).Trim()
if ($Version -ne "3.5.10") { throw "VERSION does not match the v0.2.0 packs." }

$Cache = Join-Path $Root ".cache/openssl-packs"
$FileName = "OpenSSL-$Version-$Platform.zip"
if (!$Archive) {
    $Archive = Join-Path $Cache $FileName
    New-Item -Path $Cache -ItemType Directory -Force | Out-Null
    $Url = "https://github.com/ZhaoLT2237/OpenMQTT-UE5/releases/download/v0.2.0/$FileName"
    Invoke-WebRequest -Uri $Url -UseBasicParsing -OutFile $Archive -TimeoutSec 300
}
if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne $Hashes[$Platform]) {
    throw "SHA-256 mismatch. No OpenSSL files have been installed."
}

# Only install the two target-specific directories. Never overwrite another platform.
$Stage = Join-Path $Cache ([guid]::NewGuid().ToString('N'))
Expand-Archive -LiteralPath $Archive -DestinationPath $Stage
$Source = Join-Path $Stage "ThirdParty/OpenSSL"
$Extension = if ($Platform -eq "Win64") { "lib" } else { "a" }
foreach ($Relative in @("include/$Platform/openssl/ssl.h", "include/$Platform/openssl/configuration.h",
                        "lib/$Platform/libssl.$Extension", "lib/$Platform/libcrypto.$Extension")) {
    if (!(Test-Path -LiteralPath (Join-Path $Source $Relative) -PathType Leaf)) { throw "Missing $Relative" }
}
foreach ($Part in @("include","lib")) {
    $Parent = Join-Path $Destination $Part
    New-Item -ItemType Directory -Path $Parent -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $Source "$Part/$Platform") -Destination $Parent -Recurse -Force
}
Write-Host "OpenSSL $Version installed for $Platform. Regenerate project files and rebuild the plugin."
