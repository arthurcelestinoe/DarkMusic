// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QThread>
#include <QUrl>

namespace DarkMusic
{

class AudioProxyWorker;

//! Lets a player stream a track while it is being saved, with one download for
//! both. It serves http://127.0.0.1 URLs: the first request starts the download
//! into a file, and every request is answered from that file as it grows.
//!
//! It works in a thread of its own, so that a player blocking the main thread
//! on a read cannot lock up with it.
class AudioProxy : public QObject
{
    Q_OBJECT
public:
    explicit AudioProxy(QObject *parent = nullptr);
    ~AudioProxy() override;

    struct Source {
        QString id;
        QUrl url;
        QString mimeType;
        QString partialPath; //!< the file while downloading
        QString path; //!< and once it is complete
    };

    //! The local URL for a source. Nothing is downloaded until it is requested.
    //! Empty if the local server could not start.
    QUrl publish(const Source &source);
    //! Stops serving and downloading it.
    void forget(const QString &id);

Q_SIGNALS:
    //! The file at Source::path is complete.
    void downloaded(const QString &id);

private:
    QThread m_thread;
    AudioProxyWorker *m_worker;
    QString m_base;
};

} // namespace DarkMusic
