// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Lyrics.h"

#include <QObject>

class QNetworkAccessManager;

namespace DarkMusic::LrcLib
{

//! Lyrics from lrclib.net: the song by its artist, title and length, or failing
//! that a search, keeping only records of about the same length.
class LrcLibProvider : public QObject, public LyricsProvider
{
    Q_OBJECT
public:
    explicit LrcLibProvider(QNetworkAccessManager *network, QObject *parent = nullptr);

    QFuture<Result<Lyrics>> lyrics(const Track &track) override;

private:
    struct Reply {
        int status = 0;
        QByteArray body;
        bool networkError = false;
        QString errorString;
    };
    QFuture<Reply> get(const QString &path, const QList<std::pair<QString, QString>> &query);

    QNetworkAccessManager *m_network;
};

} // namespace DarkMusic::LrcLib
