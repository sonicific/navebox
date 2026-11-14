/* $Id$ */
/** @file
 * VBox Qt GUI - Windows guest provisioning command generation.
 */

/*
 * Copyright (C) 2006-2026 Oracle and/or its affiliates.
 *
 * This file is part of VirtualBox base platform packages, as
 * available from https://www.virtualbox.org.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation, in version 3 of the
 * License.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <https://www.gnu.org/licenses>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#include <QByteArray>
#include <QStringConverter>
#include "UIWindowsGuestOptions.h"
#include "UIWindowsGuestProvisioning.h"
#include "UIWindowsPostInstallEditor.h"

/** @page pg_ui_windows_guest_provisioning Windows guest first-sign-in provisioning.
 *  Constructs a compressed command from validated wizard options.
 */

/** Wraps one guest setup operation so failures do not skip the other operations. */
static QString uiWizardNewVMWindowsSetupStep(const QString &strName, const QString &strCommands)
{
    return QStringLiteral("try {\n%2"
                          "    Add-Content -LiteralPath $env:MY_LOG_FILE -Value 'Configured %1.'\n"
                          "} catch {\n"
                          "    $failed = 1\n"
                          "    Add-Content -LiteralPath $env:MY_LOG_FILE -Value \"%1: $_\"\n"
                          "}\n").arg(strName, strCommands);
}

/** Builds the system proxy commands for an already validated @a strEndpoint. */
static QString uiWizardNewVMWindowsProxyScript(const QString &strEndpoint)
{
    return QStringLiteral(
        "    $settings = 'HKLM:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Internet Settings'\n"
        "    $policy = 'HKLM:\\SOFTWARE\\Policies\\Microsoft\\Windows\\CurrentVersion\\Internet Settings'\n"
        "    if (!(Test-Path -LiteralPath $policy)) { New-Item -Path $policy -Force | Out-Null }\n"
        "    & \"$env:SystemRoot\\System32\\netsh.exe\" winhttp set proxy 'proxy-server=%1'\n"
        "    if ($LASTEXITCODE -ne 0) { throw 'Could not configure WinHTTP proxy' }\n"
        "    New-ItemProperty -LiteralPath $settings -Name ProxyServer -Value '%1' -PropertyType String -Force | Out-Null\n"
        "    New-ItemProperty -LiteralPath $settings -Name ProxyEnable -Value 1 -PropertyType DWord -Force | Out-Null\n"
        "    New-ItemProperty -LiteralPath $policy -Name ProxySettingsPerUser -Value 0 -PropertyType DWord -Force | Out-Null\n")
        .arg(strEndpoint);
}

/** Builds the Windows DNS commands for the adapter with the specified VM MAC. */
static QString uiWizardNewVMWindowsDnsScript(const QString &strMac, const QStringList &servers, const QString &strSuffix)
{
    /* The Windows adapter alias may be localized. Use the exact VM adapter MAC. */
    QString strScript = QStringLiteral(
        "    $adapters = @(Get-NetAdapter -Physical | Where-Object { ($_.MacAddress -replace '[:-]', '') -eq '%1' })\n"
        "    if ($adapters.Count -ne 1) { throw 'Could not uniquely identify virtual network adapter 1' }\n"
        "    $index = $adapters[0].ifIndex\n").arg(strMac);
    if (!servers.isEmpty())
        strScript += QStringLiteral("    Set-DnsClientServerAddress -InterfaceIndex $index -ServerAddresses @('%1')\n")
                     .arg(servers.join(QStringLiteral("','")));
    if (!strSuffix.isEmpty())
        strScript += QStringLiteral("    Set-DnsClient -InterfaceIndex $index -ConnectionSpecificSuffix '%1'\n").arg(strSuffix);
    return strScript;
}


/** Builds one opt-in Windows policy update using trusted registry metadata. */
static QString uiWindowsGuestPolicy(const QString &strPath, const QString &strName, int iValue)
{
    return QStringLiteral(
        "    $key = '%1'\n"
        "    if (!(Test-Path -LiteralPath $key)) { New-Item -Path $key -Force | Out-Null }\n"
        "    New-ItemProperty -LiteralPath $key -Name '%2' -Value %3 -PropertyType DWord -Force | Out-Null\n")
        .arg(strPath, strName).arg(iValue);
}

QString UIWindowsGuestProvisioning::command(const UIWindowsGuestOptions *pOptions, const QString &strMac)
{
    if (!pOptions || !pOptions->guestProvisioningEnabled())
        return QString();
    QString strSteps;
    if (!pOptions->dnsServers().isEmpty() || !pOptions->dnsSuffix().isEmpty() || pOptions->option(QStringLiteral("blockNetBIOS")))
    {
        QString strNetwork = uiWizardNewVMWindowsDnsScript(strMac, pOptions->dnsServers(), pOptions->dnsSuffix());
        if (pOptions->option(QStringLiteral("blockNetBIOS")))
            strNetwork += QStringLiteral(
                "    $nic = Get-CimInstance Win32_NetworkAdapterConfiguration -Filter \"InterfaceIndex = $index\"\n"
                "    $result = Invoke-CimMethod -InputObject $nic -MethodName SetTcpipNetbios -Arguments @{TcpipNetbiosOptions=[uint32]2}\n"
                "    if ($result.ReturnValue -gt 1) { throw 'Could not disable NetBIOS' }\n");
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Windows network"), strNetwork);
    }
    if (!pOptions->proxyEndpoint().isEmpty())
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Windows system proxy"),
                                                uiWizardNewVMWindowsProxyScript(pOptions->proxyEndpoint()));
    if (!pOptions->regionalFormat().isEmpty())
    {
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Windows regional format"),
            QStringLiteral("    Set-Culture -CultureInfo '%1'\n").arg(pOptions->regionalFormat()));
        if (pOptions->applySystemLocale())
            strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Windows system locale"),
                QStringLiteral("    Set-WinSystemLocale -SystemLocale '%1'\n").arg(pOptions->regionalFormat()));
    }
    const struct { const char *pszOption; const char *pszPath; const char *pszName; int iValue; } aPolicies[] =
    {
        { "advertisingId", "HKLM:\\SOFTWARE\\Policies\\Microsoft\\Windows\\AdvertisingInfo", "DisabledByGroupPolicy", 1 },
        { "tailoredExperiences", "HKCU:\\Software\\Policies\\Microsoft\\Windows\\CloudContent", "DisableTailoredExperiencesWithDiagnosticData", 1 },
        { "backgroundApps", "HKLM:\\SOFTWARE\\Policies\\Microsoft\\Windows\\AppPrivacy", "LetAppsRunInBackground", 2 },
        { "deliveryOptimization", "HKLM:\\SOFTWARE\\Policies\\Microsoft\\Windows\\DeliveryOptimization", "DODownloadMode", 0 },
        { "notifyUpdates", "HKLM:\\SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsUpdate\\AU", "AUOptions", 2 }
    };
    for (const auto &item : aPolicies)
        if (pOptions->option(QString::fromLatin1(item.pszOption)))
            strSteps += uiWizardNewVMWindowsSetupStep(QString::fromLatin1(item.pszOption),
                uiWindowsGuestPolicy(QString::fromLatin1(item.pszPath), QString::fromLatin1(item.pszName), item.iValue));
    if (pOptions->option(QStringLiteral("highPerformance")))
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Windows power plan"),
            QStringLiteral("    & \"$env:SystemRoot\\System32\\powercfg.exe\" /setactive SCHEME_MIN\n"
                           "    if ($LASTEXITCODE -ne 0) { throw 'Could not select power plan' }\n"));
    if (pOptions->option(QStringLiteral("disableHibernate")))
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Windows hibernation"),
            QStringLiteral("    & \"$env:SystemRoot\\System32\\powercfg.exe\" /hibernate off\n"
                           "    if ($LASTEXITCODE -ne 0) { throw 'Could not disable hibernation' }\n"));
    if (pOptions->option(QStringLiteral("blockQUIC")))
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("QUIC firewall rule"),
            QStringLiteral(
                "    Get-NetFirewallRule -Name 'Navebox-Block-QUIC' -ErrorAction SilentlyContinue | Remove-NetFirewallRule\n"
                "    New-NetFirewallRule -Name 'Navebox-Block-QUIC' -DisplayName 'Navebox block QUIC' -Direction Outbound -Protocol UDP -RemotePort 443 -Action Block | Out-Null\n"));
    if (pOptions->option(QStringLiteral("blockIPv6")))
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("IPv6 firewall rules"),
            QStringLiteral(
                "    foreach ($direction in @('Inbound','Outbound')) {\n"
                "        $name = 'Navebox-Block-IPv6-' + $direction\n"
                "        Get-NetFirewallRule -Name $name -ErrorAction SilentlyContinue | Remove-NetFirewallRule\n"
                "        New-NetFirewallRule -Name $name -DisplayName $name -Direction $direction -RemoteAddress '::/0' -Action Block | Out-Null\n"
                "    }\n"));
    if (!pOptions->postInstallSettings()->items().isEmpty())
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Post-install files and applications"),
            UIWindowsPostInstall::command(pOptions->postInstallSettings()->mediaId()));
    const QString strCustomScript = pOptions->customScript();
    if (!strCustomScript.isEmpty())
        strSteps += uiWizardNewVMWindowsSetupStep(QStringLiteral("Custom Windows provisioning"),
                                                QStringLiteral("    & {\n") + strCustomScript + QStringLiteral("\n    }\n"));
    if (strSteps.isEmpty())
        return QString();

    /* qCompress stores a four-byte length, a zlib header, raw DEFLATE and an Adler checksum.
     * Windows PowerShell's DeflateStream consumes just the raw DEFLATE payload. */
    const QByteArray compressed = qCompress((QStringLiteral("$ErrorActionPreference = 'Stop'\n$failed = 0\n")
                                            + strSteps + QStringLiteral("exit $failed\n")).toUtf8(), 9);
    const QByteArray deflate = compressed.mid(6, compressed.size() - 10);
    const QString strBootstrap = QStringLiteral(
        "$m = New-Object IO.MemoryStream(,[Convert]::FromBase64String('%1'));"
        "$d = New-Object IO.Compression.DeflateStream($m,[IO.Compression.CompressionMode]::Decompress);"
        "$r = New-Object IO.StreamReader($d,[Text.Encoding]::UTF8);"
        "& ([scriptblock]::Create($r.ReadToEnd()))").arg(QString::fromLatin1(deflate.toBase64()));
    QStringEncoder encoder(QStringEncoder::Utf16LE);
    const QByteArray script = encoder(strBootstrap);
    return QStringLiteral("\"%SystemRoot%\\System32\\WindowsPowerShell\\v1.0\\powershell.exe\""
                          " -NoLogo -NoProfile -NonInteractive -EncodedCommand %1")
           .arg(QString::fromLatin1(script.toBase64()));
}
