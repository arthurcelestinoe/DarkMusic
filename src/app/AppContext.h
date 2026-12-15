#pragma once

#include "SearchModel.h"
#include "TrackListModel.h"
#include "core/Library.h"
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
    Q_PROPERTY(TrackListModel *favorites READ favorites CONSTANT)
    Q_PROPERTY(TrackListModel *history READ history CONSTANT)
    Q_PROPERTY(DarkMusic::Player *player READ player CONSTANT)
    Q_PROPERTY(bool currentIsFavorite READ currentIsFavorite NOTIFY currentIsFavoriteChanged)

public:
    AppContext(DarkMusic::MusicProvider *provider, DarkMusic::Library *library, DarkMusic::Player *player, QObject *parent = nullptr);

    static void setInstance(AppContext *instance);
    static AppContext *create(QQmlEngine *, QJSEngine *);

    SearchModel *search() const { return m_search; }
    TrackListModel *favorites() const { return m_favorites; }
    TrackListModel *history() const { return m_history; }
    DarkMusic::Player *player() const { return m_player; }
    bool currentIsFavorite() const;

    Q_INVOKABLE void play(TrackListModel *model, int row);
    Q_INVOKABLE void toggleFavorite(TrackListModel *model, int row);
    Q_INVOKABLE void toggleCurrentFavorite();

Q_SIGNALS:
    void currentIsFavoriteChanged();

private:
    DarkMusic::Library *m_library;
    DarkMusic::Player *m_player;
    SearchModel *m_search;
    TrackListModel *m_favorites;
    TrackListModel *m_history;
};
