# Maintainers only. Share the pinned archive and exact byte-level transformations.
[CmdletBinding()]
param(
    [string]$Version = "1.3.16",
    [switch]$WithTls,
    [switch]$Check,
    [string]$Python = "python"
)

$ErrorActionPreference = "Stop"
$Options = @("--version", $Version)
if ($Check) { $Options += "--check" }
if ($WithTls) { $Options += "--with-tls" }
& $Python (Join-Path $PSScriptRoot "SyncPaho.py") @Options
if ($LASTEXITCODE -ne 0) { throw "Paho verification or update failed" }
