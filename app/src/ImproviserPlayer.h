// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/stage_channel.hpp>

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

namespace pf::app {

/// Plays, to the sample, music that is still being written: an improvising engine (Improviser.h) adds notes a few
/// seconds ahead of what is heard and says up to when it has written everything. Its clock runs over what is written;
/// when the engine falls behind, it waits (the piano rings on) until there is enough again, and asks for more each time.
/// The audio thread takes no lock: a queue between the two, each event with the piece it belongs to.
class ImproviserPlayer {
public:
    // --- Any thread but the audio one -----------------------------------------------------------------------------------
    /// A new piece, from 0; what was playing is released. Returns its number (the first is 1).
    int begin();
    void stop(); // the piece dropped, its notes and pedal released
    /// Of the piece `number` (ignored when it is no longer the one playing).
    void note(int number, double t, double duration, int key, int velocity);
    void pedal(int number, double t, int value);
    /// Everything before t has been given.
    void written(int number, double t);
    /// No more will come: it plays to its last note.
    void end(int number);

    bool isPlaying() const noexcept { return piece.load() != 0; }
    bool isWaiting() const noexcept { return waiting.load(); }
    double position() const noexcept { return heard.load(); }
    double writtenTo() const noexcept { return complete.load(); }
    int waits() const noexcept { return waitCount.load(); } // how many times the engine fell behind, this piece
    /// For a display: the notes given of the piece playing (those over for a while left out), ascending, when they
    /// changed since `serial` (then updated).
    bool notes(int& serial, std::vector<pf::StageNote>& out);
    static constexpr double kMostAhead = 8.0;               // seconds written ahead that are always enough to go on

    // --- Audio thread -------------------------------------------------------------------------------------------------
    /// Adds the events of `numSamples` frames, frame f at offset + f x stride, as MidiFilePlayer::render does.
    void render(juce::MidiBuffer& midi, int numSamples, double sampleRate, int stride = 1, int offset = 0) noexcept;

private:
    struct Event {
        double t = 0.0;
        int piece = 0;
        std::uint8_t status = 0, data1 = 0, data2 = 0;
        int order() const noexcept { return status == 0x80 ? 0 : status == 0xB0 ? 1 : 2; } // at the same time
    };
    void add(const Event& e);
    void hand(double upTo); // the pending events before upTo to the queue; `complete` as far as they went

    std::mutex mutex;            // the writers' side
    std::vector<Event> pending;  // a heap, the earliest first
    int writing = 0;             // the piece being written (0: none)
    double lastEvent = 0.0;
    std::vector<pf::StageNote> given; // the piece's notes, for the display
    int givenSerial = 1;

    static constexpr int kQueue = 16384;
    juce::AbstractFifo fifo { kQueue };
    std::array<Event, kQueue> queue {};
    std::atomic<int> piece { 0 }, waitCount { 0 };
    std::atomic<double> complete { 0.0 }, heard { 0.0 };
    std::atomic<bool> finished { false }, waiting { false };

    // Audio thread.
    void release(juce::MidiBuffer& midi, int at) noexcept;
    int current = 0;
    double clock = 0.0, wanted = 0.0;
    bool started = false;
    std::array<std::uint8_t, 128> sounding {};
    bool pedalDown = false;
};

} // namespace pf::app
