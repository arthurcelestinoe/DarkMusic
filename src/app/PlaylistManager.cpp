// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PlaylistManager.h"

#include "core/PlaylistFile.h"

#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QUrl>
#include <QLoggingCategory>

#include <algorithm>
#include <utility>

using namespace DarkMusic;
using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcPlaylists, "darkmusic.playlists")

PlaylistManager::PlaylistManager(Library *library, OfflineTracks *offline, QObject *parent)
    : QObject(parent)
    , m_library(library)
    , m_offline(offline)
    , m_list(new PlaylistListModel(this))
    , m_openTracks(new TrackListModel(library, this))
{
    const auto refreshList = [this] {
        m_list->setPlaylists(m_library->playlists());
    };
    refreshList();
    connect(m_library, &Library::playlistsChanged, this, refreshList);
    // Covers the name, the tracks and deletion: playlistsChanged follows them all.
    connect(m_library, &Library::playlistsChanged, this, &PlaylistManager::refreshOpen);
    if (m_offline) {
        // Tracks added to an offline playlist (or removed) follow: every change
        // to playlists comes with playlistsChanged.
        connect(m_library, &Library::playlistsChanged, this, &PlaylistManager::updateOffline);
        connect(m_offline, &OfflineTracks::changed, this, &PlaylistManager::countDownloaded);
        updateOffline();
    }
}

void PlaylistManager::updateOffline()
{
    // Not knowing what is wanted is no reason to delete what is kept.
    if (const auto wanted = m_library->offlineTracks()) {
        m_offline->setWanted(*wanted);
    } else {
        qCWarning(lcPlaylists) << "cannot tell which tracks to keep offline:" << wanted.error().message;
    }
}

void PlaylistManager::setOpenOffline(bool offline)
{
    if (m_openId != 0 && m_offline && offline != m_openOffline) {
        m_library->setPlaylistOffline(m_openId, offline); // refreshOpen() follows
    }
}

void PlaylistManager::countDownloaded()
{
    int downloaded = 0;
    if (m_offline) {
        for (int row = 0; row < m_openTracks->rowCount(); ++row) {
            const Track *track = m_openTracks->trackAt(row);
            downloaded += track && m_offline->isAvailable(track->videoId) ? 1 : 0;
        }
    }
    if (downloaded != m_openDownloaded) {
        m_openDownloaded = downloaded;
        Q_EMIT openDownloadedChanged();
    }
    const bool outOfSpace = m_offline && m_offline->isOutOfSpace();
    if (outOfSpace != m_outOfSpace) {
        m_outOfSpace = outOfSpace;
        Q_EMIT offlineOutOfSpaceChanged();
    }
    const bool held = m_offline && m_offline->isHeld();
    if (held != m_held) {
        m_held = held;
        Q_EMIT offlineHeldChanged();
    }
}

void PlaylistManager::open(qint64 id)
{
    const bool wasFavorites = openIsFavorites();
    m_openId = id;
    refreshOpen();
    if (openIsFavorites() != wasFavorites) {
        Q_EMIT openNameChanged(); // which openIsFavorites follows, whatever the name
    }
}

void PlaylistManager::refreshOpen()
{
    const auto playlist = m_library->playlist(m_openId);
    if (!playlist) {
        // Deleted. The name stays, for the page that is still sliding away.
        m_openId = 0;
        m_openTracks->setTracks({});
        return;
    }
    m_openTracks->setTracks(m_library->playlistTracks(m_openId));
    if (m_openName != playlist->name) {
        m_openName = playlist->name;
        Q_EMIT openNameChanged();
    }
    if (m_openOffline != playlist->offline) {
        m_openOffline = playlist->offline;
        Q_EMIT openOfflineChanged();
    }
    countDownloaded();
}

bool PlaylistManager::create(const QString &name)
{
    return m_library->createPlaylist(name).has_value();
}

bool PlaylistManager::renameOpen(const QString &name)
{
    const auto playlist = m_library->playlist(m_openId);
    return playlist && m_library->updatePlaylist(m_openId, name, playlist->description);
}

bool PlaylistManager::deleteOpen()
{
    return m_library->deletePlaylist(m_openId);
}

void PlaylistManager::choosePlaylistFor(TrackListModel *model, int row)
{
    if (const Track *track = model ? model->trackAt(row) : nullptr) {
        choosePlaylistFor(*track);
    }
}

void PlaylistManager::choosePlaylistFor(const Track &track)
{
    if (track.videoId.isEmpty()) {
        return;
    }
    m_chosen = track;
    Q_EMIT choiceRequested();
}

void PlaylistManager::addChosenTo(qint64 id)
{
    const auto playlist = m_library->playlist(id);
    if (!playlist || m_chosen.videoId.isEmpty()) {
        Q_EMIT failed();
        return;
    }
    if (std::ranges::contains(m_library->playlistTracks(id), m_chosen.videoId, &Track::videoId)) {
        Q_EMIT trackAlreadyThere(m_chosen.title, playlist->name);
    } else if (m_library->addToPlaylist(id, {m_chosen})) {
        Q_EMIT trackAdded(m_chosen.title, playlist->name);
    } else {
        Q_EMIT failed();
    }
}

bool PlaylistManager::createWithChosen(const QString &name)
{
    const auto id = m_library->createPlaylist(name);
    if (id) {
        addChosenTo(*id);
    }
    return id.has_value();
}

void PlaylistManager::removeTrack(int row)
{
    const Track *found = m_openTracks->trackAt(row);
    if (!found) {
        return;
    }
    // Copy: removing refreshes the model that owns it.
    const Track track = *found;
    const QDateTime addedAt = openIsFavorites() ? m_library->favoriteAddedAt(track.videoId) : QDateTime();
    if (!m_library->removeFromPlaylist(m_openId, row)) {
        Q_EMIT failed();
        return;
    }
    m_lastRemoved = Removed{m_openId, track, row, addedAt};
    Q_EMIT trackRemoved(track.title, m_openName);
}

void PlaylistManager::moveTrack(int from, int to)
{
    if (!m_openTracks->moveTrack(from, to)) {
        return;
    }
    // A drag moves one track step by step: each step starts where the last ended.
    if (m_moveFrom < 0) {
        m_moveFrom = from;
    }
    m_moveTo = to;
}

void PlaylistManager::finishMove()
{
    const int from = std::exchange(m_moveFrom, -1);
    const int to = std::exchange(m_moveTo, -1);
    if (from < 0 || from == to) {
        return;
    }
    if (!m_library->movePlaylistTrack(m_openId, from, to)) {
        Q_EMIT failed();
        refreshOpen(); // back to the order saved
    }
}

void PlaylistManager::sortOpen(const QString &by, bool descending)
{
    static const QHash<QString, PlaylistOrder> orders{
        {u"title"_s, PlaylistOrder::Title},
        {u"duration"_s, PlaylistOrder::Duration},
        {u"added"_s, PlaylistOrder::Added},
    };
    const auto order = orders.constFind(by);
    if (order == orders.cend() || m_openId == 0) {
        return;
    }
    const QList<qint64> before = m_library->playlistOrder(m_openId);
    if (!m_library->sortPlaylist(m_openId, *order, descending ? Qt::DescendingOrder : Qt::AscendingOrder)) {
        Q_EMIT failed();
        return;
    }
    if (m_library->playlistOrder(m_openId) == before) {
        return; // already in that order: nothing to undo
    }
    m_lastUnsorted = Unsorted{m_openId, before};
    Q_EMIT sorted(m_openName);
}

void PlaylistManager::undoSort()
{
    if (!m_lastUnsorted) {
        return;
    }
    const Unsorted unsorted = *std::exchange(m_lastUnsorted, std::nullopt);
    if (!m_library->setPlaylistOrder(unsorted.playlistId, unsorted.order)) {
        Q_EMIT failed(); // changed meanwhile
    }
}

void PlaylistManager::undoRemoveTrack()
{
    if (!m_lastRemoved) {
        return;
    }
    const Removed removed = *std::exchange(m_lastRemoved, std::nullopt);
    if (removed.playlistId == m_library->favoritesPlaylistId()) {
        m_library->setFavorite(removed.track, true, removed.addedAt, removed.position);
        return;
    }
    if (!m_library->addToPlaylist(removed.playlistId, {removed.track})) {
        Q_EMIT failed(); // e.g. the playlist was deleted meanwhile
        return;
    }
    const int last = int(m_library->playlistTracks(removed.playlistId).size()) - 1;
    m_library->movePlaylistTrack(removed.playlistId, last, std::min(removed.position, last));
}

namespace
{
//! What QFile opens: a path, or on Android the content:// URL the system's
//! file picker gives.
QString fileOf(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}
}

QString PlaylistManager::exportFileName() const
{
    // Safe on every file system: no separators nor characters Windows or
    // Android refuse.
    QString name = m_openName;
    for (QChar &c : name) {
        if (c.category() == QChar::Other_Control || u"/\\:*?\"<>|"_s.contains(c)) {
            c = u'_';
        }
    }
    name = name.trimmed().left(100);
    return (name.isEmpty() || name.startsWith(u'.') ? u"playlist"_s : name) + u".json"_s;
}

void PlaylistManager::exportOpen(const QUrl &file)
{
    const auto playlist = m_library->playlist(m_openId);
    if (!playlist || file.isEmpty()) {
        Q_EMIT exportFailed();
        return;
    }
    const QByteArray data = PlaylistFile::write({playlist->name, playlist->description, m_library->playlistEntries(m_openId)});
    const QString path = fileOf(file);
    bool ok = false;
    if (file.isLocalFile()) {
        // All or nothing: an existing file is replaced only once the new one is complete.
        QSaveFile out(path);
        ok = out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit();
    } else {
        // The document the picker made for it, new and empty: QSaveFile cannot
        // rename over a content:// URL.
        QFile out(path);
        ok = out.open(QIODevice::WriteOnly | QIODevice::Truncate) && out.write(data) == data.size();
        out.close();
    }
    if (!ok) {
        qCWarning(lcPlaylists) << "cannot write" << file;
        Q_EMIT exportFailed();
        return;
    }
    Q_EMIT exported(m_openName);
}

void PlaylistManager::importFile(const QUrl &file, const QString &fallbackName)
{
    QFile in(fileOf(file));
    if (!in.open(QIODevice::ReadOnly)) {
        qCWarning(lcPlaylists) << "cannot read" << file;
        Q_EMIT importFailed(false);
        return;
    }
    // A bit more than allowed, for read() to tell it is too large.
    const auto read = PlaylistFile::read(in.read(PlaylistFile::MaxBytes + 1));
    if (!read) {
        qCWarning(lcPlaylists) << "cannot import" << file << read.error().message;
        Q_EMIT importFailed(read.error().kind == Error::Kind::Unsupported);
        return;
    }
    PlaylistData playlist = read->playlist;
    if (playlist.name.isEmpty()) {
        playlist.name = fallbackName;
    }
    const auto id = m_library->createPlaylist(playlist);
    if (!id) {
        Q_EMIT importFailed(false);
        return;
    }
    Q_EMIT imported(*id, playlist.name, read->skipped);
}
