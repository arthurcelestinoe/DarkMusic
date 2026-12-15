#pragma once

#include "SearchModel.h"
#include "playback/Player.h"

#include <QObject>
#include <QtQmlIntegration>

class QQmlEngine;
class QJSEngine;

// Lets QML see DarkMusic::Player (properties and the State enum) without
// making the playback library depend on QML.
struct PlayerForeign {
    Q_GADGET
    QML_FOREIGN(DarkMusic::Player)
    QML_NAMED_ELEMENT(Player)
    QML_UNCREATABLE("Provided by App.player")
};

//! The objects QML talks to. Built in main() (composition root) and handed to
//! QML as the `App` singleton, so QML never constructs services itself.
class AppContext : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON
    Q_PROPERTY(SearchModel *search READ search CONSTANT)
    Q_PROPERTY(DarkMusic::Player *player READ player CONSTANT)

public:
    AppContext(SearchModel *search, DarkMusic::Player *player, QObject *parent = nullptr);

    static void setInstance(AppContext *instance);
    static AppContext *create(QQmlEngine *, QJSEngine *);

    SearchModel *search() const { return m_search; }
    DarkMusic::Player *player() const { return m_player; }

    Q_INVOKABLE void playSearchResult(int row);

private:
    SearchModel *m_search;
    DarkMusic::Player *m_player;
};
