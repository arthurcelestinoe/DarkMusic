// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Error.h"
#include "core/StreamManifest.h"

#include <QByteArray>

namespace DarkMusic::InnerTube
{

//! Parses a /youtubei/v1/player response into the audio-only streams it offers.
//! Streams that would need signature deciphering (signatureCipher) are skipped.
Result<StreamManifest> parsePlayerResponse(const QByteArray &json, const QString &source);

} // namespace DarkMusic::InnerTube
