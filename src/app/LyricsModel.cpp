// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LyricsModel.h"

using namespace DarkMusic;

namespace
{
constexpr qsizetype MaxRemembered = 50;
}

LyricsModel::LyricsModel(LyricsProvider *provider, Player *player, QObject *parent)
    : QAbstractListModel(parent)
    , m_provider(provider)
    , m_player(player)
{
    connect(m_player, &Player::trackChanged, this, &LyricsModel::load);
    connect(m_player, &Player::positionChanged, this, &LyricsModel::updateLine);
}

int LyricsModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return int(synced() ? m_lyrics.synced.size() : m_plainLines.size());
}

QVariant LyricsModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const int row = index.row();
    switch (role) {
    case TextRole:
        return synced() ? m_lyrics.synced.at(row).text : m_plainLines.at(row);
    case TimeRole:
        return synced() ? m_lyrics.synced.at(row).timeMs : qint64(-1);
    }
    return {};
}

QHash<int, QByteArray> LyricsModel::roleNames() const
{
    return {{TextRole, "line"}, {TimeRole, "time"}};
}

void LyricsModel::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    Q_EMIT activeChanged();
    load();
}

void LyricsModel::setKeepLoaded(bool keep)
{
    if (m_keepLoaded == keep) {
        return;
    }
    m_keepLoaded = keep;
    load();
}

QString LyricsModel::text() const
{
    if (m_status != Ready) {
        return {};
    }
    if (!synced()) {
        return m_lyrics.plain;
    }
    QStringList lines;
    lines.reserve(m_lyrics.synced.size());
    for (const LyricLine &line : m_lyrics.synced) {
        const qint64 centis = line.timeMs / 10;
        lines.append(QStringLiteral("[%1:%2.%3] %4")
                         .arg(centis / 6000, 2, 10, QLatin1Char('0'))
                         .arg(centis / 100 % 60, 2, 10, QLatin1Char('0'))
                         .arg(centis % 100, 2, 10, QLatin1Char('0'))
                         .arg(line.text));
    }
    return lines.join(u'\n');
}

void LyricsModel::retry()
{
    m_videoId.clear();
    load();
}

void LyricsModel::load()
{
    const Track track = m_player->currentTrack();
    if (track.videoId == m_videoId) {
        return; // shown already, or on its way
    }
    if (track.videoId.isEmpty()) {
        show({}, Idle, {});
        return;
    }
    if (const auto found = m_found.constFind(track.videoId); found != m_found.cend()) {
        show(track.videoId, found->instrumental ? Instrumental : found->isEmpty() ? Unavailable : Ready, *found);
        return;
    }
    if (!(m_active || m_keepLoaded) || !m_provider) {
        // Not shown: fetch when it is. Clear what belongs to another song.
        show({}, Idle, {});
        return;
    }
    show(track.videoId, Loading, {});
    const quint64 request = ++m_request;
    const QString videoId = track.videoId;
    m_provider->lyrics(track).then(this, [this, request, videoId](const Result<Lyrics> &lyrics) {
        if (request != m_request) {
            return; // another song since
        }
        if (!lyrics) {
            show(videoId, Failed, {});
            return;
        }
        if (m_found.size() >= MaxRemembered) {
            m_found.clear();
        }
        m_found.insert(videoId, *lyrics);
        show(videoId, lyrics->instrumental ? Instrumental : lyrics->isEmpty() ? Unavailable : Ready, *lyrics);
    });
}

void LyricsModel::show(const QString &videoId, Status status, Lyrics lyrics)
{
    if (status != Loading) {
        ++m_request; // a reply still on its way is stale now
    }
    beginResetModel();
    m_videoId = videoId;
    m_lyrics = std::move(lyrics);
    m_plainLines = synced() ? QStringList() : m_lyrics.plain.split(u'\n');
    if (m_lyrics.isEmpty()) {
        m_plainLines.clear();
    }
    endResetModel();
    m_status = status;
    Q_EMIT statusChanged();
    m_currentLine = -2; // so that updateLine() announces it
    updateLine();
}

void LyricsModel::updateLine()
{
    const int line = synced() ? int(lineAt(m_lyrics.synced, m_player->position())) : -1;
    if (line != m_currentLine) {
        m_currentLine = line;
        Q_EMIT currentLineChanged();
    }
}
