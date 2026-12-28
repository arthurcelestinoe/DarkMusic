// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Local sound files standing in for streams.

#include "core/StreamResolver.h"

#include <QDataStream>
#include <QFile>
#include <QHash>
#include <QSet>
#include <QPromise>
#include <QTest>

#include <memory>
#include <utility>

using namespace Qt::StringLiterals;
using namespace DarkMusic;

inline void writeSilence(const QString &path, int ms)
{
    constexpr quint32 Rate = 8000;
    const quint32 bytes = Rate * 2 * ms / 1000;
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + bytes);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << Rate << quint32(Rate * 2) << quint16(2) << quint16(16);
    out.writeRawData("data", 4);
    out << bytes;
    file.write(QByteArray(bytes, '\0'));
}

//! Answers when told to, with local files as streams.
class FakeResolver : public StreamResolver
{
public:
    using Answer = Result<StreamManifest>;

    QHash<QString, QUrl> urls;
    QHash<QString, QUrl> lowUrls; //!< a stream of low quality as well
    QStringList resolved;
    QStringList invalidated;
    QStringList invalidatedAudio; //!< also in invalidated
    QHash<QString, int> failures; //!< how many resolves of an id fail first
    QSet<QString> unplayable; //!< refused by the service
    bool manual = false;
    QList<std::pair<QString, std::shared_ptr<QPromise<Answer>>>> pending;

    QFuture<Answer> resolve(const QString &videoId) override
    {
        resolved.append(videoId);
        auto promise = std::make_shared<QPromise<Answer>>();
        promise->start();
        pending.append({videoId, promise});
        const auto future = promise->future();
        if (!manual) {
            answer();
        }
        return future;
    }
    void invalidate(const QString &videoId) override
    {
        invalidated.append(videoId);
    }
    void invalidateAudio(const QString &videoId) override
    {
        invalidatedAudio.append(videoId);
        StreamResolver::invalidateAudio(videoId);
    }
    void answer()
    {
        for (const auto &[id, promise] : std::exchange(pending, {})) {
            if (unplayable.contains(id)) {
                promise->addResult(Answer(fail(Error::Kind::Unplayable, u"Video unavailable"_s)));
                promise->finish();
                continue;
            }
            if (failures.value(id) > 0) {
                --failures[id];
                promise->addResult(Answer(fail(Error::Kind::Network, u"offline"_s)));
                promise->finish();
                continue;
            }
            StreamManifest m;
            m.videoId = id;
            AudioStream s;
            s.itag = 251;
            s.codec = AudioStream::Codec::Opus;
            s.url = urls.value(id);
            m.audio = {s};
            if (lowUrls.contains(id)) {
                s.itag = 249;
                s.url = lowUrls.value(id);
                m.audio.append(s);
            }
            promise->addResult(Answer(m));
            promise->finish();
        }
    }
};
