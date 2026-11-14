# $Id$
# Silent Google Chrome installation inside an unattended Windows guest.
# Copyright (C) 2026 Oracle and/or its affiliates.
# SPDX-License-Identifier: GPL-3.0-only

param([string] $StateDirectory)
$ErrorActionPreference = 'Stop'

function Test-NaveboxGoogleSignature([string] $Path) {
    $signature = Get-AuthenticodeSignature -LiteralPath $Path
    return $signature.Status -eq 'Valid' -and $signature.SignerCertificate -and
        $signature.SignerCertificate.GetNameInfo([Security.Cryptography.X509Certificates.X509NameType]::SimpleName, $false) -eq 'Google LLC' -and
        $signature.SignerCertificate.Subject -match '(^|,\s*)O=Google LLC(,|$)'
}

$chromePaths = @()
foreach ($base in @($env:ProgramFiles, ${env:ProgramFiles(x86)})) {
    if ($base) { $chromePaths += Join-Path $base 'Google\Chrome\Application\chrome.exe' }
}
foreach ($path in $chromePaths) {
    if ([IO.File]::Exists($path) -and (Test-NaveboxGoogleSignature $path)) {
        return
    }
}

if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64' -or $env:PROCESSOR_ARCHITEW6432 -eq 'ARM64') {
    throw 'The bundled Chrome preset currently supports x86/x64 Windows guests'
}
$address = if ([Environment]::Is64BitOperatingSystem) {
    'https://dl.google.com/dl/chrome/install/googlechromestandaloneenterprise64.msi'
} else {
    'https://dl.google.com/dl/chrome/install/googlechromestandaloneenterprise.msi'
}
$installer = Join-Path $StateDirectory ('Chrome-' + [Guid]::NewGuid().ToString() + '.msi')
$installerLog = Join-Path $StateDirectory 'chrome-install.log'
try {
    Receive-NaveboxFile $address $installer
    if (!(Test-NaveboxGoogleSignature $installer)) {
        throw 'Chrome installer signature is invalid or its publisher is not Google LLC'
    }
    $arguments = '/i "' + $installer + '" /qn /norestart /L*v "' + $installerLog + '"'
    $process = Start-Process -FilePath (Join-Path $env:SystemRoot 'System32\msiexec.exe') -ArgumentList $arguments -Wait -PassThru
    if ($process.ExitCode -notin @(0, 1641, 3010)) {
        throw ('Chrome MSI returned exit code ' + $process.ExitCode + '; see ' + $installerLog)
    }
    $installed = $false
    foreach ($path in $chromePaths) {
        if ([IO.File]::Exists($path) -and (Test-NaveboxGoogleSignature $path)) { $installed = $true }
    }
    if (!$installed) { throw ('Chrome MSI finished but a signed Chrome installation was not found; see ' + $installerLog) }
    if ($process.ExitCode -in @(1641, 3010)) { Add-Content -LiteralPath $installerLog -Value 'Restart required.' }
} finally {
    if ([IO.File]::Exists($installer)) { [IO.File]::Delete($installer) }
}
