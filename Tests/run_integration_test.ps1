#requires -Version 5.1
<#
.SYNOPSIS
    Runs the OpenMQTT automation tests in a headless Unreal Editor.

.DESCRIPTION
    Starts the two Python test brokers (normal on 18830, drop-once on 18831), runs the
    editor with the automation filter, watches the log for the explicit PASS/FAIL markers
    and terminates the editor if it lingers on shutdown.

.EXAMPLE
    pwsh ./Tests/run_integration_test.ps1 -Project ../MyProject/MyProject.uproject
#>
[CmdletBinding()]
param(
    [string]$Editor = "C:\Users\zlt\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe",
    [Parameter(Mandatory = $true)][string]$Project,
    [string]$Python = "",
    [string]$Filter = "OpenMQTT",
    [int]$TimeoutSeconds = 480
)

$ErrorActionPreference = "Stop"

$ProjectPath = (Resolve-Path $Project).Path
$LogDir = Join-Path (Split-Path $ProjectPath) "Saved\Logs"
New-Item -ItemType Directory -Path $LogDir -Force | Out-Null
$StdOut = Join-Path $LogDir "automation-stdout.log"
$StdErr = Join-Path $LogDir "automation-stderr.log"
$BrokerScript = Join-Path $PSScriptRoot "mini_broker.py"
$PluginRoot = Split-Path -Parent $PSScriptRoot
$OpenSSL = Join-Path $PluginRoot "ThirdParty\OpenSSL\bin\openssl.exe"

# Test PKI: CA1, an untrusted CA2, server / wrong-host / client certificates.
$CertDir = Join-Path $PluginRoot "Tests\certs"
$CaPath = Join-Path $CertDir "ca.crt"
if (-not (Test-Path $CaPath)) {
    Write-Host "Generating the TLS test PKI..." -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot "gen_certs.ps1") -OpenSSL $OpenSSL -OutputDir $CertDir
}

$env:OPENMQTT_TLS_DIR = $CertDir
$ServerCert = Join-Path $CertDir "server.crt"
$ServerKey = Join-Path $CertDir "server.key"
$WrongHostCert = Join-Path $CertDir "wronghost.crt"
$WrongHostKey = Join-Path $CertDir "wronghost.key"
$ExpiredCert = Join-Path $CertDir "expired.crt"
$ExpiredKey = Join-Path $CertDir "expired.key"
$IncompleteCert = Join-Path $CertDir "incomplete.crt"
$IncompleteKey = Join-Path $CertDir "incomplete.key"

if (-not $Python) {
    $PythonCommand = Get-Command python -ErrorAction SilentlyContinue
    if ($PythonCommand) {
        $Python = $PythonCommand.Source
    }
    else {
        $Python = "C:\Users\zlt\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe"
    }
}

if (-not (Test-Path $Python)) { throw "Python not found: $Python" }
if (-not (Test-Path $BrokerScript)) { throw "Broker script not found: $BrokerScript" }

$BrokerConfigs = @(
    @{ Port = 18830; Extra = @() },
    @{ Port = 18831; Extra = @('--drop-once') },
    @{ Port = 18883; Extra = @('--tls-cert', "`"$ServerCert`"", '--tls-key', "`"$ServerKey`"") },
    @{ Port = 18885; Extra = @('--tls-cert', "`"$WrongHostCert`"", '--tls-key', "`"$WrongHostKey`"") },
    @{ Port = 18886; Extra = @('--tls-cert', "`"$ServerCert`"", '--tls-key', "`"$ServerKey`"",
                               '--tls-ca', "`"$CaPath`"") },
    @{ Port = 18887; Extra = @('--tls-cert', "`"$ExpiredCert`"", '--tls-key', "`"$ExpiredKey`"") },
    @{ Port = 18888; Extra = @('--tls-cert', "`"$IncompleteCert`"", '--tls-key', "`"$IncompleteKey`"") }
)

$Brokers = @()
foreach ($Config in $BrokerConfigs) {
    $BrokerArgs = @("`"$BrokerScript`"", "--port", $Config.Port, "--verbose") + $Config.Extra
    $Brokers += Start-Process -FilePath $Python -ArgumentList ($BrokerArgs -join ' ') `
        -RedirectStandardOutput (Join-Path $LogDir "broker-$($Config.Port).log") `
        -RedirectStandardError (Join-Path $LogDir "broker-$($Config.Port).err") `
        -PassThru -WindowStyle Hidden
}

Remove-Item $StdOut -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 2

$EditorProcess = $null
try {
    $Arguments = "`"$ProjectPath`" -unattended -nop4 -nosplash -nullrhi -NoSound " +
        "-ExecCmds=`"Automation RunTests $Filter`" -TestExit=`"Automation Test Queue Empty`" " +
        "-stdout -FullStdOutLogOutput"

    Write-Host "Starting headless editor..." -ForegroundColor Cyan
    $EditorProcess = Start-Process -FilePath $Editor -ArgumentList $Arguments `
        -RedirectStandardOutput $StdOut -RedirectStandardError $StdErr -PassThru -WindowStyle Hidden

    $Deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Get-Date) -lt $Deadline) {
        if ($EditorProcess.HasExited) { break }
        if (Test-Path $StdOut) {
            $Passed = @(Select-String -Path $StdOut -Pattern 'OPENMQTT_INTEGRATION_TEST_PASS' -ErrorAction SilentlyContinue)
            $Failed = @(Select-String -Path $StdOut -Pattern 'OPENMQTT_INTEGRATION_TEST_FAIL' -ErrorAction SilentlyContinue)
            if (($Passed.Count + $Failed.Count) -ge 13) {
                Start-Sleep -Seconds 2
                break
            }
        }
        Start-Sleep -Milliseconds 1000
    }
}
finally {
    if ($EditorProcess -and -not $EditorProcess.HasExited) {
        Stop-Process -Id $EditorProcess.Id -Force -ErrorAction SilentlyContinue
    }
    foreach ($Broker in $Brokers) {
        Stop-Process -Id $Broker.Id -Force -ErrorAction SilentlyContinue
    }
}

Write-Host ""
Write-Host "=== Automation result ===" -ForegroundColor Cyan
if (Test-Path $StdOut) {
    $Results = @(Select-String -Path $StdOut -Pattern 'OPENMQTT_INTEGRATION_TEST_(PASS|FAIL)' -ErrorAction SilentlyContinue)
    if ($Results.Count -eq 0) {
        Write-Host "No marker found. Check $StdOut" -ForegroundColor Yellow
    }
    foreach ($Result in $Results) {
        $IsFail = $Result.Line -match 'FAIL'
        $Color = if ($IsFail) { "Red" } else { "Green" }
        Write-Host $Result.Line.Trim() -ForegroundColor $Color
    }
}
else {
    Write-Host "Log not found: $StdOut" -ForegroundColor Yellow
}

Write-Host ""
Write-Host "=== UE errors ===" -ForegroundColor Cyan
if (Test-Path $StdOut) {
    $Errors = @(Select-String -Path $StdOut -Pattern 'LogAutomationController: Error:|LogOpenMqttImpl: Error:' -ErrorAction SilentlyContinue)
    if ($Errors.Count -eq 0) { Write-Host "none" }
    foreach ($Error in $Errors) { Write-Host $Error.Line.Trim() -ForegroundColor Red }
}
