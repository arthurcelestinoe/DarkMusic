// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CatalogListModel.h"

using namespace DarkMusic;
using namespace Qt::StringLiterals;

CatalogListModel::CatalogListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int CatalogListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant CatalogListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const CatalogItem &item = m_items.at(index.row());
    switch (role) {
    case KindRole:
        switch (item.kind) {
        case CatalogItem::Kind::Album:
            return u"album"_s;
        case CatalogItem::Kind::Artist:
            return u"artist"_s;
        case CatalogItem::Kind::Playlist:
            return u"playlist"_s;
        }
        return {};
    case ItemIdRole:
        return item.id;
    case Qt::DisplayRole:
    case TitleRole:
        return item.title;
    case SubtitleRole:
        return item.subtitle;
    case ThumbnailRole:
        return item.thumbnail;
    }
    return {};
}

QHash<int, QByteArray> CatalogListModel::roleNames() const
{
    return {
        {KindRole, "kind"},
        {ItemIdRole, "itemId"},
        {TitleRole, "title"},
        {SubtitleRole, "subtitle"},
        {ThumbnailRole, "thumbnail"},
    };
}

void CatalogListModel::setItems(CatalogItemList items)
{
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    Q_EMIT countChanged();
}
