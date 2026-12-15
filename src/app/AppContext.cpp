#include "AppContext.h"

#include <QQmlEngine>

using namespace DarkMusic;

static AppContext *s_instance = nullptr;

AppContext::AppContext(MusicProvider *provider, Library *library, Player *player, QObject *parent)
    : QObject(parent)
    , m_library(library)
    , m_player(player)
    , m_search(new SearchModel(provider, library, this))
    , m_favorites(new TrackListModel(library, this))
    , m_history(new TrackListModel(library, this))
{
    const auto refreshFavorites = [this] {
        m_favorites->setTracks(m_library->favorites());
    };
    const auto refreshHistory = [this] {
        m_history->setTracks(m_library->recentlyPlayed());
    };
    refreshFavorites();
    refreshHistory();

    connect(m_library, &Library::favoritesChanged, this, refreshFavorites);
    connect(m_library, &Library::favoritesChanged, this, &AppContext::currentIsFavoriteChanged);
    connect(m_library, &Library::historyChanged, this, refreshHistory);
    connect(m_player, &Player::trackChanged, this, &AppContext::currentIsFavoriteChanged);
    connect(m_player, &Player::trackStarted, m_library, &Library::recordPlay);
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

void AppContext::play(TrackListModel *model, int row)
{
    if (const Track *track = model ? model->trackAt(row) : nullptr) {
        m_player->play(*track);
    }
}

void AppContext::toggleFavorite(TrackListModel *model, int row)
{
    if (const Track *track = model ? model->trackAt(row) : nullptr) {
        // Copy: toggling refreshes the favourites model, which may own `track`.
        const Track copy = *track;
        m_library->setFavorite(copy, !m_library->isFavorite(copy.videoId));
    }
}

void AppContext::toggleCurrentFavorite()
{
    const Track &track = m_player->currentTrack();
    m_library->setFavorite(track, !m_library->isFavorite(track.videoId));
}
