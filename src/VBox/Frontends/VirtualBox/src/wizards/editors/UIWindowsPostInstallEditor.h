/* $Id$ */
/** @file
 * VBox Qt GUI - Windows post-install selection editor.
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

#ifndef FEQT_INCLUDED_SRC_wizards_editors_UIWindowsPostInstallEditor_h
#define FEQT_INCLUDED_SRC_wizards_editors_UIWindowsPostInstallEditor_h
#ifndef RT_WITHOUT_PRAGMA_ONCE
# pragma once
#endif

#include <QWidget>
#include "UIWindowsPostInstall.h"
class QTableWidget;

/** Maintains an explicit ordered list of first-sign-in copy/install operations. */
class UIWindowsPostInstallEditor : public QWidget
{
    Q_OBJECT;
signals:
    /** Notifies the wizard when the payload selection changes. */
    void sigChanged();
public:
    /** Constructs an empty payload editor with a stable random media ID. */
    explicit UIWindowsPostInstallEditor(QWidget *pParent = 0);
    /** Returns the ordered operations. */
    QList<UIWindowsPostInstallItem> items() const { return m_items; }
    /** Returns the media identifier used to find the correct optical disk. */
    QString mediaId() const { return m_strMediaId; }
    /** Clears executable and host-specific selections when importing a profile. */
    void clear();
private:
    /** Opens a validated item dialog, optionally editing an existing row. */
    void editItem(int iRow, UIWindowsPostInstallItem::Source enmSource);
    /** Refreshes the item summary after a change. */
    void refresh();
    QList<UIWindowsPostInstallItem> m_items; /**< Holds the selected operations. */
    QString m_strMediaId; /**< Holds the stable per-wizard media ID. */
    QTableWidget *m_pTable; /**< Shows destinations and explicit actions. */
};

#endif /* !FEQT_INCLUDED_SRC_wizards_editors_UIWindowsPostInstallEditor_h */
