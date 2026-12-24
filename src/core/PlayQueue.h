// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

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
    //! Changes the order while playing. The current track stays; shuffled, all
    //! the others follow it.
    void setShuffled(bool shuffle, QRandomGenerator *random = nullptr);

    bool isEmpty() const { return m_order.isEmpty(); }
    bool isShuffled() const { return m_shuffled; }
    const TrackList &tracks() const { return m_tracks; }
    //! The tracks as they will play; position() is an index into this.
    TrackList inPlayOrder() const;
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
    //! Moves to a position in play order; false if there is none.
    bool jumpTo(int position);

private:
    TrackList m_tracks;
    QList<int> m_order; //!< indexes into m_tracks, in play order
    int m_position = -1;
    bool m_shuffled = false;
};

} // namespace DarkMusic
