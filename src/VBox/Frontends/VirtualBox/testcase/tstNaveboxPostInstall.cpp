/* $Id$ */
/** @file
 * VBox Qt GUI - Post-install payload validation and real ISO regression tests.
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

#include <QCryptographicHash>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QUuid>
#include "UIWindowsPostInstall.h"
#include "UIWindowsPostInstallEditor.h"
#include "UIWindowsGuestOptions.h"
#include "UIWindowsGuestProvisioning.h"
#include <iprt/file.h>
#include <iprt/errcore.h>
#include <iprt/fsvfs.h>
#include <iprt/fsisomaker.h>
#include <iprt/test.h>
#include <iprt/vfs.h>

/** @page pg_tst_navebox_post_install Payload snapshot tests without any guest or installer execution. */

/** Reads one ISO entry through the actual IPRT ISO filesystem implementation. */
static QByteArray tstPayloadRead(RTVFS hIso, const char *pszPath)
{
    RTVFSFILE hFile = NIL_RTVFSFILE;
    RTTESTI_CHECK_RC_RET(RTVfsFileOpen(hIso, pszPath, RTFILE_O_READ | RTFILE_O_OPEN | RTFILE_O_DENY_NONE, &hFile), VINF_SUCCESS,
                        QByteArray());
    uint64_t cbFile = 0;
    RTTESTI_CHECK_RC(RTVfsFileQuerySize(hFile, &cbFile), VINF_SUCCESS);
    RTTESTI_CHECK(cbFile <= 16 * 1024 * 1024);
    if (cbFile > 16 * 1024 * 1024)
    {
        RTVfsFileRelease(hFile);
        return QByteArray();
    }
    QByteArray bytes(static_cast<int>(cbFile), Qt::Uninitialized);
    size_t cbRead = 0;
    RTTESTI_CHECK(RT_SUCCESS(RTVfsFileRead(hFile, bytes.data(), bytes.size(), &cbRead)));
    RTVfsFileRelease(hFile);
    bytes.resize(cbRead);
    return bytes;
}

/** Exercises the actual modal editor, guest gating and profile exclusion. */
static void tstPayloadEditor(const QString &strSource)
{
    RTTestISub("Post-install editor, guest gating and profile exclusion");
    UIWindowsGuestOptions options(8);
    options.setGuestProvisioningEnabled(true);
    auto *pEditor = options.postInstallSettings();
    RTTESTI_CHECK(pEditor->items().size() == 2);
    RTTESTI_CHECK(UIWindowsPostInstall::validate(pEditor->items()).isEmpty());
    RTTESTI_CHECK(pEditor->items().first().enmSource == UIWindowsPostInstallItem::BundledFolder);
    RTTESTI_CHECK(pEditor->items().last().enmSource == UIWindowsPostInstallItem::GoogleChrome);
    pEditor->setParent(0);
    pEditor->resize(820, 430);
    pEditor->show();
    QApplication::processEvents();
    const QString strDefaultSnapshots = qEnvironmentVariable("VBOX_NEWVM_TEST_SNAPSHOTS");
    if (!strDefaultSnapshots.isEmpty())
    {
        QDir().mkpath(strDefaultSnapshots);
        RTTESTI_CHECK(pEditor->grab().save(strDefaultSnapshots + QStringLiteral("/postinstall-defaults.png")));
    }
    pEditor->clear();
    QTimer::singleShot(0, [strSource]
    {
        QDialog *pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        RTTESTI_CHECK(pDialog);
        if (!pDialog)
            return;
        auto *pSource = pDialog->findChild<QLineEdit*>(QStringLiteral("postInstallSource"));
        auto *pName = pDialog->findChild<QLineEdit*>(QStringLiteral("postInstallName"));
        RTTESTI_CHECK(pSource && pName);
        if (!pSource || !pName)
        {
            pDialog->reject();
            return;
        }
        pSource->setText(strSource);
        pName->setText(QStringLiteral("Welcome.txt"));
        QApplication::processEvents();
        const QString strDirectory = qEnvironmentVariable("VBOX_NEWVM_TEST_SNAPSHOTS");
        if (!strDirectory.isEmpty())
        {
            QDir().mkpath(strDirectory);
            RTTESTI_CHECK(pDialog->grab().save(strDirectory + QStringLiteral("/postinstall-item.png")));
        }
        auto *pOk = pDialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        RTTESTI_CHECK(pOk->isEnabled());
        if (pOk->isEnabled())
            pOk->click();
        else
            pDialog->reject();
    });
    for (QPushButton *pButton : pEditor->findChildren<QPushButton*>())
        if (pButton->text() == QLatin1String("Add host file..."))
        {
            pButton->click();
            break;
        }
    RTTESTI_CHECK(pEditor->items().size() == 1);
    for (QPushButton *pButton : pEditor->findChildren<QPushButton*>())
        if (pButton->text() == QLatin1String("Add Chrome + tune2socks"))
        {
            pButton->click();
            RTTESTI_CHECK(pEditor->items().size() == 3);
            pButton->click();
            RTTESTI_CHECK(pEditor->items().size() == 3);
            break;
        }
    RTTESTI_CHECK(!UIWindowsGuestProvisioning::command(&options, options.macAddress()).isEmpty());
    const QByteArray profile = options.exportProfile();
    RTTESTI_CHECK(!profile.contains(strSource.toUtf8()) && !profile.contains("Welcome.txt"));
    options.setGuestProvisioningEnabled(false);
    RTTESTI_CHECK(UIWindowsGuestProvisioning::command(&options, options.macAddress()).isEmpty());
    options.setGuestProvisioningEnabled(true);
    QApplication::processEvents();
    const QString strDirectory = qEnvironmentVariable("VBOX_NEWVM_TEST_SNAPSHOTS");
    if (!strDirectory.isEmpty())
        RTTESTI_CHECK(pEditor->grab().save(strDirectory + QStringLiteral("/postinstall-panel.png")));
    pEditor->hide();
    pEditor->setParent(&options);
    QString strError;
    RTTESTI_CHECK(options.importProfile(profile, strError));
    RTTESTI_CHECK(pEditor->items().isEmpty());
}

/** Covers unsafe inputs and proves the generated ISO is independent of later host edits. */
void tstNaveboxPostInstall()
{
    RTTestISub("Post-install input validation and immutable ISO snapshot");
    QTemporaryDir temporary;
    RTTESTI_CHECK(temporary.isValid());
    UIWindowsPostInstallItem link;
    link.enmSource = UIWindowsPostInstallItem::Download;
    link.strSource = QStringLiteral("https://example.com/app.exe?version=1&lang=vi");
    link.strName = QStringLiteral("app.exe");
    RTTESTI_CHECK(UIWindowsPostInstall::validate(link).isEmpty());
    link.fInstall = true;
    link.strArguments = QStringLiteral("/S");
    RTTESTI_CHECK(!UIWindowsPostInstall::validate(link).isEmpty());
    link.strSha256 = QString(64, 'a');
    RTTESTI_CHECK(UIWindowsPostInstall::validate(link).isEmpty());
    const QStringList urls { QStringLiteral("http://example.com/a"), QStringLiteral("file:///C:/a"),
        QStringLiteral("https://user:secret@example.com/a"), QStringLiteral("https://example.com/a#fragment"),
        QStringLiteral("https://example.com/a\nb"), QStringLiteral("https://example.com/a b") };
    for (const QString &strUrl : urls)
    {
        auto bad = link;
        bad.strSource = strUrl;
        RTTESTI_CHECK(!UIWindowsPostInstall::validate(bad).isEmpty());
    }
    for (const QString &strName : QStringList { "..", "a/b", "a\\b", "a:stream", "CON.txt", "lpt9", "a.", "a ", "a?" })
    {
        auto bad = link;
        bad.strName = strName;
        RTTESTI_CHECK(!UIWindowsPostInstall::validate(bad).isEmpty());
    }
    auto duplicate = link;
    duplicate.strName = QStringLiteral("APP.EXE");
    RTTESTI_CHECK(!UIWindowsPostInstall::validate(QList<UIWindowsPostInstallItem> { link, duplicate }).isEmpty());
    RTTESTI_CHECK(!UIWindowsPostInstall::validate(QList<UIWindowsPostInstallItem>(33, link)).isEmpty());
    RTTESTI_CHECK(UIWindowsPostInstall::command(QStringLiteral("';throw 'injected")).isEmpty());

    const QString strOriginal = temporary.filePath(QStringLiteral("source.txt"));
    QFile source(strOriginal);
    RTTESTI_CHECK(source.open(QIODevice::WriteOnly));
    RTTESTI_CHECK(source.write("original snapshot") == 17);
    source.close();
    tstPayloadEditor(strOriginal);
    RTTestISub("Post-install input validation and immutable ISO snapshot");
    QDir().mkpath(temporary.filePath(QStringLiteral("folder/empty")));
    RTTESTI_CHECK(QFile::copy(strOriginal, temporary.filePath(QStringLiteral("folder/nested [1].txt"))));
    const QString strLongName = QString(110, 'x') + QStringLiteral(".txt");
    RTTESTI_CHECK(QFile::copy(strOriginal, temporary.filePath(QStringLiteral("folder/") + strLongName)));
    UIWindowsPostInstallItem file;
    file.strSource = strOriginal;
    file.strName = QString::fromUtf8("T\xc3\xa0i li\xe1\xbb\x87u [1].txt");
    UIWindowsPostInstallItem folder;
    folder.enmSource = UIWindowsPostInstallItem::HostFolder;
    folder.strSource = temporary.filePath(QStringLiteral("folder"));
    folder.strName = QStringLiteral("Documents");
    const QString strId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString strIso = temporary.filePath(QStringLiteral("payload.iso"));
    QString strError;
    RTTESTI_CHECK(UIWindowsPostInstall::createIso({ file, folder, link }, strId, strIso, strError));
    if (!QFileInfo::exists(strIso))
    {
        RTTestIFailed("Payload media: %s", qPrintable(strError));
        return;
    }
    RTTESTI_CHECK(source.open(QIODevice::WriteOnly | QIODevice::Truncate));
    source.write("changed");
    source.close();
    RTVFSFILE hFile = NIL_RTVFSFILE;
    const QByteArray isoPath = strIso.toUtf8();
    RTTESTI_CHECK_RC_RET(RTVfsFileOpenNormal(isoPath.constData(), RTFILE_O_READ | RTFILE_O_OPEN | RTFILE_O_DENY_NONE, &hFile),
                        VINF_SUCCESS, (void)0);
    RTVFS hIso = NIL_RTVFS;
    const int vrc = RTFsIso9660VolOpen(hFile, 0, &hIso, NULL);
    RTVfsFileRelease(hFile);
    RTTESTI_CHECK_RC_RET(vrc, VINF_SUCCESS, (void)0);
    const QByteArray manifestBytes = tstPayloadRead(hIso, "/manifest.json");
    const QJsonObject manifest = QJsonDocument::fromJson(manifestBytes).object();
    RTTESTI_CHECK(manifest.value("id").toString() == strId);
    RTTESTI_CHECK(!manifestBytes.contains(strOriginal.toUtf8()));
    const auto entries = manifest.value("items").toArray();
    RTTESTI_CHECK(entries.size() == 3);
    const QByteArray filePath = ('/' + entries.at(0).toObject().value("source").toString()).toUtf8();
    RTTESTI_CHECK(tstPayloadRead(hIso, filePath.constData()) == "original snapshot");
    RTTESTI_CHECK(entries.at(0).toObject().value("sha256").toString()
        == QString::fromLatin1(QCryptographicHash::hash("original snapshot", QCryptographicHash::Sha256).toHex()));
    const auto tree = entries.at(1).toObject().value("entries").toArray();
    RTTESTI_CHECK(tree.size() == 3);
    for (const auto &value : tree)
    {
        const auto entry = value.toObject();
        const QByteArray path = ('/' + entry.value("source").toString()).toUtf8();
        if (entry.value("folder").toBool())
        {
            RTVFSDIR hDir = NIL_RTVFSDIR;
            RTTESTI_CHECK_RC(RTVfsDirOpen(hIso, path.constData(), 0, &hDir), VINF_SUCCESS);
            RTVfsDirRelease(hDir);
        }
        else
            RTTESTI_CHECK(tstPayloadRead(hIso, path.constData()) == "original snapshot");
    }
    RTTESTI_CHECK(entries.at(0).toObject().value("name").toString() == file.strName);
    RTTESTI_CHECK(tstPayloadRead(hIso, "/provision.ps1").contains("Receive-NaveboxFile"));
    RTVfsRelease(hIso);
    /* Exercise the same ISO push/mapping used by UnattendedInstaller. An optional
     * real Windows ISO makes this a remaster integration test without any VM. */
    QList<QByteArray> args { "payload-remaster-test", "--udf", "--no-rock-ridge" };
    const QString strWindowsIso = qEnvironmentVariable("VBOX_POSTINSTALL_TEST_ISO");
    if (!strWindowsIso.isEmpty())
        args << "--import-iso" << strWindowsIso.toUtf8();
    args << (QByteArray("--push-iso=") + isoPath) << "/vboxuserpayload=/" << "--pop";
    QList<char*> pointers;
    for (QByteArray &arg : args)
        pointers.append(arg.data());
    RTERRINFOSTATIC errInfo;
    const int vrcMerged = RTFsIsoMakerCmdEx(pointers.size(), pointers.data(), NIL_RTVFSDIR, NULL, &hFile,
                                          RTErrInfoInitStatic(&errInfo));
    RTTESTI_CHECK_RC(vrcMerged, VINF_SUCCESS);
    if (RT_SUCCESS(vrcMerged))
    {
        /* Snapshot before mounting: nesting the ISO reader over the maker and
         * its source ISO readers would acquire unordered peer volume locks. */
        const QString strMerged = temporary.filePath(QStringLiteral("merged.iso"));
        QFile merged(strMerged);
        RTTESTI_CHECK(merged.open(QIODevice::WriteOnly | QIODevice::NewOnly));
        uint64_t cbImage = 0;
        RTTESTI_CHECK_RC(RTVfsFileQuerySize(hFile, &cbImage), VINF_SUCCESS);
        QByteArray buffer(1024 * 1024, Qt::Uninitialized);
        for (uint64_t off = 0; off < cbImage;)
        {
            const size_t cbToRead = static_cast<size_t>(qMin<uint64_t>(buffer.size(), cbImage - off));
            size_t cbRead = 0;
            const int vrcRead = RTVfsFileReadAt(hFile, off, buffer.data(), cbToRead, &cbRead);
            RTTESTI_CHECK(RT_SUCCESS(vrcRead) && cbRead == cbToRead);
            if (RT_FAILURE(vrcRead) || cbRead != cbToRead)
                break;
            RTTESTI_CHECK(merged.write(buffer.constData(), cbRead) == static_cast<qint64>(cbRead));
            off += cbRead;
        }
        merged.close();
        RTVfsFileRelease(hFile);
        const QByteArray mergedPath = strMerged.toUtf8();
        RTTESTI_CHECK_RC_RET(RTVfsFileOpenNormal(mergedPath.constData(), RTFILE_O_READ | RTFILE_O_OPEN | RTFILE_O_DENY_NONE, &hFile),
                            VINF_SUCCESS, (void)0);
        const int vrcOpen = RTFsIso9660VolOpen(hFile, 0, &hIso, NULL);
        RTVfsFileRelease(hFile);
        RTTESTI_CHECK_RC(vrcOpen, VINF_SUCCESS);
        if (RT_SUCCESS(vrcOpen))
        {
            RTTESTI_CHECK(tstPayloadRead(hIso, "/vboxuserpayload/manifest.json") == manifestBytes);
            RTTESTI_CHECK(tstPayloadRead(hIso, "/vboxuserpayload/files/0/data") == "original snapshot");
            RTVfsRelease(hIso);
        }
    }
    QFile iso(strIso);
    RTTESTI_CHECK(iso.open(QIODevice::ReadOnly));
    QCryptographicHash before(QCryptographicHash::Sha256);
    RTTESTI_CHECK(before.addData(&iso));
    iso.close();
    RTTESTI_CHECK(!UIWindowsPostInstall::createIso({ file }, strId, strIso, strError));
    RTTESTI_CHECK(iso.open(QIODevice::ReadOnly));
    QCryptographicHash after(QCryptographicHash::Sha256);
    RTTESTI_CHECK(after.addData(&iso));
    iso.close();
    RTTESTI_CHECK(before.result() == after.result());
    file.strSha256 = QString(64, '0');
    RTTESTI_CHECK(!UIWindowsPostInstall::createIso({ file }, strId, temporary.filePath("bad.iso"), strError));
    RTTESTI_CHECK(!QFileInfo::exists(temporary.filePath("bad.iso")));

    RTTestISub("Default Chrome and complete bundled tune2socks payload");
    const auto defaults = UIWindowsPostInstall::defaults();
    auto badChrome = defaults.last();
    badChrome.strSource = QStringLiteral("https://example.com/unsigned.msi");
    RTTESTI_CHECK(!UIWindowsPostInstall::validate(badChrome).isEmpty());
    auto badBundle = defaults.first();
    badBundle.strSource = QStringLiteral(":/postinstall/other");
    RTTESTI_CHECK(!UIWindowsPostInstall::validate(badBundle).isEmpty());
    const QString strDefaultsIso = temporary.filePath(QStringLiteral("defaults.iso"));
    RTTESTI_CHECK(UIWindowsPostInstall::createIso(defaults, strId, strDefaultsIso, strError));
    const QByteArray defaultsPath = strDefaultsIso.toUtf8();
    RTTESTI_CHECK_RC_RET(RTVfsFileOpenNormal(defaultsPath.constData(), RTFILE_O_READ | RTFILE_O_OPEN | RTFILE_O_DENY_NONE, &hFile),
                        VINF_SUCCESS, (void)0);
    const int vrcDefaults = RTFsIso9660VolOpen(hFile, 0, &hIso, NULL);
    RTVfsFileRelease(hFile);
    RTTESTI_CHECK_RC_RET(vrcDefaults, VINF_SUCCESS, (void)0);
    const auto defaultItems = QJsonDocument::fromJson(tstPayloadRead(hIso, "/manifest.json")).object().value("items").toArray();
    RTTESTI_CHECK(defaultItems.size() == 2 && defaultItems.at(1).toObject().value("chrome").toBool());
    RTTESTI_CHECK(defaultItems.at(0).toObject().value("name").toString() == QLatin1String("tune2socks"));
    RTTESTI_CHECK(defaultItems.at(0).toObject().value("destination").toInt() == 0);
    int cBundledFiles = 0;
    for (const auto &value : defaultItems.at(0).toObject().value("entries").toArray())
    {
        const auto entry = value.toObject();
        if (!entry.value("folder").toBool())
        {
            ++cBundledFiles;
            QFile original(QStringLiteral(":/postinstall/tune2socks/") + entry.value("path").toString());
            RTTESTI_CHECK(original.open(QIODevice::ReadOnly));
            const QByteArray payloadPath = ('/' + entry.value("source").toString()).toUtf8();
            RTTESTI_CHECK(tstPayloadRead(hIso, payloadPath.constData()) == original.readAll());
        }
    }
    RTTESTI_CHECK(cBundledFiles == 9);
    RTTESTI_CHECK(tstPayloadRead(hIso, "/chrome.ps1").contains("Get-AuthenticodeSignature"));
    RTVfsRelease(hIso);
}
