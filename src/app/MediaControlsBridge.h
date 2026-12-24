// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/MediaControls.h"

#include <QElapsedTimer>
#include <QObject>
#include <QUrl>

class AppContext;
class QNetworkAccessManager;

//! Keeps the system's media controls up to date, and obeys them.
class MediaControlsBridge : public QObject
{
    Q_OBJECT
public:
    MediaControlsBridge(AppContext *app, DarkMusic::MediaControls *controls, QNetworkAccessManager *network, QObject *parent = nullptr);

private:
    void update();
    void followPosition();
    void fetchCover();

    AppContext *m_app;
    DarkMusic::MediaControls *m_controls;
    QNetworkAccessManager *m_network;
    DarkMusic::MediaControls::State m_shown;
    QElapsedTimer m_shownAt;
    QUrl m_cover;
};
