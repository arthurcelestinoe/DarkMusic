// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Lyrics.h"

#include <QByteArray>

namespace DarkMusic::LrcLib
{

//! A record of /api/get (one song). Empty Lyrics if it has none.
Result<Lyrics> parseRecord(const QByteArray &json);

//! The best record of /api/search for a song of `durationSeconds` (0: unknown):
//! one of about the same length, synced if any is. Lyrics timed for another
//! version (live, edit) would run out of step, so other lengths are left out.
Result<Lyrics> pickFromSearch(const QByteArray &json, int durationSeconds);

//! A title as it is likely listed: without "(Official Audio)", "[HQ]",
//! "(feat. ...)" and the like, nor a leading "Artist - " of uploads.
QString cleanTitle(const QString &title, const QString &artist);

} // namespace DarkMusic::LrcLib
