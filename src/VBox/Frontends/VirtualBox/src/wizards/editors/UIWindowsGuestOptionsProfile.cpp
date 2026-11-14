/* $Id$ */
/** @file
 * VBox Qt GUI - Versioned, non-executable new machine profiles.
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

#include "UIWindowsGuestOptions.h"
#include "UIWindowsPostInstallEditor.h"
#include "UINewVMIdentity.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QSpinBox>
#include <cmath>

/** @page pg_ui_new_vm_profiles Reusable new machine profiles.
 * The allowlist deliberately excludes unique identifiers, credentials and scripts.
 * Import validates a temporary editor before changing any live control.
 */

QByteArray UIWindowsGuestOptions::exportProfile() const
{
    QJsonObject values;
    const QMap<QString, QComboBox*> choices =
    {
        { "attachment", m_pNetworkMode }, { "nic", m_pAdapterType },
        { "gpu", m_pGraphicsController }, { "audio", m_pAudioController }, { "acceleration", m_pGraphics },
        { "timeZone", m_pTimeZone }, { "culture", m_pRegionalFormat }
    };
    for (auto it = choices.cbegin(); it != choices.cend(); ++it)
        values.insert(it.key(), QJsonValue::fromVariant(it.value()->currentData()));
    values.insert(QStringLiteral("bridge"), bridgedAdapter());
    values.insert(QStringLiteral("network"), networkName());
    values.insert(QStringLiteral("cable"), m_pCableConnected->isChecked());
    values.insert(QStringLiteral("secondaryNat"), secondaryNatEnabled());
    values.insert(QStringLiteral("monitors"), m_pMonitorCount->value());
    values.insert(QStringLiteral("dns"), m_pDnsServers->text());
    values.insert(QStringLiteral("suffix"), m_pDnsSuffix->text());
    values.insert(QStringLiteral("proxy"), m_pProxy->text());
    values.insert(QStringLiteral("systemLocale"), m_pSystemLocale->isChecked());
    for (auto it = m_options.cbegin(); it != m_options.cend(); ++it)
        values.insert(QStringLiteral("windows.") + it.key(), it.value()->isChecked());
    for (auto it = m_identity.cbegin(); it != m_identity.cend(); ++it)
        if (!UINewVMIdentity::uniqueKeys().contains(it.key()))
            values.insert(it.key(), it.value()->text());
    const QJsonObject profile = { { "format", "navebox-new-machine" }, { "version", 1 }, { "settings", values } };
    return QJsonDocument(profile).toJson(QJsonDocument::Indented);
}

bool UIWindowsGuestOptions::importProfile(const QByteArray &data, QString &strError)
{
    strError.clear();
    const QString strInvalid = QCoreApplication::translate("UIWizardNewVM", "Invalid or unsupported machine profile. No settings were changed.");
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    const QJsonObject profile = document.object();
    if (data.size() > 65536 || error.error != QJsonParseError::NoError || !document.isObject()
        || profile.size() != 3 || profile.value("format") != QJsonValue("navebox-new-machine")
        || profile.value("version") != QJsonValue(1) || !profile.value("settings").isObject())
    {
        strError = strInvalid;
        return false;
    }
    const QJsonObject values = profile.value("settings").toObject();
    const QJsonObject schema = QJsonDocument::fromJson(exportProfile()).object().value("settings").toObject();
    if (values.keys() != schema.keys())
    {
        strError = strInvalid;
        return false;
    }
    for (auto it = values.constBegin(); it != values.constEnd(); ++it)
        if (it.value().type() != schema.value(it.key()).type()
            || (it.value().isString() && (it.value().toString().size() > 512 || it.value().toString().contains(QChar::Null)))
            || (it.value().isDouble() && (!std::isfinite(it.value().toDouble())
                || it.value().toDouble() != std::floor(it.value().toDouble()) || qAbs(it.value().toDouble()) > 10000)))
        {
            strError = strInvalid;
            return false;
        }
    UIWindowsGuestOptions probe(m_pMonitorCount->maximum());
    QStringList bridges;
    for (int i = 0; i < m_pBridge->count(); ++i)
        bridges << m_pBridge->itemText(i);
    probe.setBridgedAdapters(bridges);
    probe.setNetworkNames(m_hostOnlyNetworks, m_natNetworks);
    probe.setGuestProvisioningEnabled(true);
    probe.applyProfileValues(values);
    /* Read back as well: combo boxes and spin boxes must not clamp invalid input. */
    if (QJsonDocument::fromJson(probe.exportProfile()).object().value("settings").toObject() != values)
        strError = strInvalid;
    else
        strError = probe.validationError();
    if (!strError.isEmpty())
        return false;
    applyProfileValues(values);
    m_pCustomScript->clear();
    m_pPostInstall->clear();
    regenerateIdentity();
    return true;
}

void UIWindowsGuestOptions::applyProfileValues(const QJsonObject &values)
{
    const QMap<QString, QComboBox*> choices =
    {
        { "attachment", m_pNetworkMode }, { "nic", m_pAdapterType },
        { "gpu", m_pGraphicsController }, { "audio", m_pAudioController }, { "acceleration", m_pGraphics },
        { "timeZone", m_pTimeZone }, { "culture", m_pRegionalFormat }
    };
    for (auto it = choices.cbegin(); it != choices.cend(); ++it)
        it.value()->setCurrentIndex(it.value()->findData(values.value(it.key()).toVariant()));
    m_pBridge->setCurrentIndex(m_pBridge->findText(values.value("bridge").toString()));
    const QString strNetwork = values.value("network").toString();
    m_pNetworkName->setCurrentIndex(m_pNetworkName->findText(strNetwork));
    if (m_pNetworkName->isEditable())
        m_pNetworkName->setEditText(strNetwork);
    m_pCableConnected->setChecked(values.value("cable").toBool());
    m_pSecondaryNat->setChecked(values.value("secondaryNat").toBool());
    m_pMonitorCount->setValue(values.value("monitors").toInt());
    m_pDnsServers->setText(values.value("dns").toString());
    m_pDnsSuffix->setText(values.value("suffix").toString());
    m_pProxy->setText(values.value("proxy").toString());
    m_pSystemLocale->setChecked(values.value("systemLocale").toBool());
    for (auto it = m_options.cbegin(); it != m_options.cend(); ++it)
        it.value()->setChecked(values.value(QStringLiteral("windows.") + it.key()).toBool());
    for (auto it = m_identity.cbegin(); it != m_identity.cend(); ++it)
        if (!UINewVMIdentity::uniqueKeys().contains(it.key()))
            it.value()->setText(values.value(it.key()).toString());
}
