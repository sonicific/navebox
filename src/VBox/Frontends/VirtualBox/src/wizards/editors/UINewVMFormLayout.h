/* $Id$ */
/** @file
 * VBox Qt GUI - Responsive new machine form layout.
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

#ifndef FEQT_INCLUDED_SRC_wizards_editors_UINewVMFormLayout_h
#define FEQT_INCLUDED_SRC_wizards_editors_UINewVMFormLayout_h
#ifndef RT_WITHOUT_PRAGMA_ONCE
# pragma once
#endif

#include <QLayout>
#include <QList>
#include <iprt/cdefs.h>
class QLabel;

/** A one/two-column form which keeps field widths equal, including incomplete rows. */
class UINewVMFormLayout : public QLayout
{
public:
    /** Converts an existing form after all of its controls have been prepared. */
    static void convert(QWidget *pPanel);
    /** Finds the original translated label after a field has moved into a grid cell. */
    static QLabel *labelForField(QWidget *pField);
    /** Constructs an empty responsive layout. */
    explicit UINewVMFormLayout(QWidget *pParent);
    /** Deletes layout items while leaving child-widget ownership with their parents. */
    virtual ~UINewVMFormLayout() RT_OVERRIDE;
    /** Adds a field cell in form order. */
    virtual void addItem(QLayoutItem *pItem) RT_OVERRIDE;
    /** Returns the number of owned items. */
    virtual int count() const RT_OVERRIDE;
    /** Returns an item without transferring ownership. */
    virtual QLayoutItem *itemAt(int iIndex) const RT_OVERRIDE;
    /** Removes an item and transfers ownership to the caller. */
    virtual QLayoutItem *takeAt(int iIndex) RT_OVERRIDE;
    /** Returns the narrowest usable single-column size. */
    virtual QSize minimumSize() const RT_OVERRIDE;
    /** Returns the preferred two-column size. */
    virtual QSize sizeHint() const RT_OVERRIDE;
    /** Allows horizontal growth while retaining natural row heights. */
    virtual Qt::Orientations expandingDirections() const RT_OVERRIDE;
    /** Enables width-dependent row wrapping. */
    virtual bool hasHeightForWidth() const RT_OVERRIDE;
    /** Returns the wrapped height for the supplied width. */
    virtual int heightForWidth(int iWidth) const RT_OVERRIDE;
    /** Places cells in equal-width columns and mirrors them for RTL layouts. */
    virtual void setGeometry(const QRect &rect) RT_OVERRIDE;

private:
    /** One owned layout item with its row-span policy. */
    struct Item
    {
        QLayoutItem *m_pItem; /**< Holds the field cell or paragraph item. */
        bool m_fFullWidth; /**< Marks paragraphs which occupy a complete row. */
    };
    /** Returns the minimum width needed for one field column. */
    int columnMinimum() const;
    /** Calculates height and optionally positions the visible fields. */
    int arrange(const QRect &rect, bool fApply) const;
    QList<Item> m_items; /**< Owns all items in keyboard/form order. */
};

#endif /* !FEQT_INCLUDED_SRC_wizards_editors_UINewVMFormLayout_h */
