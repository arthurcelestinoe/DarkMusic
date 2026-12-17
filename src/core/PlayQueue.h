#pragma once

#include "Track.h"

#include <QList>

class QRandomGenerator;

namespace DarkMusic
{

//! What plays next: a snapshot of a track list plus a play order (straight or
//! shuffled). Pure logic, no playback.
class PlayQueue
{
public:
    //! Starts at `index`. Shuffled, that track still plays first; a negative
    //! index picks a random first track.
    void start(TrackList tracks, int index, bool shuffle, QRandomGenerator *random = nullptr);
    void clear();

    bool isEmpty() const { return m_order.isEmpty(); }
    bool isShuffled() const { return m_shuffled; }
    const TrackList &tracks() const { return m_tracks; }
    //! Position in play order, -1 when empty.
    int position() const { return m_position; }
    int size() const { return int(m_order.size()); }

    const Track *current() const;
    //! The track next() would move to, if any.
    const Track *upcoming() const;
    bool hasNext() const { return m_position + 1 < size(); }
    bool hasPrevious() const { return m_position > 0; }
    //! Moves on; false (and no move) at the end.
    bool next();
    bool previous();

private:
    TrackList m_tracks;
    QList<int> m_order; //!< indexes into m_tracks, in play order
    int m_position = -1;
    bool m_shuffled = false;
};

} // namespace DarkMusic
