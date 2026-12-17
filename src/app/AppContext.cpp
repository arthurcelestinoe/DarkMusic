#include "AppContext.h"

#include <QQmlEngine>

#include <utility>

using namespace DarkMusic;

static AppContext *s_instance = nullptr;

AppContext::AppContext(MusicProvider *provider, Library *library, Player *player, QObject *parent)
    : QObject(parent)
    , m_library(library)
    , m_player(player)
    , m_search(new SearchModel(provider, library, this))
    , m_favorites(new TrackListModel(library, this))
    , m_history(new TrackListModel(library, this))
    , m_mostPlayed(new TrackListModel(library, this))
    , m_playlists(new PlaylistManager(library, this))
{
    const auto refreshFavorites = [this] {
        m_favorites->setTracks(m_library->favorites());
    };
    const auto refreshHistory = [this] {
        m_history->setTracks(m_library->recentlyPlayed());
        m_mostPlayed->setTracks(m_library->mostPlayed());
    };
    refreshFavorites();
    refreshHistory();

    connect(m_library, &Library::favoritesChanged, this, refreshFavorites);
    connect(m_library, &Library::favoritesChanged, this, &AppContext::currentIsFavoriteChanged);
    connect(m_library, &Library::historyChanged, this, refreshHistory);
    connect(m_player, &Player::trackChanged, this, &AppContext::currentIsFavoriteChanged);
    connect(m_player, &Player::trackStarted, m_library, &Library::recordPlay);
    connect(m_player, &Player::nearEnd, this, [this] {
        if (const Track *next = m_queue.upcoming()) {
            m_player->preload(*next);
        }
    });
    connect(m_player, &Player::finished, this, [this] {
        if (m_queue.next()) {
            playCurrent();
        }
    });
}

void AppContext::setInstance(AppContext *instance)
{
    s_instance = instance;
}

AppContext *AppContext::create(QQmlEngine *, QJSEngine *)
{
    Q_ASSERT_X(s_instance, "AppContext::create", "setInstance() must be called before loading QML");
    QQmlEngine::setObjectOwnership(s_instance, QQmlEngine::CppOwnership);
    return s_instance;
}

bool AppContext::currentIsFavorite() const
{
    return m_library->isFavorite(m_player->currentTrack().videoId);
}

void AppContext::startQueue(const TrackList &tracks, int row, bool shuffle)
{
    if (tracks.isEmpty()) {
        return;
    }
    m_queue.start(tracks, row, shuffle);
    playCurrent();
}

void AppContext::playCurrent()
{
    if (const Track *track = m_queue.current()) {
        m_player->play(*track);
    }
    Q_EMIT queueChanged();
}

void AppContext::play(TrackListModel *model, int row)
{
    if (model && model->trackAt(row)) {
        startQueue(model->tracks(), row, false);
    }
}

void AppContext::playAll(TrackListModel *model, bool shuffle)
{
    if (model) {
        startQueue(model->tracks(), shuffle ? -1 : 0, shuffle);
    }
}

void AppContext::next()
{
    if (m_queue.next()) {
        playCurrent();
    }
}

void AppContext::previous()
{
    constexpr qint64 RestartAfterMs = 3000;
    if (m_player->position() > RestartAfterMs || !m_queue.previous()) {
        m_player->seek(0);
        return;
    }
    playCurrent();
}

void AppContext::setFavorite(const Track &track, bool favorite)
{
    if (track.videoId.isEmpty()) {
        return;
    }
    if (!favorite) {
        m_lastRemovedFavorite = Removed{track, m_library->favoriteAddedAt(track.videoId)};
    }
    m_library->setFavorite(track, favorite);
    if (!favorite) {
        Q_EMIT favoriteRemoved(track.title);
    }
}

void AppContext::toggleFavorite(TrackListModel *model, int row)
{
    if (const Track *track = model ? model->trackAt(row) : nullptr) {
        // Copy: toggling refreshes the favourites model, which may own `track`.
        const Track copy = *track;
        setFavorite(copy, !m_library->isFavorite(copy.videoId));
    }
}

void AppContext::toggleCurrentFavorite()
{
    const Track track = m_player->currentTrack();
    setFavorite(track, !m_library->isFavorite(track.videoId));
}

void AppContext::choosePlaylistForCurrent()
{
    m_playlists->choosePlaylistFor(m_player->currentTrack());
}

void AppContext::undoRemoveFavorite()
{
    if (m_lastRemovedFavorite) {
        const Removed removed = *std::exchange(m_lastRemovedFavorite, std::nullopt);
        m_library->setFavorite(removed.track, true, removed.addedAt);
    }
}
