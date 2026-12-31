// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <algorithm>

namespace pf::app {

/// How many frames the device asks for at once, when it hands them to the callback in several blocks: a PipeWire graph that runs
/// at its own 1024 frames asks a block of 128 for them eight times in a row, then waits 21 ms. Set around these calls, on their own
/// thread; 0 elsewhere: a block is all that is asked.
inline thread_local int framesAskedAtOnce = 0;

/// Whether the sound is there in time, callback after callback (audio thread; plain arithmetic). What counts is all that the
/// device asks at once: the wait between two such cycles is not a dropout, nor is a block longer than itself when the others make up for
/// it. Told by the block alone, a healthy output at 1024 frames counted 47 dropouts a second.
class CycleMeter {
public:
    struct Seen {
        bool whole = false;   // the cycle ends with this callback, and what follows is known...
        double seconds = 0.0; // ...how long it lasts
        float used = 0.0f;    // ...how much of that it took
        bool late = false;    // ...more than all of it: the device missed audio
        bool gap = false;     // (at its first callback) it was called long after the last cycle: the driver or the system held it back
    };

    /// Seconds of any clock. `allowance`: the longest gap that the device's own buffer covers.
    Seen after(double start, double end, int frames, int askedAtOnce, double rate, double allowance) noexcept
    {
        Seen s;
        if (done == 0) {
            // (a late cycle delays the next one too: that gap is the same dropout, counted once)
            s.gap = before > 0.0 && !wasLate && start - began > std::max(1.5 * before, allowance) + 0.002;
            began = start;
        }
        done += frames;
        if (done < askedAtOnce)
            return s;
        s.whole = true;
        s.seconds = done / std::max(rate, 1.0);
        s.used = (float) ((end - began) / std::max(s.seconds, 1e-9));
        s.late = wasLate = s.used > 1.0f;
        before = s.seconds;
        done = 0;
        return s;
    }

    void reset() noexcept { *this = {}; }

private:
    double began = 0.0, before = 0.0; // the cycle under way, and how long the last one lasts (0: none yet)
    int done = 0;
    bool wasLate = false;
};

} // namespace pf::app
