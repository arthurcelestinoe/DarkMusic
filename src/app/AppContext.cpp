#include "AppContext.h"

#include <QQmlEngine>

static AppContext *s_instance = nullptr;

AppContext::AppContext(SearchModel *search, DarkMusic::Player *player, QObject *parent)
    : QObject(parent)
    , m_search(search)
    , m_player(player)
{
}

void AppContext::setInstance(AppContext *instance)
{
    s_instance = instance;
}

AppContext *AppContext::create(QQmlEngine *, QJSEngine *)
{
    Q_ASSERT_X(s_instance, "AppContext::create", "setInstance() must be called before loading QML");
    QQmlEngine::setObjectOwnership(s_instance, QQmlEngine::CppOwnership);
    return s_instance;
}

void AppContext::playSearchResult(int row)
{
    if (row >= 0 && row < m_search->rowCount()) {
        m_player->play(m_search->trackAt(row));
    }
}
