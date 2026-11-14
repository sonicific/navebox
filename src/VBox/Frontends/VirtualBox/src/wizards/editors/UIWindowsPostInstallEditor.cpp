/* $Id$ */
/** @file
 * VBox Qt GUI - Windows post-install selection editor implementation.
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

#include <QCheckBox>
#include <QAction>
#include <QCoreApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include "UIIconPool.h"
#include "UINewVMFormLayout.h"
#include "UIWindowsPostInstallEditor.h"

/** @page pg_ui_windows_post_install_editor Windows first-sign-in payload editor. */

/** Returns translated wizard strings. */
static QString uiPostEditorTr(const char *pszText)
{
    return QCoreApplication::translate("UIWizardNewVM", pszText);
}

UIWindowsPostInstallEditor::UIWindowsPostInstallEditor(QWidget *pParent)
    : QWidget(pParent)
    , m_items(UIWindowsPostInstall::defaults())
    , m_strMediaId(QUuid::createUuid().toString(QUuid::WithoutBraces))
    , m_pTable(new QTableWidget(0, 3, this))
{
    QVBoxLayout *pLayout = new QVBoxLayout(this);
    QLabel *pHelp = new QLabel(uiPostEditorTr("Copy host files/folders or download direct HTTPS links at the first Windows sign-in. "
        "Host data is packaged into a private ISO. Install EXE/MSI files only when you explicitly enable installation. "
        "New Windows VMs start with tune2socks on Desktop and silent Google Chrome installation selected. "
        "Remove either item to opt out. Requires unattended Windows 10/11; Chrome needs guest internet access."), this);
    pHelp->setWordWrap(true);
    pLayout->addWidget(pHelp);
    QWidget *pActionPanel = new QWidget(this);
    QFormLayout *pActions = new QFormLayout(pActionPanel);
    pLayout->addWidget(pActionPanel);
    const struct { const char *pszText; const char *pszIcon; UIWindowsPostInstallItem::Source enmSource; } actions[] =
    {
        { "Add host file...", ":/select_file_16px.png", UIWindowsPostInstallItem::HostFile },
        { "Add host folder...", ":/file_manager_16px.png", UIWindowsPostInstallItem::HostFolder },
        { "Add download link...", ":/nw_16px.png", UIWindowsPostInstallItem::Download }
    };
    for (const auto &action : actions)
    {
        QPushButton *pButton = new QPushButton(UIIconPool::iconSet(action.pszIcon), uiPostEditorTr(action.pszText), this);
        pActions->addRow(pButton);
        connect(pButton, &QPushButton::clicked, this, [this, action] { editItem(-1, action.enmSource); });
    }
    QPushButton *pDefaults = new QPushButton(UIIconPool::iconSet(":/refresh_16px.png"),
                                             uiPostEditorTr("Add Chrome + tune2socks"), this);
    pActions->addRow(pDefaults);
    connect(pDefaults, &QPushButton::clicked, this, [this]
    {
        for (const auto &item : UIWindowsPostInstall::defaults())
        {
            bool fPresent = false;
            for (const auto &selected : m_items)
                if (selected.enmSource == item.enmSource
                    || (selected.iDestination == item.iDestination && selected.strName.compare(item.strName, Qt::CaseInsensitive) == 0))
                    fPresent = true;
            if (!fPresent && m_items.size() < 32)
                m_items.append(item);
        }
        refresh();
    });
    UINewVMFormLayout::convert(pActionPanel);
    m_pTable->setHorizontalHeaderLabels(QStringList() << uiPostEditorTr("Name") << uiPostEditorTr("Destination") << uiPostEditorTr("Action"));
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_pTable->verticalHeader()->hide();
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pTable->setMinimumHeight(150);
    pLayout->addWidget(m_pTable);
    QHBoxLayout *pRowActions = new QHBoxLayout;
    pLayout->addLayout(pRowActions);
    QPushButton *pEdit = new QPushButton(UIIconPool::iconSet(":/vm_settings_16px.png"), uiPostEditorTr("Edit..."), this);
    QPushButton *pRemove = new QPushButton(UIIconPool::iconSet(":/file_manager_delete_16px.png"), uiPostEditorTr("Remove"), this);
    pRowActions->addWidget(pEdit);
    pRowActions->addWidget(pRemove);
    pRowActions->addStretch();
    pEdit->setEnabled(false);
    pRemove->setEnabled(false);
    connect(m_pTable, &QTableWidget::itemSelectionChanged, this, [this, pEdit, pRemove]
    {
        pEdit->setEnabled(m_pTable->currentRow() >= 0);
        pRemove->setEnabled(m_pTable->currentRow() >= 0);
    });
    connect(pEdit, &QPushButton::clicked, this, [this]
    {
        if (m_pTable->currentRow() >= 0)
            editItem(m_pTable->currentRow(), m_items.at(m_pTable->currentRow()).enmSource);
    });
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int iRow, int)
    { editItem(iRow, m_items.at(iRow).enmSource); });
    connect(pRemove, &QPushButton::clicked, this, [this]
    {
        const int iRow = m_pTable->currentRow();
        if (iRow >= 0)
        {
            m_items.removeAt(iRow);
            refresh();
        }
    });
    refresh();
}

void UIWindowsPostInstallEditor::clear()
{
    m_items.clear();
    refresh();
}

void UIWindowsPostInstallEditor::refresh()
{
    m_pTable->setRowCount(m_items.size());
    const QStringList destinations { uiPostEditorTr("Desktop"), uiPostEditorTr("Public Desktop"), uiPostEditorTr("Downloads") };
    for (int i = 0; i < m_items.size(); ++i)
    {
        const auto &item = m_items.at(i);
        const bool fChrome = item.enmSource == UIWindowsPostInstallItem::GoogleChrome;
        m_pTable->setItem(i, 0, new QTableWidgetItem(fChrome ? uiPostEditorTr("Google Chrome (latest stable)") : item.strName));
        m_pTable->setItem(i, 1, new QTableWidgetItem(fChrome ? uiPostEditorTr("Windows (all users)") : destinations.at(item.iDestination)));
        m_pTable->setItem(i, 2, new QTableWidgetItem(item.fInstall ? uiPostEditorTr("Install") : uiPostEditorTr("Copy only")));
        m_pTable->item(i, 0)->setToolTip(fChrome ? uiPostEditorTr("Official Google MSI; verifies its Google publisher signature before silent installation.")
            : item.enmSource == UIWindowsPostInstallItem::Download ? uiPostEditorTr("HTTPS download")
            : item.enmSource == UIWindowsPostInstallItem::BundledFolder ? uiPostEditorTr("Bundled from post-install/tune2socks; copy only.")
            : item.strSource);
    }
    emit sigChanged();
}

void UIWindowsPostInstallEditor::editItem(int iRow, UIWindowsPostInstallItem::Source enmSource)
{
    if (iRow < 0 && m_items.size() >= 32)
        return;
    UIWindowsPostInstallItem item;
    item.enmSource = enmSource;
    if (iRow >= 0)
        item = m_items.at(iRow);
    const bool fChrome = enmSource == UIWindowsPostInstallItem::GoogleChrome;
    const bool fBundled = enmSource == UIWindowsPostInstallItem::BundledFolder;
    const bool fFolder = enmSource == UIWindowsPostInstallItem::HostFolder || fBundled;
    QDialog dialog(this);
    dialog.setWindowTitle(uiPostEditorTr("Windows post-install item"));
    dialog.resize(680, 390);
    QVBoxLayout *pLayout = new QVBoxLayout(&dialog);
    QWidget *pFields = new QWidget(&dialog);
    pLayout->addWidget(pFields);
    QFormLayout *pForm = new QFormLayout(pFields);
    QLineEdit *pSource = new QLineEdit(item.strSource, pFields);
    QLineEdit *pName = new QLineEdit(item.strName, pFields);
    QComboBox *pDestination = new QComboBox(pFields);
    pDestination->addItems(QStringList() << uiPostEditorTr("Desktop") << uiPostEditorTr("Public Desktop") << uiPostEditorTr("Downloads"));
    pDestination->setCurrentIndex(item.iDestination);
    if (fChrome)
    {
        pDestination->setItemText(item.iDestination, uiPostEditorTr("Windows (all users)"));
        pDestination->setEnabled(false);
    }
    QCheckBox *pInstall = new QCheckBox(uiPostEditorTr("Install this EXE/MSI automatically"), pFields);
    pInstall->setChecked(item.fInstall);
    pInstall->setEnabled(!fFolder && !fChrome);
    QLineEdit *pArguments = new QLineEdit(item.strArguments, pFields);
    pArguments->setMaxLength(1024);
    pArguments->setPlaceholderText(uiPostEditorTr("EXE: vendor silent flags; MSI: /qn /norestart included"));
    QLineEdit *pHash = new QLineEdit(item.strSha256, pFields);
    pSource->setObjectName(QStringLiteral("postInstallSource"));
    pName->setObjectName(QStringLiteral("postInstallName"));
    pArguments->setObjectName(QStringLiteral("postInstallArguments"));
    pHash->setObjectName(QStringLiteral("postInstallHash"));
    pHash->setMaxLength(64);
    pHash->setPlaceholderText(fChrome ? uiPostEditorTr("Google publisher signature is verified")
                                    : uiPostEditorTr("Required for downloaded installers"));
    pHash->setEnabled(!fFolder && !fChrome);
    pSource->setReadOnly(fChrome || fBundled);
    pName->setReadOnly(fChrome);
    pForm->addRow(fChrome ? uiPostEditorTr("Official Google download (guest architecture)")
        : fBundled ? uiPostEditorTr("Bundled folder")
        : enmSource == UIWindowsPostInstallItem::Download ? uiPostEditorTr("Direct HTTPS URL") : uiPostEditorTr("Host source"), pSource);
    pForm->addRow(uiPostEditorTr("File or folder name"), pName);
    pForm->addRow(uiPostEditorTr("Windows destination"), pDestination);
    pForm->addRow(pInstall);
    pForm->addRow(uiPostEditorTr("Silent installer arguments"), pArguments);
    pForm->addRow(uiPostEditorTr("SHA-256"), pHash);
    if (enmSource == UIWindowsPostInstallItem::HostFile || enmSource == UIWindowsPostInstallItem::HostFolder)
    {
        QAction *pBrowse = pSource->addAction(UIIconPool::iconSet(":/select_file_16px.png"), QLineEdit::TrailingPosition);
        connect(pBrowse, &QAction::triggered, &dialog, [=, &dialog]
        {
            const QString strPath = enmSource == UIWindowsPostInstallItem::HostFolder
                ? QFileDialog::getExistingDirectory(&dialog, uiPostEditorTr("Select host folder"), pSource->text())
                : QFileDialog::getOpenFileName(&dialog, uiPostEditorTr("Select host file"), pSource->text());
            if (!strPath.isEmpty())
            {
                pSource->setText(strPath);
                pName->setText(QFileInfo(strPath).fileName());
            }
        });
    }
    else if (enmSource == UIWindowsPostInstallItem::Download)
        connect(pSource, &QLineEdit::editingFinished, &dialog, [=]
        {
            if (pName->text().isEmpty())
                pName->setText(QFileInfo(QUrl(pSource->text()).path()).fileName());
        });
    QLabel *pHelp = new QLabel(uiPostEditorTr("Existing destination data is preserved. MSI uses /qn /norestart; EXE flags depend on the vendor. "
        "Installation runs as the guest setup administrator. Results appear in a report on the guest Desktop."), &dialog);
    pHelp->setWordWrap(true);
    pLayout->addWidget(pHelp);
    QLabel *pError = new QLabel(&dialog);
    pError->setWordWrap(true);
    pLayout->addWidget(pError);
    QDialogButtonBox *pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    pButtons->button(QDialogButtonBox::Ok)->setIcon(UIIconPool::iconSet(":/state_saved_16px.png"));
    pButtons->button(QDialogButtonBox::Cancel)->setIcon(UIIconPool::iconSet(":/cancel_16px.png"));
    pLayout->addWidget(pButtons);
    auto update = [=, &item]
    {
        item.strSource = pSource->text().trimmed();
        item.strName = pName->text();
        item.iDestination = pDestination->currentIndex();
        item.fInstall = pInstall->isChecked();
        item.strArguments = pArguments->text();
        item.strSha256 = pHash->text().trimmed();
        pArguments->setEnabled(item.fInstall && !fChrome);
        auto candidates = m_items;
        if (iRow >= 0)
            candidates[iRow] = item;
        else
            candidates.append(item);
        const QString strError = UIWindowsPostInstall::validate(candidates);
        pError->setText(strError);
        pButtons->button(QDialogButtonBox::Ok)->setEnabled(strError.isEmpty());
    };
    for (QLineEdit *pField : { pSource, pName, pArguments, pHash })
        connect(pField, &QLineEdit::textChanged, &dialog, update);
    connect(pDestination, &QComboBox::currentIndexChanged, &dialog, update);
    connect(pInstall, &QCheckBox::toggled, &dialog, update);
    connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    UINewVMFormLayout::convert(pFields);
    update();
    if (dialog.exec() == QDialog::Accepted)
    {
        if (iRow >= 0)
            m_items[iRow] = item;
        else
            m_items.append(item);
        refresh();
    }
}
