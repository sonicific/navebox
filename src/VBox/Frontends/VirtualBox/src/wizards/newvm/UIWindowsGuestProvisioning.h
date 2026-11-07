/* $Id$ */
/** @file
 * VBox Qt GUI - Windows guest provisioning command declarations.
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

#ifndef FEQT_INCLUDED_SRC_wizards_newvm_UIWindowsGuestProvisioning_h
#define FEQT_INCLUDED_SRC_wizards_newvm_UIWindowsGuestProvisioning_h
#ifndef RT_WITHOUT_PRAGMA_ONCE
# pragma once
#endif

#include <QString>
class UIWindowsGuestOptions;

/** Generates Windows setup commands for the New Machine wizard. */
namespace UIWindowsGuestProvisioning
{
    /** Returns a compressed first-sign-in command for validated guest settings. */
    QString command(const UIWindowsGuestOptions *pOptions, const QString &strMac);
}

#endif /* !FEQT_INCLUDED_SRC_wizards_newvm_UIWindowsGuestProvisioning_h */
