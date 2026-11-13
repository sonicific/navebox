/* $Id$ */
/** @file
 * VBox Qt GUI - Registered machine identity collision checks.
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

#include "UINewVMIdentityRegistry.h"
#include "UINewVMIdentity.h"
#include "CVirtualBox.h"
#include "CMachine.h"
#include "CNetworkAdapter.h"
#include "CPlatform.h"
#include "CPlatformProperties.h"
#include <QCoreApplication>

/** @page pg_ui_new_vm_identity_registry Registered identity validation.
 * Only machines registered in the current user profile can be inspected.
 * An inaccessible machine prevents a claim that its identifiers are distinct.
 */

QString UINewVMIdentityRegistry::check(CVirtualBox vbox, const QMap<QString, QStringList> &candidate, const QUuid &exclude)
{
    const QString strReadError = QCoreApplication::translate("UIWizardNewVM", "Cannot verify registered machine identities. Restore access to inaccessible machines before creating a new VM.");
    const QVector<CMachine> machines = vbox.GetMachines();
    if (!vbox.isOk())
        return strReadError;
    for (CMachine machine : machines)
    {
        const QUuid id = machine.GetId();
        if (!machine.isOk())
            return strReadError;
        if (id == exclude)
            continue;
        if (!machine.GetAccessible() || !machine.isOk())
            return strReadError;
        const QString strName = machine.GetName();
        if (!machine.isOk())
            return strReadError;
        QMap<QString, QStringList> values;
        values[QStringLiteral("DmiSystemUuid")] << machine.GetHardwareUUID().toString(QUuid::WithoutBraces)
                                              << id.toString(QUuid::WithoutBraces);
        if (!machine.isOk())
            return strReadError;
        for (const QString &strKey : UINewVMIdentity::uniqueKeys())
            for (const char *pszDevice : { "pcbios", "efi" })
            {
                QString strValue = machine.GetExtraData(QStringLiteral("VBoxInternal/Devices/%1/0/Config/%2")
                                                        .arg(QLatin1String(pszDevice), strKey));
                if (!machine.isOk())
                    return strReadError;
                if (strValue.startsWith(QLatin1String("string:")))
                    strValue = strValue.mid(7);
                values[strKey] << strValue;
            }
        CPlatform platform = machine.GetPlatform();
        if (!machine.isOk())
            return strReadError;
        const KPlatformArchitecture enmArchitecture = platform.GetArchitecture();
        if (!platform.isOk())
            return strReadError;
        const KChipsetType enmChipset = platform.GetChipsetType();
        if (!platform.isOk())
            return strReadError;
        CPlatformProperties properties = vbox.GetPlatformProperties(enmArchitecture);
        if (!vbox.isOk())
            return strReadError;
        const ULONG cAdapters = properties.GetMaxNetworkAdapters(enmChipset);
        if (!properties.isOk())
            return strReadError;
        for (ULONG i = 0; i < cAdapters; ++i)
        {
            CNetworkAdapter adapter = machine.GetNetworkAdapter(i);
            if (!machine.isOk() || adapter.isNull())
                return strReadError;
            values[QStringLiteral("MAC")] << adapter.GetMACAddress();
            if (!adapter.isOk())
                return strReadError;
        }
        const QString strCollision = UINewVMIdentity::collision(candidate, values);
        if (!strCollision.isEmpty())
            return QCoreApplication::translate("UIWizardNewVM", "%1 is already used by machine '%2'. Generate a new identity or enter a distinct value.")
                   .arg(strCollision, strName);
    }
    return QString();
}
