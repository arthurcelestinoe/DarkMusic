// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "VisitorData.h"

#include "Http.h"
#include "JsonPath.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QNetworkAccessManager>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcVisitor, "darkmusic.innertube.visitor")

namespace
{
const QString StoreKey = QStringLiteral("innertube.visitorData");
constexpr qint64 LifetimeSecs = 30 * 24 * 3600;
}

namespace DarkMusic::InnerTube
{

Result<QString> parseSwJsData(const QByteArray &body)
{
    // The response is JSON behind an XSSI guard: )]}'
    QByteArrayView json(body);
    if (json.startsWith(")]}'")) {
        json = json.sliced(4);
    }
    const QJsonDocument doc = QJsonDocument::fromJson(json.toByteArray());
    const QString value = at(doc.array(), u"0.2.0.0.13").toString();
    if (value.isEmpty()) {
        return fail(Error::Kind::Parse, u"no visitorData in sw.js_data"_s);
    }
    return value;
}

VisitorData::VisitorData(QNetworkAccessManager *network, KeyValueStore *store, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_store(store)
{
    if (m_store) {
        m_value = m_store->value(StoreKey).value_or(QString());
    }
}

QFuture<QString> VisitorData::get()
{
    if (!m_value.isEmpty()) {
        return QtFuture::makeReadyValueFuture(m_value);
    }
    if (m_pending.isValid() && !m_pending.isFinished()) {
        return m_pending; // a fetch is already running: share it
    }

    QNetworkRequest request(QUrl(u"https://www.youtube.com/sw.js_data"_s));
    request.setTransferTimeout(15000);
    request.setHeader(QNetworkRequest::UserAgentHeader, u"Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:133.0) Gecko/20100101 Firefox/133.0"_s);

    m_pending = collect(m_network->get(request)).then(this, [this](const HttpResponse &response) {
        auto value = response.ok() ? parseSwJsData(response.body) : fail(Error::Kind::Network, u"HTTP %1"_s.arg(response.status));
        if (!value) {
            qCWarning(lcVisitor) << "could not get visitorData:" << value.error().message;
            return QString();
        }
        m_value = *value;
        if (m_store) {
            m_store->setValue(StoreKey, m_value, QDateTime::currentDateTimeUtc().addSecs(LifetimeSecs));
        }
        return m_value;
    });
    return m_pending;
}

void VisitorData::invalidate(const QString &rejected)
{
    if (rejected.isEmpty() || rejected != m_value) {
        return;
    }
    qCInfo(lcVisitor) << "visitorData refused, fetching a new one";
    m_value.clear();
    if (m_store) {
        m_store->remove(StoreKey);
    }
}

} // namespace DarkMusic::InnerTube
