// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ClientProfile.h"
#include "VisitorData.h"
#include "core/StreamResolver.h"

#include <QObject>

class QNetworkAccessManager;

namespace DarkMusic::InnerTube
{

//! Gets audio URLs from /youtubei/v1/player, trying each enabled client profile
//! in order (VISIONOS -> IOS -> ANDROID_VR ...) and stopping at the first one whose
//! URLs actually serve bytes. Same strategy as NPP-exe/Harmony-Music, plus an
//! anonymous visitorData on every request (needed since late 2026 to avoid the
//! "confirm you're not a bot" answer).
class InnerTubeStreamResolver : public QObject, public StreamResolver
{
    Q_OBJECT
public:
    //! `store`, if given, keeps the visitorData token across runs.
    InnerTubeStreamResolver(QNetworkAccessManager *network, QList<ClientProfile> profiles, KeyValueStore *store = nullptr, QObject *parent = nullptr);

    QFuture<Result<StreamManifest>> resolve(const QString &videoId) override;

    //! Sends further requests through another manager, e.g. a new one after
    //! a change of network: the old connections may hang, and with HTTP/2 one
    //! connection carries every request to the host.
    void setNetwork(QNetworkAccessManager *network);
    //! The stream the probe asks for: the one that will be played.
    void setQuality(StreamManifest::Quality quality) { m_quality = quality; }

    //! Uses a single profile, without fallback. Used for diagnostics.
    QFuture<Result<StreamManifest>> resolveWith(const QString &videoId, const ClientProfile &profile);

    const QList<ClientProfile> &profiles() const
    {
        return m_profiles;
    }

private:
    using Promise = QPromise<Result<StreamManifest>>;
    struct Attempt;
    void start(std::shared_ptr<Attempt> attempt);
    void tryProfile(std::shared_ptr<Attempt> attempt, qsizetype index);
    QFuture<Result<StreamManifest>> request(const QString &videoId, const ClientProfile &profile, const QString &visitorData);
    void requestPlayer(const QString &videoId, const ClientProfile &profile, const QString &visitorData, std::shared_ptr<Promise> promise);
    void probe(StreamManifest manifest, const ClientProfile &profile, std::shared_ptr<Promise> promise);

    QNetworkAccessManager *m_network;
    StreamManifest::Quality m_quality = StreamManifest::Quality::High;
    VisitorData *m_visitorData;
    QList<ClientProfile> m_profiles;
};

} // namespace DarkMusic::InnerTube
