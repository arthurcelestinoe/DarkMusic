// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Playlist.h"

#include <QAbstractListModel>
#include <QtQmlIntegration>

//! The user's playlists for QML.
class PlaylistListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.playlists")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        PlaylistIdRole = Qt::UserRole + 1,
        NameRole,
        TrackCountRole,
        ThumbnailRole,
        OfflineRole,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setPlaylists(DarkMusic::PlaylistList playlists);

Q_SIGNALS:
    void countChanged();

private:
    DarkMusic::PlaylistList m_playlists;
};
