// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CatalogSearchModel.h"

using namespace DarkMusic;

CatalogSearchModel::CatalogSearchModel(MusicProvider *provider, CatalogItem::Kind kind, QObject *parent)
    : CatalogListModel(parent)
    , m_provider(provider)
    , m_kind(kind)
{
}

void CatalogSearchModel::search(const QString &query)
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
    m_provider->searchCatalog(query, m_kind).then(this, [this, request](const Result<CatalogItemList> &result) {
        if (request != m_request) {
            return; // a newer search is on its way
        }
        setBusy(false);
        setItems(result.value_or(CatalogItemList{}));
        if (!result) {
            setError(result.error().message);
        }
    });
}

void CatalogSearchModel::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        Q_EMIT busyChanged();
    }
}

void CatalogSearchModel::setError(const QString &error)
{
    if (m_error != error) {
        m_error = error;
        Q_EMIT errorStringChanged();
    }
}
