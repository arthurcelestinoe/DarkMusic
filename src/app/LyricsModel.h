// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Lyrics.h"
#include "playback/Player.h"

#include <QAbstractListModel>
#include <QHash>
#include <QtQmlIntegration>

//! The lyrics of the song playing, line by line, and the line being sung.
//! Fetched only while `active` (shown): each song costs a few requests.
class LyricsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.lyrics")
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    //! Lines have times: they follow the song.
    Q_PROPERTY(bool synced READ synced NOTIFY statusChanged)
    Q_PROPERTY(QString source READ source NOTIFY statusChanged)
    //! The row being sung; -1 before the first, or if not synced.
    Q_PROPERTY(int currentLine READ currentLine NOTIFY currentLineChanged)

public:
    enum Status {
        Idle, //!< nothing playing, or not asked for yet
        Loading,
        Ready,
        Instrumental,
        Unavailable, //!< the song has none we know of
        Failed, //!< could not ask (offline...): retry() may help
    };
    Q_ENUM(Status)

    enum Role {
        TextRole = Qt::UserRole + 1,
        TimeRole, //!< milliseconds; -1 for plain lyrics
    };

    LyricsModel(DarkMusic::LyricsProvider *provider, DarkMusic::Player *player, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool active() const { return m_active; }
    void setActive(bool active);
    Status status() const { return m_status; }
    bool synced() const { return !m_lyrics.synced.isEmpty(); }
    QString source() const { return m_lyrics.source; }
    int currentLine() const { return m_currentLine; }

    Q_INVOKABLE void retry();

    //! Fetches for every song, shown or not: for the system's media controls,
    //! which show them too.
    void setKeepLoaded(bool keep);
    //! The current song's words, in LRC if synced; empty if none (yet).
    QString text() const;

Q_SIGNALS:
    void activeChanged();
    void statusChanged();
    void currentLineChanged();

private:
    void load();
    void show(const QString &videoId, Status status, DarkMusic::Lyrics lyrics);
    void updateLine();

    DarkMusic::LyricsProvider *m_provider;
    DarkMusic::Player *m_player;
    bool m_active = false;
    bool m_keepLoaded = false;
    Status m_status = Idle;
    QString m_videoId; //!< the song shown (or being fetched)
    DarkMusic::Lyrics m_lyrics;
    QStringList m_plainLines;
    int m_currentLine = -1;
    quint64 m_request = 0;
    //! Found this session, by video id: going back to a song asks no one.
    QHash<QString, DarkMusic::Lyrics> m_found;
};
