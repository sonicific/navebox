/* $Id$ */
/** @file
 * VBox Qt GUI - New machine identity generation and comparison.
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

#ifndef FEQT_INCLUDED_SRC_wizards_editors_UINewVMIdentity_h
#define FEQT_INCLUDED_SRC_wizards_editors_UINewVMIdentity_h
#ifndef RT_WITHOUT_PRAGMA_ONCE
# pragma once
#endif

#include <QMap>
#include <QStringList>

/** Identity operations independent of COM and the wizard lifetime. */
namespace UINewVMIdentity
{
    /** Returns a random locally administered unicast MAC in canonical form. */
    QString generateMac();
    /** Returns fresh SMBIOS UUID and serial values. */
    QMap<QString, QString> generate();
    /** Returns the SMBIOS fields which must be distinct between registered machines. */
    QStringList uniqueKeys();
    /** Normalizes UUIDs, MACs and case-insensitive serials for comparison. */
    QString normalized(const QString &strKey, const QString &strValue);
    /** Returns the first matching nonempty identity key, or an empty string. */
    QString collision(const QMap<QString, QStringList> &candidate, const QMap<QString, QStringList> &existing);
}

#endif /* !FEQT_INCLUDED_SRC_wizards_editors_UINewVMIdentity_h */
