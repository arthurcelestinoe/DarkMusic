// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// darkmusic-cli: exercises the backends without the GUI.
//
//   darkmusic-cli search "daft punk"
//   darkmusic-cli albums "daft punk"             # or: artists, playlists
//   darkmusic-cli album MPREb_7ltM34kr0mH        # or: artist UCRr1xG_2WIDs18a6cIiCxeA
//   darkmusic-cli playlist VLOLAK5uy_...           # all pages of a list, e.g. an artist's songs
//   darkmusic-cli lyrics "get lucky daft punk"   # of the first song found, like the app
//   darkmusic-cli resolve dQw4w9WgXcQ            # fallback chain, like the app
//   darkmusic-cli resolve dQw4w9WgXcQ --all      # test every client separately
//   darkmusic-cli resolve dQw4w9WgXcQ --clients my-clients.json
//   darkmusic-cli resolve dQw4w9WgXcQ --db /tmp/dm.sqlite   # with URL cache + saved visitorData

#include "providers/innertube/InnerTubeStreamResolver.h"
#include "core/CachingStreamResolver.h"
#include "providers/innertube/YTMusicProvider.h"
#include "providers/lrclib/LrcLibProvider.h"
#include "storage/Database.h"
#include "storage/SqliteKeyValueStore.h"
#include "storage/SqliteStreamCache.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QNetworkAccessManager>
#include <QTextStream>

#include <utility>

using namespace Qt::StringLiterals;
using namespace DarkMusic;

namespace
{

//! Standard output without control characters but newline and tab. Titles,
//! lyrics and error messages come from the network, and the terminal would
//! act on escape sequences in them (move the cursor, set the window title,
//! and with some terminals more).
class TerminalOutput : public QIODevice
{
public:
    TerminalOutput()
    {
        if (m_stdout.open(stdout, QIODevice::WriteOnly | QIODevice::Unbuffered)) {
            open(QIODevice::WriteOnly | QIODevice::Unbuffered);
        }
    }

protected:
    qint64 readData(char *, qint64) override
    {
        return -1;
    }

    qint64 writeData(const char *data, qint64 size) override
    {
        QByteArray clean;
        clean.reserve(size + 1);
        for (qint64 i = 0; i < size; ++i) {
            const auto byte = static_cast<unsigned char>(data[i]);
            // C1 controls (U+0080 to U+009F) are C2 80 to C2 9F in UTF-8.
            if (std::exchange(m_afterC2, false)) {
                if (byte >= 0x80 && byte <= 0x9f) {
                    continue;
                }
                clean.append(char(0xc2));
            }
            if (byte == 0xc2) {
                m_afterC2 = true;
            } else if ((byte >= 0x20 && byte != 0x7f) || byte == '\n' || byte == '\t') {
                clean.append(char(byte));
            }
        }
        return m_stdout.write(clean) == clean.size() ? size : -1;
    }

private:
    QFile m_stdout;
    bool m_afterC2 = false;
};

QTextStream &out()
{
    static TerminalOutput terminal;
    static QTextStream stream(&terminal);
    return stream;
}

// Results that are already available (e.g. from the cache) run their
// continuation before exec() starts, and an exit() issued then is lost.
// Queue it so it always reaches the event loop.
void quit(int code)
{
    QMetaObject::invokeMethod(qApp, [code] { qApp->exit(code); }, Qt::QueuedConnection);
}

QString codecName(AudioStream::Codec codec)
{
    switch (codec) {
    case AudioStream::Codec::Opus:
        return u"opus"_s;
    case AudioStream::Codec::Aac:
        return u"aac"_s;
    case AudioStream::Codec::Other:
        break;
    }
    return u"?"_s;
}

QString formatDuration(int seconds)
{
    return u"%1:%2"_s.arg(seconds / 60).arg(seconds % 60, 2, 10, u'0');
}

void printManifest(const StreamManifest &manifest, bool verbose)
{
    out() << "client " << manifest.source << ", expires " << manifest.expiresAt.toLocalTime().toString(Qt::ISODate) << '\n';
    for (const AudioStream &s : manifest.audio) {
        out() << u"  itag %1  %2  %3 kbps  %4 KiB"_s.arg(s.itag, 3)
                     .arg(codecName(s.codec), -4)
                     .arg(s.bitrate / 1000, 4)
                     .arg(s.contentLength / 1024, 6)
              << '\n';
    }
    if (const auto best = manifest.pick(StreamManifest::Quality::High)) {
        out() << "best: itag " << best->itag << '\n';
        if (verbose) {
            out() << best->url.toString() << '\n';
        }
    }
}

int search(InnerTube::YTMusicProvider &provider, const QString &query)
{
    provider.searchSongs(query).then(qApp, [](const Result<TrackList> &result) {
        if (!result) {
            out() << "error: " << result.error().message << Qt::endl;
            quit(1);
            return;
        }
        for (const Track &t : *result) {
            out() << t.videoId << "  " << formatDuration(t.durationSeconds).rightJustified(5) << "  " << t.title << " — " << t.artists.join(u", "_s);
            if (!t.album.isEmpty()) {
                out() << "  [" << t.album << ']';
            }
            out() << '\n';
        }
        out() << result->size() << " songs" << Qt::endl;
        quit(result->isEmpty() ? 1 : 0);
    });
    return qApp->exec();
}

void printTracks(const TrackList &tracks)
{
    for (const Track &t : tracks) {
        out() << "  " << t.videoId << "  " << formatDuration(t.durationSeconds).rightJustified(5) << "  " << t.title << " — "
              << t.artists.join(u", "_s);
        if (!t.album.isEmpty()) {
            out() << "  [" << t.album << ']';
        }
        out() << '\n';
    }
}

void printItems(const CatalogItemList &items)
{
    for (const CatalogItem &item : items) {
        out() << "  " << item.id << "  " << item.title << "  (" << item.subtitle << ")\n";
    }
}

// Runs a provider call and prints its result, or the error.
template<typename T, typename Print>
int show(QFuture<Result<T>> future, Print print)
{
    future.then(qApp, [print](const Result<T> &result) {
        if (!result) {
            out() << "error: " << result.error().message << Qt::endl;
            quit(1);
            return;
        }
        print(*result);
        out().flush();
        quit(0);
    });
    return qApp->exec();
}

int browse(InnerTube::YTMusicProvider &provider, const QString &command, const QString &argument)
{
    if (command == u"albums"_s || command == u"artists"_s || command == u"playlists"_s) {
        const auto kind = command == u"albums"_s ? CatalogItem::Kind::Album
            : command == u"artists"_s            ? CatalogItem::Kind::Artist
                                                 : CatalogItem::Kind::Playlist;
        return show(provider.searchCatalog(argument, kind), [](const CatalogItemList &items) {
            printItems(items);
            out() << items.size() << " results\n";
        });
    }
    if (command == u"album"_s) {
        return show(provider.album(argument), [](const Album &album) {
            out() << album.title << " — " << album.artists.join(u", "_s) << " (" << album.artistId << ")  " << album.type << ' ' << album.year << '\n'
                  << album.thumbnail.toString() << '\n';
            printTracks(album.tracks);
        });
    }
    if (command == u"playlist"_s) {
        return show(provider.playlist(argument), [](const CatalogPlaylist &playlist) {
            out() << playlist.title << " — " << playlist.author << "  " << playlist.info << '\n'
                  << playlist.thumbnail.toString() << '\n' << playlist.description.left(100) << '\n';
            printTracks(playlist.tracks);
            out() << playlist.tracks.size() << " tracks\n";
        });
    }
    return show(provider.artist(argument), [](const Artist &artist) {
        out() << artist.name << "  songs: " << artist.songsId << '\n' << artist.thumbnail.toString() << '\n' << artist.description.left(100) << "…\nTop songs:\n";
        printTracks(artist.topSongs);
        for (const Shelf &shelf : artist.shelves) {
            out() << shelf.title << ":\n";
            printItems(shelf.items);
        }
    });
}

//! The lyrics of the first song found for `query`: LRCLIB, then YouTube Music.
int lyrics(InnerTube::YTMusicProvider &provider, LyricsProvider &lyricsProvider, const QString &query)
{
    provider.searchSongs(query).then(qApp, [&lyricsProvider](const Result<TrackList> &songs) {
        if (!songs || songs->isEmpty()) {
            out() << "error: " << (songs ? u"no songs"_s : songs.error().message) << Qt::endl;
            quit(1);
            return;
        }
        const Track track = songs->first();
        printTracks({track});
        lyricsProvider.lyrics(track).then(qApp, [](const Result<Lyrics> &lyrics) {
            if (!lyrics) {
                out() << "error: " << lyrics.error().message << Qt::endl;
                quit(1);
                return;
            }
            out() << "source: " << lyrics->source << (lyrics->instrumental ? " (instrumental)" : "") << '\n';
            if (!lyrics->synced.isEmpty()) {
                for (const LyricLine &line : lyrics->synced.first(std::min<qsizetype>(8, lyrics->synced.size()))) {
                    out() << "  [" << formatDuration(int(line.timeMs / 1000)) << "] " << line.text << '\n';
                }
                out() << lyrics->synced.size() << " synced lines\n";
            } else {
                out() << lyrics->plain.left(300) << '\n';
            }
            out().flush();
            quit(0);
        });
    });
    return qApp->exec();
}

int resolve(StreamResolver &resolver, const QString &videoId, bool verbose)
{
    QElapsedTimer timer;
    timer.start();
    resolver.resolve(videoId).then(qApp, [verbose, timer](const Result<StreamManifest> &result) {
        out() << "resolved in " << timer.elapsed() << " ms\n";
        if (!result) {
            out() << "error: " << result.error().message << Qt::endl;
            quit(1);
            return;
        }
        printManifest(*result, verbose);
        out().flush();
        quit(0);
    });
    return qApp->exec();
}

// Tries every profile on its own (disabled ones too): tells which clients work today.
int resolveAll(InnerTube::InnerTubeStreamResolver &resolver, const QString &videoId)
{
    QList<QFuture<Result<StreamManifest>>> futures;
    for (const auto &profile : resolver.profiles()) {
        futures.append(resolver.resolveWith(videoId, profile));
    }

    QtFuture::whenAll(futures.begin(), futures.end()).then(qApp, [&resolver](const QList<QFuture<Result<StreamManifest>>> &done) {
        int working = 0;
        for (qsizetype i = 0; i < done.size(); ++i) {
            const auto &profile = resolver.profiles().at(i);
            const Result<StreamManifest> result = done.at(i).result();
            QString itags;
            if (result) {
                ++working;
                for (const auto &s : result->audio) {
                    itags += QString::number(s.itag) + u' ';
                }
            }
            out() << u"%1 %2 %3  %4"_s.arg(result ? u"OK  "_s : u"FAIL"_s)
                         .arg(profile.id, -14)
                         .arg(profile.enabled ? u"     "_s : u"(off)"_s)
                         .arg(result ? u"itags "_s + itags.trimmed() : result.error().message)
                  << '\n';
        }
        out().flush();
        quit(working > 0 ? 0 : 1);
    });
    return qApp->exec();
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"darkmusic-cli"_s);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"DarkMusic backend diagnostics"_s);
    parser.addHelpOption();
    parser.addPositionalArgument(u"command"_s, u"search|albums|artists|playlists|lyrics <query> | album|artist|playlist <id> | resolve <videoId>"_s);
    parser.addPositionalArgument(u"argument"_s, u"query or id"_s);
    const QCommandLineOption allOption(u"all"_s, u"resolve: test every client separately"_s);
    const QCommandLineOption clientsOption(u"clients"_s, u"resolve: client profiles JSON to use"_s, u"file"_s);
    const QCommandLineOption verboseOption({u"v"_s, u"verbose"_s}, u"print stream URLs"_s);
    const QCommandLineOption dbOption(u"db"_s, u"resolve: SQLite file for the URL cache and visitorData"_s, u"file"_s);
    parser.addOptions({allOption, clientsOption, verboseOption, dbOption});
    parser.process(app);

    const QStringList args = parser.positionalArguments();
    if (args.size() < 2) {
        parser.showHelp(1);
    }
    const QString command = args.at(0);
    const QString argument = args.mid(1).join(u' ');

    QNetworkAccessManager network;

    if (command == u"search"_s) {
        InnerTube::YTMusicProvider provider(&network);
        return search(provider, argument);
    }
    if (const QStringList browsing{u"albums"_s, u"artists"_s, u"playlists"_s, u"album"_s, u"artist"_s, u"playlist"_s}; browsing.contains(command)) {
        InnerTube::YTMusicProvider provider(&network);
        return browse(provider, command, argument);
    }
    if (command == u"lyrics"_s) {
        InnerTube::YTMusicProvider provider(&network);
        LrcLib::LrcLibProvider lrcLib(&network);
        FallbackLyricsProvider lyricsProvider(&lrcLib, &provider);
        return lyrics(provider, lyricsProvider, argument);
    }

    if (command == u"resolve"_s) {
        auto profiles = InnerTube::loadClientProfiles(parser.value(clientsOption));
        if (!profiles) {
            out() << "error: " << profiles.error().message << Qt::endl;
            return 2;
        }
        std::unique_ptr<Storage::Database> database;
        if (parser.isSet(dbOption)) {
            auto opened = Storage::Database::open(parser.value(dbOption));
            if (!opened) {
                out() << "error: " << opened.error().message << Qt::endl;
                return 2;
            }
            database = std::move(*opened);
        }
        std::optional<Storage::SqliteKeyValueStore> settings;
        std::optional<Storage::SqliteStreamCache> cache;
        if (database) {
            settings.emplace(database.get());
            cache.emplace(database.get());
        }

        InnerTube::InnerTubeStreamResolver innerTube(&network, std::move(*profiles), settings ? &*settings : nullptr);
        if (parser.isSet(allOption)) {
            return resolveAll(innerTube, argument);
        }
        if (cache) {
            CachingStreamResolver cached(&innerTube, &*cache);
            return resolve(cached, argument, parser.isSet(verboseOption));
        }
        return resolve(innerTube, argument, parser.isSet(verboseOption));
    }

    parser.showHelp(1);
}
