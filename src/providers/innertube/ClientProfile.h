// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Error.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUrl>

namespace DarkMusic::InnerTube
{

//! One InnerTube client identity (VISIONOS, IOS, ANDROID_VR...), loaded from JSON
//! so that it can be updated without recompiling when YouTube changes things.
struct ClientProfile {
    QString id;
    bool enabled = true;
    QUrl url;
    QString userAgent;
    QJsonObject client; //!< goes verbatim into context.client

    QString clientName() const;
    QString clientVersion() const;
};

//! Loads profiles from a clients.json document.
Result<QList<ClientProfile>> parseClientProfiles(const QByteArray &json);

//! Loads profiles from DARKMUSIC_CLIENTS if set, otherwise from the built-in resource.
Result<QList<ClientProfile>> loadClientProfiles(const QString &overridePath = {});

} // namespace DarkMusic::InnerTube
