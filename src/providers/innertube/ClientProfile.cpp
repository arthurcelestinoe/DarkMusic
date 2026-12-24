// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ClientProfile.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

QString ClientProfile::clientName() const
{
    return client.value(u"clientName"_s).toString();
}

QString ClientProfile::clientVersion() const
{
    return client.value(u"clientVersion"_s).toString();
}

Result<QList<ClientProfile>> parseClientProfiles(const QByteArray &json)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (doc.isNull()) {
        return fail(Error::Kind::Config, u"clients.json: "_s + error.errorString());
    }

    QList<ClientProfile> profiles;
    for (const QJsonValue &entry : doc[u"clients"_s].toArray()) {
        ClientProfile p;
        p.id = entry[u"id"_s].toString();
        p.enabled = entry[u"enabled"_s].toBool(true);
        p.url = QUrl(entry[u"url"_s].toString());
        p.userAgent = entry[u"userAgent"_s].toString();
        p.client = entry[u"client"_s].toObject();

        if (p.id.isEmpty() || !p.url.isValid() || p.clientName().isEmpty() || p.clientVersion().isEmpty()) {
            return fail(Error::Kind::Config, u"clients.json: incomplete client entry '%1'"_s.arg(p.id));
        }
        profiles.append(std::move(p));
    }

    if (profiles.isEmpty()) {
        return fail(Error::Kind::Config, u"clients.json: no clients defined"_s);
    }
    return profiles;
}

Result<QList<ClientProfile>> loadClientProfiles(const QString &overridePath)
{
    QString path = overridePath;
    if (path.isEmpty()) {
        path = qEnvironmentVariable("DARKMUSIC_CLIENTS");
    }
    if (path.isEmpty()) {
        path = u":/darkmusic/innertube/clients.json"_s;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(Error::Kind::Config, u"cannot read %1: %2"_s.arg(path, file.errorString()));
    }
    return parseClientProfiles(file.readAll());
}

} // namespace DarkMusic::InnerTube
