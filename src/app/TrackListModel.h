// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Library.h"
#include "core/Track.h"

#include <QAbstractListModel>
#include <QtQmlIntegration>

//! A list of tracks for QML. Knows the Library only to answer the `favorite` role.
class TrackListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    //! Sum of the durations, in seconds.
    Q_PROPERTY(int totalDuration READ totalDuration NOTIFY countChanged)

public:
    enum Role {
        VideoIdRole = Qt::UserRole + 1,
        TitleRole,
        ArtistsRole,
        AlbumRole,
        DurationRole,
        ThumbnailRole,
        FavoriteRole,
    };

    explicit TrackListModel(DarkMusic::Library *library, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int totalDuration() const;

    //! Replaces the list. A single insertion or removal is applied as such, so
    //! views keep their scroll position and can animate it.
    //! Moves a row, only here: for a list being reordered by hand, which is
    //! saved once the user lets go.
    bool moveTrack(int from, int to);
    void setTracks(DarkMusic::TrackList tracks);
    const DarkMusic::Track *trackAt(int row) const;
    const DarkMusic::TrackList &tracks() const { return m_tracks; }

Q_SIGNALS:
    void countChanged();

private:
    DarkMusic::Library *m_library;
    DarkMusic::TrackList m_tracks;
};
