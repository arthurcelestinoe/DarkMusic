// SPDX-FileCopyrightText: 2027 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Catalog.h"

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>

#include <optional>

namespace DarkMusic
{

class MusicProvider;

//! The service's home page, kept in a file: shown at once on opening, and
//! without a network, then replaced once a newer one comes. Fetched again
//! when older than MaxAge, or when asked.
class HomeFeed : public QObject
{
    Q_OBJECT
public:
    //! As Harmony Music does: the service changes its suggestions a few times a day.
    static constexpr qint64 MaxAgeSeconds = 3 * 3600;
    //! Larger cache files are not ones we wrote.
    static constexpr qint64 MaxCacheBytes = 4 * 1024 * 1024;

    HomeFeed(MusicProvider *provider, const QString &cacheFile, QObject *parent = nullptr);

    const QList<Shelf> &shelves() const { return m_shelves; }
    //! When what is shown was fetched; invalid while there is nothing.
    QDateTime fetchedAt() const { return m_fetchedAt; }
    bool loading() const { return m_loading; }
    //! Why the last fetch failed; empty if it did not.
    QString errorString() const { return m_error; }

    //! Shows the copy in the file, then fetches a new one if it is old or missing.
    void load();
    //! Fetches a new one, however recent the one shown.
    void refresh();

    struct Saved {
        QList<Shelf> shelves;
        QDateTime fetchedAt;
    };
    static QByteArray toJson(const Saved &saved);
    //! Nothing if it is not a home page we saved.
    static std::optional<Saved> fromJson(const QByteArray &json);

Q_SIGNALS:
    void changed();

private:
    void save() const;

    MusicProvider *m_provider;
    QString m_cacheFile;
    QList<Shelf> m_shelves;
    QDateTime m_fetchedAt;
    bool m_loading = false;
    bool m_readCache = false;
    QString m_error;
    quint64 m_request = 0;
};

} // namespace DarkMusic
