// SPDX-FileCopyrightText: 2027 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "HomeModel.h"

#include "CatalogListModel.h"
#include "TrackListModel.h"

#include <QLocale>

using namespace DarkMusic;
using namespace Qt::StringLiterals;

HomeModel::HomeModel(HomeFeed *feed, Library *library, QObject *parent)
    : QObject(parent)
    , m_feed(feed)
    , m_library(library)
{
    connect(feed, &HomeFeed::changed, this, &HomeModel::update);
}

QString HomeModel::fetchedAt() const
{
    const QDateTime at = m_feed->fetchedAt();
    return at.isValid() ? QLocale().toString(at.toLocalTime(), QLocale::ShortFormat) : QString();
}

void HomeModel::load()
{
    m_feed->load();
}

void HomeModel::refresh()
{
    m_feed->refresh();
}

void HomeModel::update()
{
    // Made again only for another page: a new list would throw away the
    // delegates, and with them where each shelf was scrolled to.
    if (m_feed->fetchedAt() != m_shown) {
        m_shown = m_feed->fetchedAt();
        for (const QVariant &shelf : std::as_const(m_shelves)) {
            const QVariantMap map = shelf.toMap();
            map.value(u"items"_s).value<QObject *>()->deleteLater();
            map.value(u"tracks"_s).value<QObject *>()->deleteLater();
        }
        m_shelves.clear();
        for (const Shelf &shelf : m_feed->shelves()) {
            auto *items = new CatalogListModel(this);
            items->setItems(shelf.items);
            auto *tracks = new TrackListModel(m_library, this);
            tracks->setTracks(shelf.tracks);
            m_shelves.append(QVariantMap{
                {u"title"_s, shelf.title},
                {u"items"_s, QVariant::fromValue(items)},
                {u"tracks"_s, QVariant::fromValue(tracks)},
            });
        }
    }
    Q_EMIT changed();
}
