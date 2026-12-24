#pragma once

#include "CatalogListModel.h"
#include "TrackListModel.h"
#include "core/MusicProvider.h"

#include <QObject>
#include <QtQmlIntegration>

//! What an album or artist page shows, fetched when made. Each page has its own
//! (App.album(), App.artist()), so pages can be stacked: album, its artist,
//! another album...
class CatalogDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by App.album() or App.artist()")
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString errorString READ errorString NOTIFY changed)

public:
    bool busy() const { return m_busy; }
    QString errorString() const { return m_error; }

    //! After an error: try again.
    Q_INVOKABLE void reload();

Q_SIGNALS:
    void changed();

protected:
    CatalogDetails(DarkMusic::MusicProvider *provider, QString id, QObject *parent);
    //! Starts the request; calls finish() when done.
    virtual void load() = 0;
    void finish(const QString &error);

    DarkMusic::MusicProvider *m_provider;
    QString m_id;

private:
    bool m_busy = false;
    QString m_error;
};

class AlbumDetails : public CatalogDetails
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by App.album()")
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artists READ artists NOTIFY changed)
    //! Empty if the service links no artist.
    Q_PROPERTY(QString artistId READ artistId NOTIFY changed)
    //! "Album", "Single", "EP"...
    Q_PROPERTY(QString type READ type NOTIFY changed)
    Q_PROPERTY(QString year READ year NOTIFY changed)
    Q_PROPERTY(QUrl thumbnail READ thumbnail NOTIFY changed)
    Q_PROPERTY(TrackListModel *tracks READ tracks CONSTANT)

public:
    AlbumDetails(DarkMusic::MusicProvider *provider, DarkMusic::Library *library, const QString &id, QObject *parent = nullptr);

    QString title() const { return m_album.title; }
    QString artists() const;
    QString artistId() const { return m_album.artistId; }
    QString type() const { return m_album.type; }
    QString year() const { return m_album.year; }
    QUrl thumbnail() const { return m_album.thumbnail; }
    TrackListModel *tracks() const { return m_tracks; }

private:
    void load() override;

    DarkMusic::Album m_album;
    TrackListModel *m_tracks;
};

class ArtistDetails : public CatalogDetails
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by App.artist()")
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString description READ description NOTIFY changed)
    Q_PROPERTY(QUrl thumbnail READ thumbnail NOTIFY changed)
    Q_PROPERTY(TrackListModel *topSongs READ topSongs CONSTANT)
    //! For App.songs(): all the artist's songs. Empty if there is no such list.
    Q_PROPERTY(QString songsId READ songsId NOTIFY changed)
    //! [{title, items: CatalogListModel}]: albums, singles, related artists.
    Q_PROPERTY(QVariantList shelves READ shelves NOTIFY changed)

public:
    ArtistDetails(DarkMusic::MusicProvider *provider, DarkMusic::Library *library, const QString &id, QObject *parent = nullptr);

    QString name() const { return m_artist.name; }
    QString description() const { return m_artist.description; }
    QUrl thumbnail() const { return m_artist.thumbnail; }
    TrackListModel *topSongs() const { return m_topSongs; }
    QString songsId() const { return m_artist.songsId; }
    QVariantList shelves() const { return m_shelves; }

private:
    void load() override;

    DarkMusic::Artist m_artist;
    TrackListModel *m_topSongs;
    QVariantList m_shelves;
};

//! A long list of tracks from the service, such as all of an artist's songs.
class SongListDetails : public CatalogDetails
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by App.songs()")
    Q_PROPERTY(TrackListModel *tracks READ tracks CONSTANT)

public:
    SongListDetails(DarkMusic::MusicProvider *provider, DarkMusic::Library *library, const QString &id, QObject *parent = nullptr);

    TrackListModel *tracks() const { return m_tracks; }

private:
    void load() override;

    TrackListModel *m_tracks;
};
