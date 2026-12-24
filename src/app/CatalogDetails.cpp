#include "CatalogDetails.h"

#include <QVariantMap>

using namespace DarkMusic;
using namespace Qt::StringLiterals;

CatalogDetails::CatalogDetails(MusicProvider *provider, QString id, QObject *parent)
    : QObject(parent)
    , m_provider(provider)
    , m_id(std::move(id))
{
}

void CatalogDetails::reload()
{
    if (m_busy) {
        return;
    }
    m_busy = true;
    m_error.clear();
    Q_EMIT changed();
    load();
}

void CatalogDetails::finish(const QString &error)
{
    m_busy = false;
    m_error = error;
    Q_EMIT changed();
}

AlbumDetails::AlbumDetails(MusicProvider *provider, Library *library, const QString &id, QObject *parent)
    : CatalogDetails(provider, id, parent)
    , m_tracks(new TrackListModel(library, this))
{
    reload();
}

QString AlbumDetails::artists() const
{
    return m_album.artists.join(u", "_s);
}

void AlbumDetails::load()
{
    // `this` as context: a page closed meanwhile takes the answer with it.
    m_provider->album(m_id).then(this, [this](const Result<Album> &result) {
        if (result) {
            m_album = *result;
            m_tracks->setTracks(m_album.tracks);
        }
        finish(result ? QString() : result.error().message);
    });
}

ArtistDetails::ArtistDetails(MusicProvider *provider, Library *library, const QString &id, QObject *parent)
    : CatalogDetails(provider, id, parent)
    , m_topSongs(new TrackListModel(library, this))
{
    reload();
}

void ArtistDetails::load()
{
    m_provider->artist(m_id).then(this, [this](const Result<Artist> &result) {
        if (result) {
            m_artist = *result;
            m_topSongs->setTracks(m_artist.topSongs);
            for (const QVariant &shelf : std::as_const(m_shelves)) {
                shelf.toMap().value(u"items"_s).value<QObject *>()->deleteLater();
            }
            m_shelves.clear();
            for (const Shelf &shelf : std::as_const(m_artist.shelves)) {
                auto *items = new CatalogListModel(this);
                items->setItems(shelf.items);
                m_shelves.append(QVariantMap{{u"title"_s, shelf.title}, {u"items"_s, QVariant::fromValue(items)}});
            }
        }
        finish(result ? QString() : result.error().message);
    });
}

SongListDetails::SongListDetails(MusicProvider *provider, Library *library, const QString &id, QObject *parent)
    : CatalogDetails(provider, id, parent)
    , m_tracks(new TrackListModel(library, this))
{
    reload();
}

void SongListDetails::load()
{
    m_provider->playlistTracks(m_id).then(this, [this](const Result<TrackList> &result) {
        if (result) {
            m_tracks->setTracks(*result);
        }
        finish(result ? QString() : result.error().message);
    });
}
