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

#include "UINewVMFormLayout.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

/** @page pg_ui_new_vm_form_layout Responsive new machine customization forms. */

UINewVMFormLayout::UINewVMFormLayout(QWidget *pParent) : QLayout(pParent)
{
    setSpacing(12);
}

UINewVMFormLayout::~UINewVMFormLayout()
{
    while (!m_items.isEmpty())
        delete takeAt(0);
}

void UINewVMFormLayout::convert(QWidget *pPanel)
{
    QFormLayout *pForm = qobject_cast<QFormLayout*>(pPanel->layout());
    if (!pForm)
        return;
    QList<QFormLayout::TakeRowResult> rows;
    const QMargins margins = pForm->contentsMargins();
    while (pForm->rowCount())
        rows << pForm->takeRow(0);
    delete pForm;
    UINewVMFormLayout *pGrid = new UINewVMFormLayout(pPanel);
    pGrid->setContentsMargins(margins);
    for (const auto &row : rows)
    {
        QLabel *pLabel = row.labelItem ? qobject_cast<QLabel*>(row.labelItem->widget()) : 0;
        QWidget *pField = row.fieldItem ? row.fieldItem->widget() : 0;
        delete row.labelItem;
        delete row.fieldItem;
        if (!pField)
            continue;
        /* Help, validation and long checkbox descriptions keep their wrapping width. */
        const bool fParagraph = !pLabel && !qobject_cast<QPushButton*>(pField);
        if (fParagraph)
        {
            pGrid->addWidget(pField);
            pGrid->m_items.last().m_fFullWidth = true;
            continue;
        }
        QWidget *pCell = new QWidget(pPanel);
        pCell->setObjectName(QStringLiteral("newVMFormCell"));
        pCell->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        QVBoxLayout *pCellLayout = new QVBoxLayout(pCell);
        pCellLayout->setContentsMargins(0, 0, 0, 0);
        pCellLayout->setSpacing(4);
        if (pLabel && !qobject_cast<QCheckBox*>(pField))
        {
            pLabel->setObjectName(QStringLiteral("newVMFieldLabel"));
            pLabel->setWordWrap(true);
            pLabel->setBuddy(pField);
            pCellLayout->addWidget(pLabel);
        }
        else
        {
            delete pLabel;
            pCellLayout->addStretch();
        }
        if (QComboBox *pCombo = qobject_cast<QComboBox*>(pField))
        {
            pCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            pCombo->setMinimumContentsLength(12);
        }
        pField->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        pCellLayout->addWidget(pField);
        pGrid->addWidget(pCell);
    }
}

QLabel *UINewVMFormLayout::labelForField(QWidget *pField)
{
    QWidget *pParent = pField->parentWidget();
    if (QFormLayout *pForm = qobject_cast<QFormLayout*>(pParent->layout()))
        return qobject_cast<QLabel*>(pForm->labelForField(pField));
    return pParent->findChild<QLabel*>(QStringLiteral("newVMFieldLabel"), Qt::FindDirectChildrenOnly);
}

void UINewVMFormLayout::addItem(QLayoutItem *pItem) { m_items.append({pItem, false}); }
int UINewVMFormLayout::count() const { return m_items.size(); }
QLayoutItem *UINewVMFormLayout::itemAt(int iIndex) const
{
    return iIndex >= 0 && iIndex < m_items.size() ? m_items.at(iIndex).m_pItem : 0;
}
QLayoutItem *UINewVMFormLayout::takeAt(int iIndex)
{
    return iIndex >= 0 && iIndex < m_items.size() ? m_items.takeAt(iIndex).m_pItem : 0;
}
Qt::Orientations UINewVMFormLayout::expandingDirections() const { return Qt::Horizontal; }
bool UINewVMFormLayout::hasHeightForWidth() const { return true; }
int UINewVMFormLayout::heightForWidth(int iWidth) const { return arrange(QRect(0, 0, iWidth, 0), false); }

int UINewVMFormLayout::columnMinimum() const
{
    int iWidth = qMax(240, parentWidget()->fontMetrics().horizontalAdvance(QLatin1Char('M')) * 24);
    for (const Item &item : m_items)
        if (!item.m_fFullWidth && !item.m_pItem->isEmpty())
            iWidth = qMax(iWidth, item.m_pItem->minimumSize().width());
    return iWidth;
}

QSize UINewVMFormLayout::minimumSize() const
{
    int iWidth = columnMinimum();
    for (const Item &item : m_items)
        if (!item.m_pItem->isEmpty())
            iWidth = qMax(iWidth, item.m_pItem->minimumSize().width());
    const QMargins margins = contentsMargins();
    return QSize(iWidth + margins.left() + margins.right(), margins.top() + margins.bottom());
}

QSize UINewVMFormLayout::sizeHint() const
{
    const QMargins margins = contentsMargins();
    const int iWidth = 2 * columnMinimum() + spacing() + margins.left() + margins.right();
    return QSize(iWidth, heightForWidth(iWidth));
}

void UINewVMFormLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    arrange(rect, true);
}

int UINewVMFormLayout::arrange(const QRect &rect, bool fApply) const
{
    const QRect contents = rect.marginsRemoved(contentsMargins());
    const int cColumns = contents.width() >= 2 * columnMinimum() + spacing() ? 2 : 1;
    const int iCellWidth = qMax(0, (contents.width() - (cColumns - 1) * spacing()) / cColumns);
    QList<QLayoutItem*> row;
    int iY = contents.y();
    int iRowHeight = 0;
    const auto flush = [&]
    {
        if (row.isEmpty())
            return;
        if (fApply)
            for (int i = 0; i < row.size(); ++i)
            {
                const QRect logical(contents.x() + i * (iCellWidth + spacing()), iY, iCellWidth, iRowHeight);
                row.at(i)->setGeometry(QStyle::visualRect(parentWidget()->layoutDirection(), contents, logical));
            }
        iY += iRowHeight + spacing();
        iRowHeight = 0;
        row.clear();
    };
    for (const Item &item : m_items)
    {
        QLayoutItem *pItem = item.m_pItem;
        if (pItem->isEmpty())
            continue;
        if (item.m_fFullWidth)
        {
            flush();
            const int iHeight = pItem->hasHeightForWidth() ? pItem->heightForWidth(contents.width()) : pItem->sizeHint().height();
            if (fApply)
                pItem->setGeometry(QRect(contents.x(), iY, contents.width(), iHeight));
            iY += iHeight + spacing();
            continue;
        }
        row << pItem;
        const int iHeight = pItem->hasHeightForWidth() ? pItem->heightForWidth(iCellWidth) : pItem->sizeHint().height();
        iRowHeight = qMax(iRowHeight, iHeight);
        if (row.size() == cColumns)
            flush();
    }
    flush();
    return qMax(0, iY - contents.y() - spacing()) + contentsMargins().top() + contentsMargins().bottom();
}
