/* $Id$ */
/** @file
 * VBox Qt GUI - Windows post-install payload model and media builder.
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

#ifndef FEQT_INCLUDED_SRC_wizards_newvm_UIWindowsPostInstall_h
#define FEQT_INCLUDED_SRC_wizards_newvm_UIWindowsPostInstall_h
#ifndef RT_WITHOUT_PRAGMA_ONCE
# pragma once
#endif

#include <QList>
#include <QString>
class QWidget;

/** One explicitly selected copy or installation operation inside the guest. */
struct UIWindowsPostInstallItem
{
    /** Source kinds; host paths are never included in the guest manifest. */
    enum Source { HostFile, HostFolder, Download, GoogleChrome, BundledFolder };
    Source enmSource = HostFile; /**< Holds the source kind. */
    QString strSource; /**< Holds an absolute host path or HTTPS URL. */
    QString strName; /**< Holds a single Windows destination file/folder name. */
    int iDestination = 0; /**< Selects Desktop, Public Desktop, or Downloads. */
    bool fInstall = false; /**< Enables explicit EXE/MSI installation. */
    QString strArguments; /**< Holds vendor-documented silent installer arguments. */
    QString strSha256; /**< Holds an optional hash, required for downloaded installers. */
};

/** Validates selections and snapshots host data into a read-only payload ISO. */
namespace UIWindowsPostInstall
{
    /** Returns the requested Chrome installation and bundled Desktop folder defaults. */
    QList<UIWindowsPostInstallItem> defaults();
    /** Validates one item without enumerating folder contents. */
    QString validate(const UIWindowsPostInstallItem &item);
    /** Validates the list, including case-insensitive destination conflicts. */
    QString validate(const QList<UIWindowsPostInstallItem> &items);
    /** Creates a new ISO atomically, with cancellable progress when a parent is supplied. */
    bool createIso(const QList<UIWindowsPostInstallItem> &items, const QString &strId,
                   const QString &strPath, QString &strError, QWidget *pParent = 0);
    /** Locates this wizard's payload on optical media and runs its guest script. */
    QString command(const QString &strId);
}

#endif /* !FEQT_INCLUDED_SRC_wizards_newvm_UIWindowsPostInstall_h */
