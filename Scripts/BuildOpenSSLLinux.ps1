#requires -Version 5.1
<#
.SYNOPSIS
    Cross-builds OpenSSL for Linux x64 / LinuxArm64 with the Unreal Linux toolchain.

.DESCRIPTION
    OpenSSL's Linux build wants a Unix shell and GNU make, which this Windows host does
    not have. The script assembles a minimal POSIX-ish environment:

      * git's sh + perl   (Unix semantics; its perl is missing a few pure-perl modules)
      * busybox-w32       (native Win32 shell + coreutils, no MSYS runtime, no fork storm)
      * Strawberry gmake  (GNU make)
      * a small PERL5LIB  (pure-perl modules copied out of Strawberry)

    Outputs are installed per platform:

        ThirdParty/OpenSSL/lib/Linux/lib{ssl,crypto}.a
        ThirdParty/OpenSSL/lib/LinuxArm64/lib{ssl,crypto}.a
        ThirdParty/OpenSSL/include/Linux/openssl/*.h
        ThirdParty/OpenSSL/include/LinuxArm64/openssl/*.h

    Each platform gets its own include tree because OpenSSL generates a platform
    specific configuration.h.

.PARAMETER Version
    OpenSSL LTS release. Default: 3.5.10.

.PARAMETER ToolchainRoot
    Unreal Linux toolchain root. Default: C:\UnrealToolchains\v22_clang-16.0.6-centos7.
#>
[CmdletBinding()]
param(
    [string]$Version = "3.5.10",
    [string]$ToolchainRoot = "C:\UnrealToolchains\v22_clang-16.0.6-centos7"
)

$ErrorActionPreference = "Stop"

$PluginRoot = Split-Path -Parent $PSScriptRoot
$Cache = Join-Path $PluginRoot ".cache"
$OpenSSLWork = Join-Path $Cache "openssl"
$SourceDir = Join-Path $OpenSSLWork "openssl-$Version"
$Archive = Join-Path $OpenSSLWork "openssl-$Version.tar.gz"
$Destination = Join-Path $PluginRoot "ThirdParty\OpenSSL"
$Perl5Lib = Join-Path $Cache "perl5lib"
$BusyboxDir = Join-Path $Cache "busybox"
$BusyboxBin = Join-Path $BusyboxDir "bin"
$Gmake = Join-Path $Cache "strawberry\perl\c\bin\gmake.exe"
$GitPerl = "C:/PROGRA~1/Git/usr/bin/perl.exe"
$GitSh = "C:\Program Files\Git\usr\bin\sh.exe"

if (-not (Test-Path $GitSh)) { throw "Git for Windows not found (need sh.exe)" }
if (-not (Test-Path $Gmake)) { throw "gmake not found at $Gmake (portable Strawberry Perl expected)" }
if (-not (Test-Path "$ToolchainRoot\x86_64-unknown-linux-gnu\bin\clang.exe")) {
    throw "Unreal Linux toolchain not found at $ToolchainRoot"
}

# --- OpenSSL source ---------------------------------------------------------
New-Item -ItemType Directory -Path $OpenSSLWork -Force | Out-Null
if (-not (Test-Path $Archive)) {
    $Url = "https://github.com/openssl/openssl/releases/download/openssl-$Version/openssl-$Version.tar.gz"
    Write-Host "Downloading $Url" -ForegroundColor Cyan
    Invoke-WebRequest -Uri $Url -OutFile $Archive -UseBasicParsing
}
if ($Version -eq "3.5.10" -and (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne "809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03") {
    throw "OpenSSL archive SHA-256 mismatch. Check the upstream release."
}
if (-not (Test-Path (Join-Path $SourceDir "Configure"))) {
    tar -xzf $Archive -C $OpenSSLWork
}

# --- busybox (native Win32 POSIX shell) -------------------------------------
New-Item -ItemType Directory -Path $BusyboxBin -Force | Out-Null
$BusyboxExe = Join-Path $BusyboxDir "busybox.exe"
if (-not (Test-Path $BusyboxExe)) {
    Write-Host "Downloading busybox-w32" -ForegroundColor Cyan
    Invoke-WebRequest -Uri "https://frippery.org/files/busybox/busybox.exe" -OutFile $BusyboxExe -UseBasicParsing
}
foreach ($Applet in @('sh','rm','cp','mv','mkdir','rmdir','chmod','ln','cat','sed','awk','grep','sort',
                      'uniq','head','tail','tr','cut','test','printf','echo','touch','uname','dirname',
                      'basename','expr','find','xargs','diff','tar','gzip','wc','id','which','env')) {
    Copy-Item $BusyboxExe (Join-Path $BusyboxBin "$Applet.exe") -Force
}

# --- pure-perl modules missing from git's perl ------------------------------
$StrawberryLib = Join-Path $Cache "strawberry\perl\perl\lib"
if (Test-Path $StrawberryLib) {
    New-Item -ItemType Directory -Path $Perl5Lib -Force | Out-Null
    foreach ($Item in @('ExtUtils', 'Pod', 'Getopt', 'Text', 'Locale', 'Params')) {
        $Source = Join-Path $StrawberryLib $Item
        if (Test-Path $Source) {
            Copy-Item $Source (Join-Path $Perl5Lib $Item) -Recurse -Force
        }
    }
}
if (-not (Test-Path (Join-Path $Perl5Lib "Params\Check.pm"))) {
    throw "PERL5LIB bootstrap failed: $Perl5Lib is missing Params::Check (portable Strawberry Perl required)"
}

function Build-OpenSSLArch {
    param(
        [string]$ArchName,
        [string]$OpenSSLTarget,
        [string]$Triple
    )

    $Toolchain = "C:/UnrealToolchains/v22_clang-16.0.6-centos7/$Triple"
    $Work = Join-Path $OpenSSLWork "build-$ArchName"

    Write-Host "=== Building OpenSSL $Version for $ArchName ($OpenSSLTarget) ===" -ForegroundColor Cyan

    if (Test-Path $Work) { Remove-Item $Work -Recurse -Force }
    Copy-Item $SourceDir $Work -Recurse -Force

    $ConfigureScript = Join-Path $OpenSSLWork "configure-$ArchName.sh"
    @"
#!/bin/sh
set -e
export PATH="/c/PROGRA~1/Git/usr/bin:$($Cache.Replace('\','/'))/strawberry/perl/c/bin:$($Cache.Replace('\','/'))/strawberry/perl/perl/bin:`$PATH"
export PERL5LIB=$($Perl5Lib.Replace('\','/'))
cd "$($Work.Replace('\','/'))"
perl ./Configure $OpenSSLTarget no-shared no-tests no-asm no-apps -fvisibility=hidden \
  CC="$Toolchain/bin/clang.exe --target=$Triple --sysroot=$Toolchain" \
  AR="$Toolchain/bin/llvm-ar.exe" RANLIB="$Toolchain/bin/llvm-ranlib.exe" NM="$Toolchain/bin/llvm-nm.exe" \
  --prefix=/tmp/openssl-$ArchName
"@ | Set-Content -Path $ConfigureScript -Encoding ASCII

    & $GitSh $ConfigureScript
    if ($LASTEXITCODE -ne 0) { throw "Configure failed for $ArchName" }

    $env:PATH = "$BusyboxBin;$($Cache)\strawberry\perl\c\bin;$env:PATH"
    $env:PERL5LIB = "/e/" + ($Perl5Lib.Substring(3).Replace('\', '/'))
    Push-Location $Work
    & $Gmake -j4 "SHELL=$($BusyboxBin.Replace('\','/'))/sh.exe" ".SHELLFLAGS=-c" "PERL=$GitPerl"
    $MakeExit = $LASTEXITCODE
    Pop-Location
    if ($MakeExit -ne 0) { throw "gmake failed for $ArchName" }

    $LibDir = Join-Path $Destination "lib\$ArchName"
    New-Item -ItemType Directory -Path $LibDir -Force | Out-Null
    Copy-Item (Join-Path $Work "libssl.a"), (Join-Path $Work "libcrypto.a") $LibDir -Force

    $IncludeDir = Join-Path $Destination "include\$ArchName"
    if (Test-Path $IncludeDir) { Remove-Item $IncludeDir -Recurse -Force }
    New-Item -ItemType Directory -Path $IncludeDir -Force | Out-Null
    Copy-Item (Join-Path $Work "include\openssl") (Join-Path $IncludeDir "openssl") -Recurse -Force

    Write-Host "  installed to $LibDir" -ForegroundColor Green
}

Build-OpenSSLArch -ArchName "Linux" -OpenSSLTarget "linux-x86_64" -Triple "x86_64-unknown-linux-gnu"
Build-OpenSSLArch -ArchName "LinuxArm64" -OpenSSLTarget "linux-aarch64" -Triple "aarch64-unknown-linux-gnueabi"
Copy-Item (Join-Path $SourceDir "LICENSE.txt") $Destination -Force

Write-Host "Done. Linux and LinuxArm64 OpenSSL installed under $Destination" -ForegroundColor Green
