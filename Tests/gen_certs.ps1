#requires -Version 5.1
<#
.SYNOPSIS
    Generates the throwaway PKI used by the TLS integration tests.

.DESCRIPTION
    Creates, under Tests/certs:

        ca / ca2                  a trusted CA and a second CA the client must NOT trust
        root -> intermediate      a two level chain
        server                    SAN IP:127.0.0.1,DNS:localhost, signed by ca
        wronghost                 SAN DNS:wronghost.example only, signed by ca
        client                    extendedKeyUsage=clientAuth, signed by ca
        expired                   valid-looking cert signed by ca with a past validity window
        incomplete                leaf signed by the intermediate; the broker serves no chain

    Everything is short-lived test material and is gitignored.
#>
[CmdletBinding()]
param(
    [string]$OpenSSL = "",
    [string]$OutputDir = ""
)

$ErrorActionPreference = "Stop"

$PluginRoot = Split-Path -Parent $PSScriptRoot
if (-not $OpenSSL) { $OpenSSL = Join-Path $PluginRoot "ThirdParty\OpenSSL\bin\openssl.exe" }
if (-not $OutputDir) { $OutputDir = Join-Path $PSScriptRoot "certs" }
if (-not (Test-Path $OpenSSL)) { throw "openssl.exe not found: $OpenSSL" }

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$UnixDir = $OutputDir.Replace('\', '/')

function Invoke-OpenSSL {
    param([string[]]$Arguments, [string]$What)
    $Previous = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $OpenSSL @Arguments 2>&1 | Out-Null
    $Exit = $LASTEXITCODE
    $ErrorActionPreference = $Previous
    if ($Exit -ne 0) { throw "openssl failed ($What), exit $Exit" }
}

function New-Ca {
    param([string]$Name, [string]$Subject)
    $Config = Join-Path $OutputDir "$Name-ca.cnf"
    @"
[req]
distinguished_name = dn
x509_extensions = v3
prompt = no

[dn]
CN = $Subject

[v3]
basicConstraints = critical,CA:TRUE
keyUsage = critical,keyCertSign,cRLSign
"@ | Set-Content -Path $Config -Encoding ASCII

    Invoke-OpenSSL -What "create CA $Name" -Arguments @(
        "req", "-x509", "-newkey", "rsa:2048", "-nodes",
        "-keyout", (Join-Path $OutputDir "$Name.key"),
        "-out", (Join-Path $OutputDir "$Name.crt"),
        "-days", "3650", "-config", $Config
    )
}

function New-Csr {
    param([string]$Name, [string]$CommonName)
    $Config = Join-Path $OutputDir "$Name-req.cnf"
    @"
[req]
distinguished_name = dn
prompt = no

[dn]
CN = $CommonName
"@ | Set-Content -Path $Config -Encoding ASCII

    Invoke-OpenSSL -What "create CSR $Name" -Arguments @(
        "req", "-new", "-newkey", "rsa:2048", "-nodes",
        "-keyout", (Join-Path $OutputDir "$Name.key"),
        "-out", (Join-Path $OutputDir "$Name.csr"),
        "-config", $Config
    )
}

function Sign-Csr {
    param(
        [string]$Name,
        [string]$CaName,
        [string]$San,
        [string]$ExtendedKeyUsage,
        [string]$BasicConstraints = "critical,CA:FALSE",
        [string]$KeyUsage = "critical,digitalSignature,keyEncipherment"
    )

    $ExtConfig = Join-Path $OutputDir "$Name-ext.cnf"
    @"
[v3]
basicConstraints = $BasicConstraints
keyUsage = $KeyUsage
extendedKeyUsage = $ExtendedKeyUsage
subjectAltName = $San
"@ | Set-Content -Path $ExtConfig -Encoding ASCII

    Invoke-OpenSSL -What "sign $Name with $CaName" -Arguments @(
        "x509", "-req", "-in", (Join-Path $OutputDir "$Name.csr"),
        "-CA", (Join-Path $OutputDir "$CaName.crt"), "-CAkey", (Join-Path $OutputDir "$CaName.key"),
        "-CAcreateserial", "-out", (Join-Path $OutputDir "$Name.crt"),
        "-days", "3650", "-extfile", $ExtConfig, "-extensions", "v3"
    )
}

# --- CAs --------------------------------------------------------------------
New-Ca -Name "ca" -Subject "OpenMQTT Test CA"
New-Ca -Name "ca2" -Subject "OpenMQTT Other CA"
New-Ca -Name "root" -Subject "OpenMQTT Root CA"

# Intermediate CA, signed by root.
New-Csr -Name "intermediate" -CommonName "OpenMQTT Intermediate CA"
$IntExt = Join-Path $OutputDir "intermediate-ext.cnf"
@"
[v3]
basicConstraints = critical,CA:TRUE,pathlen:0
keyUsage = critical,keyCertSign,cRLSign
"@ | Set-Content -Path $IntExt -Encoding ASCII
Invoke-OpenSSL -What "sign intermediate with root" -Arguments @(
    "x509", "-req", "-in", (Join-Path $OutputDir "intermediate.csr"),
    "-CA", (Join-Path $OutputDir "root.crt"), "-CAkey", (Join-Path $OutputDir "root.key"),
    "-CAcreateserial", "-out", (Join-Path $OutputDir "intermediate.crt"),
    "-days", "3650", "-extfile", $IntExt, "-extensions", "v3"
)

# --- Leaf certificates ------------------------------------------------------
New-Csr -Name "server" -CommonName "localhost"
Sign-Csr -Name "server" -CaName "ca" -San "IP:127.0.0.1,DNS:localhost" -ExtendedKeyUsage "serverAuth"

New-Csr -Name "wronghost" -CommonName "wronghost.example"
Sign-Csr -Name "wronghost" -CaName "ca" -San "DNS:wronghost.example" -ExtendedKeyUsage "serverAuth"

New-Csr -Name "client" -CommonName "openmqtt-client"
Sign-Csr -Name "client" -CaName "ca" -San "DNS:openmqtt-client" -ExtendedKeyUsage "clientAuth"

# Leaf signed by the intermediate. Only this leaf is served, so a client that
# trusts root alone cannot build the chain.
New-Csr -Name "incomplete" -CommonName "localhost"
Sign-Csr -Name "incomplete" -CaName "intermediate" -San "IP:127.0.0.1,DNS:localhost" -ExtendedKeyUsage "serverAuth"

# --- Expired certificate ----------------------------------------------------
# openssl req/x509 cannot backdate, so issue through `openssl ca` with an explicit
# past validity window.
$CaDb = Join-Path $OutputDir "ca-db"
New-Item -ItemType Directory -Path (Join-Path $CaDb "newcerts") -Force | Out-Null
# Must be a truly empty file: a stray CRLF makes OpenSSL's TXT_DB parser fail.
[System.IO.File]::WriteAllBytes((Join-Path $CaDb "index.txt"), [byte[]]@())
Set-Content -Path (Join-Path $CaDb "serial") -Value "1000" -Encoding ASCII
$CaConf = Join-Path $OutputDir "ca-issue.cnf"
$UnixDb = $CaDb.Replace('\', '/')
@"
[ca]
default_ca = CA_default

[CA_default]
dir = $UnixDb
database = `$dir/index.txt
new_certs_dir = `$dir/newcerts
certificate = $UnixDir/ca.crt
private_key = $UnixDir/ca.key
serial = `$dir/serial
default_md = sha256
policy = policy_any
unique_subject = no
copy_extensions = none

[policy_any]
commonName = supplied
"@ | Set-Content -Path $CaConf -Encoding ASCII

New-Csr -Name "expired" -CommonName "localhost"
$ExpiredExt = Join-Path $OutputDir "expired-ext.cnf"
@"
[v3]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = IP:127.0.0.1,DNS:localhost
"@ | Set-Content -Path $ExpiredExt -Encoding ASCII

Invoke-OpenSSL -What "issue expired certificate" -Arguments @(
    "ca", "-batch", "-config", $CaConf,
    "-in", (Join-Path $OutputDir "expired.csr"),
    "-out", (Join-Path $OutputDir "expired.crt"),
    "-startdate", "20200101000000Z", "-enddate", "20200102000000Z",
    "-extfile", $ExpiredExt, "-extensions", "v3", "-notext"
)

Remove-Item (Join-Path $OutputDir "*.csr") -Force -ErrorAction SilentlyContinue
Write-Host "Test PKI generated in $OutputDir" -ForegroundColor Green
