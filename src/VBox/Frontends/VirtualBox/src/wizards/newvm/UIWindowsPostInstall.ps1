# $Id$
# Windows guest post-install payload runner (Windows PowerShell 5.1).
# Copyright (C) 2026 Oracle and/or its affiliates.
# SPDX-License-Identifier: GPL-3.0-only

param([string] $PayloadRoot)
$ErrorActionPreference = 'Stop'

# Files copied from optical media should be editable in their guest destination.
function Copy-NaveboxPayloadFile([string] $Source, [string] $Target) {
    [IO.File]::Copy($Source, $Target, $false)
    $attributes = [IO.File]::GetAttributes($Target)
    [IO.File]::SetAttributes($Target, ($attributes -band (-bnot [IO.FileAttributes]::ReadOnly)))
}

# This script runs only inside the new guest at its first unattended sign-in.
function Receive-NaveboxFile([string] $Address, [string] $Path) {
    for ($attempt = 0; $attempt -lt 3; $attempt++) {
        $response = $null
        $inputStream = $null
        $outputStream = $null
        try {
            $uri = [Uri] $Address
            for ($redirect = 0; $redirect -le 5; $redirect++) {
                if ($uri.Scheme -ne 'https' -or $uri.UserInfo -or $uri.Fragment) {
                    throw 'Download requires HTTPS without credentials or fragments'
                }
                $request = [Net.HttpWebRequest]::Create($uri)
                $request.AllowAutoRedirect = $false
                $request.Timeout = 120000
                $request.ReadWriteTimeout = 120000
                $response = $request.GetResponse()
                $status = [int] $response.StatusCode
                if ($status -in @(301, 302, 303, 307, 308)) {
                    $location = $response.Headers['Location']
                    if (!$location -or $redirect -eq 5) { throw 'Too many download redirects' }
                    $uri = [Uri]::new($uri, $location)
                    $response.Close()
                    $response = $null
                    continue
                }
                if ($status -ne 200 -or $response.ContentLength -gt 2147483648) {
                    throw 'Invalid download response or file larger than 2 GiB'
                }
                break
            }
            $inputStream = $response.GetResponseStream()
            $outputStream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew)
            $buffer = New-Object byte[] 1048576
            [long] $total = 0
            while (($count = $inputStream.Read($buffer, 0, $buffer.Length)) -gt 0) {
                $total += $count
                if ($total -gt 2147483648) { throw 'Download exceeds 2 GiB' }
                $outputStream.Write($buffer, 0, $count)
            }
            if ($total -eq 0 -or ($response.ContentLength -ge 0 -and $total -ne $response.ContentLength)) {
                throw 'Incomplete or empty download'
            }
            return
        } catch {
            if ($attempt -eq 2) { throw 'Download failed after three attempts; check the URL and guest network' }
        } finally {
            if ($outputStream) { $outputStream.Dispose() }
            if ($inputStream) { $inputStream.Dispose() }
            if ($response) { $response.Close() }
        }
        if ([IO.File]::Exists($Path)) { [IO.File]::Delete($Path) }
        Start-Sleep -Seconds (2 * ($attempt + 1))
    }
}

$manifest = [IO.File]::ReadAllText((Join-Path $PayloadRoot 'manifest.json')) | ConvertFrom-Json
if ($manifest.version -ne 1 -or !$manifest.id -or @($manifest.items).Count -gt 32) {
    throw 'Unsupported post-install manifest'
}
$stateDirectory = Join-Path $env:LOCALAPPDATA ('Navebox\Setup\' + $manifest.id)
[IO.Directory]::CreateDirectory($stateDirectory) | Out-Null
$desktop = [Environment]::GetFolderPath('DesktopDirectory')
$destinations = @($desktop, [Environment]::GetFolderPath('CommonDesktopDirectory'), (Join-Path $env:USERPROFILE 'Downloads'))
$report = Join-Path $desktop ('Navebox setup ' + $manifest.id.Substring(0, 8) + '.txt')
$results = @()
$hadFailure = $false
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

for ($index = 0; $index -lt @($manifest.items).Count; $index++) {
    $item = $manifest.items[$index]
    $temporary = $null
    $checkpoint = Join-Path $stateDirectory ($index.ToString() + '.done')
    try {
        if ([IO.File]::Exists($checkpoint)) {
            $results += ('Already completed: ' + $item.name)
            continue
        }
        if ($item.chrome) {
            & ([scriptblock]::Create([IO.File]::ReadAllText((Join-Path $PayloadRoot 'chrome.ps1')))) $stateDirectory
            [IO.File]::WriteAllText($checkpoint, 'Completed')
            $results += 'Completed: Google Chrome'
            continue
        }
        if ($item.destination -notin @(0, 1, 2) -or !$item.name -or $item.name -match '[<>:"/\\|?*\x00-\x1f]' -or
            $item.name -match '[. ]$' -or $item.name -match '^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$)') {
            throw 'Invalid destination'
        }
        $base = $destinations[$item.destination]
        if (!$base) { throw 'Windows destination folder is unavailable' }
        [IO.Directory]::CreateDirectory($base) | Out-Null
        $target = Join-Path $base $item.name
        if (Test-Path -LiteralPath $target) { throw 'Destination already exists; existing data was preserved' }
        if ($item.download) {
            $temporary = Join-Path $base ('.navebox-' + [Guid]::NewGuid().ToString() + '.partial')
            Receive-NaveboxFile $item.source $temporary
            $source = $temporary
        } else {
            $source = Join-Path $PayloadRoot $item.source
        }
        if ($item.sha256) {
            if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $item.sha256) {
                throw 'SHA-256 verification failed'
            }
        } elseif ($item.install -and $item.download) {
            throw 'Downloaded installers require a SHA-256 hash'
        }
        if ($item.folder) {
            [IO.Directory]::CreateDirectory($target) | Out-Null
            foreach ($entry in $item.entries) {
                if (!$entry.path -or [IO.Path]::IsPathRooted($entry.path) -or $entry.path -match '(^|[/\\])\.\.([/\\]|$)') {
                    throw 'Invalid relative payload path'
                }
                $entryTarget = Join-Path $target $entry.path
                if ($entry.folder) {
                    [IO.Directory]::CreateDirectory($entryTarget) | Out-Null
                } else {
                    Copy-NaveboxPayloadFile (Join-Path $PayloadRoot $entry.source) $entryTarget
                }
            }
        } else {
            Copy-NaveboxPayloadFile $source $target
        }
        if ($item.install) {
            $extension = [IO.Path]::GetExtension($target).ToLowerInvariant()
            if ($extension -eq '.msi') {
                $arguments = '/i "' + $target + '" /qn /norestart ' + $item.arguments
                $process = Start-Process -FilePath (Join-Path $env:SystemRoot 'System32\msiexec.exe') -ArgumentList $arguments -Wait -PassThru
            } elseif ($extension -eq '.exe' -and $item.arguments) {
                $process = Start-Process -FilePath $target -ArgumentList $item.arguments -WorkingDirectory $base -Wait -PassThru
            } else {
                throw 'Unsupported installer or missing silent arguments'
            }
            if ($process.ExitCode -notin @(0, 1641, 3010)) {
                throw ('Installer returned exit code ' + $process.ExitCode)
            }
            if ($process.ExitCode -in @(1641, 3010)) {
                $results += ('Restart required: ' + $item.name)
            }
        }
        [IO.File]::WriteAllText($checkpoint, 'Completed')
        $results += ('Completed: ' + $item.name)
    } catch {
        $hadFailure = $true
        $results += ('Failed: ' + $item.name + ' - ' + $_.Exception.Message)
    } finally {
        if ($temporary -and [IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) }
    }
}
[IO.File]::WriteAllLines($report, [string[]] $results, [Text.Encoding]::UTF8)
if ($env:MY_LOG_FILE) { Add-Content -LiteralPath $env:MY_LOG_FILE -Value $results }
if ($hadFailure) { throw ('Some post-install items failed. See ' + $report) }
