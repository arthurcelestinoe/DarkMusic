#include "PlaylistManager.h"

#include <algorithm>
#include <utility>

using namespace DarkMusic;

PlaylistManager::PlaylistManager(Library *library, QObject *parent)
    : QObject(parent)
    , m_library(library)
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
}

void PlaylistManager::open(qint64 id)
{
    m_openId = id;
    refreshOpen();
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
    if (!m_library->removeFromPlaylist(m_openId, row)) {
        Q_EMIT failed();
        return;
    }
    m_lastRemoved = Removed{m_openId, track, row};
    Q_EMIT trackRemoved(track.title, m_openName);
}

void PlaylistManager::undoRemoveTrack()
{
    if (!m_lastRemoved) {
        return;
    }
    const Removed removed = *std::exchange(m_lastRemoved, std::nullopt);
    if (!m_library->addToPlaylist(removed.playlistId, {removed.track})) {
        Q_EMIT failed(); // e.g. the playlist was deleted meanwhile
        return;
    }
    const int last = int(m_library->playlistTracks(removed.playlistId).size()) - 1;
    m_library->movePlaylistTrack(removed.playlistId, last, std::min(removed.position, last));
}
