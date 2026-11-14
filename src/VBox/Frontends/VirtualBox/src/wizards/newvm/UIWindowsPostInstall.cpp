/* $Id$ */
/** @file
 * VBox Qt GUI - Windows post-install payload validation and snapshotting.
 */

/*
 * Copyright (C) 2026 Oracle and/or its affiliates.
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

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>
#include "UIWindowsPostInstall.h"
#include <iprt/errcore.h>
#include <iprt/fsisomaker.h>
#include <iprt/path.h>
#include <iprt/vfs.h>

/** @page pg_ui_windows_post_install Windows post-install payload media.
 *  Snapshots selected host data; never runs installers or downloads on the host.
 */

/** Returns translated post-install text. */
static QString uiPostInstallTr(const char *pszText)
{
    return QCoreApplication::translate("UIWizardNewVM", pszText);
}

/** Rejects Windows path syntax, device names, ADS and ambiguous trailing characters. */
static bool uiPostInstallNameValid(const QString &strName)
{
    static const QRegularExpression invalid(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]"));
    static const QRegularExpression device(QStringLiteral("\\A(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\.|\\z)"),
                                            QRegularExpression::CaseInsensitiveOption);
    return !strName.isEmpty() && strName.size() <= 120 && !invalid.match(strName).hasMatch()
        && !device.match(strName).hasMatch() && !strName.endsWith('.') && !strName.endsWith(' ');
}

/** Rejects all Windows reparse points, including placeholders not recognized as Qt links. */
static bool uiPostInstallOrdinary(const QFileInfo &info)
{
    RTFSOBJINFO objInfo;
    const QByteArray path = info.absoluteFilePath().toUtf8();
    return !info.isSymLink() && !info.isJunction()
        && RT_SUCCESS(RTPathQueryInfoEx(path.constData(), &objInfo, RTFSOBJATTRADD_NOTHING, RTPATH_F_ON_LINK))
        && !(objInfo.Attr.fMode & RTFS_DOS_NT_REPARSE_POINT)
        && (RTFS_IS_FILE(objInfo.Attr.fMode) || RTFS_IS_DIRECTORY(objInfo.Attr.fMode));
}

QList<UIWindowsPostInstallItem> UIWindowsPostInstall::defaults()
{
    UIWindowsPostInstallItem folder;
    folder.enmSource = UIWindowsPostInstallItem::BundledFolder;
    folder.strSource = QStringLiteral(":/postinstall/tune2socks");
    folder.strName = QStringLiteral("tune2socks");
    UIWindowsPostInstallItem chrome;
    chrome.enmSource = UIWindowsPostInstallItem::GoogleChrome;
    chrome.strSource = QStringLiteral("https://dl.google.com/dl/chrome/install/googlechromestandaloneenterprise64.msi");
    chrome.strName = QStringLiteral("GoogleChromeStandaloneEnterprise.msi");
    chrome.iDestination = 2;
    chrome.fInstall = true;
    /* Copy Desktop data before waiting for a network download or installer. */
    return { folder, chrome };
}

QString UIWindowsPostInstall::validate(const UIWindowsPostInstallItem &item)
{
    if (!uiPostInstallNameValid(item.strName) || item.iDestination < 0 || item.iDestination > 2)
        return uiPostInstallTr("Enter a valid Windows file or folder name and destination.");
    if (item.enmSource == UIWindowsPostInstallItem::GoogleChrome)
    {
        const auto chrome = defaults().last();
        if (item.strSource != chrome.strSource || item.strName != chrome.strName || !item.fInstall
            || !item.strArguments.isEmpty() || !item.strSha256.isEmpty())
            return uiPostInstallTr("The Google Chrome preset must use the official, publisher-verified installer.");
    }
    else if (item.enmSource == UIWindowsPostInstallItem::BundledFolder)
    {
        if (item.strSource != QLatin1String(":/postinstall/tune2socks") || !QDir(item.strSource).exists()
            || item.fInstall || !item.strArguments.isEmpty() || !item.strSha256.isEmpty())
            return uiPostInstallTr("The bundled tune2socks folder is unavailable or its copy settings are invalid.");
    }
    else if (item.enmSource == UIWindowsPostInstallItem::Download)
    {
        const QUrl url(item.strSource, QUrl::StrictMode);
        if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty()
            || !url.userInfo().isEmpty() || url.hasFragment() || item.strSource.size() > 2048
            || item.strSource.contains(QRegularExpression(QStringLiteral("[\\x00-\\x20]"))))
            return uiPostInstallTr("Enter a direct HTTPS download URL without credentials, fragments or spaces.");
    }
    else
    {
        const QFileInfo source(item.strSource);
        if ((item.enmSource != UIWindowsPostInstallItem::HostFile && item.enmSource != UIWindowsPostInstallItem::HostFolder)
            || item.strSource.startsWith(':') || !source.isAbsolute() || !source.isReadable() || !uiPostInstallOrdinary(source)
            || (item.enmSource == UIWindowsPostInstallItem::HostFolder ? !source.isDir() : !source.isFile()))
            return uiPostInstallTr("Select a readable host file or folder. Links and junctions are not supported.");
    }
    static const QRegularExpression hash(QStringLiteral("\\A[0-9A-Fa-f]{64}\\z"));
    if ((!item.strSha256.isEmpty() && !hash.match(item.strSha256).hasMatch())
        || (item.enmSource == UIWindowsPostInstallItem::HostFolder && !item.strSha256.isEmpty()))
        return uiPostInstallTr("SHA-256 must contain exactly 64 hexadecimal characters.");
    if (item.fInstall)
    {
        const QString strSuffix = QFileInfo(item.strName).suffix().toLower();
        if (item.enmSource == UIWindowsPostInstallItem::HostFolder
            || (strSuffix != QLatin1String("exe") && strSuffix != QLatin1String("msi")))
            return uiPostInstallTr("Automatic installation requires an EXE or MSI file.");
        if (item.enmSource == UIWindowsPostInstallItem::Download && item.strSha256.isEmpty())
            return uiPostInstallTr("A downloaded installer requires its published SHA-256 hash.");
        if (strSuffix == QLatin1String("exe") && item.strArguments.trimmed().isEmpty())
            return uiPostInstallTr("Enter the EXE vendor's silent installation arguments.");
    }
    if (item.strArguments.size() > 1024 || item.strArguments.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f]"))))
        return uiPostInstallTr("Installer arguments must be a single line of at most 1024 characters.");
    return QString();
}

QString UIWindowsPostInstall::validate(const QList<UIWindowsPostInstallItem> &items)
{
    if (items.size() > 32)
        return uiPostInstallTr("Add at most 32 post-install items.");
    QSet<QString> names;
    for (const auto &item : items)
    {
        const QString strError = validate(item);
        if (!strError.isEmpty())
            return strError;
        const QString strKey = QString::number(item.iDestination) + '/' + item.strName.toCaseFolded();
        if (names.contains(strKey))
            return uiPostInstallTr("Two post-install items have the same destination name.");
        names.insert(strKey);
    }
    return QString();
}

/** Copies a bounded tree without following host links; the staging directory is private to this operation. */
static bool uiPostInstallCopy(const QString &strSource, const QString &strTarget, quint64 &cbTotal,
                              int &cEntries, QProgressDialog *pProgress, QString &strError,
                              QJsonArray &tree, const QString &strMediaRoot, const QString &strGuestPath = QString(), int iDepth = 0,
                              bool fResource = false)
{
    const QFileInfo info(strSource);
    const bool fOrdinary = fResource ? strSource.startsWith(QLatin1String(":/postinstall/tune2socks"))
                                    : uiPostInstallOrdinary(info);
    if (++cEntries > 10000 || iDepth > 32 || !fOrdinary || !info.isReadable()
        || (!info.isFile() && !info.isDir()) || !uiPostInstallNameValid(info.fileName()))
    {
        strError = uiPostInstallTr("Payloads support up to 10,000 ordinary files/folders with valid Windows names, without links or junctions.");
        return false;
    }
    if (pProgress)
    {
        QApplication::processEvents();
        if (pProgress->wasCanceled())
        {
            strError = uiPostInstallTr("Payload creation was canceled.");
            return false;
        }
    }
    /* Keep media paths ASCII. Original Unicode names live only in JSON and are
     * restored inside Windows, independent of ISO/UDF name normalization. */
    if (!strGuestPath.isEmpty())
        tree.append(QJsonObject { { "source", QDir(strMediaRoot).relativeFilePath(strTarget) },
                                  { "path", strGuestPath }, { "folder", info.isDir() } });
    if (info.isDir())
    {
        if (!QDir().mkpath(strTarget))
            return false;
        const auto entries = QDir(strSource).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        QSet<QString> names;
        for (const QFileInfo &entry : entries)
        {
            if (names.contains(entry.fileName().toCaseFolded()))
            {
                strError = uiPostInstallTr("Host folder names conflict on a case-insensitive Windows filesystem.");
                return false;
            }
            names.insert(entry.fileName().toCaseFolded());
            const QString strRelative = strGuestPath.isEmpty() ? entry.fileName() : strGuestPath + '/' + entry.fileName();
            if (!uiPostInstallCopy(entry.absoluteFilePath(), strTarget + '/' + QString::number(cEntries),
                                   cbTotal, cEntries, pProgress, strError, tree, strMediaRoot, strRelative, iDepth + 1, fResource))
                return false;
        }
        return true;
    }
    QFile source(strSource);
    QFile target(strTarget);
    if (!source.open(QIODevice::ReadOnly) || !target.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return false;
    if ((!fResource && !uiPostInstallOrdinary(QFileInfo(strSource)))
        || info.size() > Q_INT64_C(4294967296) - static_cast<qint64>(cbTotal))
        return false;
    while (!source.atEnd())
    {
        const QByteArray bytes = source.read(1024 * 1024);
        cbTotal += bytes.size();
        if (bytes.isEmpty() || cbTotal > UINT64_C(4294967296) || target.write(bytes) != bytes.size())
        {
            strError = uiPostInstallTr("Could not read payload data, or the total exceeds 4 GiB.");
            return false;
        }
        if (pProgress)
        {
            QApplication::processEvents();
            if (pProgress->wasCanceled())
            {
                strError = uiPostInstallTr("Payload creation was canceled.");
                return false;
            }
        }
    }
    return source.error() == QFile::NoError && target.flush();
}

bool UIWindowsPostInstall::createIso(const QList<UIWindowsPostInstallItem> &items, const QString &strId,
                                    const QString &strPath, QString &strError, QWidget *pParent)
{
    strError = validate(items);
    if (!strError.isEmpty())
        return false;
    if (items.isEmpty() || QUuid(strId).isNull() || QFileInfo::exists(strPath))
    {
        strError = uiPostInstallTr("The payload requires items, a valid media ID and a new output path.");
        return false;
    }
    strError = uiPostInstallTr("Could not prepare Windows post-install payload data.");
    QTemporaryDir staging(QFileInfo(strPath).absolutePath() + QStringLiteral("/.navebox-payload-XXXXXX"));
    if (!staging.isValid())
    {
        strError = uiPostInstallTr("Could not create the payload staging directory.");
        return false;
    }
    QProgressDialog progress(uiPostInstallTr("Preparing Windows post-install media..."), uiPostInstallTr("Cancel"), 0, 0, pParent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(pParent ? 500 : 2147483647);
    if (pParent)
        progress.show();
    quint64 cbTotal = 0;
    int cEntries = 0;
    QJsonArray manifestItems;
    for (int i = 0; i < items.size(); ++i)
    {
        const auto &item = items.at(i);
        QString strSource = item.strSource;
        QString strHash = item.strSha256.toLower();
        QJsonArray tree;
        const bool fChrome = item.enmSource == UIWindowsPostInstallItem::GoogleChrome;
        const bool fDownload = item.enmSource == UIWindowsPostInstallItem::Download || fChrome;
        const bool fBundled = item.enmSource == UIWindowsPostInstallItem::BundledFolder;
        if (!fDownload)
        {
            const QString strDirectory = QStringLiteral("files/%1").arg(i);
            QDir(staging.path()).mkpath(strDirectory);
            strSource = strDirectory + QStringLiteral("/data");
            if (!uiPostInstallCopy(item.strSource, staging.filePath(strSource), cbTotal, cEntries,
                                   pParent ? &progress : 0, strError, tree, staging.path(), QString(), 0, fBundled))
            {
                if (strError.isEmpty())
                    strError = uiPostInstallTr("Could not snapshot a host payload file or folder.");
                return false;
            }
            if (item.enmSource == UIWindowsPostInstallItem::HostFile)
            {
                QFile file(staging.filePath(strSource));
                QCryptographicHash hash(QCryptographicHash::Sha256);
                if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file))
                    return false;
                const QString strActual = QString::fromLatin1(hash.result().toHex());
                if (!strHash.isEmpty() && strHash != strActual)
                {
                    strError = uiPostInstallTr("A selected host file does not match its SHA-256 hash.");
                    return false;
                }
                strHash = strActual;
            }
        }
        manifestItems.append(QJsonObject { { "source", strSource }, { "name", item.strName },
            { "download", fDownload }, { "chrome", fChrome },
            { "folder", item.enmSource == UIWindowsPostInstallItem::HostFolder || fBundled },
            { "destination", item.iDestination }, { "install", item.fInstall },
            { "arguments", item.strArguments }, { "sha256", strHash }, { "entries", tree } });
    }
    QFile manifest(staging.filePath(QStringLiteral("manifest.json")));
    const QByteArray json = QJsonDocument(QJsonObject { { "version", 1 }, { "id", strId }, { "items", manifestItems } }).toJson();
    if (!manifest.open(QIODevice::WriteOnly) || manifest.write(json) != json.size())
        return false;
    manifest.close();
    if (!QFile::copy(QStringLiteral(":/postinstall/windows.ps1"), staging.filePath(QStringLiteral("provision.ps1"))))
    {
        strError = uiPostInstallTr("Could not load the Windows provisioning script.");
        return false;
    }
    if (!QFile::copy(QStringLiteral(":/postinstall/chrome.ps1"), staging.filePath(QStringLiteral("chrome.ps1"))))
    {
        strError = uiPostInstallTr("Could not load the Google Chrome installation script.");
        return false;
    }
    QList<QByteArray> args { "navebox-payload", "--iso-level=3", "--no-joliet", "--no-rock-ridge", "--udf",
                            "--volume-id=NAVEBOX_PAYLOAD",
                            (QStringLiteral("/=") + staging.path()).toUtf8() };
    QList<char*> pointers;
    for (QByteArray &arg : args)
        pointers.append(arg.data());
    RTVFSFILE hIso = NIL_RTVFSFILE;
    RTERRINFOSTATIC errInfo;
    int vrc = RTFsIsoMakerCmdEx(pointers.size(), pointers.data(), NIL_RTVFSDIR, NULL, &hIso, RTErrInfoInitStatic(&errInfo));
    if (RT_FAILURE(vrc))
    {
        strError = uiPostInstallTr("Could not build the payload ISO: ") + QString::fromUtf8(errInfo.szMsg);
        return false;
    }
    QSaveFile output(strPath);
    uint64_t cbImage = 0;
    bool fOk = RT_SUCCESS(RTVfsFileQuerySize(hIso, &cbImage)) && cbImage > 0
            && cbImage < UINT64_C(5368709120) && output.open(QIODevice::WriteOnly);
    RTFOFF offRead = 0;
    QByteArray buffer(1024 * 1024, Qt::Uninitialized);
    while (fOk && static_cast<uint64_t>(offRead) < cbImage)
    {
        size_t cbRead = 0;
        /* ISO maker virtual files require an explicit offset for consecutive reads. */
        const size_t cbToRead = static_cast<size_t>(qMin<uint64_t>(buffer.size(), cbImage - offRead));
        vrc = RTVfsFileReadAt(hIso, offRead, buffer.data(), cbToRead, &cbRead);
        offRead += cbRead;
        if (RT_FAILURE(vrc) || cbRead != cbToRead)
            fOk = false;
        else
            fOk = output.write(buffer.constData(), cbRead) == static_cast<qint64>(cbRead);
        if (pParent)
        {
            QApplication::processEvents();
            fOk = fOk && !progress.wasCanceled();
        }
    }
    RTVfsFileRelease(hIso);
    if (fOk && output.commit())
    {
        strError.clear();
        return true;
    }
    strError = uiPostInstallTr("Payload ISO creation failed or was canceled. No completed media was saved.")
             + QStringLiteral(" (rc=%1, offset=%2/%3, %4)").arg(vrc).arg(offRead).arg(cbImage).arg(output.errorString());
    return false;
}

QString UIWindowsPostInstall::command(const QString &strId)
{
    /* The media ID is validated independently of all user-controlled script data. */
    if (QUuid(strId).isNull() || QUuid(strId).toString(QUuid::WithoutBraces) != strId)
        return QString();
    return QStringLiteral(
        "    $payloads = @(Get-CimInstance Win32_LogicalDisk -Filter 'DriveType=5' | ForEach-Object {\n"
        "        $root = $_.DeviceID + '\\vboxuserpayload'\n"
        "        $manifest = Join-Path $root 'manifest.json'\n"
        "        if (Test-Path -LiteralPath $manifest) {\n"
        "            $data = [IO.File]::ReadAllText($manifest) | ConvertFrom-Json\n"
        "            if ($data.id -eq '%1') { $root }\n"
        "        }\n"
        "    })\n"
        "    if ($payloads.Count -ne 1) { throw 'Could not uniquely locate Windows post-install media' }\n"
        "    & ([scriptblock]::Create([IO.File]::ReadAllText((Join-Path $payloads[0] 'provision.ps1')))) $payloads[0]\n")
        .arg(strId);
}
