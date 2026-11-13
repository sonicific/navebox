/* $Id$ */
/** @file
 * VBox Qt GUI - New machine hardware application independent of guest setup.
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

#include "UINewVMHardware.h"
#include "UIWindowsGuestOptions.h"
#include "UINotificationMessage.h"
#include "CMachine.h"
#include "CNetworkAdapter.h"
#include <QUuid>
#include <iprt/assert.h>

/** @page pg_ui_new_vm_hardware Guest-independent machine hardware customization. */

bool UINewVMHardware::applyIdentity(CMachine &machine, const UIWindowsGuestOptions &options, bool fEfi)
{
    AssertReturn(options.isComplete(), false);
    const QMap<QString, QString> identity = options.identityValues();
    const QString strPrefix = fEfi ? QStringLiteral("VBoxInternal/Devices/efi/0/Config/")
                                   : QStringLiteral("VBoxInternal/Devices/pcbios/0/Config/");
    /* Align the hardware UUID with the explicit firmware UUID. */
    machine.SetHardwareUUID(QUuid(identity.value(QStringLiteral("DmiSystemUuid"))));
    if (!machine.isOk())
    {
        UINotificationMessage::cannotChangeMachineParameter(machine);
        return false;
    }
    for (auto it = identity.cbegin(); it != identity.cend(); ++it)
    {
        const QString strValue = it.key() == QStringLiteral("DmiSystemUuid") ? it.value()
                                : QStringLiteral("string:") + it.value();
        machine.SetExtraData(strPrefix + it.key(), strValue);
        if (!machine.isOk())
        {
            UINotificationMessage::cannotChangeMachineParameter(machine);
            return false;
        }
    }
    return true;
}

bool UINewVMHardware::applyNetwork(CMachine &machine, const UIWindowsGuestOptions &options)
{
    AssertReturn(options.isComplete(), false);
    const QString strMac = options.macAddress();
    CNetworkAdapter comAdapter = machine.GetNetworkAdapter(0);
    if (!machine.isOk())
        return UINotificationMessage::cannotAcquireMachineParameter(machine);
    AssertReturn(!comAdapter.isNull(), false);
    static const KNetworkAttachmentType s_aAttachments[] =
    {
        KNetworkAttachmentType_NAT, KNetworkAttachmentType_Bridged, KNetworkAttachmentType_Internal,
        KNetworkAttachmentType_HostOnly, KNetworkAttachmentType_NATNetwork, KNetworkAttachmentType_Null
    };
    const int iMode = options.networkMode();
    AssertReturn(iMode >= 0 && iMode < static_cast<int>(RT_ELEMENTS(s_aAttachments)), false);
    comAdapter.SetEnabled(iMode != 5);
    if (comAdapter.isOk())
        comAdapter.SetAttachmentType(s_aAttachments[iMode]);
    if (comAdapter.isOk())
        comAdapter.SetCableConnected(options.cableConnected());
    if (comAdapter.isOk() && iMode == 2)
        comAdapter.SetInternalNetwork(options.networkName());
    if (comAdapter.isOk() && iMode == 3)
        comAdapter.SetHostOnlyInterface(options.networkName());
    if (comAdapter.isOk() && iMode == 4)
        comAdapter.SetNATNetwork(options.networkName());
    if (comAdapter.isOk() && options.networkMode() == 1)
        comAdapter.SetBridgedInterface(options.bridgedAdapter());
    if (comAdapter.isOk() && options.networkAdapterType() >= 0)
        comAdapter.SetAdapterType(static_cast<KNetworkAdapterType>(options.networkAdapterType()));
    if (!comAdapter.isOk())
    {
        UINotificationMessage::cannotChangeNetworkAdapterParameter(comAdapter);
        return false;
    }
    comAdapter.SetMACAddress(strMac);
    if (!comAdapter.isOk())
    {
        UINotificationMessage::cannotChangeNetworkAdapterParameter(comAdapter);
        return false;
    }
    CNetworkAdapter comSecondary = machine.GetNetworkAdapter(1);
    if (!machine.isOk())
        return UINotificationMessage::cannotAcquireMachineParameter(machine);
    AssertReturn(!comSecondary.isNull(), false);
    comSecondary.SetEnabled(options.secondaryNatEnabled());
    if (comSecondary.isOk() && options.secondaryNatEnabled())
    {
        comSecondary.SetAttachmentType(KNetworkAttachmentType_NAT);
        if (comSecondary.isOk() && !options.secondaryMacAddress().isEmpty())
            comSecondary.SetMACAddress(options.secondaryMacAddress());
    }
    if (!comSecondary.isOk())
    {
        UINotificationMessage::cannotChangeNetworkAdapterParameter(comSecondary);
        return false;
    }
    return true;
}

