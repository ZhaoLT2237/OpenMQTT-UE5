#requires -Version 5.1
<#
.SYNOPSIS
    Builds a pinned OpenSSL for the plugin and installs it into ThirdParty/OpenSSL.

.DESCRIPTION
    Produces a static (no-shared, no-asm) VC-WIN64A build and lays it out exactly as
    OpenMQTTRuntime.Build.cs expects:

        ThirdParty/OpenSSL/include/Win64/openssl/*.h
        ThirdParty/OpenSSL/lib/Win64/libssl.lib, libcrypto.lib
        ThirdParty/OpenSSL/bin/openssl.exe
        ThirdParty/OpenSSL/VERSION

    Modular Win64 builds use this copy. Monolithic Win64 games use the engine's
    matching headers and libraries to avoid duplicate symbols in the executable.

.PARAMETER Version
    OpenSSL LTS release to build. Default: 3.5.10.

.PARAMETER Proxy
    Optional HTTP proxy for the download, e.g. http://127.0.0.1:7897.

.PARAMETER Perl
    Path to a native Windows perl.exe. A portable Strawberry Perl under
    .cache/strawberry is used when present; otherwise perl from PATH.

.EXAMPLE
    pwsh ./Scripts/BuildOpenSSL.ps1
#>
[CmdletBinding()]
param(
    [string]$Version = "3.5.10",
    [string]$Proxy = "",
    [string]$Perl = ""
)

$ErrorActionPreference = "Stop"

$PluginRoot = Split-Path -Parent $PSScriptRoot
$WorkDir = Join-Path $PluginRoot ".cache\openssl"
$SourceDir = Join-Path $WorkDir "openssl-$Version"
$InstallDir = Join-Path $WorkDir "install"
$Archive = Join-Path $WorkDir "openssl-$Version.tar.gz"
$Destination = Join-Path $PluginRoot "ThirdParty\OpenSSL"
$Url = "https://github.com/openssl/openssl/releases/download/openssl-$Version/openssl-$Version.tar.gz"

New-Item -ItemType Directory -Path $WorkDir -Force | Out-Null

if (-not (Test-Path $Archive)) {
    Write-Host "Downloading $Url" -ForegroundColor Cyan
    $Request = @{ Uri = $Url; OutFile = $Archive; UseBasicParsing = $true; TimeoutSec = 600 }
    if ($Proxy) { $Request.Proxy = $Proxy }
    Invoke-WebRequest @Request
}

if ($Version -eq "3.5.10" -and (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne "809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03") {
    throw "OpenSSL archive SHA-256 mismatch. Check the upstream release."
}
if (-not (Test-Path (Join-Path $SourceDir "Configure"))) {
    Write-Host "Extracting..." -ForegroundColor Cyan
    tar -xzf $Archive -C $WorkDir
}

if (-not $Perl) {
    $Portable = Join-Path $PluginRoot ".cache\strawberry\perl\perl\bin\perl.exe"
    if (Test-Path $Portable) { $Perl = $Portable }
    else { $Perl = (Get-Command perl -ErrorAction Stop).Source }
}

$PerlDir = Split-Path -Parent $Perl
$VcVars = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if (-not (Test-Path $VcVars)) { throw "vcvars64.bat not found: $VcVars" }

$Batch = Join-Path $WorkDir "build.bat"
@"
@echo off
call "$VcVars" >nul
if errorlevel 1 exit /b 2
set "PATH=$PerlDir;%PATH%"
cd /d "$SourceDir"
perl Configure VC-WIN64A no-shared no-tests no-asm --prefix="$InstallDir" || exit /b 3
nmake || exit /b 4
nmake install_sw || exit /b 5
exit /b 0
"@ | Set-Content -Path $Batch -Encoding ASCII

Write-Host "Building OpenSSL $Version (this takes several minutes)..." -ForegroundColor Cyan
cmd /c "`"$Batch`""
if ($LASTEXITCODE -ne 0) { throw "OpenSSL build failed (exit $LASTEXITCODE)" }

New-Item -ItemType Directory -Path (Join-Path $Destination "lib\Win64"), (Join-Path $Destination "bin"), (Join-Path $Destination "include\Win64") -Force | Out-Null
$DestinationInclude = Join-Path $Destination "include\Win64"
if (Test-Path (Join-Path $DestinationInclude "openssl")) { Remove-Item (Join-Path $DestinationInclude "openssl") -Recurse -Force }
Copy-Item (Join-Path $InstallDir "include\openssl") (Join-Path $DestinationInclude "openssl") -Recurse -Force
Copy-Item (Join-Path $InstallDir "lib\libssl.lib"), (Join-Path $InstallDir "lib\libcrypto.lib") (Join-Path $Destination "lib\Win64") -Force
Copy-Item (Join-Path $InstallDir "bin\openssl.exe") (Join-Path $Destination "bin") -Force
Copy-Item (Join-Path $SourceDir "LICENSE.txt") $Destination -Force
Set-Content -Path (Join-Path $Destination "VERSION") -Value $Version -Encoding ASCII

Write-Host "Installed OpenSSL $Version into $Destination" -ForegroundColor Green
& (Join-Path $Destination "bin\openssl.exe") version
