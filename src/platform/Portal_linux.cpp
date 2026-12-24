// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// org.freedesktop.portal.Settings: the desktop's appearance preferences.

#include "SystemTheme.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDBusArgument>

using namespace Qt::StringLiterals;

namespace DarkMusic::Platform
{

namespace
{
const QString Service = u"org.freedesktop.portal.Desktop"_s;
const QString Path = u"/org/freedesktop/portal/desktop"_s;
const QString Interface = u"org.freedesktop.portal.Settings"_s;
const QString Namespace = u"org.freedesktop.appearance"_s;

//! Relays the portal's SettingChanged signal to a std::function.
class PortalWatcher : public QObject
{
    Q_OBJECT
public:
    PortalWatcher(QObject *parent, std::function<void()> callback)
        : QObject(parent)
        , m_callback(std::move(callback))
    {
        QDBusConnection::sessionBus().connect(Service, Path, Interface, u"SettingChanged"_s, this, SLOT(onSettingChanged(QString, QString, QDBusVariant)));
    }

private Q_SLOTS:
    void onSettingChanged(const QString &group, const QString &key, const QDBusVariant &)
    {
        if (group == Namespace && key == u"accent-color"_s) {
            m_callback();
        }
    }

private:
    std::function<void()> m_callback;
};
}

std::optional<QColor> portalAccentColor()
{
    QDBusMessage call = QDBusMessage::createMethodCall(Service, Path, Interface, u"ReadOne"_s);
    call << Namespace << u"accent-color"_s;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 1000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return std::nullopt;
    }

    // The value is a variant holding (ddd): red, green, blue in [0, 1].
    // Out-of-range components mean "no accent set".
    QVariant value = reply.arguments().constFirst().value<QDBusVariant>().variant();
    if (value.canConvert<QDBusVariant>()) {
        value = value.value<QDBusVariant>().variant();
    }
    const QDBusArgument arg = value.value<QDBusArgument>();
    double r = -1, g = -1, b = -1;
    arg.beginStructure();
    arg >> r >> g >> b;
    arg.endStructure();
    const auto valid = [](double c) {
        return c >= 0.0 && c <= 1.0;
    };
    if (!valid(r) || !valid(g) || !valid(b)) {
        return std::nullopt;
    }
    return QColor::fromRgbF(float(r), float(g), float(b));
}

void watchPortalAppearance(QObject *context, std::function<void()> callback)
{
    new PortalWatcher(context, std::move(callback));
}

} // namespace DarkMusic::Platform

#include "Portal_linux.moc"
