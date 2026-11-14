/* $Id$ */
/** @file
 * VBox Qt GUI - New machine identity, profiles and provisioning regression tests.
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

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QTabWidget>
#include <QUuid>
#include "UIConverter.h"
#include "UIAppearance.h"
#include "UIDesktopWidgetWatchdog.h"
#include "UITranslationEventListener.h"
#include "UIWindowsGuestOptions.h"
#include "UIWindowsGuestProvisioning.h"
#include "UINewVMIdentity.h"
#include <iprt/test.h>

/** @page pg_tst_navebox_new_vm New machine regression tests without user VMs. */

/** Runs opt-in registry integration in a separate, explicitly marked QA profile. */
void tstNaveboxNewVMRegistry();
/** Exercises payload validation and an actual read-only ISO snapshot. */
void tstNaveboxPostInstall();

/** Changes one reusable setting without bypassing the profile parser. */
static QByteArray tstProfileWith(const QByteArray &data, const QString &strKey, const QJsonValue &value)
{
    QJsonObject profile = QJsonDocument::fromJson(data).object();
    QJsonObject settings = profile.value("settings").toObject();
    settings.insert(strKey, value);
    profile.insert(QStringLiteral("settings"), settings);
    return QJsonDocument(profile).toJson();
}

/** Covers canonical comparison, random ID format and stable editor defaults. */
static void tstIdentity()
{
    RTTestISub("Stable distinct identity and canonical collisions");
    QSet<QString> macs;
    QSet<QString> uuids;
    for (int i = 0; i < 1024; ++i)
    {
        const QString strMac = UINewVMIdentity::generateMac();
        RTTESTI_CHECK(strMac.size() == 12 && !(strMac.left(2).toUInt(0, 16) & 1) && (strMac.left(2).toUInt(0, 16) & 2));
        RTTESTI_CHECK(!macs.contains(strMac));
        macs.insert(strMac);
        const auto values = UINewVMIdentity::generate();
        const QString strUuid = values.value(QStringLiteral("DmiSystemUuid"));
        RTTESTI_CHECK(!QUuid(strUuid).isNull() && !uuids.contains(strUuid));
        uuids.insert(strUuid);
        for (const QString &strKey : UINewVMIdentity::uniqueKeys())
            RTTESTI_CHECK(!values.value(strKey).isEmpty());
    }
    QMap<QString, QStringList> a, b;
    a["MAC"] << "02:ab:cd:12:34:56";
    b["MAC"] << "02ABCD123456";
    RTTESTI_CHECK(UINewVMIdentity::collision(a, b) == "MAC");
    b["MAC"] = QStringList() << "02ABCD123457";
    RTTESTI_CHECK(UINewVMIdentity::collision(a, b).isEmpty());
    a["DmiSystemSerial"] << " SERIAL-1 ";
    b["DmiSystemSerial"] << "serial-1";
    RTTESTI_CHECK(UINewVMIdentity::collision(a, b) == "DmiSystemSerial");
    b["DmiSystemSerial"] = QStringList() << "string:serial-1";
    RTTESTI_CHECK(UINewVMIdentity::collision(a, b).isEmpty());
    a.clear(); b.clear();
    const QUuid id = QUuid::createUuid();
    a["DmiSystemUuid"] << id.toString();
    b["DmiSystemUuid"] << id.toString(QUuid::WithoutBraces).toUpper();
    RTTESTI_CHECK(UINewVMIdentity::collision(a, b) == "DmiSystemUuid");
    a["DmiSystemUuid"] = QStringList() << "";
    RTTESTI_CHECK(UINewVMIdentity::collision(a, b).isEmpty());

    UIWindowsGuestOptions editor(8);
    RTTESTI_CHECK(editor.isComplete());
    const auto identity = editor.identityValues();
    const QString strMac = editor.macAddress();
    for (int i = 0; i < 10; ++i)
        RTTESTI_CHECK(editor.isComplete() && editor.identityValues() == identity && editor.macAddress() == strMac);
    editor.regenerateIdentity();
    RTTESTI_CHECK(editor.isComplete() && editor.identityValues() != identity && editor.macAddress() != strMac);
    QLineEdit *pUuid = editor.findChild<QLineEdit*>(QStringLiteral("DmiSystemUuid"));
    pUuid->clear();
    RTTESTI_CHECK(!editor.isComplete());
    pUuid->setText(QStringLiteral("00000000-0000-0000-0000-000000000000"));
    RTTESTI_CHECK(!editor.isComplete());
    pUuid->setText(QUuid::createUuid().toString(QUuid::WithoutBraces) + "junk");
    RTTESTI_CHECK(!editor.isComplete());
    editor.regenerateIdentity();
    const auto presetIdentity = editor.identityValues();
    const QString strPresetMac = editor.macAddress();
    RTTESTI_CHECK(QMetaObject::invokeMethod(&editor, "sltApplyPreset", Qt::DirectConnection));
    RTTESTI_CHECK(editor.identityValues() == presetIdentity && editor.macAddress() == strPresetMac);
    editor.findChild<QCheckBox*>(QStringLiteral("secondaryNat"))->setChecked(true);
    editor.findChild<QLineEdit*>(QStringLiteral("secondaryMac"))->setText(editor.macAddress());
    RTTESTI_CHECK(!editor.isComplete());
    editor.regenerateIdentity();
    RTTESTI_CHECK(editor.isComplete());
}

/** Covers strict atomic profiles, hardware-only operation and provision gating. */
static void tstProfiles()
{
    RTTestISub("Versioned allowlist profiles and fresh identity");
    UIWindowsGuestOptions editor(8);
    editor.setBridgedAdapters(QStringList() << "bridge-test");
    editor.setNetworkNames(QStringList() << "host-test", QStringList() << "nat-test");
    const QByteArray profile = editor.exportProfile();
    RTTESTI_CHECK(!profile.contains("DmiSystemUuid") && !profile.contains("DmiSystemSerial")
                  && !profile.contains(editor.macAddress().toUtf8()) && !profile.contains("script"));
    const auto identity = editor.identityValues();
    QString strError;
    RTTESTI_CHECK(editor.importProfile(profile, strError) && strError.isEmpty());
    RTTESTI_CHECK(editor.exportProfile() == profile && editor.identityValues() != identity);
    const auto stable = editor.identityValues();
    const QList<QByteArray> invalid =
    {
        QByteArray("[]"), QByteArray("{bad"), QByteArray(65537, ' '),
        QByteArray(profile).replace("\"version\": 1", "\"version\": 2"),
        tstProfileWith(profile, "monitors", 999), tstProfileWith(profile, "monitors", 1.5),
        tstProfileWith(profile, "nic", 9876), tstProfileWith(profile, "gpu", -42),
        tstProfileWith(profile, "secondaryNat", "true"), tstProfileWith(profile, "script", "Write-Host bad"),
        tstProfileWith(profile, "DmiSystemUuid", QUuid::createUuid().toString()),
        tstProfileWith(profile, "dns", "1.1.1.1';throw 'injected"),
        tstProfileWith(profile, "DmiSystemVendor", QString(100, 'A')),
        tstProfileWith(profile, "proxy", "http://user:password@proxy.test:8080")
    };
    for (const QByteArray &bad : invalid)
    {
        RTTESTI_CHECK(!editor.importProfile(bad, strError) && !strError.isEmpty());
        RTTESTI_CHECK(editor.exportProfile() == profile && editor.identityValues() == stable);
    }
    for (int i = 0; i < 6; ++i)
    {
        QByteArray data = tstProfileWith(profile, "attachment", i);
        data = tstProfileWith(data, "network", i == 2 ? "private-lab" : i == 3 ? "host-test" : i == 4 ? "nat-test" : "");
        RTTESTI_CHECK(editor.importProfile(data, strError));
        RTTESTI_CHECK(editor.networkMode() == i && editor.cableConnected() == (i != 5));
    }
    RTTESTI_CHECK(!editor.importProfile(tstProfileWith(tstProfileWith(profile, "attachment", 4), "network", "missing"), strError));
    QByteArray data = tstProfileWith(profile, "dns", "1.1.1.1, 8.8.8.8");
    data = tstProfileWith(data, "windows.advertisingId", true);
    RTTESTI_CHECK(editor.importProfile(data, strError));
    RTTESTI_CHECK(UIWindowsGuestProvisioning::command(&editor, editor.macAddress()).isEmpty());
    editor.setGuestProvisioningEnabled(true);
    RTTESTI_CHECK(editor.isComplete());
    const QString strCommand = UIWindowsGuestProvisioning::command(&editor, editor.macAddress());
    RTTESTI_CHECK(strCommand.contains("-EncodedCommand") && strCommand.size() < 7600);
    editor.setGuestProvisioningEnabled(false);
    RTTESTI_CHECK(editor.isComplete() && UIWindowsGuestProvisioning::command(&editor, editor.macAddress()).isEmpty());
    QFile diagnostics(QStringLiteral(":/diagnostics/browser.html"));
    RTTESTI_CHECK(diagnostics.open(QIODevice::ReadOnly));
    const QByteArray html = diagnostics.readAll();
    RTTESTI_CHECK(html.contains("canvas2d") && html.contains("connect-src 'none'") && !html.contains("fetch("));
}

/** Optionally renders the real editor panels for visual inspection. */
static void tstSnapshots()
{
    const QString strDirectory = QString::fromLocal8Bit(qgetenv("VBOX_NEWVM_TEST_SNAPSHOTS"));
    if (strDirectory.isEmpty())
        return;
    QDir directory(strDirectory);
    RTTESTI_CHECK(directory.exists() || directory.mkpath("."));
    QTabWidget tabs;
    UIWindowsGuestOptions editor(8);
    const QList<QWidget*> panels = { editor.presetSettings(), editor.networkSettings(), editor.fingerprintSettings(), editor.graphicsSettings() };
    for (QWidget *pPanel : panels)
    {
        QScrollArea *pScroll = new QScrollArea;
        pScroll->setWidgetResizable(true);
        pScroll->setWidget(pPanel);
        tabs.addTab(pScroll, QString::number(tabs.count()));
    }
    tabs.resize(900, 850);
    tabs.show();
    for (int i = 0; i < tabs.count(); ++i)
    {
        tabs.setCurrentIndex(i);
        QApplication::processEvents();
        RTTESTI_CHECK(tabs.grab().save(directory.filePath(QStringLiteral("newvm-%1.png").arg(i))));
    }
}

/** Verifies even field widths and responsive reflow without changing values. */
static void tstResponsiveForms()
{
    RTTestISub("Responsive field widths, narrow layout and action icons");
    UIWindowsGuestOptions editor(8);
    const QByteArray profile = editor.exportProfile();
    for (QPushButton *pButton : editor.findChildren<QPushButton*>())
        RTTESTI_CHECK(!pButton->icon().isNull());
    for (QWidget *pPanel : { editor.presetSettings(), editor.networkSettings(), editor.graphicsSettings() })
    {
        pPanel->setParent(0);
        pPanel->show();
        QApplication::processEvents();
        for (bool fRtl : { false, true })
        {
            pPanel->setLayoutDirection(fRtl ? Qt::RightToLeft : Qt::LeftToRight);
            for (int iWidth : { 900, 360 })
            {
                pPanel->resize(iWidth, pPanel->layout()->heightForWidth(iWidth));
                pPanel->show();
                QApplication::processEvents();
                pPanel->layout()->activate();
                QSet<int> columns;
                int iFieldWidth = -1;
                const auto cells = pPanel->findChildren<QWidget*>(QStringLiteral("newVMFormCell"), Qt::FindDirectChildrenOnly);
                RTTESTI_CHECK(!cells.isEmpty());
                for (QWidget *pCell : cells)
                {
                    columns.insert(pCell->x());
                    RTTESTI_CHECK(pCell->width() > 0 && pPanel->rect().contains(pCell->geometry()));
                    if (iFieldWidth >= 0)
                        RTTESTI_CHECK(qAbs(iFieldWidth - pCell->width()) <= 1);
                    iFieldWidth = pCell->width();
                }
                RTTESTI_CHECK(columns.size() == (iWidth == 900 ? 2 : 1));
                for (QLabel *pLabel : pPanel->findChildren<QLabel*>(QString(), Qt::FindDirectChildrenOnly))
                    if (pLabel->isVisible() && pLabel->wordWrap())
                        RTTESTI_CHECK(pLabel->height() >= pLabel->heightForWidth(pLabel->width()));
            }
        }
        pPanel->hide();
        pPanel->setParent(&editor);
    }
    RTTESTI_CHECK(editor.exportProfile() == profile);
}

int main(int argc, char **argv)
{
    RTTEST hTest;
    const int rc = RTTestInitAndCreate("tstNaveboxNewVM", &hTest);
    if (rc)
        return rc;
    RTTestBanner(hTest);
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("VBOX_DESKTOPWATCHDOGPOLICY_SYNTHTEST", "Disabled");
    QApplication app(argc, argv);
    app.setStyle(QStringLiteral("Fusion"));
    app.setStyleSheet(UIAppearance::styleSheet(app.palette()));
    const QString strFont = QString::fromLocal8Bit(qgetenv("VBOX_GUI_TEST_FONT"));
    if (!strFont.isEmpty())
    {
        const int iFont = QFontDatabase::addApplicationFont(strFont);
        RTTESTI_CHECK(iFont >= 0);
        if (iFont >= 0)
            app.setFont(QFont(QFontDatabase::applicationFontFamilies(iFont).value(0), 9));
    }
    UIConverter::create();
    UIDesktopWidgetWatchdog::create();
    UITranslationEventListener::create();
    tstIdentity();
    tstProfiles();
    tstNaveboxPostInstall();
    tstResponsiveForms();
    tstSnapshots();
    if (qEnvironmentVariableIsSet("VBOX_NEWVM_TEST_REGISTRY"))
        tstNaveboxNewVMRegistry();
    UITranslationEventListener::destroy();
    UIDesktopWidgetWatchdog::destroy();
    UIConverter::destroy();
    return RTTestSummaryAndDestroy(hTest);
}
