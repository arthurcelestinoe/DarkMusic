// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QStringView>

namespace DarkMusic::InnerTube
{

//! Walks InnerTube's deeply nested JSON: at(v, u"a.b.0.c") is v["a"]["b"][0]["c"].
//! Any missing step yields an undefined QJsonValue instead of failing.
QJsonValue at(const QJsonValue &value, QStringView path);

//! Concatenates the "text" of every element of a `runs` array.
QString runsText(const QJsonValue &runs);

//! Every object under the key `renderer`, wherever it is nested, in document
//! order; not looking inside the ones found. InnerTube moves its shelves and
//! cards around often, while the renderers themselves stay the same.
QList<QJsonObject> findAll(const QJsonValue &value, QStringView renderer);

//! The first of findAll(), or an empty object.
QJsonObject findFirst(const QJsonValue &value, QStringView renderer);

} // namespace DarkMusic::InnerTube
