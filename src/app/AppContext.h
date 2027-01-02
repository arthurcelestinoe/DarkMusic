// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "CatalogDetails.h"
#include "CatalogSearchModel.h"
#include "LyricsModel.h"
#include "PlaylistManager.h"
#include "SearchModel.h"
#include "BackupManager.h"
#include "HomeModel.h"
#include "Settings.h"
#include "TrackListModel.h"
#include "core/Library.h"
#include "core/PlayQueue.h"
#include "playback/Player.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QtQmlIntegration>

class QQmlEngine;
class QJSEngine;

// Lets QML see DarkMusic::Player (properties and the State enum) without
// making the playback library depend on QML.
struct PlayerForeign {
    Q_GADGET
    QML_FOREIGN(DarkMusic::Player)
    QML_NAMED_ELEMENT(Player)
    QML_UNCREATABLE("Provided by App.player")
};

//! The objects QML talks to. Built in main() (composition root) and handed to
//! QML as the `App` singleton, so QML never constructs services itself.
class AppContext : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON
    Q_PROPERTY(SearchModel *search READ search CONSTANT)
    Q_PROPERTY(CatalogSearchModel *albumSearch READ albumSearch CONSTANT)
    Q_PROPERTY(CatalogSearchModel *artistSearch READ artistSearch CONSTANT)
    Q_PROPERTY(CatalogSearchModel *playlistSearch READ playlistSearch CONSTANT)
    Q_PROPERTY(TrackListModel *history READ history CONSTANT)
    Q_PROPERTY(TrackListModel *mostPlayed READ mostPlayed CONSTANT)
    Q_PROPERTY(PlaylistManager *playlists READ playlists CONSTANT)
    Q_PROPERTY(DarkMusic::Player *player READ player CONSTANT)
    Q_PROPERTY(LyricsModel *lyrics READ lyrics CONSTANT)
    Q_PROPERTY(Settings *settings READ settings CONSTANT)
    Q_PROPERTY(BackupManager *backup READ backup CONSTANT)
    Q_PROPERTY(HomeModel *home READ home CONSTANT)
    //! For Kirigami.AboutPage: KAboutData::applicationData().
    Q_PROPERTY(QVariant aboutData READ aboutData CONSTANT)
    Q_PROPERTY(bool currentIsFavorite READ currentIsFavorite NOTIFY currentIsFavoriteChanged)
    //! trackLinks() of the track playing.
    Q_PROPERTY(QVariantList currentTrackLinks READ currentTrackLinks NOTIFY currentTrackLinksChanged)
    Q_PROPERTY(bool hasNext READ hasNext NOTIFY queueChanged)
    Q_PROPERTY(bool hasPrevious READ hasPrevious NOTIFY queueChanged)
    Q_PROPERTY(bool shuffled READ shuffled WRITE setShuffled NOTIFY queueChanged)
    //! Plays the current track over and over. next() and previous() still move.
    Q_PROPERTY(bool repeatTrack READ repeatTrack WRITE setRepeatTrack NOTIFY repeatTrackChanged)
    //! What is playing, in play order. play() on it moves within the queue.
    Q_PROPERTY(TrackListModel *queue READ queue CONSTANT)
    Q_PROPERTY(int queuePosition READ queuePosition NOTIFY queueChanged)

public:
    AppContext(DarkMusic::MusicProvider *provider,
               DarkMusic::Library *library,
               DarkMusic::Player *player,
               DarkMusic::LyricsProvider *lyrics = nullptr,
               DarkMusic::OfflineTracks *offline = nullptr,
               QObject *parent = nullptr);

    static void setInstance(AppContext *instance);
    //! Before QML is loaded.
    void setSettings(Settings *settings) { m_settings = settings; }
    Settings *settings() const { return m_settings; }
    void setBackup(BackupManager *backup) { m_backup = backup; }
    BackupManager *backup() const { return m_backup; }
    void setHome(HomeModel *home) { m_home = home; }
    HomeModel *home() const { return m_home; }
    static QVariant aboutData();
    static AppContext *create(QQmlEngine *, QJSEngine *);

    SearchModel *search() const { return m_search; }
    CatalogSearchModel *albumSearch() const { return m_albumSearch; }
    CatalogSearchModel *artistSearch() const { return m_artistSearch; }
    CatalogSearchModel *playlistSearch() const { return m_playlistSearch; }
    LyricsModel *lyrics() const { return m_lyrics; }
    TrackListModel *history() const { return m_history; }
    TrackListModel *mostPlayed() const { return m_mostPlayed; }
    PlaylistManager *playlists() const { return m_playlists; }
    DarkMusic::Player *player() const { return m_player; }
    bool currentIsFavorite() const;
    bool hasNext() const { return m_queue.hasNext(); }
    bool hasPrevious() const { return m_queue.hasPrevious(); }
    bool shuffled() const { return m_queue.isShuffled(); }
    void setShuffled(bool shuffled);
    bool repeatTrack() const { return m_repeatTrack; }
    void setRepeatTrack(bool repeat);
    TrackListModel *queue() const { return m_queueModel; }
    int queuePosition() const { return m_queue.position(); }

    //! `text`, shown as written by components whose textFormat is not ours
    //! to set (menus, notifications, page titles, placeholder messages).
    Q_INVOKABLE static QString plain(const QString &text);

    //! Plays `row`, then the rest of the list, shuffled if that is on.
    Q_INVOKABLE void play(TrackListModel *model, int row);
    //! Plays the whole list, from the top or shuffled.
    Q_INVOKABLE void playAll(TrackListModel *model, bool shuffle);
    //! Pauses or resumes; after the end or an error, plays the track again.
    Q_INVOKABLE void playPause();
    Q_INVOKABLE void next();
    //! Back to the start of the track, or to the previous one if near its start.
    Q_INVOKABLE void previous();

    //! A new album, artist or playlist page's contents, owned by the caller
    //! (QML): it goes away with the page.
    Q_INVOKABLE AlbumDetails *album(const QString &id);
    Q_INVOKABLE ArtistDetails *artist(const QString &id);
    Q_INVOKABLE CatalogPlaylistDetails *catalogPlaylist(const QString &id);

    //! Where a track leads: [{kind: "album"|"artist", itemId, title}], album
    //! first, for the artists and album the service links.
    Q_INVOKABLE QVariantList trackLinks(TrackListModel *model, int row) const;
    QVariantList currentTrackLinks() const;
    //! Songs saved by older versions have no links: asks the service for them,
    //! once a session, and saves them. trackLinksFound() tells when they come.
    Q_INVOKABLE void findTrackLinks(TrackListModel *model, int row);

    //! `cover` at about `size` pixels, to ask for no more than is shown.
    Q_INVOKABLE QUrl coverAtSize(const QUrl &cover, int size) const;

    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void toggleFavorite(TrackListModel *model, int row);
    Q_INVOKABLE void toggleCurrentFavorite();
    Q_INVOKABLE void choosePlaylistForCurrent();
    //! Puts back the last favourite removed, where it was.
    Q_INVOKABLE void undoRemoveFavorite();

Q_SIGNALS:
    void currentIsFavoriteChanged();
    void currentTrackLinksChanged();
    void queueChanged();
    //! From QML: leave the screen, but keep running.
    void backgroundRequested();
    void repeatTrackChanged();
    //! A favourite was removed by the user; undoRemoveFavorite() can restore it.
    void favoriteRemoved(const QString &title);
    //! Emitted from QML, by whatever offers to go to an album or artist: the
    //! window opens its page.
    void catalogRequested(const QString &kind, const QString &itemId, const QString &title);
    //! trackLinks() of the song `videoId` changed: findTrackLinks() found them.
    void trackLinksFound(const QString &videoId);

private:
    void setFavorite(const DarkMusic::Track &track, bool favorite);
    void startQueue(const DarkMusic::TrackList &tracks, int row, bool shuffle);
    void playCurrent(bool repeating = false);
    //! Goes on to the next track when the current one cannot be played.
    void skipUnplayable();
    void preloadUpcoming();
    QVariantList linksFor(const DarkMusic::Track &track) const;
    void findLinks(const DarkMusic::Track &track);

    DarkMusic::MusicProvider *m_provider;
    DarkMusic::Library *m_library;
    DarkMusic::Player *m_player;
    SearchModel *m_search;
    CatalogSearchModel *m_albumSearch;
    CatalogSearchModel *m_artistSearch;
    CatalogSearchModel *m_playlistSearch;
    TrackListModel *m_history;
    Settings *m_settings = nullptr;
    BackupManager *m_backup = nullptr;
    HomeModel *m_home = nullptr;
    TrackListModel *m_mostPlayed;
    PlaylistManager *m_playlists;
    LyricsModel *m_lyrics;
    DarkMusic::PlayQueue m_queue;
    TrackListModel *m_queueModel;
    bool m_repeatTrack = false;
    bool m_repeating = false; //!< playing again by itself, not by request
    static constexpr int MaxUnplayableInARow = 3;
    int m_unplayableInARow = 0; //!< tracks skipped since one was played or chosen
    struct Removed {
        DarkMusic::Track track;
        QDateTime addedAt;
        int position;
    };
    std::optional<Removed> m_lastRemovedFavorite;
    //! Links found by findLinks(), by video id; an empty list if there are none.
    QHash<QString, QVariantList> m_foundLinks;
    QSet<QString> m_findingLinks;
};
