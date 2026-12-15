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

} // namespace DarkMusic::InnerTube
