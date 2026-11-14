/* $Id$ */
/** @file
 * VBox Qt GUI - Windows guest customization editor.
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

/* Qt includes: */
#include <QCheckBox>
#include <QAction>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSpinBox>
#include <QStringConverter>
#include <QTimeZone>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include "UIIconPool.h"
#include "UITranslationEventListener.h"
#include "UIWindowsGuestOptions.h"
#include "UIWindowsPostInstallEditor.h"
#include "UIWindowsGuestProvisioning.h"
#include "UINewVMIdentity.h"
#include "UINewVMFormLayout.h"
#include <QCoreApplication>
#include <QFileDialog>
#include <QMessageBox>
#include <QSaveFile>
#include "KAudioControllerType.h"
#include "KGraphicsControllerType.h"
#include "KNetworkAdapterType.h"
#include <iprt/net.h>
#include <iprt/assert.h>

/** @page pg_ui_windows_guest_options Windows guest configuration panels. */

UIWindowsGuestOptions::UIWindowsGuestOptions(ulong uMaxGuestMonitors, QWidget *pParent /* = 0 */)
    : QWidget(pParent)
    , m_fGuestProvisioningEnabled(false)
    , m_pPostInstall(new UIWindowsPostInstallEditor(this))
    , m_pCableConnected(new QCheckBox)
    , m_pNetworkName(new QComboBox)
    , m_pGuestSettingsHint(new QLabel)
    , m_pPresetGroup(new QWidget(this))
    , m_pPreset(new QComboBox(m_pPresetGroup))
    , m_pPresetHint(new QLabel(m_pPresetGroup))
    , m_pAntiOSGroup(new QWidget(this))
    , m_pFingerprintGroup(new QWidget(this))
    , m_pNetworkMode(new QComboBox)
    , m_pBridge(new QComboBox)
    , m_pAdapterType(new QComboBox)
    , m_pSecondaryNat(new QCheckBox)
    , m_pSecondaryMac(new QLineEdit)
    , m_pGraphicsController(new QComboBox)
    , m_pAudioController(new QComboBox)
    , m_pCustomScript(new QLineEdit(m_pAntiOSGroup))
    , m_pNetworkGroup(new QWidget(this))
    , m_pProxy(new QLineEdit(m_pNetworkGroup))
    , m_pDnsServers(new QLineEdit(m_pNetworkGroup))
    , m_pDnsSuffix(new QLineEdit(m_pNetworkGroup))
    , m_pMacAddress(new QLineEdit(m_pNetworkGroup))
    , m_pRegionalGroup(new QWidget(this))
    , m_pTimeZone(new QComboBox(m_pRegionalGroup))
    , m_pRegionalFormat(new QComboBox(m_pRegionalGroup))
    , m_pSystemLocale(new QCheckBox(m_pRegionalGroup))
    , m_pGraphicsGroup(new QWidget(this))
    , m_pGraphics(new QComboBox(m_pGraphicsGroup))
    , m_pMonitorCount(new QSpinBox(m_pGraphicsGroup))
    , m_pValidationError(new QLabel(m_pNetworkGroup))
{
    QFormLayout *pNetworkLayout = new QFormLayout(m_pNetworkGroup);
    pNetworkLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_pNetworkMode->addItem(QString(), 0);
    m_pNetworkMode->addItem(QString(), 1);
    m_pNetworkMode->addItem(QString(), 2);
    m_pNetworkMode->addItem(QString(), 3);
    m_pNetworkMode->addItem(QString(), 4);
    m_pNetworkMode->addItem(QString(), 5);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pNetworkMode);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pBridge);
    m_pNetworkName->setEditable(true);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pNetworkName);
    m_pCableConnected->setChecked(true);
    pNetworkLayout->addRow(QString(), m_pCableConnected);
    m_pGuestSettingsHint->setWordWrap(true);
    pNetworkLayout->addRow(m_pGuestSettingsHint);
    m_pAdapterType->addItem(QString(), -1);
    m_pAdapterType->addItem(QStringLiteral("Intel PRO/1000 MT Desktop"), KNetworkAdapterType_I82540EM);
    m_pAdapterType->addItem(QStringLiteral("Intel PRO/1000 T Server"), KNetworkAdapterType_I82543GC);
    m_pAdapterType->addItem(QStringLiteral("Paravirtualized Network (virtio-net)"), KNetworkAdapterType_Virtio);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pAdapterType);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pMacAddress);
    pNetworkLayout->addRow(QString(), m_pSecondaryNat);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pSecondaryMac);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pDnsServers);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pDnsSuffix);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pProxy);
    m_pValidationError->setWordWrap(true);
    pNetworkLayout->addRow(m_pValidationError);
    connect(m_pNetworkMode, &QComboBox::currentIndexChanged, this, [this]
    {
        m_pBridge->setEnabled(networkMode() == 1);
        m_pCableConnected->setEnabled(networkMode() != 5);
        updateNetworkNames();
        updateValidation();
    });
    m_pBridge->setEnabled(false);
    updateNetworkNames();
    connect(m_pNetworkName, &QComboBox::currentTextChanged, this, &UIWindowsGuestOptions::updateValidation);
    connect(m_pBridge, &QComboBox::currentIndexChanged, this, &UIWindowsGuestOptions::updateValidation);
    connect(m_pSecondaryNat, &QCheckBox::toggled, this, [this](bool fEnabled)
    {
        m_pSecondaryMac->setEnabled(fEnabled);
        updateValidation();
    });
    m_pSecondaryMac->setEnabled(false);
    for (QLineEdit *pMac : { m_pMacAddress, m_pSecondaryMac })
    {
        QAction *pGenerate = pMac->addAction(UIIconPool::iconSet(":/refresh_16px.png"), QLineEdit::TrailingPosition);
        pGenerate->setToolTip(QCoreApplication::translate("UIWizardNewVM", "Generate a locally administered MAC address"));
        connect(pGenerate, &QAction::triggered, this, [pMac]
        {
            pMac->setText(UINewVMIdentity::generateMac());
        });
    }

    QSet<QString> zones;
    zones.insert(QStringLiteral("UTC"));
    for (const QByteArray &id : QTimeZone::availableTimeZoneIds())
    {
        const QByteArray windowsId = QTimeZone::ianaIdToWindowsId(id);
        if (!windowsId.isEmpty())
            zones.insert(QString::fromLatin1(windowsId));
    }
    QStringList sortedZones = zones.values();
    sortedZones.sort();
    m_pTimeZone->addItem(QString(), QString());
    for (const QString &strZone : sortedZones)
        m_pTimeZone->addItem(strZone, strZone);
    QFormLayout *pRegionalLayout = new QFormLayout(m_pRegionalGroup);
    pRegionalLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    pRegionalLayout->addRow(new QLabel(m_pRegionalGroup), m_pTimeZone);
    m_pRegionalFormat->addItem(QString(), QString());
    /* Offer common Windows culture tags with both a language and a region. */
    static const char * const s_apszFormats[] =
    {
        "ar-SA", "de-DE", "en-AU", "en-CA", "en-GB", "en-US", "es-ES", "es-MX", "fr-CA", "fr-FR",
        "hi-IN", "id-ID", "it-IT", "ja-JP", "ko-KR", "nl-NL", "pl-PL", "pt-BR", "pt-PT", "ru-RU",
        "th-TH", "tr-TR", "uk-UA", "vi-VN", "zh-CN", "zh-TW"
    };
    for (const char *pszFormat : s_apszFormats)
    {
        const QString strTag = QString::fromLatin1(pszFormat);
        const QLocale locale(strTag);
        m_pRegionalFormat->addItem(QStringLiteral("%1 (%2) - %3")
                                   .arg(locale.nativeLanguageName(), locale.nativeTerritoryName(), strTag), strTag);
    }
    pRegionalLayout->addRow(new QLabel(m_pRegionalGroup), m_pRegionalFormat);
    pRegionalLayout->addRow(QString(), m_pSystemLocale);
    m_pSystemLocale->setEnabled(false);
    connect(m_pRegionalFormat, &QComboBox::currentIndexChanged, this, [this]
    {
        m_pSystemLocale->setEnabled(!regionalFormat().isEmpty());
    });

    m_pGraphics->addItem(QString(), Qt::PartiallyChecked);
#ifdef VBOX_WITH_3D_ACCELERATION
    m_pGraphics->addItem(QString(), Qt::Checked);
    m_pGraphics->addItem(QString(), Qt::Unchecked);
#else
    m_pGraphics->setEnabled(false);
#endif
    QFormLayout *pGraphicsLayout = new QFormLayout(m_pGraphicsGroup);
    pGraphicsLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_pMonitorCount->setRange(0, static_cast<int>(uMaxGuestMonitors));
    m_pMonitorCount->setEnabled(uMaxGuestMonitors > 0);
    pGraphicsLayout->addRow(new QLabel(m_pGraphicsGroup), m_pMonitorCount);
    pGraphicsLayout->addRow(new QLabel(m_pGraphicsGroup), m_pGraphics);
    m_pGraphicsController->addItem(QString(), -1);
    m_pGraphicsController->addItem(QStringLiteral("VBoxSVGA"), KGraphicsControllerType_VBoxSVGA);
    m_pGraphicsController->addItem(QStringLiteral("VBoxVGA (legacy)"), KGraphicsControllerType_VBoxVGA);
    m_pGraphicsController->addItem(QStringLiteral("VMSVGA"), KGraphicsControllerType_VMSVGA);
    pGraphicsLayout->addRow(new QLabel(m_pGraphicsGroup), m_pGraphicsController);
    m_pAudioController->addItem(QString(), -1);
    m_pAudioController->addItem(QStringLiteral("Intel HD Audio"), KAudioControllerType_HDA);
    m_pAudioController->addItem(QStringLiteral("ICH AC97"), KAudioControllerType_AC97);
    pGraphicsLayout->addRow(new QLabel(m_pGraphicsGroup), m_pAudioController);
    connect(m_pGraphicsController, &QComboBox::currentIndexChanged, this, &UIWindowsGuestOptions::updateValidation);
    connect(m_pGraphics, &QComboBox::currentIndexChanged, this, &UIWindowsGuestOptions::updateValidation);

    prepareAdvancedPanels();
    connect(m_pPostInstall, &UIWindowsPostInstallEditor::sigChanged, this, &UIWindowsGuestOptions::updateValidation);
    for (QWidget *pPanel : { m_pPresetGroup, m_pNetworkGroup, m_pRegionalGroup,
                             m_pGraphicsGroup, m_pAntiOSGroup, m_pFingerprintGroup })
        UINewVMFormLayout::convert(pPanel);
    regenerateIdentity();
    setGuestProvisioningEnabled(false);
    /* Stable names are also used by the profile serializer and regression tests. */
    m_pNetworkMode->setObjectName(QStringLiteral("attachment"));
    m_pMacAddress->setObjectName(QStringLiteral("primaryMac"));
    m_pSecondaryMac->setObjectName(QStringLiteral("secondaryMac"));
    m_pSecondaryNat->setObjectName(QStringLiteral("secondaryNat"));
    m_pNetworkName->setObjectName(QStringLiteral("networkName"));

    for (QLineEdit *pField : { m_pMacAddress, m_pSecondaryMac, m_pDnsServers, m_pDnsSuffix, m_pProxy })
        connect(pField, &QLineEdit::textChanged, this, &UIWindowsGuestOptions::updateValidation);
    connect(&translationEventListener(), &UITranslationEventListener::sigRetranslateUI,
            this, &UIWindowsGuestOptions::sltRetranslateUI);
    sltRetranslateUI();
}

void UIWindowsGuestOptions::updateValidation()
{
    const QString strError = validationError();
    m_pValidationError->setText(strError);
    m_pValidationError->setVisible(!strError.isEmpty());
    emit sigValidityChanged();
}

void UIWindowsGuestOptions::prepareAdvancedPanels()
{
    QFormLayout *pProfiles = new QFormLayout(m_pPresetGroup);
    m_pPresetHint->setWordWrap(true);
    pProfiles->addRow(m_pPresetHint);
    m_pPreset->addItems(QStringList() << QCoreApplication::translate("UIWizardNewVM", "Windows defaults")
                                     << QCoreApplication::translate("UIWizardNewVM", "Quiet workstation")
                                     << QCoreApplication::translate("UIWizardNewVM", "Media workstation")
                                     << QCoreApplication::translate("UIWizardNewVM", "Network compatibility lab"));
    pProfiles->addRow(QCoreApplication::translate("UIWizardNewVM", "Configuration profile"), m_pPreset);
    QPushButton *pApply = new QPushButton(QCoreApplication::translate("UIWizardNewVM", "Apply selected preset"), m_pPresetGroup);
    pApply->setIcon(UIIconPool::iconSet(":/refresh_16px.png"));
    pProfiles->addRow(QString(), pApply);
    QPushButton *pExport = new QPushButton(QCoreApplication::translate("UIWizardNewVM", "Save reusable profile..."));
    QPushButton *pImport = new QPushButton(QCoreApplication::translate("UIWizardNewVM", "Load profile with new identity..."));
    pExport->setIcon(UIIconPool::iconSet(":/edata_save_16px.png"));
    pImport->setIcon(UIIconPool::iconSet(":/import_16px.png"));
    pProfiles->addRow(pExport);
    pProfiles->addRow(pImport);
    connect(pExport, &QPushButton::clicked, this, [this]
    {
        const QByteArray data = exportProfile();
        UIWindowsGuestOptions probe(m_pMonitorCount->maximum());
        QStringList bridges;
        for (int i = 0; i < m_pBridge->count(); ++i)
            bridges << m_pBridge->itemText(i);
        probe.setBridgedAdapters(bridges);
        probe.setNetworkNames(m_hostOnlyNetworks, m_natNetworks);
        QString strError;
        if (!probe.importProfile(data, strError))
        {
            QMessageBox::warning(this, QCoreApplication::translate("UIWizardNewVM", "Save profile"), strError);
            return;
        }
        const QString strPath = QFileDialog::getSaveFileName(this, QCoreApplication::translate("UIWizardNewVM", "Save profile"),
                                                            QString(), QStringLiteral("Navebox profile (*.json)"));
        if (strPath.isEmpty())
            return;
        QSaveFile file(strPath);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
            QMessageBox::warning(this, QCoreApplication::translate("UIWizardNewVM", "Save profile"), file.errorString());
    });
    connect(pImport, &QPushButton::clicked, this, [this]
    {
        const QString strPath = QFileDialog::getOpenFileName(this, QCoreApplication::translate("UIWizardNewVM", "Load profile"),
                                                            QString(), QStringLiteral("Navebox profile (*.json)"));
        if (strPath.isEmpty())
            return;
        QFile file(strPath);
        QString strError;
        if (!file.open(QIODevice::ReadOnly))
            strError = file.errorString();
        else if (file.size() > 65536)
            strError = QCoreApplication::translate("UIWizardNewVM", "Profiles must be at most 64 KiB.");
        else
            importProfile(file.readAll(), strError);
        if (!strError.isEmpty())
            QMessageBox::warning(this, QCoreApplication::translate("UIWizardNewVM", "Load profile"), strError);
    });
    connect(pApply, &QPushButton::clicked, this, &UIWindowsGuestOptions::sltApplyPreset);

    QFormLayout *pOS = new QFormLayout(m_pAntiOSGroup);
    const struct { const char *pszKey; const char *pszLabel; bool fNetwork; } aOptions[] =
    {
        { "blockIPv6", "Block IPv6 traffic in this guest", true },
        { "blockNetBIOS", "Disable NetBIOS on adapter 1", true },
        { "blockQUIC", "Block QUIC (outbound UDP 443)", true },
        { "advertisingId", "Disable the Windows advertising ID", false },
        { "tailoredExperiences", "Disable tailored diagnostic experiences", false },
        { "backgroundApps", "Disable background activity for Windows apps", false },
        { "deliveryOptimization", "Disable peer-to-peer update downloads", false },
        { "notifyUpdates", "Notify before Windows Update downloads (managed editions)", false },
        { "highPerformance", "Use the high performance power plan", false },
        { "disableHibernate", "Disable hibernation", false }
    };
    for (const auto &item : aOptions)
    {
        QCheckBox *pCheck = new QCheckBox(QCoreApplication::translate("UIWizardNewVM", item.pszLabel));
        m_options.insert(QString::fromLatin1(item.pszKey), pCheck);
        QFormLayout *pTarget = item.fNetwork ? static_cast<QFormLayout*>(m_pNetworkGroup->layout()) : pOS;
        pTarget->addRow(pCheck);
        connect(pCheck, &QCheckBox::toggled, this, &UIWindowsGuestOptions::updateValidation);
    }
    QLabel *pScriptHelp = new QLabel(QCoreApplication::translate("UIWizardNewVM", "Optional PowerShell runs inside this Windows guest as the setup "
                                                      "administrator at first sign-in. Select a UTF-8 .ps1 file."), m_pAntiOSGroup);
    pScriptHelp->setWordWrap(true);
    pOS->addRow(pScriptHelp);
    QAction *pBrowseScript = m_pCustomScript->addAction(UIIconPool::iconSet(":/select_file_16px.png"), QLineEdit::TrailingPosition);
    pBrowseScript->setToolTip(QCoreApplication::translate("UIWizardNewVM", "Select a UTF-8 PowerShell script"));
    connect(pBrowseScript, &QAction::triggered, this, [this]
    {
        const QString strPath = QFileDialog::getOpenFileName(this, QCoreApplication::translate("UIWizardNewVM", "Guest provisioning script"),
                                                            m_pCustomScript->text(), QStringLiteral("PowerShell (*.ps1)"));
        if (!strPath.isEmpty())
            m_pCustomScript->setText(strPath);
    });
    pOS->addRow(QCoreApplication::translate("UIWizardNewVM", "Guest provisioning script"), m_pCustomScript);
    connect(m_pCustomScript, &QLineEdit::textChanged, this, &UIWindowsGuestOptions::updateValidation);

    QFormLayout *pIdentity = new QFormLayout(m_pFingerprintGroup);
    QLabel *pIdentityHelp = new QLabel(QCoreApplication::translate("UIWizardNewVM", "These SMBIOS values are exposed by the VM firmware to the guest OS. Unique UUID, serials and MACs are checked against registered VMs before creation. "
                                                        "Canvas and WebGL output depends on the guest graphics driver, fonts and applications."));
    pIdentityHelp->setWordWrap(true);
    pIdentity->addRow(pIdentityHelp);
    const struct { const char *pszKey; const char *pszLabel; } aIdentity[] =
    {
        { "DmiSystemVendor", "System manufacturer" }, { "DmiSystemProduct", "System model" },
        { "DmiSystemVersion", "System version" }, { "DmiSystemSerial", "System serial number" },
        { "DmiSystemUuid", "System UUID" }, { "DmiBoardVendor", "Motherboard manufacturer" },
        { "DmiBoardProduct", "Motherboard model" }, { "DmiBoardSerial", "Motherboard serial number" },
        { "DmiBIOSVendor", "BIOS manufacturer" }, { "DmiBIOSVersion", "BIOS version" },
        { "DmiSystemSKU", "System SKU" }, { "DmiSystemFamily", "System family" },
        { "DmiBoardVersion", "Motherboard version" }, { "DmiBoardAssetTag", "Motherboard asset tag" },
        { "DmiChassisVendor", "Chassis manufacturer" }, { "DmiChassisVersion", "Chassis version" },
        { "DmiChassisSerial", "Chassis serial number" }, { "DmiChassisAssetTag", "Chassis asset tag" }
    };
    for (const auto &item : aIdentity)
    {
        QLineEdit *pField = new QLineEdit(m_pFingerprintGroup);
        pField->setMaxLength(64);
        pField->setObjectName(QString::fromLatin1(item.pszKey));
        pField->setPlaceholderText(QCoreApplication::translate("UIWizardNewVM", "Firmware default"));
        m_identity.insert(QString::fromLatin1(item.pszKey), pField);
        pIdentity->addRow(QCoreApplication::translate("UIWizardNewVM", item.pszLabel), pField);
        connect(pField, &QLineEdit::textChanged, this, &UIWindowsGuestOptions::updateValidation);
    }
    QPushButton *pGenerate = new QPushButton(QCoreApplication::translate("UIWizardNewVM", "Generate new serials, UUID and MACs"), m_pFingerprintGroup);
    pGenerate->setIcon(UIIconPool::iconSet(":/refresh_16px.png"));
    pIdentity->addRow(QString(), pGenerate);
    connect(pGenerate, &QPushButton::clicked, this, &UIWindowsGuestOptions::regenerateIdentity);
    QPushButton *pDiagnostics = new QPushButton(QCoreApplication::translate("UIWizardNewVM", "Export offline browser diagnostics..."));
    pDiagnostics->setIcon(UIIconPool::iconSet(":/file_manager_16px.png"));
    pIdentity->addRow(pDiagnostics);
    connect(pDiagnostics, &QPushButton::clicked, this, [this]
    {
        const QString strPath = QFileDialog::getSaveFileName(this, QCoreApplication::translate("UIWizardNewVM", "Export browser diagnostics"),
                                                            QStringLiteral("navebox-browser-diagnostics.html"), QStringLiteral("HTML (*.html)"));
        if (strPath.isEmpty())
            return;
        QFile source(QStringLiteral(":/diagnostics/browser.html"));
        QSaveFile destination(strPath);
        if (!source.open(QIODevice::ReadOnly))
        {
            QMessageBox::warning(this, QCoreApplication::translate("UIWizardNewVM", "Export browser diagnostics"), source.errorString());
            return;
        }
        const QByteArray data = source.readAll();
        if (!destination.open(QIODevice::WriteOnly) || destination.write(data) != data.size() || !destination.commit())
            QMessageBox::warning(this, QCoreApplication::translate("UIWizardNewVM", "Export browser diagnostics"), destination.errorString());
    });
}

void UIWindowsGuestOptions::sltApplyPreset()
{
    const int iPreset = m_pPreset->currentIndex();
    for (QCheckBox *pCheck : m_options)
        pCheck->setChecked(false);
    m_pNetworkMode->setCurrentIndex(0);
    m_pSecondaryNat->setChecked(false);
    m_pAdapterType->setCurrentIndex(0);
    m_pGraphicsController->setCurrentIndex(0);
    m_pAudioController->setCurrentIndex(0);
    m_pMonitorCount->setValue(0);
    m_pGraphics->setCurrentIndex(0);
    for (QLineEdit *pField : { m_pDnsServers, m_pDnsSuffix, m_pProxy })
        pField->clear();
    m_pCableConnected->setChecked(true);
    m_pTimeZone->setCurrentIndex(0);
    m_pRegionalFormat->setCurrentIndex(0);
    m_pSystemLocale->setChecked(false);
    if (iPreset == 1)
        for (const char *pszKey : { "advertisingId", "tailoredExperiences", "backgroundApps", "deliveryOptimization" })
            m_options.value(QString::fromLatin1(pszKey))->setChecked(true);
    if (iPreset == 2)
    {
        m_options.value(QStringLiteral("highPerformance"))->setChecked(true);
        m_options.value(QStringLiteral("disableHibernate"))->setChecked(true);
        m_pMonitorCount->setValue(qMin(2, m_pMonitorCount->maximum()));
#ifdef VBOX_WITH_3D_ACCELERATION
        m_pGraphics->setCurrentIndex(1);
#endif
    }
    if (iPreset == 3)
    {
        m_options.value(QStringLiteral("blockQUIC"))->setChecked(true);
        m_options.value(QStringLiteral("blockNetBIOS"))->setChecked(true);
    }
    updateValidation();
}

void UIWindowsGuestOptions::setBridgedAdapters(const QStringList &names)
{
    m_pBridge->clear();
    m_pBridge->addItems(names);
}

int UIWindowsGuestOptions::networkMode() const
{
    return m_pNetworkMode->currentData().toInt();
}

QString UIWindowsGuestOptions::bridgedAdapter() const
{
    return m_pBridge->currentText();
}

int UIWindowsGuestOptions::networkAdapterType() const
{
    return m_pAdapterType->currentData().toInt();
}

bool UIWindowsGuestOptions::secondaryNatEnabled() const
{
    return m_pSecondaryNat->isChecked();
}

QString UIWindowsGuestOptions::secondaryMacAddress() const
{
    return m_pSecondaryMac->text().trimmed().remove(':').remove('-').toUpper();
}

int UIWindowsGuestOptions::graphicsController() const
{
    return m_pGraphicsController->currentData().toInt();
}

int UIWindowsGuestOptions::audioController() const
{
    return m_pAudioController->currentData().toInt();
}

bool UIWindowsGuestOptions::option(const QString &strName) const
{
    return m_fGuestProvisioningEnabled && m_options.contains(strName) && m_options.value(strName)->isChecked();
}

QMap<QString, QString> UIWindowsGuestOptions::identityValues() const
{
    QMap<QString, QString> values;
    for (auto it = m_identity.cbegin(); it != m_identity.cend(); ++it)
        if (!it.value()->text().trimmed().isEmpty())
            values.insert(it.key(), it.value()->text().trimmed());
    return values;
}

QString UIWindowsGuestOptions::customScript() const
{
    if (!m_fGuestProvisioningEnabled || m_pCustomScript->text().isEmpty())
        return QString();
    QFile file(m_pCustomScript->text());
    if (!file.open(QIODevice::ReadOnly) || file.size() > 32768)
        return QString();
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString script = decoder(file.readAll());
    return decoder.hasError() ? QString() : script;
}

bool UIWindowsGuestOptions::isComplete() const
{
    return validationError().isEmpty();
}

QString UIWindowsGuestOptions::validationError(QWidget **ppPanel /* = 0 */) const
{
    if (ppPanel)
        *ppPanel = m_pNetworkGroup;
    if (networkMode() == 1 && bridgedAdapter().isEmpty())
        return QCoreApplication::translate("UIWizardNewVM", "Select an available host interface for bridged networking.");
    if (networkMode() >= 2 && networkMode() <= 4)
    {
        const QString strName = networkName();
        static const QRegularExpression namePattern(QStringLiteral("\\A[^\\x00-\\x1f\\x7f]{1,128}\\z"));
        if (!namePattern.match(strName).hasMatch()
            || (networkMode() == 3 && !m_hostOnlyNetworks.contains(strName))
            || (networkMode() == 4 && !m_natNetworks.contains(strName)))
            return QCoreApplication::translate("UIWizardNewVM", "Select an available host-only or NAT Network, or enter an internal network name.");
    }
    if (graphicsController() == KGraphicsControllerType_VBoxVGA && acceleration3D() == Qt::Checked)
    {
        if (ppPanel)
            *ppPanel = m_pGraphicsGroup;
        return QCoreApplication::translate("UIWizardNewVM", "Use VBoxSVGA for accelerated Windows graphics.");
    }
    for (QLineEdit *pMacField : { m_pMacAddress, m_pSecondaryMac })
    {
        if (pMacField == m_pSecondaryMac && !secondaryNatEnabled())
            continue;
        const QString strMacInput = pMacField->text().trimmed();
        if (strMacInput.isEmpty())
            return QCoreApplication::translate("UIWizardNewVM", "A unique MAC address is required. Use the generate button.");
        const QString strMac = QString(strMacInput).remove(':').remove('-').toUpper();
        static const QRegularExpression pattern(QStringLiteral("\\A(?:[A-Fa-f0-9]{12}|[A-Fa-f0-9]{2}([:-])"
                                                                "(?:[A-Fa-f0-9]{2}\\1){4}[A-Fa-f0-9]{2})\\z"));
        if (!pattern.match(strMacInput).hasMatch()
            || strMac == QStringLiteral("000000000000")
            || (strMacInput.left(2).toUInt(0, 16) & 1))
            return QCoreApplication::translate("UIWizardNewVM", "Enter a nonzero unicast MAC address with 12 hexadecimal digits.");
    }
    if (secondaryNatEnabled() && !macAddress().isEmpty() && macAddress() == secondaryMacAddress())
        return QCoreApplication::translate("UIWizardNewVM", "Each virtual network adapter needs a distinct MAC address.");
    if (option(QStringLiteral("blockIPv6")))
        for (const QString &strServer : dnsServers())
            if (strServer.contains(':'))
                return QCoreApplication::translate("UIWizardNewVM", "Use IPv4 DNS servers when IPv6 traffic is blocked.");
    if (ppPanel)
        *ppPanel = m_pFingerprintGroup;
    for (auto it = m_identity.cbegin(); it != m_identity.cend(); ++it)
    {
        const QString strValue = it.value()->text().trimmed();
        if (strValue.isEmpty())
        {
            if (UINewVMIdentity::uniqueKeys().contains(it.key()))
                return QCoreApplication::translate("UIWizardNewVM", "UUID and serials are required. Generate a new identity or enter unique values.");
            continue;
        }
        if (UINewVMIdentity::uniqueKeys().contains(it.key()) && strValue == QLatin1String("0"))
            return QCoreApplication::translate("UIWizardNewVM", "A firmware placeholder cannot be used as a unique identity. Generate a new identity.");
        if (it.key() == QStringLiteral("DmiSystemUuid"))
        {
            const QUuid uuid(strValue);
            if (uuid.isNull() || (strValue.compare(uuid.toString(QUuid::WithoutBraces), Qt::CaseInsensitive) != 0
                                 && strValue.compare(uuid.toString(), Qt::CaseInsensitive) != 0))
                return QCoreApplication::translate("UIWizardNewVM", "Enter a valid, nonzero system UUID.");
        }
        else
        {
            static const QRegularExpression printable(QStringLiteral("\\A[\\x20-\\x7e]{1,64}\\z"));
            if (!printable.match(strValue).hasMatch())
                return QCoreApplication::translate("UIWizardNewVM", "SMBIOS values must contain at most 64 printable ASCII characters.");
        }
    }
    if (!m_fGuestProvisioningEnabled)
        return QString();
    if (ppPanel)
        *ppPanel = m_pPostInstall;
    const QString strPayloadError = UIWindowsPostInstall::validate(m_pPostInstall->items());
    if (!strPayloadError.isEmpty())
        return strPayloadError;
    if (networkMode() == 5 && (!dnsServers().isEmpty() || !dnsSuffix().isEmpty() || option(QStringLiteral("blockNetBIOS"))))
    {
        if (ppPanel)
            *ppPanel = m_pNetworkGroup;
        return QCoreApplication::translate("UIWizardNewVM", "Adapter 1 must be enabled to apply its Windows DNS and NetBIOS settings.");
    }
    if (ppPanel)
        *ppPanel = m_pAntiOSGroup;
    if (!m_pCustomScript->text().isEmpty())
    {
        if (QFileInfo(m_pCustomScript->text()).suffix().compare(QStringLiteral("ps1"), Qt::CaseInsensitive) != 0
            || customScript().isEmpty())
            return QCoreApplication::translate("UIWizardNewVM", "Select a readable UTF-8 PowerShell script of at most 32 KiB.");
    }

    if (ppPanel)
        *ppPanel = m_pNetworkGroup;
    const QStringList servers = dnsServers();
    if (servers.size() > 2)
        return QCoreApplication::translate("UIWizardNewVM", "Enter at most two DNS server addresses, separated by a comma.");
    for (const QString &strAddress : servers)
    {
        /* Exclude scope IDs, script syntax and ambiguous zero-padded IPv4 octets. */
        static const QRegularExpression pattern(QStringLiteral("\\A[0-9A-Fa-f:.]{1,45}\\z"));
        static const QRegularExpression leadingZero(QStringLiteral("(?:\\A|[.:])0[0-9]+(?=\\.|\\z)"));
        const QByteArray address = strAddress.toLatin1();
        if (!pattern.match(strAddress).hasMatch()
            || (strAddress.contains('.') && leadingZero.match(strAddress).hasMatch())
            || !(RTNetIsIPv4AddrStr(address.constData()) || RTNetIsIPv6AddrStr(address.constData())))
            return QCoreApplication::translate("UIWizardNewVM", "Enter DNS servers as IPv4 or IPv6 addresses without scope IDs or zero-padded IPv4 octets.");
        if (RTNetStrIsIPv4AddrAny(address.constData()) || RTNetStrIsIPv6AddrAny(address.constData()))
            return QCoreApplication::translate("UIWizardNewVM", "An unspecified IP address cannot be used as a DNS server.");
    }

    const QString strSuffix = dnsSuffix();
    if (!strSuffix.isEmpty())
    {
        static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?\\z"));
        const QString strError = QCoreApplication::translate("UIWizardNewVM", "Enter a valid DNS suffix, such as lab.example.com.");
        if (strSuffix.size() > 253)
            return strError;
        for (const QString &strLabel : strSuffix.split('.'))
            if (!pattern.match(strLabel).hasMatch())
                return strError;
    }

    const QString strEndpoint = proxyEndpoint();
    /* Accept only a host and a numeric port. */
    static const QRegularExpression pattern(QStringLiteral("\\A(?:[A-Za-z0-9][A-Za-z0-9.-]{0,252}"
                                                            "|\\[[A-Fa-f0-9:.]+\\]):[0-9]{1,5}\\z"));
    const QUrl url(QStringLiteral("http://") + strEndpoint, QUrl::StrictMode);
    if (!strEndpoint.isEmpty() && (strEndpoint.size() > 259 || !pattern.match(strEndpoint).hasMatch()
        || !url.isValid() || url.host().isEmpty() || url.port() <= 0))
        return QCoreApplication::translate("UIWizardNewVM", "Enter a proxy host and port without a URL scheme or credentials.");
    if (UIWindowsGuestProvisioning::command(this, QStringLiteral("080027000001")).size() > 7600)
    {
        if (ppPanel)
            *ppPanel = m_pAntiOSGroup;
        return QCoreApplication::translate("UIWizardNewVM", "The compressed provisioning command is too large. Shorten the custom script.");
    }
    return QString();
}

QString UIWindowsGuestOptions::proxyEndpoint() const
{
    return m_pProxy->text().trimmed();
}

QStringList UIWindowsGuestOptions::dnsServers() const
{
    const QString strText = m_pDnsServers->text().trimmed();
    if (strText.isEmpty())
        return QStringList();
    QStringList servers = strText.split(',');
    for (QString &strAddress : servers)
        strAddress = strAddress.trimmed();
    return servers;
}

QString UIWindowsGuestOptions::dnsSuffix() const
{
    return m_pDnsSuffix->text().trimmed();
}

QString UIWindowsGuestOptions::macAddress() const
{
    return m_pMacAddress->text().trimmed().remove(':').remove('-').toUpper();
}

QString UIWindowsGuestOptions::timeZone() const
{
    return m_pTimeZone->currentData().toString();
}

QString UIWindowsGuestOptions::regionalFormat() const
{
    return m_pRegionalFormat->currentData().toString();
}

bool UIWindowsGuestOptions::applySystemLocale() const
{
    return !regionalFormat().isEmpty() && m_pSystemLocale->isChecked();
}

Qt::CheckState UIWindowsGuestOptions::acceleration3D() const
{
    return static_cast<Qt::CheckState>(m_pGraphics->currentData().toInt());
}

ulong UIWindowsGuestOptions::monitorCount() const
{
    return static_cast<ulong>(m_pMonitorCount->value());
}

void UIWindowsGuestOptions::sltRetranslateUI()
{
    m_pPresetHint->setText(QCoreApplication::translate("UIWizardNewVM", "Built-in presets keep your identity and custom script. Saved customization profiles exclude UUID, serials, MACs, credentials and scripts. "
                                           "Loading a file validates all settings, clears the script and generates a new identity. RAM, CPU, storage and installer settings are configured separately."));
    m_pGuestSettingsHint->setText(QCoreApplication::translate("UIWizardNewVM", "DNS, proxy, locale and Windows policies require a supported unattended Windows 10/11 ISO. Hardware and identity settings also work with manual installation."));
    m_pCableConnected->setText(QCoreApplication::translate("UIWizardNewVM", "Cable connected"));
    m_pNetworkMode->setItemText(2, QCoreApplication::translate("UIWizardNewVM", "Internal network"));
    m_pNetworkMode->setItemText(3, QCoreApplication::translate("UIWizardNewVM", "Host-only adapter"));
    m_pNetworkMode->setItemText(4, QCoreApplication::translate("UIWizardNewVM", "NAT Network"));
    m_pNetworkMode->setItemText(5, QCoreApplication::translate("UIWizardNewVM", "Disconnected"));
    m_pProxy->setPlaceholderText(QStringLiteral("proxy.example.com:8080"));
    m_pDnsServers->setPlaceholderText(QCoreApplication::translate("UIWizardNewVM", "One or two IP addresses, separated by a comma"));
    m_pDnsSuffix->setPlaceholderText(QStringLiteral("lab.example.com"));
    m_pMacAddress->setPlaceholderText(QCoreApplication::translate("UIWizardNewVM", "Automatically generated if left blank"));
    m_pMacAddress->setToolTip(QCoreApplication::translate("UIWizardNewVM", "Use a unique unicast MAC address for virtual network adapter 1."));
    const QString strError = validationError();
    m_pValidationError->setText(strError);
    m_pValidationError->setVisible(!strError.isEmpty());
    const auto setLabel = [](QWidget *pField, const QString &strText)
    {
        QLabel *pLabel = UINewVMFormLayout::labelForField(pField);
        AssertPtrReturnVoid(pLabel);
        pLabel->setText(strText);
        pLabel->setBuddy(pField);
    };
    setLabel(m_pMacAddress, QCoreApplication::translate("UIWizardNewVM", "Adapter 1 &MAC address"));
    setLabel(m_pNetworkMode, QCoreApplication::translate("UIWizardNewVM", "Adapter 1 attachment"));
    setLabel(m_pNetworkName, QCoreApplication::translate("UIWizardNewVM", "Network name"));
    setLabel(m_pBridge, QCoreApplication::translate("UIWizardNewVM", "Host bridge interface"));
    setLabel(m_pAdapterType, QCoreApplication::translate("UIWizardNewVM", "Adapter 1 hardware model"));
    m_pNetworkMode->setItemText(0, QCoreApplication::translate("UIWizardNewVM", "NAT"));
    m_pNetworkMode->setItemText(1, QCoreApplication::translate("UIWizardNewVM", "Bridged network"));
    m_pAdapterType->setItemText(0, QCoreApplication::translate("UIWizardNewVM", "Recommended"));
    m_pSecondaryNat->setText(QCoreApplication::translate("UIWizardNewVM", "Enable adapter 2 with NAT"));
    setLabel(m_pSecondaryMac, QCoreApplication::translate("UIWizardNewVM", "Adapter 2 MAC address"));
    m_pSecondaryMac->setPlaceholderText(QCoreApplication::translate("UIWizardNewVM", "Automatically generated if left blank"));
    setLabel(m_pDnsServers, QCoreApplication::translate("UIWizardNewVM", "&DNS servers"));
    setLabel(m_pDnsSuffix, QCoreApplication::translate("UIWizardNewVM", "DNS s&uffix"));
    setLabel(m_pProxy, QCoreApplication::translate("UIWizardNewVM", "System HTTP &proxy"));
    setLabel(m_pTimeZone, QCoreApplication::translate("UIWizardNewVM", "&Time zone"));
    setLabel(m_pRegionalFormat, QCoreApplication::translate("UIWizardNewVM", "&Regional format"));
    m_pSystemLocale->setText(QCoreApplication::translate("UIWizardNewVM", "Also apply to &system locale for legacy apps"));
    m_pSystemLocale->setToolTip(QCoreApplication::translate("UIWizardNewVM", "The system locale takes effect after restarting the Windows guest."));
    setLabel(m_pGraphics, QCoreApplication::translate("UIWizardNewVM", "&3D acceleration"));
    setLabel(m_pGraphicsController, QCoreApplication::translate("UIWizardNewVM", "Virtual GPU model"));
    setLabel(m_pAudioController, QCoreApplication::translate("UIWizardNewVM", "Virtual audio model"));
    m_pGraphicsController->setItemText(0, QCoreApplication::translate("UIWizardNewVM", "Recommended"));
    m_pAudioController->setItemText(0, QCoreApplication::translate("UIWizardNewVM", "Recommended"));
    setLabel(m_pMonitorCount, QCoreApplication::translate("UIWizardNewVM", "&Monitor count"));
    m_pMonitorCount->setSpecialValueText(QCoreApplication::translate("UIWizardNewVM", "Recommended"));
    m_pTimeZone->setItemText(0, QCoreApplication::translate("UIWizardNewVM", "Installer default"));
    m_pRegionalFormat->setItemText(0, QCoreApplication::translate("UIWizardNewVM", "Installer default"));
    m_pGraphics->setItemText(0, QCoreApplication::translate("UIWizardNewVM", "Recommended"));
#ifdef VBOX_WITH_3D_ACCELERATION
    m_pGraphics->setItemText(1, QCoreApplication::translate("UIWizardNewVM", "Enable 3D acceleration"));
    m_pGraphics->setItemText(2, QCoreApplication::translate("UIWizardNewVM", "Disable 3D acceleration"));
    m_pGraphics->setToolTip(QCoreApplication::translate("UIWizardNewVM", "3D acceleration in Windows requires Guest Additions."));
#endif
}

void UIWindowsGuestOptions::regenerateIdentity()
{
    const QMap<QString, QString> values = UINewVMIdentity::generate();
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        m_identity.value(it.key())->setText(it.value());
    m_pMacAddress->setText(UINewVMIdentity::generateMac());
    do
        m_pSecondaryMac->setText(UINewVMIdentity::generateMac());
    while (macAddress() == secondaryMacAddress());
    updateValidation();
}

void UIWindowsGuestOptions::setGuestProvisioningEnabled(bool fEnabled)
{
    m_fGuestProvisioningEnabled = fEnabled;
    const QList<QWidget*> fields = { m_pDnsServers, m_pDnsSuffix, m_pProxy, m_pTimeZone };
    for (QWidget *pField : fields)
        pField->setEnabled(fEnabled);
    for (QCheckBox *pOption : m_options)
        pOption->setEnabled(fEnabled);
    m_pAntiOSGroup->setEnabled(fEnabled);
    m_pRegionalGroup->setEnabled(fEnabled);
    m_pPostInstall->setEnabled(fEnabled);
    m_pGuestSettingsHint->setVisible(!fEnabled);
    updateValidation();
}

bool UIWindowsGuestOptions::cableConnected() const
{
    return m_pCableConnected->isChecked() && networkMode() != 5;
}

QString UIWindowsGuestOptions::networkName() const
{
    return m_pNetworkName->currentText().trimmed();
}

void UIWindowsGuestOptions::setNetworkNames(const QStringList &hostOnly, const QStringList &natNetworks)
{
    m_hostOnlyNetworks = hostOnly;
    m_natNetworks = natNetworks;
    updateNetworkNames();
}

void UIWindowsGuestOptions::updateNetworkNames()
{
    m_pNetworkName->clear();
    m_pNetworkName->setEditable(networkMode() == 2);
    if (networkMode() == 3)
        m_pNetworkName->addItems(m_hostOnlyNetworks);
    if (networkMode() == 4)
        m_pNetworkName->addItems(m_natNetworks);
    m_pNetworkName->setEnabled(networkMode() >= 2 && networkMode() <= 4);
}
