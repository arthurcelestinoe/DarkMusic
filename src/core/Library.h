#pragma once

#include "Track.h"

#include <QObject>

namespace DarkMusic
{

//! The user's own data: favourites and listening history.
//! Synchronous: implementations are expected to be local and fast.
class Library : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual bool isFavorite(const QString &videoId) const = 0;
    virtual void setFavorite(const Track &track, bool favorite) = 0;
    //! Most recently added first.
    virtual TrackList favorites() const = 0;

    virtual void recordPlay(const Track &track) = 0;
    //! Distinct tracks, most recently played first.
    virtual TrackList recentlyPlayed(int limit = 100) const = 0;

Q_SIGNALS:
    void favoritesChanged();
    void historyChanged();
};

} // namespace DarkMusic
