#pragma once

#include "PlaylistListModel.h"
#include "TrackListModel.h"
#include "core/Library.h"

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

public:
    explicit PlaylistManager(DarkMusic::Library *library, QObject *parent = nullptr);

    PlaylistListModel *list() const { return m_list; }
    TrackListModel *openTracks() const { return m_openTracks; }
    QString openName() const { return m_openName; }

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

Q_SIGNALS:
    void openNameChanged();
    void choiceRequested();
    void trackAdded(const QString &title, const QString &playlist);
    void trackAlreadyThere(const QString &title, const QString &playlist);
    void trackRemoved(const QString &title, const QString &playlist);
    //! undoSort() can put the previous order back.
    void sorted(const QString &playlist);
    void failed();

private:
    void refreshOpen();

    DarkMusic::Library *m_library;
    PlaylistListModel *m_list;
    TrackListModel *m_openTracks;
    qint64 m_openId = 0;
    QString m_openName;
    DarkMusic::Track m_chosen;
    struct Removed {
        qint64 playlistId;
        DarkMusic::Track track;
        int position;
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
