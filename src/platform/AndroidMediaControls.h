// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/MediaControls.h"

namespace DarkMusic::Platform
{

//! The media notification, through PlaybackService.java. While something plays
//! (and for a while after pausing) its foreground service also keeps Android
//! from freezing or killing the app in the background. One instance at most.
class AndroidMediaControls : public MediaControls
{
    Q_OBJECT
public:
    explicit AndroidMediaControls(QObject *parent = nullptr);
    ~AndroidMediaControls() override;

    void update(const State &state) override;
    void setCover(const QByteArray &image) override;
};

//! Leaves the screen like the home button does, without closing.
void moveToBackground();

} // namespace DarkMusic::Platform
