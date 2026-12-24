// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SearchModel.h"

using namespace DarkMusic;

SearchModel::SearchModel(MusicProvider *provider, Library *library, QObject *parent)
    : TrackListModel(library, parent)
    , m_provider(provider)
{
}

void SearchModel::search(const QString &query)
{
    if (query.trimmed().isEmpty()) {
        return;
    }
    if (m_query != query) {
        m_query = query;
        Q_EMIT queryChanged();
    }
    setBusy(true);
    setError({});

    const quint64 request = ++m_request;
    m_provider->searchSongs(query).then(this, [this, request](const Result<TrackList> &result) {
        if (request != m_request) {
            return;
        }
        setBusy(false);
        setTracks(result.value_or(TrackList{}));
        if (!result) {
            setError(result.error().message);
        }
    });
}

void SearchModel::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        Q_EMIT busyChanged();
    }
}

void SearchModel::setError(const QString &error)
{
    if (m_error != error) {
        m_error = error;
        Q_EMIT errorStringChanged();
    }
}
