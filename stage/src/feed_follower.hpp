// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/audio_feed.hpp>

#include <cstdint>

namespace pf::stage {

/// PianoForge's feed: its rate, and the events of the keys, into who keeps what is played (setRate, reset, add).
class FeedFollower {
public:
    template <typename Player> void follow(Player& player)
    {
        const std::uint64_t now = pf::feedClockNs();
        if (!feed.isOpen()) {
            if (now - lastTry < 500'000'000ull)
                return;
            lastTry = now;
            if (!feed.open())
                return;
        }
        pf::AudioFeedReader::Format format;
        if (!feed.format(format) || format.sampleRate == 0)
            return;
        if (format.session != current) { // the device opened again: another clock
            current = format.session;
            player.setRate(format.sampleRate);
            player.reset();
            next = feed.eventsWritten();
        }
        pf::FeedEvent events[256];
        for (int guard = 0; guard < 32; ++guard) {
            const int n = feed.readEvents(next, events, 256);
            if (n < 0) { // fell behind (the machine slept): from now on
                player.reset();
                next = feed.eventsWritten();
                continue;
            }
            player.add(events, n);
            next += (std::uint64_t) n;
            if (n < 256)
                break;
        }
    }

    /// The sound that is heard, `frames` before the frame `until`, stereo; how many were had.
    int heard(double until, float* samples, int frames)
    {
        return feed.isOpen() && until > (double) frames ? std::max(0, feed.read(pf::FeedMix::heard, (std::uint64_t) until - (std::uint64_t) frames, samples, frames)) : 0;
    }

private:
    pf::AudioFeedReader feed;
    std::uint64_t lastTry = 0, current = ~0ull, next = 0;
};

} // namespace pf::stage
