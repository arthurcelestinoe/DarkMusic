// Composition root: builds the services, wires them together, loads QML.
// This is the only place that knows which backend implementations are used.

#include "AppContext.h"
#include "SearchModel.h"
#include "playback/Player.h"
#include "providers/innertube/InnerTubeStreamResolver.h"
#include "providers/innertube/YTMusicProvider.h"

#include <KAboutData>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QNetworkAccessManager>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#ifdef Q_OS_ANDROID
#include <QGuiApplication>
using Application = QGuiApplication;
#else
#include <QApplication>
using Application = QApplication;
#endif

using namespace Qt::StringLiterals;
using namespace DarkMusic;

int main(int argc, char *argv[])
{
    Application app(argc, argv);
    KLocalizedString::setApplicationDomain("darkmusic");

    KAboutData about(u"darkmusic"_s, i18n("DarkMusic"), u"0.1.0"_s, i18n("Music streaming client"), KAboutLicense::GPL_V3);
    KAboutData::setApplicationData(about);

#ifndef Q_OS_ANDROID
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(u"org.kde.desktop"_s);
    }
#endif

    QNetworkAccessManager network;

    auto profiles = InnerTube::loadClientProfiles();
    if (!profiles) {
        qFatal("%s", qPrintable(profiles.error().message));
    }
    InnerTube::InnerTubeStreamResolver resolver(&network, std::move(*profiles));
    InnerTube::YTMusicProvider provider(&network);

    SearchModel search(&provider);
    Player player(&resolver);
    AppContext context(&search, &player);
    AppContext::setInstance(&context);

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.loadFromModule("org.kde.darkmusic", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    return app.exec();
}
