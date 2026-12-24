// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PlayQueue.h"

#include <QRandomGenerator>

#include <algorithm>
#include <numeric>
#include <utility>

namespace DarkMusic
{

void PlayQueue::start(TrackList tracks, int index, bool shuffle, QRandomGenerator *random)
{
    m_tracks = std::move(tracks);
    m_shuffled = shuffle;
    m_order.resize(m_tracks.size());
    std::iota(m_order.begin(), m_order.end(), 0);
    if (m_tracks.isEmpty()) {
        m_position = -1;
        return;
    }
    if (!random) {
        random = QRandomGenerator::global();
    }

    if (shuffle) {
        std::shuffle(m_order.begin(), m_order.end(), *random);
        if (index >= 0 && index < m_tracks.size()) {
            // The chosen track first, the rest in random order.
            std::iter_swap(m_order.begin(), std::find(m_order.begin(), m_order.end(), index));
        }
        m_position = 0;
    } else {
        m_position = std::clamp(index, 0, int(m_tracks.size()) - 1);
    }
}

void PlayQueue::clear()
{
    start({}, -1, false);
}

void PlayQueue::setShuffled(bool shuffle, QRandomGenerator *random)
{
    if (shuffle != m_shuffled) {
        start(std::exchange(m_tracks, {}), m_order.value(m_position, -1), shuffle, random);
    }
}

TrackList PlayQueue::inPlayOrder() const
{
    TrackList result;
    result.reserve(m_order.size());
    for (const int index : m_order) {
        result.append(m_tracks.at(index));
    }
    return result;
}

const Track *PlayQueue::current() const
{
    return m_position >= 0 && m_position < size() ? &m_tracks.at(m_order.at(m_position)) : nullptr;
}

const Track *PlayQueue::upcoming() const
{
    return hasNext() ? &m_tracks.at(m_order.at(m_position + 1)) : nullptr;
}

bool PlayQueue::next()
{
    if (!hasNext()) {
        return false;
    }
    ++m_position;
    return true;
}

bool PlayQueue::previous()
{
    if (!hasPrevious()) {
        return false;
    }
    --m_position;
    return true;
}

bool PlayQueue::jumpTo(int position)
{
    if (position < 0 || position >= size()) {
        return false;
    }
    m_position = position;
    return true;
}

} // namespace DarkMusic
