// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "CatalogListModel.h"
#include "core/MusicProvider.h"

//! Albums, artists or playlists matching a query. Like SearchModel, for the
//! other tabs.
class CatalogSearchModel : public CatalogListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    //! The last query searched, so a tab can tell whether it is up to date.
    Q_PROPERTY(QString query READ query NOTIFY queryChanged)

public:
    CatalogSearchModel(DarkMusic::MusicProvider *provider, DarkMusic::CatalogItem::Kind kind, QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString errorString() const { return m_error; }
    QString query() const { return m_query; }

    Q_INVOKABLE void search(const QString &query);

Q_SIGNALS:
    void busyChanged();
    void errorStringChanged();
    void queryChanged();

private:
    void setBusy(bool busy);
    void setError(const QString &error);

    DarkMusic::MusicProvider *m_provider;
    DarkMusic::CatalogItem::Kind m_kind;
    bool m_busy = false;
    QString m_error;
    QString m_query;
    quint64 m_request = 0;
};
