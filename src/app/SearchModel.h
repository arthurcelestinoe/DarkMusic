#pragma once

#include "core/MusicProvider.h"

#include <QAbstractListModel>
#include <QtQmlIntegration>

class SearchModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.search")
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    enum Role {
        VideoIdRole = Qt::UserRole + 1,
        TitleRole,
        ArtistsRole,
        AlbumRole,
        DurationRole,
        ThumbnailRole,
    };

    explicit SearchModel(DarkMusic::MusicProvider *provider, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool busy() const { return m_busy; }
    QString errorString() const { return m_error; }

    Q_INVOKABLE void search(const QString &query);
    const DarkMusic::Track &trackAt(int row) const { return m_tracks.at(row); }

Q_SIGNALS:
    void busyChanged();
    void errorStringChanged();

private:
    void setBusy(bool busy);
    void setError(const QString &error);

    DarkMusic::MusicProvider *m_provider;
    DarkMusic::TrackList m_tracks;
    bool m_busy = false;
    QString m_error;
    quint64 m_request = 0;
};
