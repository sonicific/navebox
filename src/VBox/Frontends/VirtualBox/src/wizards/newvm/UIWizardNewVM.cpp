/* $Id: UIWizardNewVM.cpp 113942 2026-04-17 11:44:21Z serkan.bayraktar@oracle.com $ */
/** @file
 * VBox Qt GUI - UIWizardNewVM class implementation.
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
#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QLayout>
#include <QMessageBox>

/* GUI includes: */
#include "UIGlobalSession.h"
#include "UIGuestOSType.h"
#include "UILocalMachineStuff.h"
#include "UIMedium.h"
#include "UIMediumEnumerator.h"
#include "UINotificationCenter.h"
#include "UINetworkAttachmentEditor.h"
#include "UIWizardNewVM.h"
#include "UIWizardNewVMEditors.h"
#include "UIWindowsGuestOptions.h"
#include "UINewVMIdentity.h"
#include "UINewVMHardware.h"
#include "UINewVMIdentityRegistry.h"
#include "UIWindowsGuestProvisioning.h"
#include "UIWindowsPostInstallEditor.h"
#include "UIWizardNewVMNameOSTypePage.h"
#include "UIWizardNewVMExpertPage.h"

/* COM includes: */
#include "CAudioAdapter.h"
#include "CAudioSettings.h"
#include "CFirmwareSettings.h"
#include "CGraphicsAdapter.h"
#include "CExtPackManager.h"
#include "CMediumFormat.h"
#include "CNetworkAdapter.h"
#include "CPlatform.h"
#include "CPlatformProperties.h"
#include "CPlatformX86.h"
#include "CStorageController.h"
#include "CSystemProperties.h"
#include "CUSBController.h"
#include "CUSBDeviceFilters.h"

/* VirtualBox interface declarations: */
#include <VBox/com/VirtualBox.h>

/* Namespaces: */
using namespace UIExtraDataDefs;


UIWizardNewVM::UIWizardNewVM(QWidget *pParent,
                             UIActionPool *pActionPool,
                             const QString &strMachineGroup,
                             const QString &strISOFilePath /* = QString() */)
    : UINativeWizard(pParent, WizardType_NewVM, "tk_create-vm" /* help keyword */)
    , m_fMachineRegistered(false)
    , m_strMachineGroup(strMachineGroup)
    , m_iIDECount(0)
    , m_iSATACount(0)
    , m_iSCSICount(0)
    , m_iFloppyCount(0)
    , m_iSASCount(0)
    , m_iUSBCount(0)
    , m_fInstallGuestAdditions(false)
    , m_fSkipUnattendedInstall(false)
    , m_fEFIEnabled(false)
    , m_iCPUCount(1)
    , m_iMemorySize(0)
    , m_pWindowsGuestOptions(0)
    , m_fWindowsInstallCustomized(false)
    , m_uMediumVariant(0)
    , m_uMediumSize(0)
    , m_enmDiskSource(SelectedDiskSource_New)
    , m_pActionPool(pActionPool)
    , m_fStartHeadless(false)
    , m_strInitialISOFilePath(strISOFilePath)
{
#ifndef VBOX_WS_MAC
    setPixmapName(":/wizard_new_welcome.png");
#else
    setPixmapName(":/wizard_new_welcome_bg.png");
#endif
    /* Create installer: */
    m_comUnattended = gpGlobalSession->virtualBox().CreateUnattendedInstaller();
    AssertMsg(!m_comUnattended.isNull(), ("Could not create unattended installer!\n"));
}

void UIWizardNewVM::populatePages()
{
    const CSystemProperties comProperties = gpGlobalSession->virtualBox().GetSystemProperties();
    m_pWindowsGuestOptions = new UIWindowsGuestOptions(comProperties.GetMaxGuestMonitors(), this);
    m_pWindowsGuestOptions->setBridgedAdapters(UINetworkAttachmentEditor::bridgedAdapters());
    m_pWindowsGuestOptions->setNetworkNames(UINetworkAttachmentEditor::hostInterfaces(), UINetworkAttachmentEditor::natNetworks());
    m_pWindowsGuestOptions->hide();
    UIWizardNewVMExpertPage *pPage = new UIWizardNewVMExpertPage(m_pActionPool, m_pWindowsGuestOptions);
    addPage(pPage);
    if (!m_strInitialISOFilePath.isEmpty())
        pPage->setISOFilePath(m_strInitialISOFilePath);
}

void UIWizardNewVM::cleanWizard()
{
    /* A failed unregister must never turn cleanup into deletion of a registered VM. */
    if (m_fMachineRegistered)
        return;
    if (!m_strPostInstallIso.isEmpty())
    {
        QFile::remove(m_strPostInstallIso);
        m_strPostInstallIso.clear();
    }
    /* Try to delete the hard disk in case we have created one: */
    deleteVirtualDisk();
    /* Cleanup the machine folder: */
    UIWizardNewVMNameOSTypeCommon::cleanupMachineFolder(this, true);

    if (!m_machine.isNull())
        m_machine.detach();
}

bool UIWizardNewVM::createVM()
{
    const bool fCustomizeWindows = isWindowsGuestOptionsAvailable();
    m_pWindowsGuestOptions->setGuestProvisioningEnabled(fCustomizeWindows);
    if (m_fMachineRegistered)
        return false;
    if (!m_pWindowsGuestOptions->isComplete() || !checkIdentity())
    {
        cleanWizard();
        return false;
    }

    CVirtualBox vbox = gpGlobalSession->virtualBox();

    /* Create virtual machine: */
    if (m_machine.isNull())
    {
        QVector<QString> groups;
        if (!m_strMachineGroup.isEmpty())
            groups << m_strMachineGroup;
        m_machine = vbox.CreateMachine(m_strMachineFilePath,
                                       m_strMachineBaseName,
                                       KPlatformArchitecture_x86,
                                       groups, m_guestOSTypeId, QString(),
                                       QString(), QString(), QString());
        if (!vbox.isOk())
        {
            UINotificationMessage::cannotCreateMachine(vbox, this);
            cleanWizard();
            return false;
        }
    }

    CFirmwareSettings comFirmwareSettings = m_machine.GetFirmwareSettings();

    /* The newer and less tested way of configuring vms: */
    m_machine.ApplyDefaults(QString());
    /* Apply user preferences again. IMachine::applyDefaults may have overwritten the user setting: */
    m_machine.SetMemorySize(m_iMemorySize);
    int iVPUCount = qMax(1, m_iCPUCount);
    m_machine.SetCPUCount(iVPUCount);
    /* Correct the VRAM size since API does not take fullscreen memory requirements into account: */
    CGraphicsAdapter comGraphics = m_machine.GetGraphicsAdapter();
    if (m_pWindowsGuestOptions->graphicsController() >= 0)
    {
        comGraphics.SetGraphicsControllerType(static_cast<KGraphicsControllerType>(m_pWindowsGuestOptions->graphicsController()));
        if (!comGraphics.isOk())
        {
            UINotificationMessage::cannotChangeGraphicsAdapterParameter(comGraphics);
            cleanWizard();
            return false;
        }
    }
    comGraphics.SetVRAMSize(qMax(comGraphics.GetVRAMSize(),
                                 (ULONG)(UIGuestOSTypeHelpers::requiredVideoMemory(m_guestOSTypeId) / _1M)));
    if (!comGraphics.isOk())
    {
        UINotificationMessage::cannotChangeGraphicsAdapterParameter(comGraphics);
        cleanWizard();
        return false;
    }
    if (m_pWindowsGuestOptions->acceleration3D() != Qt::PartiallyChecked)
    {
        comGraphics.SetFeature(KGraphicsFeature_Acceleration3D, m_pWindowsGuestOptions->acceleration3D() == Qt::Checked);
        if (!comGraphics.isOk())
        {
            UINotificationMessage::cannotChangeGraphicsAdapterParameter(comGraphics);
            cleanWizard();
            return false;
        }
    }
    const ULONG cMonitors = m_pWindowsGuestOptions->monitorCount();
    if (cMonitors)
    {
        comGraphics.SetMonitorCount(cMonitors);
        if (comGraphics.isOk())
        {
            CPlatformProperties comPlatformProperties = vbox.GetPlatformProperties(KPlatformArchitecture_x86);
            if (!vbox.isOk())
            {
                UINotificationMessage::cannotAcquireVirtualBoxParameter(vbox);
                cleanWizard();
                return false;
            }
            ULONG uMinVRAM = 0;
            ULONG uMaxVRAM = 0;
            comPlatformProperties.GetSupportedVRAMRange(comGraphics.GetGraphicsControllerType(),
                                                        comGraphics.IsFeatureEnabled(KGraphicsFeature_Acceleration3D),
                                                        uMinVRAM, uMaxVRAM);
            if (!comPlatformProperties.isOk())
            {
                UINotificationMessage::cannotAcquirePlatformPropertiesParameter(comPlatformProperties);
                cleanWizard();
                return false;
            }
            const ULONG uRequiredVRAM = UIGuestOSTypeHelpers::requiredVideoMemory(m_guestOSTypeId, cMonitors) / _1M;
            comGraphics.SetVRAMSize(qBound(uMinVRAM, qMax(comGraphics.GetVRAMSize(), uRequiredVRAM), uMaxVRAM));
        }
        if (!comGraphics.isOk())
        {
            UINotificationMessage::cannotChangeGraphicsAdapterParameter(comGraphics);
            cleanWizard();
            return false;
        }
    }
    /* Enabled I/O APIC explicitly in we have more than 1 VCPU: */
    if (iVPUCount > 1)
        comFirmwareSettings.SetIOAPICEnabled(true);

    /* Set recommended firmware type: */
    comFirmwareSettings.SetFirmwareType(m_fEFIEnabled ? KFirmwareType_EFI : KFirmwareType_BIOS);

    if (!configureBootOrder())
    {
        cleanWizard();
        return false;
    }

    if (m_pWindowsGuestOptions->audioController() >= 0)
    {
        CAudioAdapter comAudio = m_machine.GetAudioSettings().GetAdapter();
        comAudio.SetAudioController(static_cast<KAudioControllerType>(m_pWindowsGuestOptions->audioController()));
        if (!comAudio.isOk())
        {
            UINotificationMessage::cannotChangeAudioAdapterParameter(comAudio);
            cleanWizard();
            return false;
        }
    }
    if (!UINewVMHardware::applyIdentity(m_machine, *m_pWindowsGuestOptions, m_fEFIEnabled))
    {
        cleanWizard();
        return false;
    }

    if (!configureNetwork())
    {
        cleanWizard();
        return false;
    }

    /* The Windows provisioning command can now reference the configured adapter. */
    if (isUnattendedEnabled() && !configureWindowsInstall(fCustomizeWindows))
    {
        cleanWizard();
        return false;
    }

    /* Register the VM prior to attaching hard disks: */
    vbox.RegisterMachine(m_machine);
    if (!vbox.isOk())
    {
        UINotificationMessage::cannotRegisterMachine(vbox, m_machine.GetName(), this);
        cleanWizard();
        return false;
    }

    m_fMachineRegistered = true;
    /* A second wizard may have registered a conflicting identity during creation. */
    if (!checkIdentity(true))
    {
        m_machine.Unregister(KCleanupMode_UnregisterOnly);
        if (m_machine.isOk())
        {
            m_fMachineRegistered = false;
            cleanWizard();
        }
        else
            UINotificationMessage::cannotRemoveMachine(m_machine, this);
        return false;
    }

    if (!attachDefaultDevices())
    {
        cleanWizard();
        return false;
    }

    if (isUnattendedEnabled())
    {
        m_comUnattended.SetMachine(m_machine);
        if (!checkUnattendedInstallError(m_comUnattended))
        {
            cleanWizard();
            return false;
        }
    }
    return true;
}

bool UIWizardNewVM::configureBootOrder()
{
    if (m_enmDiskSource != SelectedDiskSource_New || m_virtualDisk.isNull() || m_fEFIEnabled)
        return true;

    /* A new disk falls through to the installation DVD until it is bootable.
     * Prefer it afterwards so an attached ISO cannot restart the installer. */
    const KDeviceType aBootOrder[] = { KDeviceType_HardDisk, KDeviceType_DVD, KDeviceType_Floppy, KDeviceType_Null };
    for (ULONG i = 0; i < RT_ELEMENTS(aBootOrder); ++i)
    {
        m_machine.SetBootOrder(i + 1, aBootOrder[i]);
        if (!m_machine.isOk())
        {
            UINotificationMessage::cannotChangeMachineParameter(m_machine);
            return false;
        }
    }
    return true;
}

bool UIWizardNewVM::configureNetwork()
{
    return UINewVMHardware::applyNetwork(m_machine, *m_pWindowsGuestOptions);
}

bool UIWizardNewVM::configureWindowsInstall(bool fCustomizeWindows)
{
    /* Reset a prior failed attempt before changing media or unattended mode. */
    m_comUnattended.SetInstallUserPayload(false);
    if (!checkUnattendedInstallError(m_comUnattended))
        return false;
    m_comUnattended.SetUserPayloadIsoPath(QString());
    if (!checkUnattendedInstallError(m_comUnattended))
        return false;
    if (!m_strPostInstallIso.isEmpty())
    {
        if (!QFile::remove(m_strPostInstallIso))
            return false;
        m_strPostInstallIso.clear();
    }
    const auto *pPayload = m_pWindowsGuestOptions->postInstallSettings();
    if (fCustomizeWindows && !pPayload->items().isEmpty())
    {
        const QString strPath = QDir(m_strMachineFolder).absoluteFilePath(
            QStringLiteral("Navebox-Payload-%1.iso").arg(pPayload->mediaId()));
        QString strError;
        if (!UIWindowsPostInstall::createIso(pPayload->items(), pPayload->mediaId(), strPath, strError, this))
        {
            QMessageBox::warning(this, tr("Windows post-install media"), strError);
            return false;
        }
        m_strPostInstallIso = strPath;
        m_comUnattended.SetUserPayloadIsoPath(strPath);
        if (!checkUnattendedInstallError(m_comUnattended))
            return false;
        m_comUnattended.SetInstallUserPayload(true);
        if (!checkUnattendedInstallError(m_comUnattended))
            return false;
    }
    const QString strTimeZone = fCustomizeWindows ? m_pWindowsGuestOptions->timeZone() : QString();
    const QString strMac = m_pWindowsGuestOptions->macAddress();
    const QString strCommand = UIWindowsGuestProvisioning::command(fCustomizeWindows ? m_pWindowsGuestOptions : 0, strMac);
    const bool fHasSettings = !strTimeZone.isEmpty() || !strCommand.isEmpty();
    if (!m_fWindowsInstallCustomized && !fHasSettings)
        return true;

    /* Also clear values left by a failed attempt if the user switches ISOs. */
    m_fWindowsInstallCustomized = true;
    m_comUnattended.SetTimeZone(strTimeZone);
    if (!checkUnattendedInstallError(m_comUnattended))
        return false;
    m_comUnattended.SetPostInstallCommand(strCommand);
    if (!checkUnattendedInstallError(m_comUnattended))
        return false;
    m_fWindowsInstallCustomized = fHasSettings;
    return true;
}

bool UIWizardNewVM::createVirtualDisk()
{
    /* Prepare result: */
    bool fResult = false;

    /* Check attributes: */
    AssertReturn(!m_strMediumPath.isNull(), false);
    AssertReturn(m_uMediumSize > 0, false);

    /* Acquire VBox: */
    CVirtualBox comVBox = gpGlobalSession->virtualBox();

    /* Create new virtual hard-disk: */
    CMedium newVirtualDisk = comVBox.CreateMedium(m_comMediumFormat.GetName(), m_strMediumPath, KAccessMode_ReadWrite, KDeviceType_HardDisk);
    if (!comVBox.isOk())
    {
        UINotificationMessage::cannotCreateMediumStorage(comVBox, m_strMediumPath, this);
        return fResult;
    }

    /* Create base storage for the new virtual-disk: */
    UINotificationProgressMediumCreate *pNotification = new UINotificationProgressMediumCreate(newVirtualDisk,
                                                                                               m_uMediumSize,
                                                                                               mediumVariants());
    if (!handleNotificationProgressNow(pNotification))
        return fResult;

    /* Inform UIMediumEnumerator about it: */
    gpMediumEnumerator->createMedium(UIMedium(newVirtualDisk, UIMediumDeviceType_HardDisk, KMediumState_Created));

    /* Remember created virtual-disk: */
    m_virtualDisk = newVirtualDisk;

    /* True finally: */
    fResult = true;

    /* Return result: */
    return fResult;
}

void UIWizardNewVM::deleteVirtualDisk()
{
    /* Do nothing if an existing disk has been selected: */
    if (m_enmDiskSource == SelectedDiskSource_Existing)
        return;

    /* Make sure virtual-disk valid: */
    if (m_virtualDisk.isNull())
        return;

    /* Delete storage of existing disk: */
    UINotificationProgressMediumDeletingStorage *pNotification = new UINotificationProgressMediumDeletingStorage(m_virtualDisk);
    if (!handleNotificationProgressNow(pNotification))
        return;

    /* Detach virtual-disk finally: */
    m_virtualDisk.detach();
}

bool UIWizardNewVM::attachDefaultDevices()
{
    bool success = false;
    QUuid uMachineId = m_machine.GetId();
    CSession session = openSession(uMachineId, KLockType_Write, this);
    if (!session.isNull())
    {
        success = true;
        CMachine machine = session.GetMachine();
        if (!m_virtualDisk.isNull())
        {
            KStorageBus enmHDDBus = gpGlobalSession->guestOSTypeManager().getRecommendedHDStorageBus(m_guestOSTypeId);
            CStorageController comHDDController = machine.GetStorageControllerByInstance(enmHDDBus, 0);
            if (!comHDDController.isNull())
            {
                LONG iPortNumber = portNumberForDevice(comHDDController);
                if (iPortNumber != -1)
                {
                    machine.AttachDevice(comHDDController.GetName(), iPortNumber, 0, KDeviceType_HardDisk, m_virtualDisk);
                    if (!machine.isOk())
                    {
                        UINotificationMessage::cannotAttachDevice(machine, UIMediumDeviceType_HardDisk, m_strMediumPath,
                                                                  StorageSlot(enmHDDBus, iPortNumber, 0), this);
                        success = false;
                    }
                }
                else
                    success = false;
            }
            else
            {
                UINotificationMessage::cannotAcquireMachineParameter(machine);
                success = false;
            }
        }
        /* Save machine settings here because  portNumberForDevice needs to inquiry port attachments of the controller: */
        if (success && machine.isOk())
        {
            machine.SaveSettings();
            if (machine.isOk())
                success = true;
            else
            {
                UINotificationMessage::cannotSaveMachineSettings(machine, this);
                success = false;
            }
        }

        /* Attach optical drive: */
        KStorageBus enmDVDBus = gpGlobalSession->guestOSTypeManager().getRecommendedDVDStorageBus(m_guestOSTypeId);
        CStorageController comDVDController = machine.GetStorageControllerByInstance(enmDVDBus, 0);
        if (success && !comDVDController.isNull())
        {
            CMedium opticalDisk;
            QString strISOFilePath = ISOFilePath();
            if (!strISOFilePath.isEmpty() && !isUnattendedEnabled())
            {
                CVirtualBox vbox = gpGlobalSession->virtualBox();
                opticalDisk =
                    vbox.OpenMedium(strISOFilePath, KDeviceType_DVD, KAccessMode_ReadOnly, false);
                if (!vbox.isOk())
                {
                    UINotificationMessage::cannotOpenMedium(vbox, strISOFilePath, this);
                    success = false;
                }
            }
            LONG iPortNumber = portNumberForDevice(comDVDController);
            if (success && iPortNumber != -1)
            {
                machine.AttachDevice(comDVDController.GetName(), iPortNumber, 0, KDeviceType_DVD, opticalDisk);
                if (!machine.isOk())
                {
                    UINotificationMessage::cannotAttachDevice(machine, UIMediumDeviceType_DVD, QString(),
                                                              StorageSlot(enmDVDBus, iPortNumber, 0), this);
                    success = false;
                }
            }
        }
        /* Save machine settings here because  portNumberForDevice needs to inquiry port attachments of the controller: */
        if (success && machine.isOk())
        {
            machine.SaveSettings();
            if (!machine.isOk())
            {
                UINotificationMessage::cannotSaveMachineSettings(machine, this);
                success = false;
            }
        }

        /* Attach an empty floppy drive if recommended */
        if (success && gpGlobalSession->guestOSTypeManager().getRecommendedFloppy(m_guestOSTypeId))
        {
            CStorageController comFloppyController = machine.GetStorageControllerByInstance(KStorageBus_Floppy, 0);
            if (!comFloppyController.isNull())
            {
                machine.AttachDevice(comFloppyController.GetName(), 0, 0, KDeviceType_Floppy, CMedium());
                if (!machine.isOk())
                {
                    UINotificationMessage::cannotAttachDevice(machine, UIMediumDeviceType_Floppy, QString(),
                                                              StorageSlot(KStorageBus_Floppy, 0, 0), this);
                    success = false;
                }
            }
        }

        if (success && machine.isOk())
        {
            machine.SaveSettings();
            if (!machine.isOk())
            {
                UINotificationMessage::cannotSaveMachineSettings(machine, this);
                success = false;
            }
        }

        session.UnlockMachine();
    }
    if (!success)
    {
        /* Unregister VM on failure: */
        m_machine.Unregister(KCleanupMode_DetachAllReturnHardDisksAndVMRemovable);
        if (!m_machine.isOk())
            UINotificationMessage::cannotRemoveMachine(m_machine, this);
        else
        {
            m_fMachineRegistered = false;
            /* Only the disk created by this wizard belongs to its rollback.
             * Never pass an existing user disk or installation ISO to DeleteConfig. */
            QVector<CMedium> media;
            if (m_enmDiskSource == SelectedDiskSource_New && !m_virtualDisk.isNull())
                media << m_virtualDisk;
            UINotificationProgressMachineMediaRemove *pNotification =
                new UINotificationProgressMachineMediaRemove(m_machine, media);
            handleNotificationProgressNow(pNotification);
        }
    }

    /* Make sure we detach CMedium wrapper from IMedium pointer to avoid deletion of IMedium as m_virtualDisk
     * is deallocated.  Or in case of UINotificationProgressMachineMediaRemove handling, IMedium has been
     * already deleted so detach in this case as well. */
    if (!m_virtualDisk.isNull())
        m_virtualDisk.detach();

    return success;
}

void UIWizardNewVM::sltRetranslateUI()
{
    UINativeWizard::sltRetranslateUI();
    setWindowTitle(tr("New Virtual Machine"));
}

QString UIWizardNewVM::getNextControllerName(KStorageBus type)
{
    QString strControllerName;
    switch (type)
    {
        case KStorageBus_IDE:
        {
            strControllerName = "IDE";
            ++m_iIDECount;
            if (m_iIDECount > 1)
                strControllerName = QString("%1 %2").arg(strControllerName).arg(m_iIDECount);
            break;
        }
        case KStorageBus_SATA:
        {
            strControllerName = "SATA";
            ++m_iSATACount;
            if (m_iSATACount > 1)
                strControllerName = QString("%1 %2").arg(strControllerName).arg(m_iSATACount);
            break;
        }
        case KStorageBus_SCSI:
        {
            strControllerName = "SCSI";
            ++m_iSCSICount;
            if (m_iSCSICount > 1)
                strControllerName = QString("%1 %2").arg(strControllerName).arg(m_iSCSICount);
            break;
        }
        case KStorageBus_Floppy:
        {
            strControllerName = "Floppy";
            ++m_iFloppyCount;
            if (m_iFloppyCount > 1)
                strControllerName = QString("%1 %2").arg(strControllerName).arg(m_iFloppyCount);
            break;
        }
        case KStorageBus_SAS:
        {
            strControllerName = "SAS";
            ++m_iSASCount;
            if (m_iSASCount > 1)
                strControllerName = QString("%1 %2").arg(strControllerName).arg(m_iSASCount);
            break;
        }
        case KStorageBus_USB:
        {
            strControllerName = "USB";
            ++m_iUSBCount;
            if (m_iUSBCount > 1)
                strControllerName = QString("%1 %2").arg(strControllerName).arg(m_iUSBCount);
            break;
        }
        default:
            break;
    }
    return strControllerName;
}

QUuid UIWizardNewVM::createdMachineId() const
{
    if (m_machine.isOk())
        return m_machine.GetId();
    return QUuid();
}

CMedium &UIWizardNewVM::virtualDisk()
{
    return m_virtualDisk;
}

void UIWizardNewVM::setVirtualDisk(const CMedium &medium)
{
    m_virtualDisk = medium;
}

void UIWizardNewVM::setVirtualDisk(const QUuid &mediumId)
{
    if (m_virtualDisk.isOk() && m_virtualDisk.GetId() == mediumId)
        return;
    CMedium medium = gpMediumEnumerator->medium(mediumId).medium();
    setVirtualDisk(medium);
}

const QString &UIWizardNewVM::machineGroup() const
{
    return m_strMachineGroup;
}

const QString &UIWizardNewVM::machineFilePath() const
{
    return m_strMachineFilePath;
}

void UIWizardNewVM::setMachineFilePath(const QString &strMachineFilePath)
{
    m_strMachineFilePath = strMachineFilePath;
}

QString UIWizardNewVM::machineFileName() const
{
    return QFileInfo(machineFilePath()).completeBaseName();
}

const QString &UIWizardNewVM::machineFolder() const
{
    return m_strMachineFolder;
}

void UIWizardNewVM::setMachineFolder(const QString &strMachineFolder)
{
    m_strMachineFolder = strMachineFolder;
}

const QString &UIWizardNewVM::machineBaseName() const
{
    return m_strMachineBaseName;
}

void UIWizardNewVM::setMachineBaseName(const QString &strMachineBaseName)
{
    m_strMachineBaseName = strMachineBaseName;
}

const QString &UIWizardNewVM::createdMachineFolder() const
{
    return m_strCreatedFolder;
}

void UIWizardNewVM::setCreatedMachineFolder(const QString &strCreatedMachineFolder)
{
    m_strCreatedFolder = QDir::cleanPath(strCreatedMachineFolder);
}

QString UIWizardNewVM::detectedOSTypeId() const
{
    AssertReturn(!m_comUnattended.isNull(), QString());
    return m_comUnattended.GetDetectedOSTypeId();
}

const QString &UIWizardNewVM::guestOSFamilyId() const
{
    return m_strGuestOSFamilyId;
}

void UIWizardNewVM::setGuestOSFamilyId(const QString &strGuestOSFamilyId)
{
    m_strGuestOSFamilyId = strGuestOSFamilyId;
}

const QString &UIWizardNewVM::guestOSTypeId() const
{
    return m_guestOSTypeId;
}

void UIWizardNewVM::setGuestOSTypeId(const QString &guestOSTypeId)
{
    m_guestOSTypeId = guestOSTypeId;
}

bool UIWizardNewVM::installGuestAdditions() const
{
    AssertReturn(!m_comUnattended.isNull(), false);
    return m_comUnattended.GetInstallGuestAdditions();
}

void UIWizardNewVM::setInstallGuestAdditions(bool fInstallGA)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetInstallGuestAdditions(fInstallGA);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));
}

bool UIWizardNewVM::startHeadless() const
{
    return m_fStartHeadless;
}

void UIWizardNewVM::setStartHeadless(bool fStartHeadless)
{
    m_fStartHeadless = fStartHeadless;
}

bool UIWizardNewVM::skipUnattendedInstall() const
{
    return m_fSkipUnattendedInstall;
}

void UIWizardNewVM::setSkipUnattendedInstall(bool fSkipUnattendedInstall)
{
    m_fSkipUnattendedInstall = fSkipUnattendedInstall;
}

bool UIWizardNewVM::EFIEnabled() const
{
    return m_fEFIEnabled;
}

void UIWizardNewVM::setEFIEnabled(bool fEnabled)
{
    m_fEFIEnabled = fEnabled;
}

QString UIWizardNewVM::ISOFilePath() const
{
    AssertReturn(!m_comUnattended.isNull(), QString());
    return m_comUnattended.GetIsoPath();
}

void UIWizardNewVM::setISOFilePath(const QString &strISOFilePath)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetIsoPath(strISOFilePath);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));

    m_comUnattended.DetectIsoOS();

    const QVector<ULONG> &indices = m_comUnattended.GetDetectedImageIndices();
    QVector<ulong> qIndices;
    for (int i = 0; i < indices.size(); ++i)
        qIndices << indices[i];
    setDetectedWindowsImageNamesAndIndices(m_comUnattended.GetDetectedImageNames(), qIndices);
}

QString UIWizardNewVM::userName() const
{
    AssertReturn(!m_comUnattended.isNull(), QString());
    return m_comUnattended.GetUser();
}

void UIWizardNewVM::setUserName(const QString &strUserName)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetUser(strUserName);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));
}

QString UIWizardNewVM::password() const
{
    AssertReturn(!m_comUnattended.isNull(), QString());
    return m_comUnattended.GetUserPassword();
}

void UIWizardNewVM::setPassword(const QString &strPassword)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetUserPassword(strPassword);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));
}

QString UIWizardNewVM::guestAdditionsISOPath() const
{
    AssertReturn(!m_comUnattended.isNull(), QString());
    return m_comUnattended.GetAdditionsIsoPath();
}

void UIWizardNewVM::setGuestAdditionsISOPath(const QString &strGAISOPath)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetAdditionsIsoPath(strGAISOPath);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));
}

QString UIWizardNewVM::hostnameDomainName() const
{
    AssertReturn(!m_comUnattended.isNull(), QString());
    return m_comUnattended.GetHostname();
}

void UIWizardNewVM::setHostnameDomainName(const QString &strHostnameDomain)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetHostname(strHostnameDomain);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));
}

QString UIWizardNewVM::productKey() const
{
    AssertReturn(!m_comUnattended.isNull(), QString());
    return  m_comUnattended.GetProductKey();
}

void UIWizardNewVM::setProductKey(const QString &productKey)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetProductKey(productKey);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));
}

int UIWizardNewVM::CPUCount() const
{
    return m_iCPUCount;
}

void UIWizardNewVM::setCPUCount(int iCPUCount)
{
    m_iCPUCount = iCPUCount;
}

int UIWizardNewVM::memorySize() const
{
    return m_iMemorySize;
}

void UIWizardNewVM::setMemorySize(int iMemory)
{
    m_iMemorySize = iMemory;
}


qulonglong UIWizardNewVM::mediumVariant() const
{
    return m_uMediumVariant;
}

void UIWizardNewVM::setMediumVariant(qulonglong uMediumVariant)
{
    m_uMediumVariant = uMediumVariant;
}

const CMediumFormat &UIWizardNewVM::mediumFormat()
{
    return m_comMediumFormat;
}

void UIWizardNewVM::setMediumFormat(const CMediumFormat &mediumFormat)
{
    m_comMediumFormat = mediumFormat;
}

const QString &UIWizardNewVM::mediumPath() const
{
    return m_strMediumPath;
}

void UIWizardNewVM::setMediumPath(const QString &strMediumPath)
{
    m_strMediumPath = strMediumPath;
}

qulonglong UIWizardNewVM::mediumSize() const
{
    return m_uMediumSize;
}

void UIWizardNewVM::setMediumSize(qulonglong uMediumSize)
{
    m_uMediumSize = uMediumSize;
}

SelectedDiskSource UIWizardNewVM::diskSource() const
{
    return m_enmDiskSource;
}

void UIWizardNewVM::setDiskSource(SelectedDiskSource enmDiskSource)
{
    m_enmDiskSource = enmDiskSource;
}

void UIWizardNewVM::setDetectedWindowsImageNamesAndIndices(const QVector<QString> &names, const QVector<ulong> &ids)
{
    AssertMsg(names.size() == ids.size(),
              ("Sizes of the arrays for names and indices of the detected images should be equal."));
    m_detectedWindowsImageNames = names;
    m_detectedWindowsImageIndices = ids;
}

const QVector<QString> &UIWizardNewVM::detectedWindowsImageNames() const
{
    return m_detectedWindowsImageNames;
}

const QVector<ulong> &UIWizardNewVM::detectedWindowsImageIndices() const
{
    return m_detectedWindowsImageIndices;
}

void UIWizardNewVM::setSelectedWindowImageIndex(ulong uIndex)
{
    AssertReturnVoid(!m_comUnattended.isNull());
    m_comUnattended.SetImageIndex(uIndex);
    AssertReturnVoid(checkUnattendedInstallError(m_comUnattended));
}

ulong UIWizardNewVM::selectedWindowImageIndex() const
{
    AssertReturn(!m_comUnattended.isNull(), 0);
    return m_comUnattended.GetImageIndex();
}

QVector<KMediumVariant> UIWizardNewVM::mediumVariants() const
{
    /* Compose medium-variant: */
    QVector<KMediumVariant> variants(sizeof(qulonglong)*8);
    for (int i = 0; i < variants.size(); ++i)
    {
        qulonglong temp = m_uMediumVariant;
        temp &= UINT64_C(1)<<i;
        variants[i] = (KMediumVariant)temp;
    }
    return variants;
}

QString UIWizardNewVM::getGuestOSTypeDescription() const
{
    return gpGlobalSession->guestOSTypeManager().getDescription(m_guestOSTypeId);
}

bool UIWizardNewVM::isUnattendedEnabled() const
{
    if (m_comUnattended.isNull())
        return false;
    if (m_comUnattended.GetIsoPath().isEmpty())
        return false;
    if (m_fSkipUnattendedInstall)
        return false;
    if (!isUnattendedInstallSupported())
        return false;
    return true;
}

bool UIWizardNewVM::isUnattendedInstallSupported() const
{
    AssertReturn(!m_comUnattended.isNull(), false);
    return m_comUnattended.GetIsUnattendedInstallSupported();
}

bool UIWizardNewVM::isGuestOSTypeWindows() const
{
    return m_strGuestOSFamilyId.contains("windows", Qt::CaseInsensitive);
}

bool UIWizardNewVM::isWindowsGuestOptionsAvailable() const
{
    if (!isUnattendedEnabled())
        return false;
    const QString strOs = detectedOSTypeId();
    return strOs.startsWith(GUEST_OS_ID_STR_PARTIAL("Windows10"))
        || strOs.startsWith(GUEST_OS_ID_STR_PARTIAL("Windows11"));
}

bool UIWizardNewVM::isProductKeyRequired() const
{
    AssertReturn(!m_comUnattended.isNull(), false);
    return m_comUnattended.GetProductKeyRequired();
}

bool UIWizardNewVM::checkUnattendedInstallError(const CUnattended &comUnattended) const
{
    if (!comUnattended.isOk())
        return UINotificationMessage::cannotRunUnattendedGuestInstall(comUnattended);
    return true;
}

LONG UIWizardNewVM::portNumberForDevice(CStorageController &comController)
{
    QVector<CMediumAttachment> attachments = m_machine.GetMediumAttachmentsOfController(comController.GetName());
    QVector<LONG> attachmentPorts(attachments.size(), -1);
    for (int i = 0; i < attachmentPorts.size(); ++i)
        attachmentPorts[i] = attachments[i].GetPort();
    LONG portCount = comController.GetPortCount();
    /* Check if any of the ports in range [0, portCount) is unused. If so return it: */
    for (int i = 0; i < portCount; ++i)
    {
        if (!attachmentPorts.contains(i))
            return i;
    }

    if (!comController.isOk())
    {
        UINotificationMessage::cannotAcquireStorageControllerParameter(comController);
        return -1;
    }
    /* Check if we can increase the port count: */
    if (portCount + 1 > (LONG)comController.GetMaxPortCount())
    {
        UINotificationMessage::cannotChangeStorageControllerParameter(comController);
        return -1;
    }
    comController.SetPortCount(portCount + 1);
    if (!comController.isOk())
    {
        UINotificationMessage::cannotChangeStorageControllerParameter(comController);
        return -1;
    }
    /* Use the last port: */
    return comController.GetPortCount() - 1;
}

bool UIWizardNewVM::checkIdentity(bool fRegistered /* = false */)
{
    QMap<QString, QStringList> candidate;
    const QMap<QString, QString> values = m_pWindowsGuestOptions->identityValues();
    for (const QString &strKey : UINewVMIdentity::uniqueKeys())
        candidate[strKey] << values.value(strKey);
    candidate[QStringLiteral("MAC")] << m_pWindowsGuestOptions->macAddress();
    if (m_pWindowsGuestOptions->secondaryNatEnabled())
        candidate[QStringLiteral("MAC")] << m_pWindowsGuestOptions->secondaryMacAddress();
    const QString strError = UINewVMIdentityRegistry::check(gpGlobalSession->virtualBox(), candidate,
                                                          fRegistered ? m_machine.GetId() : QUuid());
    if (strError.isEmpty())
        return true;
    QMessageBox message(QMessageBox::Warning, tr("Machine identity"), strError, QMessageBox::Ok, this);
    message.setTextFormat(Qt::PlainText);
    message.exec();
    return false;
}
