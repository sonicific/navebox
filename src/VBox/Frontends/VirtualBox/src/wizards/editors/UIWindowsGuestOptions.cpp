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

#include "UIFilePathSelector.h"
#include "UIIconPool.h"
#include "UITranslationEventListener.h"
#include "UIWindowsGuestOptions.h"
#include "UIWindowsGuestProvisioning.h"
#include "UIWizardNewVM.h"
#include "KAudioControllerType.h"
#include "KGraphicsControllerType.h"
#include "KNetworkAdapterType.h"
#include <iprt/net.h>

/** @page pg_ui_windows_guest_options Windows guest configuration panels. */

UIWindowsGuestOptions::UIWindowsGuestOptions(ulong uMaxGuestMonitors, QWidget *pParent /* = 0 */)
    : QWidget(pParent)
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
    , m_pCustomScript(new UIFilePathSelector(m_pAntiOSGroup))
    , m_pNetworkGroup(new QWidget(this))
    , m_pProxy(new QLineEdit(m_pNetworkGroup))
    , m_pDnsServers(new QLineEdit(m_pNetworkGroup))
    , m_pDnsSuffix(new QLineEdit(m_pNetworkGroup))
    , m_pMacAddress(new QLineEdit(m_pNetworkGroup))
    , m_pRegionalGroup(new QWidget(this))
    , m_pTimeZone(new QComboBox(m_pNetworkGroup))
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
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pNetworkMode);
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pBridge);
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
        updateValidation();
    });
    m_pBridge->setEnabled(false);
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
        pGenerate->setToolTip(UIWizardNewVM::tr("Generate a locally administered MAC address"));
        connect(pGenerate, &QAction::triggered, this, [pMac]
        {
            QByteArray bytes = QUuid::createUuid().toRfc4122().left(6);
            bytes[0] = static_cast<char>((static_cast<unsigned char>(bytes[0]) & 0xfc) | 2);
            pMac->setText(QString::fromLatin1(bytes.toHex(':').toUpper()));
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
    pNetworkLayout->addRow(new QLabel(m_pNetworkGroup), m_pTimeZone);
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
    pGraphicsLayout->addRow(new QLabel(m_pGraphicsGroup), m_pGraphicsController);
    m_pAudioController->addItem(QString(), -1);
    m_pAudioController->addItem(QStringLiteral("Intel HD Audio"), KAudioControllerType_HDA);
    m_pAudioController->addItem(QStringLiteral("ICH AC97"), KAudioControllerType_AC97);
    pGraphicsLayout->addRow(new QLabel(m_pGraphicsGroup), m_pAudioController);
    connect(m_pGraphicsController, &QComboBox::currentIndexChanged, this, &UIWindowsGuestOptions::updateValidation);
    connect(m_pGraphics, &QComboBox::currentIndexChanged, this, &UIWindowsGuestOptions::updateValidation);

    prepareAdvancedPanels();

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
    m_pPreset->addItems(QStringList() << UIWizardNewVM::tr("Windows defaults")
                                     << UIWizardNewVM::tr("Quiet workstation")
                                     << UIWizardNewVM::tr("Media workstation")
                                     << UIWizardNewVM::tr("Network compatibility lab"));
    pProfiles->addRow(UIWizardNewVM::tr("Configuration profile"), m_pPreset);
    QPushButton *pApply = new QPushButton(UIWizardNewVM::tr("Apply selected preset"), m_pPresetGroup);
    pProfiles->addRow(QString(), pApply);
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
        QCheckBox *pCheck = new QCheckBox(UIWizardNewVM::tr(item.pszLabel));
        m_options.insert(QString::fromLatin1(item.pszKey), pCheck);
        QFormLayout *pTarget = item.fNetwork ? static_cast<QFormLayout*>(m_pNetworkGroup->layout()) : pOS;
        pTarget->addRow(pCheck);
        connect(pCheck, &QCheckBox::toggled, this, &UIWindowsGuestOptions::updateValidation);
    }
    QLabel *pScriptHelp = new QLabel(UIWizardNewVM::tr("Optional PowerShell runs inside this Windows guest as the setup "
                                                      "administrator at first sign-in. Select a UTF-8 .ps1 file."), m_pAntiOSGroup);
    pScriptHelp->setWordWrap(true);
    pOS->addRow(pScriptHelp);
    m_pCustomScript->setMode(UIFilePathSelector::Mode_File_Open);
    m_pCustomScript->setPath(QString());
    m_pCustomScript->setCurrentIndex(UIFilePathSelector::PathId);
    m_pCustomScript->setFileDialogFilters(QStringLiteral("PowerShell (*.ps1)"));
    pOS->addRow(UIWizardNewVM::tr("Guest provisioning script"), m_pCustomScript);
    connect(m_pCustomScript, &UIFilePathSelector::pathChanged, this, &UIWindowsGuestOptions::updateValidation);

    QFormLayout *pIdentity = new QFormLayout(m_pFingerprintGroup);
    QLabel *pIdentityHelp = new QLabel(UIWizardNewVM::tr("These SMBIOS values are exposed by the VM firmware to Windows. "
                                                        "Canvas and WebGL output depends on the guest graphics driver, fonts and applications."));
    pIdentityHelp->setWordWrap(true);
    pIdentity->addRow(pIdentityHelp);
    const struct { const char *pszKey; const char *pszLabel; } aIdentity[] =
    {
        { "DmiSystemVendor", "System manufacturer" }, { "DmiSystemProduct", "System model" },
        { "DmiSystemVersion", "System version" }, { "DmiSystemSerial", "System serial number" },
        { "DmiSystemUuid", "System UUID" }, { "DmiBoardVendor", "Motherboard manufacturer" },
        { "DmiBoardProduct", "Motherboard model" }, { "DmiBoardSerial", "Motherboard serial number" },
        { "DmiBIOSVendor", "BIOS manufacturer" }, { "DmiBIOSVersion", "BIOS version" }
    };
    for (const auto &item : aIdentity)
    {
        QLineEdit *pField = new QLineEdit(m_pFingerprintGroup);
        pField->setMaxLength(64);
        pField->setPlaceholderText(UIWizardNewVM::tr("Firmware default"));
        m_identity.insert(QString::fromLatin1(item.pszKey), pField);
        pIdentity->addRow(UIWizardNewVM::tr(item.pszLabel), pField);
        connect(pField, &QLineEdit::textChanged, this, &UIWindowsGuestOptions::updateValidation);
    }
    QPushButton *pGenerate = new QPushButton(UIWizardNewVM::tr("Generate unique serials and UUID"), m_pFingerprintGroup);
    pIdentity->addRow(QString(), pGenerate);
    connect(pGenerate, &QPushButton::clicked, this, [this]
    {
        m_identity.value(QStringLiteral("DmiSystemUuid"))->setText(QUuid::createUuid().toString(QUuid::WithoutBraces));
        for (const char *pszKey : { "DmiSystemSerial", "DmiBoardSerial" })
            m_identity.value(QString::fromLatin1(pszKey))->setText(QString::fromLatin1(QUuid::createUuid().toRfc4122().toHex().left(16).toUpper()));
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
    for (QLineEdit *pField : { m_pMacAddress, m_pSecondaryMac, m_pDnsServers, m_pDnsSuffix, m_pProxy })
        pField->clear();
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
    return m_options.contains(strName) && m_options.value(strName)->isChecked();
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
    if (m_pCustomScript->path().isEmpty())
        return QString();
    QFile file(m_pCustomScript->path());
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
        return UIWizardNewVM::tr("Select an available host interface for bridged networking.");
    if (graphicsController() == KGraphicsControllerType_VBoxVGA && acceleration3D() == Qt::Checked)
    {
        if (ppPanel)
            *ppPanel = m_pGraphicsGroup;
        return UIWizardNewVM::tr("Use VBoxSVGA for accelerated Windows graphics.");
    }
    for (QLineEdit *pMacField : { m_pMacAddress, m_pSecondaryMac })
    {
        if (pMacField == m_pSecondaryMac && !secondaryNatEnabled())
            continue;
        const QString strMacInput = pMacField->text().trimmed();
        if (strMacInput.isEmpty())
            continue;
        const QString strMac = QString(strMacInput).remove(':').remove('-').toUpper();
        static const QRegularExpression pattern(QStringLiteral("\\A(?:[A-Fa-f0-9]{12}|[A-Fa-f0-9]{2}([:-])"
                                                                "(?:[A-Fa-f0-9]{2}\\1){4}[A-Fa-f0-9]{2})\\z"));
        if (!pattern.match(strMacInput).hasMatch()
            || strMac == QStringLiteral("000000000000")
            || (strMacInput.left(2).toUInt(0, 16) & 1))
            return UIWizardNewVM::tr("Enter a nonzero unicast MAC address with 12 hexadecimal digits.");
    }
    if (secondaryNatEnabled() && !macAddress().isEmpty() && macAddress() == secondaryMacAddress())
        return UIWizardNewVM::tr("Each virtual network adapter needs a distinct MAC address.");
    if (option(QStringLiteral("blockIPv6")))
        for (const QString &strServer : dnsServers())
            if (strServer.contains(':'))
                return UIWizardNewVM::tr("Use IPv4 DNS servers when IPv6 traffic is blocked.");
    if (ppPanel)
        *ppPanel = m_pFingerprintGroup;
    for (auto it = m_identity.cbegin(); it != m_identity.cend(); ++it)
    {
        const QString strValue = it.value()->text().trimmed();
        if (strValue.isEmpty())
            continue;
        if (it.key() == QStringLiteral("DmiSystemUuid"))
        {
            if (QUuid(strValue).isNull())
                return UIWizardNewVM::tr("Enter a valid, nonzero system UUID.");
        }
        else
        {
            static const QRegularExpression printable(QStringLiteral("\\A[\\x20-\\x7e]{1,64}\\z"));
            if (!printable.match(strValue).hasMatch())
                return UIWizardNewVM::tr("SMBIOS values must contain at most 64 printable ASCII characters.");
        }
    }
    if (ppPanel)
        *ppPanel = m_pAntiOSGroup;
    if (!m_pCustomScript->path().isEmpty())
    {
        if (QFileInfo(m_pCustomScript->path()).suffix().compare(QStringLiteral("ps1"), Qt::CaseInsensitive) != 0
            || customScript().isEmpty())
            return UIWizardNewVM::tr("Select a readable UTF-8 PowerShell script of at most 32 KiB.");
    }

    if (ppPanel)
        *ppPanel = m_pNetworkGroup;
    const QStringList servers = dnsServers();
    if (servers.size() > 2)
        return UIWizardNewVM::tr("Enter at most two DNS server addresses, separated by a comma.");
    for (const QString &strAddress : servers)
    {
        /* Exclude scope IDs, script syntax and ambiguous zero-padded IPv4 octets. */
        static const QRegularExpression pattern(QStringLiteral("\\A[0-9A-Fa-f:.]{1,45}\\z"));
        static const QRegularExpression leadingZero(QStringLiteral("(?:\\A|[.:])0[0-9]+(?=\\.|\\z)"));
        const QByteArray address = strAddress.toLatin1();
        if (!pattern.match(strAddress).hasMatch()
            || (strAddress.contains('.') && leadingZero.match(strAddress).hasMatch())
            || !(RTNetIsIPv4AddrStr(address.constData()) || RTNetIsIPv6AddrStr(address.constData())))
            return UIWizardNewVM::tr("Enter DNS servers as IPv4 or IPv6 addresses without scope IDs or zero-padded IPv4 octets.");
        if (RTNetStrIsIPv4AddrAny(address.constData()) || RTNetStrIsIPv6AddrAny(address.constData()))
            return UIWizardNewVM::tr("An unspecified IP address cannot be used as a DNS server.");
    }

    const QString strSuffix = dnsSuffix();
    if (!strSuffix.isEmpty())
    {
        static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?\\z"));
        const QString strError = UIWizardNewVM::tr("Enter a valid DNS suffix, such as lab.example.com.");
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
        return UIWizardNewVM::tr("Enter a proxy host and port without a URL scheme or credentials.");
    if (UIWindowsGuestProvisioning::command(this, QStringLiteral("080027000001")).size() > 7600)
    {
        if (ppPanel)
            *ppPanel = m_pAntiOSGroup;
        return UIWizardNewVM::tr("The compressed provisioning command is too large. Shorten the custom script.");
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
    m_pPresetHint->setText(UIWizardNewVM::tr("Apply a profile, then adjust its settings in Network, AntiOS, Windows and Fingerprints. "
                                           "Profiles update the controls immediately. Identity values and custom scripts are kept."));
    m_pProxy->setPlaceholderText(QStringLiteral("proxy.example.com:8080"));
    m_pDnsServers->setPlaceholderText(UIWizardNewVM::tr("One or two IP addresses, separated by a comma"));
    m_pDnsSuffix->setPlaceholderText(QStringLiteral("lab.example.com"));
    m_pMacAddress->setPlaceholderText(UIWizardNewVM::tr("Automatically generated if left blank"));
    m_pMacAddress->setToolTip(UIWizardNewVM::tr("Use a unique unicast MAC address for virtual network adapter 1."));
    const QString strError = validationError();
    m_pValidationError->setText(strError);
    m_pValidationError->setVisible(!strError.isEmpty());
    const auto setLabel = [](QWidget *pField, const QString &strText)
    {
        QFormLayout *pForm = static_cast<QFormLayout*>(pField->parentWidget()->layout());
        QLabel *pLabel = static_cast<QLabel*>(pForm->labelForField(pField));
        pLabel->setText(strText);
        pLabel->setBuddy(pField);
    };
    setLabel(m_pMacAddress, UIWizardNewVM::tr("Adapter 1 &MAC address"));
    setLabel(m_pNetworkMode, UIWizardNewVM::tr("Adapter 1 attachment"));
    setLabel(m_pBridge, UIWizardNewVM::tr("Host bridge interface"));
    setLabel(m_pAdapterType, UIWizardNewVM::tr("Adapter 1 hardware model"));
    m_pNetworkMode->setItemText(0, UIWizardNewVM::tr("NAT"));
    m_pNetworkMode->setItemText(1, UIWizardNewVM::tr("Bridged network"));
    m_pAdapterType->setItemText(0, UIWizardNewVM::tr("Recommended"));
    m_pSecondaryNat->setText(UIWizardNewVM::tr("Enable adapter 2 with NAT"));
    setLabel(m_pSecondaryMac, UIWizardNewVM::tr("Adapter 2 MAC address"));
    m_pSecondaryMac->setPlaceholderText(UIWizardNewVM::tr("Automatically generated if left blank"));
    setLabel(m_pDnsServers, UIWizardNewVM::tr("&DNS servers"));
    setLabel(m_pDnsSuffix, UIWizardNewVM::tr("DNS s&uffix"));
    setLabel(m_pProxy, UIWizardNewVM::tr("System HTTP &proxy"));
    setLabel(m_pTimeZone, UIWizardNewVM::tr("&Time zone"));
    setLabel(m_pRegionalFormat, UIWizardNewVM::tr("&Regional format"));
    m_pSystemLocale->setText(UIWizardNewVM::tr("Also apply to &system locale for legacy apps"));
    m_pSystemLocale->setToolTip(UIWizardNewVM::tr("The system locale takes effect after restarting the Windows guest."));
    setLabel(m_pGraphics, UIWizardNewVM::tr("&3D acceleration"));
    setLabel(m_pGraphicsController, UIWizardNewVM::tr("Virtual GPU model"));
    setLabel(m_pAudioController, UIWizardNewVM::tr("Virtual audio model"));
    m_pGraphicsController->setItemText(0, UIWizardNewVM::tr("Recommended"));
    m_pAudioController->setItemText(0, UIWizardNewVM::tr("Recommended"));
    setLabel(m_pMonitorCount, UIWizardNewVM::tr("&Monitor count"));
    m_pMonitorCount->setSpecialValueText(UIWizardNewVM::tr("Recommended"));
    m_pTimeZone->setItemText(0, UIWizardNewVM::tr("Installer default"));
    m_pRegionalFormat->setItemText(0, UIWizardNewVM::tr("Installer default"));
    m_pGraphics->setItemText(0, UIWizardNewVM::tr("Recommended"));
#ifdef VBOX_WITH_3D_ACCELERATION
    m_pGraphics->setItemText(1, UIWizardNewVM::tr("Enable 3D acceleration"));
    m_pGraphics->setItemText(2, UIWizardNewVM::tr("Disable 3D acceleration"));
    m_pGraphics->setToolTip(UIWizardNewVM::tr("3D acceleration in Windows requires Guest Additions."));
#endif
}
