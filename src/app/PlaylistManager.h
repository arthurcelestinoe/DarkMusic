// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "PlaylistListModel.h"
#include "TrackListModel.h"
#include "core/Library.h"
#include "core/OfflineTracks.h"

#include <QObject>
#include <QtQmlIntegration>

#include <optional>

//! What the UI does with playlists: the list of them, the one that is open, and
//! the track waiting for the user to pick a playlist for it.
class PlaylistManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.playlists")
    Q_PROPERTY(PlaylistListModel *list READ list CONSTANT)
    Q_PROPERTY(TrackListModel *openTracks READ openTracks CONSTANT)
    Q_PROPERTY(QString openName READ openName NOTIFY openNameChanged)
    //! The open playlist is the favourites: it cannot be renamed or deleted.
    Q_PROPERTY(bool openIsFavorites READ openIsFavorites NOTIFY openNameChanged)
    Q_PROPERTY(qint64 favoritesId READ favoritesId CONSTANT)
    //! The open playlist's audio is kept on the device.
    Q_PROPERTY(bool openOffline READ openOffline WRITE setOpenOffline NOTIFY openOfflineChanged)
    //! How many of its tracks are on the device already.
    Q_PROPERTY(int openDownloaded READ openDownloaded NOTIFY openDownloadedChanged)
    //! Playlists can be kept offline at all.
    Q_PROPERTY(bool offlineSupported READ offlineSupported CONSTANT)
    //! Downloads for offline wait for room on the device.
    Q_PROPERTY(bool offlineOutOfSpace READ offlineOutOfSpace NOTIFY offlineOutOfSpaceChanged)
    //! Downloads wait for Wi-Fi (a network that is not metered).
    Q_PROPERTY(bool offlineHeld READ offlineHeld NOTIFY offlineHeldChanged)

public:
    //! `offline` (optional) keeps the audio of offline playlists: what they
    //! hold is handed to it whenever they change.
    explicit PlaylistManager(DarkMusic::Library *library, DarkMusic::OfflineTracks *offline = nullptr, QObject *parent = nullptr);

    PlaylistListModel *list() const { return m_list; }
    TrackListModel *openTracks() const { return m_openTracks; }
    QString openName() const { return m_openName; }
    bool openIsFavorites() const { return m_openId != 0 && m_openId == favoritesId(); }
    qint64 favoritesId() const { return m_library->favoritesPlaylistId(); }
    bool openOffline() const { return m_openOffline; }
    void setOpenOffline(bool offline);
    int openDownloaded() const { return m_openDownloaded; }
    bool offlineSupported() const { return m_offline; }
    bool offlineOutOfSpace() const { return m_outOfSpace; }
    bool offlineHeld() const { return m_held; }

    Q_INVOKABLE void open(qint64 id);
    Q_INVOKABLE bool create(const QString &name);
    Q_INVOKABLE bool renameOpen(const QString &name);
    Q_INVOKABLE bool deleteOpen();

    //! Remembers a track and asks for a playlist (choiceRequested). The track is
    //! copied, because its row may move while the user is choosing.
    Q_INVOKABLE void choosePlaylistFor(TrackListModel *model, int row);
    void choosePlaylistFor(const DarkMusic::Track &track);
    //! Adds the remembered track, unless the playlist already has it.
    Q_INVOKABLE void addChosenTo(qint64 id);
    Q_INVOKABLE bool createWithChosen(const QString &name);

    //! Removes a track from the open playlist.
    Q_INVOKABLE void removeTrack(int row);
    //! Puts back the last track removed, where it was.
    Q_INVOKABLE void undoRemoveTrack();

    //! Moves a track of the open playlist while the user drags it: shown at
    //! once, saved by finishMove() when they let go.
    Q_INVOKABLE void moveTrack(int from, int to);
    Q_INVOKABLE void finishMove();
    //! Sorts the open playlist for good: by "title", "duration" or "added".
    Q_INVOKABLE void sortOpen(const QString &by, bool descending);
    //! Puts back the order the last sort replaced.
    Q_INVOKABLE void undoSort();

    //! A name for the file of the open playlist: its own, made safe.
    Q_INVOKABLE QString exportFileName() const;
    //! Writes the open playlist to a file (a local path, or a content:// URL
    //! on Android): exported() or exportFailed().
    Q_INVOKABLE void exportOpen(const QUrl &file);
    //! Reads a playlist file into a new playlist, named `fallbackName` if the
    //! file gives no name: imported() or importFailed().
    Q_INVOKABLE void importFile(const QUrl &file, const QString &fallbackName);

Q_SIGNALS:
    void openNameChanged();
    void openOfflineChanged();
    void openDownloadedChanged();
    void offlineOutOfSpaceChanged();
    void offlineHeldChanged();
    void choiceRequested();
    void trackAdded(const QString &title, const QString &playlist);
    void trackAlreadyThere(const QString &title, const QString &playlist);
    void trackRemoved(const QString &title, const QString &playlist);
    //! undoSort() can put the previous order back.
    void sorted(const QString &playlist);
    void failed();
    void exported(const QString &playlist);
    void exportFailed();
    //! `skipped` tracks of the file could not be read.
    void imported(qint64 id, const QString &playlist, int skipped);
    //! `newer`: made by a newer DarkMusic, rather than not a playlist at all.
    void importFailed(bool newer);

private:
    void refreshOpen();
    void updateOffline();
    void countDownloaded();

    DarkMusic::Library *m_library;
    DarkMusic::OfflineTracks *m_offline;
    bool m_openOffline = false;
    int m_openDownloaded = 0;
    bool m_outOfSpace = false;
    bool m_held = false;
    PlaylistListModel *m_list;
    TrackListModel *m_openTracks;
    qint64 m_openId = 0;
    QString m_openName;
    DarkMusic::Track m_chosen;
    struct Removed {
        qint64 playlistId;
        DarkMusic::Track track;
        int position;
        //! For the favourites, which are put back with it.
        QDateTime addedAt;
    };
    std::optional<Removed> m_lastRemoved;
    //! The drag in progress: where the track was and where it is now.
    int m_moveFrom = -1;
    int m_moveTo = -1;
    struct Unsorted {
        qint64 playlistId;
        QList<qint64> order;
    };
    std::optional<Unsorted> m_lastUnsorted;
};
