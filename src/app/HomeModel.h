// SPDX-FileCopyrightText: 2027 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/HomeFeed.h"
#include "core/Library.h"

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration>

//! The service's home page for QML: its shelves, each with a model of its
//! albums and playlists and one of its songs.
class HomeModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.home")
    //! Of maps: title, items (CatalogListModel), tracks (TrackListModel).
    Q_PROPERTY(QVariantList shelves READ shelves NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    //! Why it could not be fetched; empty if it was.
    Q_PROPERTY(QString errorString READ errorString NOTIFY changed)
    //! When what is shown was fetched, ready to show.
    Q_PROPERTY(QString fetchedAt READ fetchedAt NOTIFY changed)

public:
    HomeModel(DarkMusic::HomeFeed *feed, DarkMusic::Library *library, QObject *parent = nullptr);

    QVariantList shelves() const { return m_shelves; }
    bool busy() const { return m_feed->loading(); }
    QString errorString() const { return m_feed->errorString(); }
    QString fetchedAt() const;

    //! On showing the page: the saved copy, then a new one if it is old.
    Q_INVOKABLE void load();
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    void update();

    DarkMusic::HomeFeed *m_feed;
    DarkMusic::Library *m_library;
    QVariantList m_shelves;
    QDateTime m_shown; //!< fetchedAt of m_shelves: they are made again only for a new page
};
