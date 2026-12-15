#pragma once

#include "TrackListModel.h"
#include "core/MusicProvider.h"

class SearchModel : public TrackListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.search")
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    SearchModel(DarkMusic::MusicProvider *provider, DarkMusic::Library *library, QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString errorString() const { return m_error; }

    Q_INVOKABLE void search(const QString &query);

Q_SIGNALS:
    void busyChanged();
    void errorStringChanged();

private:
    void setBusy(bool busy);
    void setError(const QString &error);

    DarkMusic::MusicProvider *m_provider;
    bool m_busy = false;
    QString m_error;
    quint64 m_request = 0;
};
