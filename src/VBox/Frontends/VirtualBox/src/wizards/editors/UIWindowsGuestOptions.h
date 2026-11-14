/* $Id$ */
/** @file
 * VBox Qt GUI - Windows guest customization editor declaration.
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

#ifndef FEQT_INCLUDED_SRC_wizards_editors_UIWindowsGuestOptions_h
#define FEQT_INCLUDED_SRC_wizards_editors_UIWindowsGuestOptions_h
#ifndef RT_WITHOUT_PRAGMA_ONCE
# pragma once
#endif

#include <QWidget>
#include <QMap>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QJsonObject;
class UIWindowsPostInstallEditor;

/** Virtual hardware, stable identity and optional Windows guest setup settings. */
class UIWindowsGuestOptions : public QWidget
{
    Q_OBJECT;

signals:
    /** Notifies the wizard when an input that requires validation changes. */
    void sigValidityChanged();

public:
    /** Constructs the editor with default settings and the supported maximum monitor count. */
    explicit UIWindowsGuestOptions(ulong uMaxGuestMonitors, QWidget *pParent = 0);

    /** Returns the panel with the virtual adapter and Windows network settings. */
    QWidget *networkSettings() const { return m_pNetworkGroup; }
    /** Returns the panel with the Windows regional settings. */
    QWidget *regionalSettings() const { return m_pRegionalGroup; }
    /** Returns the panel with the virtual display settings. */
    QWidget *graphicsSettings() const { return m_pGraphicsGroup; }
    /** Returns the reusable configuration profiles. */
    QWidget *presetSettings() const { return m_pPresetGroup; }
    /** Returns guest OS behavior and provisioning options. */
    QWidget *antiOSSettings() const { return m_pAntiOSGroup; }
    /** Returns the SMBIOS identity settings presented to the guest OS. */
    QWidget *fingerprintSettings() const { return m_pFingerprintGroup; }
    /** Returns the editor for host payloads and guest downloads. */
    UIWindowsPostInstallEditor *postInstallSettings() const { return m_pPostInstall; }

    /** Enables guest provisioning controls only for a supported unattended Windows ISO. */
    void setGuestProvisioningEnabled(bool fEnabled);
    /** Returns whether guest-side options can be applied by Windows setup. */
    bool guestProvisioningEnabled() const { return m_fGuestProvisioningEnabled; }
    /** Regenerates all unique identifiers without changing the hardware models. */
    void regenerateIdentity();
    /** Returns whether the virtual cable of adapter 1 is connected. */
    bool cableConnected() const;
    /** Returns the selected named network for internal, host-only or NAT Network attachment. */
    QString networkName() const;
    /** Populates host-only and NAT Network names from the current host. */
    void setNetworkNames(const QStringList &hostOnly, const QStringList &natNetworks);
    /** Serializes reusable settings, excluding unique identifiers and executable scripts. */
    QByteArray exportProfile() const;
    /** Validates and imports a profile atomically, generating fresh identifiers on success. */
    bool importProfile(const QByteArray &data, QString &strError);
    /** Populates the currently available host bridge interfaces. */
    void setBridgedAdapters(const QStringList &names);
    /** Returns attachment: 0 NAT, 1 bridged, 2 internal, 3 host-only, 4 NAT Network, 5 disconnected. */
    int networkMode() const;
    /** Returns the host interface for bridged networking. */
    QString bridgedAdapter() const;
    /** Returns the selected virtual NIC model, or -1 for recommended. */
    int networkAdapterType() const;
    /** Returns whether to attach an additional NAT network adapter. */
    bool secondaryNatEnabled() const;
    /** Returns the optional secondary NAT adapter MAC address. */
    QString secondaryMacAddress() const;
    /** Returns the selected guest graphics controller, or -1 for recommended. */
    int graphicsController() const;
    /** Returns the selected guest audio controller, or -1 for recommended. */
    int audioController() const;
    /** Returns a selected opt-in guest OS behavior setting. */
    bool option(const QString &strName) const;
    /** Returns configured SMBIOS values, including the generated identity defaults. */
    QMap<QString, QString> identityValues() const;
    /** Returns the UTF-8 PowerShell script selected for execution in the guest. */
    QString customScript() const;

    /** Returns whether all the optional settings are valid. */
    bool isComplete() const;
    /** Returns the translated error for the first invalid field, if any. */
    QString validationError(QWidget **ppPanel = 0) const;
    /** Returns the Windows proxy endpoint, or an empty string to use defaults. */
    QString proxyEndpoint() const;
    /** Returns the DNS server literals in priority order. */
    QStringList dnsServers() const;
    /** Returns the connection-specific DNS suffix, or an empty string to use defaults. */
    QString dnsSuffix() const;
    /** Returns the primary adapter MAC as 12 uppercase hex digits, or an empty string. */
    QString macAddress() const;
    /** Returns the Windows time zone ID, or an empty string to use defaults. */
    QString timeZone() const;
    /** Returns the first user's regional format tag, or an empty string to use defaults. */
    QString regionalFormat() const;
    /** Returns whether to apply the regional format as the Windows system locale too. */
    bool applySystemLocale() const;
    /** Returns the requested graphics state. PartiallyChecked preserves the default. */
    Qt::CheckState acceleration3D() const;
    /** Returns the requested monitor count, or zero to keep the default. */
    ulong monitorCount() const;

private slots:
    /** Translates the labels and choices. */
    void sltRetranslateUI();
    /** Applies the explicitly selected built-in Windows configuration. */
    void sltApplyPreset();

private:
    /** Applies already schema-validated reusable values. */
    void applyProfileValues(const QJsonObject &values);
    /** Refreshes the attachment-specific network selector. */
    void updateNetworkNames();
    /** Holds whether Windows setup can apply guest-side options. */
    bool m_fGuestProvisioningEnabled;
    UIWindowsPostInstallEditor *m_pPostInstall; /**< Holds optional first-sign-in payloads. */
    QCheckBox *m_pCableConnected; /**< Holds the adapter 1 cable state. */
    QComboBox *m_pNetworkName; /**< Holds the attachment-specific network name. */
    QStringList m_hostOnlyNetworks; /**< Holds available host-only interfaces. */
    QStringList m_natNetworks; /**< Holds registered NAT Networks. */
    QLabel *m_pGuestSettingsHint; /**< Explains guest-side applicability. */
    /** Creates the optional OS, identity, and profile panels. */
    void prepareAdvancedPanels();
    /** Refreshes input validation after settings change. */
    void updateValidation();
    QWidget *m_pPresetGroup; /**< Holds the profile selector. */
    QComboBox *m_pPreset; /**< Holds the built-in profile choices. */
    QLabel *m_pPresetHint; /**< Describes how profiles are applied. */
    QWidget *m_pAntiOSGroup; /**< Holds Windows behavior controls. */
    QWidget *m_pFingerprintGroup; /**< Holds SMBIOS controls. */
    QComboBox *m_pNetworkMode; /**< Holds the primary adapter attachment selection. */
    QComboBox *m_pBridge; /**< Holds available host bridge interfaces. */
    QComboBox *m_pAdapterType; /**< Holds the virtual NIC model. */
    QCheckBox *m_pSecondaryNat; /**< Enables the second NIC. */
    QLineEdit *m_pSecondaryMac; /**< Holds its optional MAC address. */
    QComboBox *m_pGraphicsController; /**< Holds supported virtual graphics models. */
    QComboBox *m_pAudioController; /**< Holds supported virtual sound models. */
    QLineEdit *m_pCustomScript; /**< Selects a guest-only provisioning script. */
    QMap<QString, QCheckBox*> m_options; /**< Holds opt-in OS behavior controls. */
    QMap<QString, QLineEdit*> m_identity; /**< Holds SMBIOS string overrides. */
    QWidget   *m_pNetworkGroup;    /**< Holds the network options. */
    QLineEdit *m_pProxy;           /**< Holds the optional proxy endpoint. */
    QLineEdit *m_pDnsServers;      /**< Holds the optional DNS server list. */
    QLineEdit *m_pDnsSuffix;       /**< Holds the optional connection suffix. */
    QLineEdit *m_pMacAddress;      /**< Holds the optional virtual adapter MAC. */
    QWidget   *m_pRegionalGroup;   /**< Holds the regional settings. */
    QComboBox *m_pTimeZone;        /**< Holds the Windows time zone choices. */
    QComboBox *m_pRegionalFormat;  /**< Holds the regional format choices. */
    QCheckBox *m_pSystemLocale;    /**< Holds the opt-in system locale setting. */
    QWidget   *m_pGraphicsGroup;   /**< Holds the virtual graphics options. */
    QComboBox *m_pGraphics;        /**< Holds the graphics acceleration choices. */
    QSpinBox  *m_pMonitorCount;    /**< Holds the optional display count. */
    QLabel    *m_pValidationError; /**< Holds the current validation message. */
};

#endif /* !FEQT_INCLUDED_SRC_wizards_editors_UIWindowsGuestOptions_h */
