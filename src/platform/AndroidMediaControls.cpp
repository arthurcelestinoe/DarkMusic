// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AndroidMediaControls.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QMutex>

namespace DarkMusic::Platform
{

static constexpr const char *ServiceClass = "io/github/arthurcelestinoe/darkmusic/PlaybackService";

static QBasicMutex s_mutex;
static AndroidMediaControls *s_instance = nullptr;

// Called by Java on Android's main thread, which is not Qt's.
static void onCommand(JNIEnv *, jclass, jint command, jlong argument)
{
    QMutexLocker lock(&s_mutex);
    if (!s_instance) {
        return;
    }
    QMetaObject::invokeMethod(
        s_instance,
        [controls = s_instance, command, argument] {
            switch (command) { // the constants in PlaybackService.java
            case 0:
                Q_EMIT controls->playRequested();
                break;
            case 1:
                Q_EMIT controls->pauseRequested();
                break;
            case 2:
                Q_EMIT controls->nextRequested();
                break;
            case 3:
                Q_EMIT controls->previousRequested();
                break;
            case 4:
                Q_EMIT controls->seekRequested(argument);
                break;
            case 5:
                Q_EMIT controls->stopRequested();
                break;
            }
        },
        Qt::QueuedConnection);
}

AndroidMediaControls::AndroidMediaControls(QObject *parent)
    : MediaControls(parent)
{
    const JNINativeMethod methods[] = {{"onCommand", "(IJ)V", reinterpret_cast<void *>(onCommand)}};
    QJniEnvironment env;
    if (!env.registerNativeMethods(ServiceClass, methods, std::size(methods))) {
        qWarning("Could not register the playback service's native methods");
    }
    QMutexLocker lock(&s_mutex);
    s_instance = this;
}

AndroidMediaControls::~AndroidMediaControls()
{
    {
        QMutexLocker lock(&s_mutex);
        s_instance = nullptr;
    }
    update({});
}

void AndroidMediaControls::update(const State &state)
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(ServiceClass,
                                       "update",
                                       "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IJJZ)V",
                                       context.object(),
                                       QJniObject::fromString(state.title).object<jstring>(),
                                       QJniObject::fromString(state.artist).object<jstring>(),
                                       QJniObject::fromString(state.album).object<jstring>(),
                                       jint(state.status),
                                       jlong(state.position),
                                       jlong(state.duration),
                                       jboolean(state.canGoNext));
}

void AndroidMediaControls::setCover(const QByteArray &image)
{
    QJniEnvironment env;
    const jbyteArray data = env->NewByteArray(jsize(image.size()));
    env->SetByteArrayRegion(data, 0, jsize(image.size()), reinterpret_cast<const jbyte *>(image.constData()));
    QJniObject::callStaticMethod<void>(ServiceClass, "setCover", "([B)V", data);
    env->DeleteLocalRef(data);
}

void moveToBackground()
{
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    activity.callMethod<jboolean>("moveTaskToBack", "(Z)Z", jboolean(true));
}

} // namespace DarkMusic::Platform
