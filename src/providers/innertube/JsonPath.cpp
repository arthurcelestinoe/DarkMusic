// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "JsonPath.h"

#include <QJsonArray>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

QJsonValue at(const QJsonValue &value, QStringView path)
{
    QJsonValue current = value;
    for (const QStringView key : path.tokenize(u'.')) {
        bool isIndex = false;
        const int index = key.toInt(&isIndex);
        if (isIndex && current.isArray()) {
            current = current.toArray().at(index);
        } else if (current.isObject()) {
            current = current.toObject().value(key);
        } else {
            return QJsonValue(QJsonValue::Undefined);
        }
    }
    return current;
}

QString runsText(const QJsonValue &runs)
{
    QString text;
    for (const QJsonValue &run : runs.toArray()) {
        text += run[u"text"_s].toString();
    }
    return text;
}

static void collect(const QJsonValue &value, QStringView renderer, QList<QJsonObject> &found, bool firstOnly)
{
    if (value.isArray()) {
        for (const QJsonValue &child : value.toArray()) {
            collect(child, renderer, found, firstOnly);
            if (firstOnly && !found.isEmpty()) {
                return;
            }
        }
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (it.key() == renderer) {
                found.append(it.value().toObject());
            } else {
                collect(it.value(), renderer, found, firstOnly);
            }
            if (firstOnly && !found.isEmpty()) {
                return;
            }
        }
    }
}

QList<QJsonObject> findAll(const QJsonValue &value, QStringView renderer)
{
    QList<QJsonObject> found;
    collect(value, renderer, found, false);
    return found;
}

QJsonObject findFirst(const QJsonValue &value, QStringView renderer)
{
    QList<QJsonObject> found;
    collect(value, renderer, found, true);
    return found.value(0);
}

} // namespace DarkMusic::InnerTube
