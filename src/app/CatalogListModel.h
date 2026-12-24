// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Catalog.h"

#include <QAbstractListModel>
#include <QtQmlIntegration>

//! Albums, artists and playlists for QML: search results, or a shelf of an
//! artist page.
class CatalogListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        KindRole = Qt::UserRole + 1, //!< "album", "artist" or "playlist"
        ItemIdRole,
        TitleRole,
        SubtitleRole,
        ThumbnailRole,
    };

    explicit CatalogListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setItems(DarkMusic::CatalogItemList items);
    const DarkMusic::CatalogItemList &items() const { return m_items; }

Q_SIGNALS:
    void countChanged();

private:
    DarkMusic::CatalogItemList m_items;
};
