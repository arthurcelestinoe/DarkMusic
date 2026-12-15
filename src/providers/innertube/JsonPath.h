#pragma once

#include <QJsonValue>
#include <QStringView>

namespace DarkMusic::InnerTube
{

//! Walks InnerTube's deeply nested JSON: at(v, u"a.b.0.c") is v["a"]["b"][0]["c"].
//! Any missing step yields an undefined QJsonValue instead of failing.
QJsonValue at(const QJsonValue &value, QStringView path);

//! Concatenates the "text" of every element of a `runs` array.
QString runsText(const QJsonValue &runs);

} // namespace DarkMusic::InnerTube
