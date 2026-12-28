// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MediaControlsBridge.h"

#include "AppContext.h"
#include "playback/Player.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>

using namespace DarkMusic;

static constexpr int CoverSize = 512;
// The controls move the position on by themselves; correct them beyond this.
static constexpr qint64 MaxDriftMs = 1'500;
static constexpr int CoverTimeoutMs = 15'000;
static constexpr qint64 MaxCoverBytes = 4 << 20;

static MediaControls::Status statusOf(Player::State state)
{
    switch (state) {
    case Player::State::Loading:
        return MediaControls::Status::Loading;
    case Player::State::Playing:
        return MediaControls::Status::Playing;
    case Player::State::Paused:
    case Player::State::Error: // "play" tries again
        return MediaControls::Status::Paused;
    case Player::State::Idle:
        break;
    }
    return MediaControls::Status::Stopped;
}

MediaControlsBridge::MediaControlsBridge(AppContext *app, MediaControls *controls, QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_app(app)
    , m_controls(controls)
    , m_network(network)
{
    Player *player = app->player();
    connect(player, &Player::stateChanged, this, &MediaControlsBridge::update);
    connect(player, &Player::trackChanged, this, &MediaControlsBridge::update);
    connect(player, &Player::trackChanged, this, &MediaControlsBridge::fetchCover);
    connect(player, &Player::durationChanged, this, &MediaControlsBridge::update);
    connect(player, &Player::positionChanged, this, &MediaControlsBridge::followPosition);
    connect(app, &AppContext::queueChanged, this, &MediaControlsBridge::update);

    connect(controls, &MediaControls::playRequested, this, [this, player] {
        if (player->state() == Player::State::Loading) {
            player->resume(); // a paused track reloading plays once loaded
        } else if (player->state() != Player::State::Playing) {
            m_app->playPause();
        }
    });
    connect(controls, &MediaControls::pauseRequested, player, &Player::pause);
    connect(controls, &MediaControls::nextRequested, app, &AppContext::next);
    connect(controls, &MediaControls::previousRequested, app, &AppContext::previous);
    connect(controls, &MediaControls::seekRequested, player, &Player::seek);
    connect(controls, &MediaControls::stopRequested, player, &Player::stop);
}

void MediaControlsBridge::update()
{
    const Player *player = m_app->player();
    m_shown = {
        .title = player->title(),
        .artist = player->artist(),
        .album = player->currentTrack().album,
        .status = statusOf(player->state()),
        .position = player->position(),
        .duration = player->duration(),
        .canGoNext = m_app->hasNext(),
    };
    m_shownAt.start();
    m_controls->update(m_shown);
}

void MediaControlsBridge::followPosition()
{
    if (m_shown.status == MediaControls::Status::Stopped) {
        return;
    }
    const qint64 expected = m_shown.position + (m_shown.status == MediaControls::Status::Playing ? m_shownAt.elapsed() : 0);
    if (qAbs(m_app->player()->position() - expected) > MaxDriftMs) {
        update(); // a seek, or a stall
    }
}

void MediaControlsBridge::fetchCover()
{
    const QUrl cover = m_app->coverAtSize(m_app->player()->thumbnail(), CoverSize);
    if (cover == m_cover) {
        return;
    }
    m_cover = cover;
    m_controls->setCover({}); // rather none than the previous track's
    if (cover.isEmpty()) {
        return;
    }
    QNetworkRequest request(cover);
    request.setTransferTimeout(CoverTimeoutMs);
    QNetworkReply *reply = m_network->get(request);
    // A cover of a few hundred pixels is tens of KiB; this one is not one.
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received) {
        if (received > MaxCoverBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, cover] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            if (cover == m_cover) {
                m_cover.clear(); // try again next time
            }
        } else if (cover == m_cover) {
            m_controls->setCover(reply->readAll());
        }
    });
}
