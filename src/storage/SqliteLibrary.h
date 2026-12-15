#pragma once

#include "Database.h"
#include "core/Library.h"

namespace DarkMusic::Storage
{

class SqliteLibrary : public Library
{
    Q_OBJECT
public:
    explicit SqliteLibrary(Database *database, QObject *parent = nullptr);

    bool isFavorite(const QString &videoId) const override;
    void setFavorite(const Track &track, bool favorite) override;
    TrackList favorites() const override;

    void recordPlay(const Track &track) override;
    TrackList recentlyPlayed(int limit = 100) const override;

private:
    void upsertTrack(const Track &track);
    TrackList queryTracks(const QString &sql, const QVariantList &bindings) const;

    Database *m_database;
};

} // namespace DarkMusic::Storage
