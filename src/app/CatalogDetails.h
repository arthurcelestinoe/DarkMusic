// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "CatalogListModel.h"
#include "TrackListModel.h"
#include "core/MusicProvider.h"

#include <QObject>
#include <QtQmlIntegration>

#include <optional>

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
    //! For App.catalogPlaylist(): all the artist's songs. Empty if there is no such list.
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

//! A playlist of the service, such as one found by search, or all of an
//! artist's songs.
class CatalogPlaylistDetails : public CatalogDetails
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by App.catalogPlaylist()")
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString author READ author NOTIFY changed)
    Q_PROPERTY(QString description READ description NOTIFY changed)
    //! E.g. "25 songs · 1 hour, 49 minutes".
    Q_PROPERTY(QString info READ info NOTIFY changed)
    Q_PROPERTY(QUrl thumbnail READ thumbnail NOTIFY changed)
    Q_PROPERTY(TrackListModel *tracks READ tracks CONSTANT)
    //! The library's copy, for App.playlists.open(); 0 if not saved.
    Q_PROPERTY(qint64 savedId READ savedId NOTIFY savedIdChanged)
    //! False for a playlist longer than what was loaded: it cannot be saved.
    Q_PROPERTY(bool complete READ complete NOTIFY changed)
    //! The last saveToLibrary() changed the copy's tracks: undoUpdate() puts
    //! them back.
    Q_PROPERTY(bool undoable READ undoable NOTIFY undoableChanged)

public:
    CatalogPlaylistDetails(DarkMusic::MusicProvider *provider, DarkMusic::Library *library, const QString &id, QObject *parent = nullptr);

    QString title() const { return m_playlist.title; }
    QString author() const { return m_playlist.author; }
    QString description() const { return m_playlist.description; }
    QString info() const { return m_playlist.info; }
    QUrl thumbnail() const { return m_playlist.thumbnail; }
    TrackListModel *tracks() const { return m_tracks; }
    qint64 savedId() const;
    bool complete() const { return m_playlist.complete; }
    bool undoable() const { return m_undo.has_value(); }

    //! Copies the playlist into the library, or brings the copy's tracks up to
    //! date. Returns the library's id, 0 on failure. Refuses an empty or
    //! incomplete playlist, which would lose tracks of the copy.
    Q_INVOKABLE qint64 saveToLibrary();
    //! The copy's tracks as before the last saveToLibrary(), the user's own
    //! changes to them included.
    Q_INVOKABLE bool undoUpdate();

Q_SIGNALS:
    void savedIdChanged();
    void undoableChanged();

private:
    void load() override;

    DarkMusic::Library *m_library;
    DarkMusic::CatalogPlaylist m_playlist;
    TrackListModel *m_tracks;
    std::optional<DarkMusic::TrackList> m_undo;
};
