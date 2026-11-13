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

#include "UINewVMIdentity.h"
#include <QUuid>

/** @page pg_ui_new_vm_identity Stable identity for independently created machines.
 * Random values are generated once per editor, never on boot or validation.
 */

QString UINewVMIdentity::generateMac()
{
    QByteArray bytes = QUuid::createUuid().toRfc4122().left(6);
    bytes[0] = static_cast<char>((static_cast<unsigned char>(bytes[0]) & 0xfc) | 2);
    return QString::fromLatin1(bytes.toHex().toUpper());
}

QMap<QString, QString> UINewVMIdentity::generate()
{
    QMap<QString, QString> values;
    values.insert(QStringLiteral("DmiSystemUuid"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    for (const char *pszKey : { "DmiSystemSerial", "DmiBoardSerial", "DmiChassisSerial" })
        values.insert(QString::fromLatin1(pszKey), QString::fromLatin1(QUuid::createUuid().toRfc4122().toHex().toUpper()));
    return values;
}

QStringList UINewVMIdentity::uniqueKeys()
{
    return QStringList() << QStringLiteral("DmiSystemUuid") << QStringLiteral("DmiSystemSerial")
                         << QStringLiteral("DmiBoardSerial") << QStringLiteral("DmiChassisSerial");
}

QString UINewVMIdentity::normalized(const QString &strKey, const QString &strValue)
{
    QString strResult = strValue.trimmed();
    if (strKey == QLatin1String("DmiSystemUuid"))
    {
        const QUuid uuid(strResult);
        return uuid.isNull() ? QString() : uuid.toString(QUuid::WithoutBraces);
    }
    if (strKey == QLatin1String("MAC"))
        strResult.remove(':').remove('-');
    return strResult.trimmed().toCaseFolded();
}

QString UINewVMIdentity::collision(const QMap<QString, QStringList> &candidate,
                                 const QMap<QString, QStringList> &existing)
{
    for (auto it = candidate.cbegin(); it != candidate.cend(); ++it)
        for (const QString &strValue : it.value())
        {
            const QString strNormalized = normalized(it.key(), strValue);
            if (!strNormalized.isEmpty())
                for (const QString &strOther : existing.value(it.key()))
                    if (strNormalized == normalized(it.key(), strOther))
                        return it.key();
        }
    return QString();
}
