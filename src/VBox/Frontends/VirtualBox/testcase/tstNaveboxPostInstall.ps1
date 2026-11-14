# $Id$
# Isolated Windows PowerShell 5.1 payload-runner regression tests.
# Copyright (C) 2026 Oracle and/or its affiliates.
# SPDX-License-Identifier: GPL-3.0-only

param([Parameter(Mandatory = $true)][string] $ScratchRoot)
$ErrorActionPreference = 'Stop'
$scriptPath = Join-Path $PSScriptRoot '..\src\wizards\newvm\UIWindowsPostInstall.ps1'
$tokens = $null
$parseErrors = $null
[Management.Automation.Language.Parser]::ParseFile($scriptPath, [ref] $tokens, [ref] $parseErrors) | Out-Null
if ($parseErrors.Count) { throw ($parseErrors | Out-String) }
$chromeScriptPath = Join-Path $PSScriptRoot '..\..\..\..\..\post-install\install_chrome.ps1'
[Management.Automation.Language.Parser]::ParseFile($chromeScriptPath, [ref] $tokens, [ref] $parseErrors) | Out-Null
if ($parseErrors.Count) { throw ($parseErrors | Out-String) }
$root = Join-Path ([IO.Path]::GetFullPath($ScratchRoot)) ([Guid]::NewGuid().ToString())
$media = Join-Path $root 'media'
$desktop = Join-Path $root 'Desktop'
$publicDesktop = Join-Path $root 'Public Desktop'
$profile = Join-Path $root 'Profile'
foreach ($path in @($media, $desktop, $publicDesktop, $profile)) { [IO.Directory]::CreateDirectory($path) | Out-Null }

# Redirect the fixed known-folder expressions in memory. Production code has no test-mode switch.
$runner = [IO.File]::ReadAllText($scriptPath)
$runner = $runner.Replace("[Environment]::GetFolderPath('DesktopDirectory')", "'" + $desktop.Replace("'", "''") + "'")
$runner = $runner.Replace("[Environment]::GetFolderPath('CommonDesktopDirectory')", "'" + $publicDesktop.Replace("'", "''") + "'")
$script:launches = @()
function Start-Process {
    param($FilePath, $ArgumentList, $WorkingDirectory, [switch] $Wait, [switch] $PassThru)
    $script:launches += [pscustomobject] @{ path = $FilePath; arguments = $ArgumentList }
    if ($ArgumentList -match '\\Chrome-[0-9a-f-]{36}\.msi"') {
        if ($script:chromeExitCode -eq 0) {
            $chrome = Join-Path $env:ProgramFiles 'Google\Chrome\Application\chrome.exe'
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($chrome)) | Out-Null
            [IO.File]::WriteAllText($chrome, 'mock Chrome; never executed')
        }
        return [pscustomobject] @{ ExitCode = $script:chromeExitCode }
    }
    return [pscustomobject] @{ ExitCode = $(if ($FilePath.EndsWith('app.exe')) { 3010 } else { 0 }) }
}
function Start-Sleep { param($Seconds) }
function Get-AuthenticodeSignature {
    param($LiteralPath)
    $certificate = [pscustomobject] @{ Subject = ('CN=' + $script:chromePublisher + ', O=' + $script:chromePublisher + ', C=US') }
    $certificate | Add-Member ScriptMethod GetNameInfo { param($Kind, $Issuer) return $script:chromePublisher }
    return [pscustomobject] @{ Status = $script:chromeSignatureStatus; SignerCertificate = $certificate }
}
function New-TestRequest($Uri) {
    $script:requests += $Uri.AbsoluteUri
    $response = [pscustomobject] @{ StatusCode = 200; ContentLength = 8; Headers = @{} }
    if ($Uri.AbsolutePath -eq '/redirect') {
        $response.StatusCode = 302
        $response.Headers.Location = 'https://example.test/file'
    }
    if ($Uri.AbsolutePath -eq '/downgrade') {
        $response.StatusCode = 302
        $response.Headers.Location = 'http://example.test/file'
    }
    $response | Add-Member ScriptMethod GetResponseStream { return [IO.MemoryStream]::new([Text.Encoding]::UTF8.GetBytes('snapshot')) }
    $response | Add-Member ScriptMethod Close {}
    $request = [pscustomobject] @{ AllowAutoRedirect = $false; Timeout = 0; ReadWriteTimeout = 0; Response = $response }
    $request | Add-Member ScriptMethod GetResponse { return $this.Response }
    return $request
}
function Assert-True([bool] $Condition, [string] $Message) { if (!$Condition) { throw $Message } }
function New-ItemData([string] $Source, [string] $Name, [int] $Destination = 0) {
    return [ordered] @{ source = $Source; name = $Name; destination = $Destination; folder = $false;
        download = $false; install = $false; arguments = ''; sha256 = '' }
}

$savedLocal = $env:LOCALAPPDATA
$savedProfile = $env:USERPROFILE
$savedLog = $env:MY_LOG_FILE
$savedProgramFiles = $env:ProgramFiles
$savedProgramFiles32 = ${env:ProgramFiles(x86)}
try {
    $env:LOCALAPPDATA = Join-Path $root 'Local'
    $env:USERPROFILE = $profile
    $env:MY_LOG_FILE = Join-Path $root 'setup.log'
    $env:ProgramFiles = Join-Path $root 'Program Files'
    ${env:ProgramFiles(x86)} = Join-Path $root 'Program Files (x86)'
    $id = [Guid]::NewGuid().ToString()
    [IO.File]::WriteAllText((Join-Path $media 'data.txt'), 'snapshot')
    [IO.File]::WriteAllText((Join-Path $media 'app.exe'), 'not an executable; tests mock process launch')
    [IO.File]::WriteAllText((Join-Path $media 'app.msi'), 'not an installer; tests mock process launch')
    [IO.Directory]::CreateDirectory((Join-Path $media 'folder\empty')) | Out-Null
    [IO.File]::WriteAllText((Join-Path $media 'folder\nested [1].txt'), 'nested data')
    [IO.File]::SetAttributes((Join-Path $media 'folder\nested [1].txt'), [IO.FileAttributes]::ReadOnly)
    $unicodeName = [char]0x54 + [string][char]0xe0 + 'i lieu [1].txt'
    $file = New-ItemData 'data.txt' $unicodeName
    $folder = New-ItemData 'folder' 'Documents' 1
    $folder.folder = $true
    $folder.entries = @(@{source = 'folder/empty'; path = 'empty'; folder = $true},
        @{source = 'folder/nested [1].txt'; path = 'nested [1].txt'; folder = $false})
    $exe = New-ItemData 'app.exe' 'app.exe' 2
    $exe.install = $true
    $exe.arguments = '/S /D="C:\Program Files\Test"; $(throw ''must remain data'')'
    $msi = New-ItemData 'app.msi' 'app.msi' 2
    $msi.install = $true
    $items = @($file, $folder, $exe, $msi)
    $manifestPath = Join-Path $media 'manifest.json'
    [IO.File]::WriteAllText($manifestPath, (@{version = 1; id = $id; items = $items} | ConvertTo-Json -Depth 5))
    & ([scriptblock]::Create($runner)) $media
    Assert-True ([IO.File]::ReadAllText((Join-Path $desktop $unicodeName)) -eq 'snapshot') 'Unicode/literal file copy failed'
    Assert-True ([IO.Directory]::Exists((Join-Path $publicDesktop 'Documents\empty'))) 'Empty folder copy failed'
    Assert-True ([IO.File]::ReadAllText((Join-Path $publicDesktop 'Documents\nested [1].txt')) -eq 'nested data') 'Nested literal copy failed'
    Assert-True (([IO.File]::GetAttributes((Join-Path $publicDesktop 'Documents\nested [1].txt')) -band [IO.FileAttributes]::ReadOnly) -eq 0) 'Copied optical-media file is not editable'
    Assert-True ($script:launches.Count -eq 2) 'Unexpected process launch count'
    Assert-True ($script:launches[0].arguments -eq $exe.arguments) 'EXE arguments changed or evaluated'
    Assert-True ($script:launches[1].arguments -match '/qn /norestart') 'MSI silent defaults missing'
    $report = Join-Path $desktop ('Navebox setup ' + $id.Substring(0, 8) + '.txt')
    Assert-True ([IO.File]::ReadAllText($report).Contains('Restart required: app.exe')) 'Restart status missing'
    & ([scriptblock]::Create($runner)) $media
    Assert-True ($script:launches.Count -eq 2) 'Completed installers ran twice'

    # Failure of one operation must preserve existing data and allow later items to finish.
    $badHash = New-ItemData 'data.txt' 'bad-hash.txt'
    $badHash.sha256 = '0' * 64
    $existing = New-ItemData 'data.txt' $unicodeName
    $after = New-ItemData 'data.txt' 'after.txt'
    $badDownload = New-ItemData 'file:///must-not-read-host' 'download.txt'
    $badDownload.download = $true
    $id = [Guid]::NewGuid().ToString()
    [IO.File]::WriteAllText($manifestPath, (@{version = 1; id = $id; items = @($badHash, $existing, $after, $badDownload)} | ConvertTo-Json -Depth 5))
    $failed = $false
    try { & ([scriptblock]::Create($runner)) $media } catch { $failed = $true }
    Assert-True $failed 'Failed operations were reported as successful'
    Assert-True (![IO.File]::Exists((Join-Path $desktop 'bad-hash.txt'))) 'Hash mismatch was copied'
    Assert-True ([IO.File]::ReadAllText((Join-Path $desktop $unicodeName)) -eq 'snapshot') 'Existing data changed'
    Assert-True ([IO.File]::Exists((Join-Path $desktop 'after.txt'))) 'Later operations were skipped'
    Assert-True (![IO.File]::Exists((Join-Path $desktop 'download.txt'))) 'Non-HTTPS source was downloaded'
    Assert-True (@(Get-ChildItem -LiteralPath $desktop -Filter '*.partial' -Force).Count -eq 0) 'Partial downloads leaked'

    # Stub only HTTP responses: exercise the real retry, redirect, streaming and hash code.
    $transportRunner = $runner.Replace('[Net.HttpWebRequest]::Create($uri)', '(New-TestRequest $uri)')
    $script:requests = @()
    $download = New-ItemData 'https://example.test/redirect' 'downloaded.txt'
    $download.download = $true
    $download.sha256 = (Get-FileHash -LiteralPath (Join-Path $media 'data.txt') -Algorithm SHA256).Hash
    $downgrade = New-ItemData 'https://example.test/downgrade' 'insecure.txt'
    $downgrade.download = $true
    $id = [Guid]::NewGuid().ToString()
    [IO.File]::WriteAllText($manifestPath, (@{version = 1; id = $id; items = @($download, $downgrade)} | ConvertTo-Json -Depth 5))
    $failed = $false
    try { & ([scriptblock]::Create($transportRunner)) $media } catch { $failed = $true }
    Assert-True $failed 'HTTPS-to-HTTP redirect was accepted'
    Assert-True ([IO.File]::ReadAllText((Join-Path $desktop 'downloaded.txt')) -eq 'snapshot') 'HTTPS redirect/download/hash path failed'
    Assert-True (![IO.File]::Exists((Join-Path $desktop 'insecure.txt'))) 'Insecure redirected file was saved'
    Assert-True (@($script:requests | Where-Object { $_.StartsWith('http:') }).Count -eq 0) 'An HTTP request was issued'
    Assert-True (@($script:requests | Where-Object { $_.EndsWith('/downgrade') }).Count -eq 3) 'Retry limit was not enforced'

    [IO.File]::Copy([IO.Path]::GetFullPath($chromeScriptPath), (Join-Path $media 'chrome.ps1'))
    $chromeItem = New-ItemData '' 'GoogleChromeStandaloneEnterprise.msi' 2
    $chromeItem.chrome = $true
    $script:chromePublisher = 'Google LLC'
    $script:chromeSignatureStatus = 'Valid'
    $script:chromeExitCode = 0
    $launchesBeforeChrome = $script:launches.Count
    $id = [Guid]::NewGuid().ToString()
    [IO.File]::WriteAllText($manifestPath, (@{version = 1; id = $id; items = @($chromeItem)} | ConvertTo-Json -Depth 5))
    & ([scriptblock]::Create($transportRunner)) $media
    Assert-True ($script:launches.Count -eq $launchesBeforeChrome + 1) 'Chrome MSI was not launched exactly once'
    Assert-True ($script:launches[-1].arguments -match '/qn /norestart') 'Chrome MSI was not silent'
    Assert-True ($script:requests[-1].StartsWith('https://dl.google.com/dl/chrome/install/')) 'Chrome source was not official'
    & ([scriptblock]::Create($transportRunner)) $media
    Assert-True ($script:launches.Count -eq $launchesBeforeChrome + 1) 'Completed Chrome installation repeated'
    $requestsBeforeExisting = $script:requests.Count
    $id = [Guid]::NewGuid().ToString()
    [IO.File]::WriteAllText($manifestPath, (@{version = 1; id = $id; items = @($chromeItem)} | ConvertTo-Json -Depth 5))
    & ([scriptblock]::Create($transportRunner)) $media
    Assert-True ($script:requests.Count -eq $requestsBeforeExisting -and $script:launches.Count -eq $launchesBeforeChrome + 1) 'Existing signed Chrome was downloaded or installed again'
    [IO.File]::Delete((Join-Path $env:ProgramFiles 'Google\Chrome\Application\chrome.exe'))

    foreach ($case in @(@{publisher = 'Other Publisher'; status = 'Valid'; exitCode = 0; launched = 0},
                        @{publisher = 'Google LLC'; status = 'NotTrusted'; exitCode = 0; launched = 0},
                        @{publisher = 'Google LLC'; status = 'Valid'; exitCode = 1603; launched = 1})) {
        $script:chromePublisher = $case.publisher
        $script:chromeSignatureStatus = $case.status
        $script:chromeExitCode = $case.exitCode
        $before = $script:launches.Count
        $id = [Guid]::NewGuid().ToString()
        $after = New-ItemData 'data.txt' ('after-chrome-' + $id + '.txt')
        [IO.File]::WriteAllText($manifestPath, (@{version = 1; id = $id; items = @($chromeItem, $after)} | ConvertTo-Json -Depth 5))
        $failed = $false
        try { & ([scriptblock]::Create($transportRunner)) $media } catch { $failed = $true }
        Assert-True $failed 'Chrome failure was reported as successful'
        Assert-True ($script:launches.Count -eq $before + $case.launched) 'Publisher/signature verification was bypassed'
        Assert-True ([IO.File]::Exists((Join-Path $desktop $after.name))) 'Chrome failure skipped another payload'
        $statePath = Join-Path $env:LOCALAPPDATA ('Navebox\Setup\' + $id)
        Assert-True (@(Get-ChildItem -LiteralPath $statePath -Filter '*.msi').Count -eq 0) 'Chrome temporary MSI leaked'
    }
    Write-Output 'PASS: payload copies, Unicode, silent installers, checkpoints, HTTPS enforcement, Chrome source/signature/publisher verification and MSI failures.'
} finally {
    $env:LOCALAPPDATA = $savedLocal
    $env:USERPROFILE = $savedProfile
    $env:MY_LOG_FILE = $savedLog
    $env:ProgramFiles = $savedProgramFiles
    ${env:ProgramFiles(x86)} = $savedProgramFiles32
}
