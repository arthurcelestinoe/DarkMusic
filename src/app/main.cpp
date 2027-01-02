// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// Composition root: builds the services, wires them together, loads QML.
// This is the only place that knows which backend implementations are used.

#include "AppContext.h"
#include "EnglishOnly.h"
#include "HomeModel.h"
#include "MediaControlsBridge.h"
#include "SearchModel.h"
#include "Settings.h"
#include "SingleInstance.h"
#include "audiocache/CachedAudioResolver.h"
#include "audiocache/OfflineAudio.h"
#include "core/CachingStreamResolver.h"
#include "playback/Player.h"
#include "platform/NetworkMonitor.h"
#include "platform/SystemTheme.h"
#include "providers/innertube/InnerTubeStreamResolver.h"
#include "providers/innertube/YTMusicProvider.h"
#include "providers/lrclib/LrcLibProvider.h"
#include "storage/Database.h"
#include "storage/SqliteKeyValueStore.h"
#include "storage/SqliteLibrary.h"
#include "storage/SqliteStreamCache.h"

#include <KAboutData>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QQuickStyle>

#include <utility>

#ifdef Q_OS_ANDROID
#include "platform/AndroidMediaControls.h"
#include <QGuiApplication>
using Application = QGuiApplication;
#else
#include "platform/MprisMediaControls.h"
#include <QApplication>
#include <QMessageBox>
using Application = QApplication;
#endif

using namespace Qt::StringLiterals;
using namespace DarkMusic;

// Exported: on Android the app is a shared library and Qt looks main() up by name.
Q_DECL_EXPORT int main(int argc, char *argv[])
{
    // Breeze icons as fallback when the desktop's icon theme lacks ours
    // (or none is set, e.g. outside Plasma without qt6ct). Must precede the app.
    KIconTheme::initTheme();

    Application app(argc, argv);
#ifndef Q_OS_ANDROID
    // Without a configured widget style Qt would draw the controls with Fusion.
    if (qEnvironmentVariableIsEmpty("QT_STYLE_OVERRIDE") && !qEnvironmentVariable("QT_QPA_PLATFORMTHEME").contains(u"ct"_s)
        && !qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(u"KDE"_s)) {
        QApplication::setStyle(u"breeze"_s);
    }
#endif
    KLocalizedString::setApplicationDomain("darkmusic");
    // Not translated yet: see EnglishOnly. (KI18n, for libraries that use it.)
    KLocalizedString::setLanguages({u"en"_s});
    EnglishOnly englishOnly;

    KAboutData about(u"darkmusic"_s,
                     i18n("DarkMusic"),
                     QStringLiteral(DARKMUSIC_VERSION),
                     i18n("Music streaming client"),
                     KAboutLicense::GPL_V3,
                     i18n("© 2026 Arthur Celestino"));
    about.setDesktopFileName(QStringLiteral(DARKMUSIC_APP_ID));
    about.setHomepage(u"https://github.com/arthurcelestinoe/DarkMusic"_s);
    about.setBugAddress("https://github.com/arthurcelestinoe/DarkMusic/issues");
    // From the resources: on Android there is no icon theme to find it in.
    about.setProgramLogo(QUrl(u"qrc:/darkmusic/darkmusic.svg"_s));
    about.addAuthor(i18n("Arthur Celestino"), i18n("Author"), QString(), u"https://github.com/arthurcelestinoe"_s);
    about.addCredit(i18n("Harmony Music"),
                    i18n("The app DarkMusic follows, by anandnet, and its fork by NPP-exe"),
                    QString(),
                    u"https://github.com/NPP-exe/Harmony-Music"_s);
    about.addCredit(i18n("LRCLIB"), i18n("Synced lyrics"), QString(), u"https://lrclib.net"_s);
    about.addCredit(i18n("KDE"), i18n("Kirigami and KDE Frameworks"), QString(), u"https://kde.org"_s);
    KAboutData::setApplicationData(about);

#ifndef Q_OS_ANDROID
    // Before anything touches the data: a second copy would delete the first
    // one's downloads in progress. (Android runs one copy of an app anyway.)
    SingleInstance instance(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),
                            QStringLiteral(DARKMUSIC_APP_ID) + u'-' + qEnvironmentVariable("USER"));
    if (!instance.acquire()) {
        return 0;
    }
#endif

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
#ifdef Q_OS_ANDROID
        QQuickStyle::setStyle(u"org.kde.breeze"_s);
#else
        QQuickStyle::setStyle(u"org.kde.desktop"_s);
#endif
    }

    auto database = Storage::Database::open(Storage::Database::defaultPath());
    if (!database) {
        qCritical("%s", qPrintable(database.error().message));
#ifndef Q_OS_ANDROID
        QMessageBox::critical(nullptr, i18n("DarkMusic"), i18n("DarkMusic cannot open its library.") + u"\n\n"_s + database.error().message);
#endif
        return 1;
    }
    Storage::SqliteKeyValueStore settings(database->get());
    Storage::SqliteStreamCache streamCache(database->get());
    Storage::SqliteLibrary library(database->get());
    streamCache.prune();

    QNetworkAccessManager network;
    // The stream resolver's own: it is replaced when the network changes.
    QNetworkAccessManager *streamNetwork = new QNetworkAccessManager(&app);

    auto profiles = InnerTube::loadClientProfiles();
    if (!profiles) {
        qFatal("%s", qPrintable(profiles.error().message));
    }
    InnerTube::InnerTubeStreamResolver innerTube(streamNetwork, std::move(*profiles), &settings);
    CachingStreamResolver urlResolver(&innerTube, &streamCache);

    Settings userSettings(&settings);
    AudioCache audioCache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/audio"_s, userSettings.audioCacheTracks());
    QObject::connect(&userSettings, &Settings::audioCacheTracksChanged, &audioCache, [&audioCache, &userSettings] {
        audioCache.setLimit(userSettings.audioCacheTracks());
    });
    AudioProxy audioProxy;
    // Not in the cache directory: the system may clear that, and these are the
    // user's to keep.
    OfflineAudio offlineAudio(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/offline"_s, &urlResolver, &audioCache);
    CachedAudioResolver resolver(&urlResolver, &audioCache, &audioProxy, &offlineAudio);
    InnerTube::YTMusicProvider provider(&network);

    Player player(&resolver);
    QObject::connect(&player, &Player::trackStarted, &audioCache, [&audioCache](const Track &track) {
        audioCache.notePlayed(track.videoId);
    });
    // Wi-Fi to mobile data and back: connections made on the old network can
    // hang until they time out (15 s), with the next track waiting for them.
    // Cancelling the requests is not enough: with HTTP/2, new ones would go
    // over the same dead connection. So start with a fresh manager.
    Platform::NetworkMonitor networkMonitor;
    QObject::connect(&networkMonitor, &Platform::NetworkMonitor::changed, &player, [&app, &streamNetwork, &innerTube, &player, &offlineAudio] {
        QNetworkAccessManager *old = std::exchange(streamNetwork, new QNetworkAccessManager(&app));
        innerTube.setNetwork(streamNetwork);
        for (QNetworkReply *reply : old->findChildren<QNetworkReply *>()) {
            reply->abort();
        }
        old->deleteLater();
        player.retryLoading();
        offlineAudio.resetNetwork();
    });
    // As the user asked: offline playlists wait for Wi-Fi.
    const auto holdOffline = [&offlineAudio, &userSettings, &networkMonitor] {
        offlineAudio.setHeld(userSettings.offlineUnmeteredOnly() && networkMonitor.isMetered());
    };
    holdOffline();
    const auto applyQuality = [&] {
        const auto quality = userSettings.audioQuality();
        innerTube.setQuality(quality);
        resolver.setQuality(quality);
        offlineAudio.setQuality(quality);
        player.setQuality(quality);
    };
    applyQuality();
    QObject::connect(&userSettings, &Settings::audioQualityChanged, &player, applyQuality);
    QObject::connect(&networkMonitor, &Platform::NetworkMonitor::meteredChanged, &offlineAudio, holdOffline);
    QObject::connect(&userSettings, &Settings::offlineUnmeteredOnlyChanged, &offlineAudio, holdOffline);
    // Synced lyrics from LRCLIB; YouTube Music knows plain ones of more songs.
    LrcLib::LrcLibProvider lrcLib(&network);
    FallbackLyricsProvider lyrics(&lrcLib, &provider);
    AppContext context(&provider, &library, &player, &lyrics, &offlineAudio);
    context.setSettings(&userSettings);
    BackupManager backup(&library, &userSettings);
    context.setBackup(&backup);
    HomeFeed homeFeed(&provider, QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/home.json"_s);
    HomeModel home(&homeFeed, &library);
    context.setHome(&home);
    AppContext::setInstance(&context);
#ifdef Q_OS_ANDROID
    Platform::AndroidMediaControls mediaControls;
    MediaControlsBridge mediaControlsBridge(&context, &mediaControls, &network);
    QObject::connect(&context, &AppContext::backgroundRequested, &context, &Platform::moveToBackground);
#else
    Platform::MprisMediaControls mediaControls(QStringLiteral(DARKMUSIC_APP_ID));
    mediaControls.offer();
    MediaControlsBridge mediaControlsBridge(&context, &mediaControls, &network);
    // Shell widgets show the words as well, so they are fetched for every song.
    context.lyrics()->setKeepLoaded(true);
    QObject::connect(&mediaControls, &Platform::MprisMediaControls::quitRequested, &app, &QCoreApplication::quit);
#endif

    Platform::SystemTheme systemTheme;
    systemTheme.apply();

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.loadFromModule("DarkMusic", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
#ifndef Q_OS_ANDROID
    const auto raise = [&engine] {
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
            window->show();
            window->raise();
            window->requestActivate();
        }
    };
    QObject::connect(&instance, &SingleInstance::activationRequested, &engine, raise);
    QObject::connect(&mediaControls, &Platform::MprisMediaControls::raiseRequested, &engine, raise);
#endif

    // Development aid: DARKMUSIC_SCREENSHOT=out.png saves the window once it has
    // settled and quits. Works with QT_QPA_PLATFORM=offscreen.
    if (const QString shot = qEnvironmentVariable("DARKMUSIC_SCREENSHOT"); !shot.isEmpty()) {
        QTimer::singleShot(3000, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
                window->grabWindow().save(shot);
            }
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
