#include "AppContext.h"

#include <QQmlEngine>
#include <QVariantMap>

#include <utility>

using namespace DarkMusic;
using namespace Qt::StringLiterals;

static AppContext *s_instance = nullptr;

AppContext::AppContext(MusicProvider *provider, Library *library, Player *player, QObject *parent)
    : QObject(parent)
    , m_provider(provider)
    , m_library(library)
    , m_player(player)
    , m_search(new SearchModel(provider, library, this))
    , m_albumSearch(new CatalogSearchModel(provider, CatalogItem::Kind::Album, this))
    , m_artistSearch(new CatalogSearchModel(provider, CatalogItem::Kind::Artist, this))
    , m_favorites(new TrackListModel(library, this))
    , m_history(new TrackListModel(library, this))
    , m_mostPlayed(new TrackListModel(library, this))
    , m_playlists(new PlaylistManager(library, this))
    , m_queueModel(new TrackListModel(library, this))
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
    connect(m_player, &Player::trackChanged, this, &AppContext::currentTrackLinksChanged);
    connect(m_player, &Player::trackStarted, this, [this](const Track &track) {
        // One song on repeat all day would otherwise lead "most played".
        if (!m_repeating) {
            m_library->recordPlay(track);
        }
    });
    connect(m_player, &Player::nearEnd, this, &AppContext::preloadUpcoming);
    connect(m_player, &Player::finished, this, [this] {
        if (m_repeatTrack || m_queue.next()) {
            playCurrent(m_repeatTrack);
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
    m_queueModel->setTracks(m_queue.inPlayOrder());
    playCurrent();
}

void AppContext::playCurrent(bool repeating)
{
    m_repeating = repeating;
    if (const Track *track = m_queue.current()) {
        m_player->play(*track);
    }
    Q_EMIT queueChanged();
}

void AppContext::play(TrackListModel *model, int row)
{
    if (!model || !model->trackAt(row)) {
        return;
    }
    if (model == m_queueModel) {
        m_queue.jumpTo(row);
        playCurrent();
        return;
    }
    startQueue(model->tracks(), row, m_queue.isShuffled());
}

void AppContext::playAll(TrackListModel *model, bool shuffle)
{
    if (model) {
        startQueue(model->tracks(), shuffle ? -1 : 0, shuffle);
    }
}

void AppContext::preloadUpcoming()
{
    if (const Track *track = m_repeatTrack ? m_queue.current() : m_queue.upcoming()) {
        m_player->preload(*track);
    }
}

void AppContext::setShuffled(bool shuffled)
{
    if (shuffled == m_queue.isShuffled()) {
        return;
    }
    m_queue.setShuffled(shuffled);
    m_queueModel->setTracks(m_queue.inPlayOrder());
    Q_EMIT queueChanged();
    // Another track comes next now, and nearEnd() has already been.
    if (m_player->isNearEnd()) {
        preloadUpcoming();
    }
}

void AppContext::setRepeatTrack(bool repeat)
{
    if (repeat == m_repeatTrack) {
        return;
    }
    m_repeatTrack = repeat;
    Q_EMIT repeatTrackChanged();
    if (m_player->isNearEnd()) {
        preloadUpcoming();
    }
}

AlbumDetails *AppContext::album(const QString &id)
{
    auto *details = new AlbumDetails(m_provider, m_library, id);
    QQmlEngine::setObjectOwnership(details, QQmlEngine::JavaScriptOwnership);
    return details;
}

ArtistDetails *AppContext::artist(const QString &id)
{
    auto *details = new ArtistDetails(m_provider, m_library, id);
    QQmlEngine::setObjectOwnership(details, QQmlEngine::JavaScriptOwnership);
    return details;
}

SongListDetails *AppContext::songs(const QString &id)
{
    auto *details = new SongListDetails(m_provider, m_library, id);
    QQmlEngine::setObjectOwnership(details, QQmlEngine::JavaScriptOwnership);
    return details;
}

namespace
{
QVariantList linksOf(const Track &track)
{
    QVariantList links;
    if (!track.albumId.isEmpty()) {
        links.append(QVariantMap{{u"kind"_s, u"album"_s}, {u"itemId"_s, track.albumId}, {u"title"_s, track.album}});
    }
    for (qsizetype i = 0; i < track.artists.size() && i < track.artistIds.size(); ++i) {
        if (!track.artistIds.at(i).isEmpty()) {
            links.append(QVariantMap{{u"kind"_s, u"artist"_s}, {u"itemId"_s, track.artistIds.at(i)}, {u"title"_s, track.artists.at(i)}});
        }
    }
    return links;
}
}

QVariantList AppContext::trackLinks(TrackListModel *model, int row) const
{
    const Track *track = model ? model->trackAt(row) : nullptr;
    return track ? linksOf(*track) : QVariantList();
}

QVariantList AppContext::currentTrackLinks() const
{
    return linksOf(m_player->currentTrack());
}

QUrl AppContext::coverAtSize(const QUrl &cover, int size) const
{
    return m_provider->coverAtSize(cover, size);
}

void AppContext::playPause()
{
    if (m_player->state() == Player::State::Idle || m_player->state() == Player::State::Error) {
        playCurrent();
    } else {
        m_player->togglePause();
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
