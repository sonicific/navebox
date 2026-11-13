/* $Id$ */
/** @file
 * VBox Qt GUI - Opt-in identity registry integration tests in an empty QA profile.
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

#include "UINewVMIdentity.h"
#include "UINewVMIdentityRegistry.h"
#include "UINewVMHardware.h"
#include "UIWindowsGuestOptions.h"
#include "CVirtualBoxClient.h"
#include "CVirtualBox.h"
#include "CMachine.h"
#include "CMedium.h"
#include "CNetworkAdapter.h"
#include "CFirmwareSettings.h"
#include "CProgress.h"
#include <QDir>
#include <QFileInfo>
#include <QCheckBox>
#include <QComboBox>
#include <VBox/com/VirtualBox.h>
#include <iprt/test.h>

/** @page pg_tst_navebox_new_vm_registry Isolated COM identity and network tests. */

/** Runs registry integration tests only inside the explicitly marked, empty profile. */
void tstNaveboxNewVMRegistry()
{
    const QString strHome = QDir(QString::fromLocal8Bit(qgetenv("VBOX_USER_HOME"))).canonicalPath();
    RTTestISub("Isolated BIOS/EFI registry collision and persistence");
    if (strHome.isEmpty() || !QFileInfo::exists(strHome + "/navebox-newvm-test-profile"))
    {
        RTTestIFailed("An explicitly marked VBOX_USER_HOME is required");
        return;
    }
    const HRESULT hrc = COMBase::InitializeCOM(true);
    RTTESTI_CHECK(SUCCEEDED(hrc));
    if (FAILED(hrc))
        return;
    {
        CVirtualBoxClient client;
        client.createInstance(CLSID_VirtualBoxClient);
        RTTESTI_CHECK(client.isOk());
        if (client.isOk())
        {
            CVirtualBox vbox = client.GetVirtualBox();
            const bool fCorrectProfile = client.isOk()
                                      && QFileInfo(vbox.GetSettingsFilePath()).dir().canonicalPath() == strHome
                                      && vbox.GetMachines().isEmpty() && vbox.isOk();
            RTTESTI_CHECK(fCorrectProfile);
            if (fCorrectProfile)
                for (bool fEfi : { false, true })
                {
                    const QString strName = fEfi ? "identity-qa-efi" : "identity-qa-bios";
                    CMachine machine = vbox.CreateMachine(strHome + '/' + strName + '/' + strName + ".vbox", strName,
                                                          KPlatformArchitecture_x86, QVector<QString>(), "Other_64",
                                                          QString(), QString(), QString(), QString());
                    RTTESTI_CHECK(vbox.isOk() && !machine.isNull());
                    if (!vbox.isOk() || machine.isNull())
                        break;
                    machine.ApplyDefaults(QString());
                    RTTESTI_CHECK(machine.isOk());
                    UIWindowsGuestOptions options(8);
                    options.findChild<QCheckBox*>(QStringLiteral("secondaryNat"))->setChecked(true);
                    RTTESTI_CHECK(UINewVMHardware::applyNetwork(machine, options));
                    RTTESTI_CHECK(machine.GetNetworkAdapter(0).GetMACAddress() == options.macAddress());
                    RTTESTI_CHECK(machine.GetNetworkAdapter(1).GetMACAddress() == options.secondaryMacAddress());
                    RTTESTI_CHECK(machine.GetNetworkAdapter(1).GetEnabled());
                    options.findChild<QCheckBox*>(QStringLiteral("secondaryNat"))->setChecked(false);
                    QComboBox *pAttachment = options.findChild<QComboBox*>(QStringLiteral("attachment"));
                    pAttachment->setCurrentIndex(2);
                    options.findChild<QComboBox*>(QStringLiteral("networkName"))->setEditText(QStringLiteral("identity-qa-internal"));
                    RTTESTI_CHECK(UINewVMHardware::applyNetwork(machine, options));
                    RTTESTI_CHECK(machine.GetNetworkAdapter(0).GetAttachmentType() == KNetworkAttachmentType_Internal
                                  && machine.GetNetworkAdapter(0).GetInternalNetwork() == "identity-qa-internal");
                    pAttachment->setCurrentIndex(5);
                    RTTESTI_CHECK(UINewVMHardware::applyNetwork(machine, options));
                    RTTESTI_CHECK(!machine.GetNetworkAdapter(0).GetEnabled() && !machine.GetNetworkAdapter(1).GetEnabled());
                    pAttachment->setCurrentIndex(0);
                    RTTESTI_CHECK(UINewVMHardware::applyNetwork(machine, options));
                    RTTESTI_CHECK(machine.GetNetworkAdapter(0).GetEnabled()
                                  && machine.GetNetworkAdapter(0).GetAttachmentType() == KNetworkAttachmentType_NAT);
                    const auto identity = options.identityValues();
                    const QString strPrefix = fEfi ? "VBoxInternal/Devices/efi/0/Config/" : "VBoxInternal/Devices/pcbios/0/Config/";
                    machine.GetFirmwareSettings().SetFirmwareType(fEfi ? KFirmwareType_EFI : KFirmwareType_BIOS);
                    RTTESTI_CHECK(UINewVMHardware::applyIdentity(machine, options, fEfi));
                    QMap<QString, QStringList> candidate;
                    for (auto it = identity.cbegin(); it != identity.cend(); ++it)
                    {
                        if (UINewVMIdentity::uniqueKeys().contains(it.key()))
                            candidate[it.key()] << it.value();
                    }
                    const QString strMac = UINewVMIdentity::generateMac();
                    CNetworkAdapter adapter = machine.GetNetworkAdapter(7);
                    adapter.SetMACAddress(strMac);
                    RTTESTI_CHECK(adapter.isOk());
                    candidate["MAC"] << strMac;
                    RTTESTI_CHECK(UINewVMIdentityRegistry::check(vbox, candidate).isEmpty());
                    vbox.RegisterMachine(machine);
                    RTTESTI_CHECK(vbox.isOk());
                    if (!vbox.isOk())
                        break;
                    const QUuid id = machine.GetId();
                    RTTESTI_CHECK(!UINewVMIdentityRegistry::check(vbox, candidate).isEmpty());
                    for (const QString &strKey : UINewVMIdentity::uniqueKeys())
                    {
                        QMap<QString, QStringList> one;
                        one[strKey] << identity.value(strKey);
                        RTTESTI_CHECK(!UINewVMIdentityRegistry::check(vbox, one).isEmpty());
                    }
                    RTTESTI_CHECK(UINewVMIdentityRegistry::check(vbox, candidate, id).isEmpty());
                    const auto fresh = UINewVMIdentity::generate();
                    QMap<QString, QStringList> distinct;
                    for (auto it = fresh.cbegin(); it != fresh.cend(); ++it)
                        distinct[it.key()] << it.value();
                    RTTESTI_CHECK(UINewVMIdentityRegistry::check(vbox, distinct).isEmpty());
                    QMap<QString, QStringList> macOnly;
                    macOnly["MAC"] << strMac.toLower();
                    RTTESTI_CHECK(!UINewVMIdentityRegistry::check(vbox, macOnly).isEmpty());
                    CMachine readback = vbox.FindMachine(id.toString());
                    RTTESTI_CHECK(vbox.isOk());
                    RTTESTI_CHECK(readback.GetHardwareUUID() == QUuid(identity.value("DmiSystemUuid")));
                    RTTESTI_CHECK(readback.GetExtraData(strPrefix + "DmiChassisSerial") == "string:" + identity.value("DmiChassisSerial"));
                    machine.Unregister(KCleanupMode_UnregisterOnly);
                    RTTESTI_CHECK(machine.isOk());
                    if (!machine.isOk())
                        break;
                    CProgress progress = machine.DeleteConfig(QVector<CMedium>());
                    if (machine.isOk())
                    {
                        progress.WaitForCompletion(30000);
                        RTTESTI_CHECK(progress.isOk() && progress.GetCompleted() && progress.GetResultCode() == 0);
                    }
                    else
                        RTTestIFailed("Could not remove QA machine configuration");
                }
        }
    }
    COMBase::CleanupCOM();
}
