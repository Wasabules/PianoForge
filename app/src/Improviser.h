// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "ImproviserPlayer.h"
#include "Improvisers.h"
#include "PipedProcess.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <memory>
#include <mutex>

namespace pf::app {

/// The autopilot: an improvising engine (Improvisers.h) run beside PianoForge, asked for a piece, and what it writes
/// handed to the ImproviserPlayer. The protocol is lines of JSON, both ways (improvisers/README.md). The engine stays
/// loaded between two pieces, and for five minutes after the last. Message thread, but for the lines received.
class Improviser final : private juce::Timer {
public:
    explicit Improviser(ImproviserPlayer& p) : player(p) {}
    ~Improviser() override { shutdown(); }

    struct Controls {
        float density = 0.5f, loudness = 0.5f, variety = 0.5f; // 0 to 1
        bool operator==(const Controls&) const = default;
    };
    /// What the piece goes on from: notes and pedal timed in seconds, up to `length` where the new music starts.
    struct Prompt {
        juce::MidiMessageSequence sequence;
        double length = 0.0;
        bool heard = false; // played first, the new music following it (else it has been heard already)
    };

    /// Starts a piece (the one playing is dropped). Returns an error, or an empty string.
    juce::String start(const ImproviserInfo& engine, const Prompt& prompt, const Controls& controls, int seed);
    void stop();                       // at once
    void finish();                     // the engine brings it to its end (one that cannot is stopped)
    void setControls(const Controls& c);
    void shutdown();                   // the engine closed too
    void refresh();                    // tells the engine what is heard; its own timer does it

    enum class State { off, loading, writing, playing, waiting, finishing, failed };
    State state() const;
    /// For the window: "Loading the model...", "Playing 0:42, 6 s written ahead"...
    juce::String status() const;
    juce::String engineId() const { return running.id; }
    static juce::File logFile();

    /// The notes and sustain pedal of `sequence` in its last `seconds` before `length`, as a start message holds them.
    static juce::var promptMessage(const Prompt& prompt, double seconds = 90.0);

private:
    void timerCallback() override { refresh(); }
    void received(const juce::String& line);
    bool send(const juce::var& message);

    ImproviserPlayer& player;
    std::unique_ptr<PipedProcess> process;
    ImproviserInfo running;
    Controls sent;
    double leadIn = 0.0;               // the prompt heard first: the new music's 0 in the player's time
    bool finishAsked = false;
    double idleSince = 0.0;

    // Shared with the reading thread.
    mutable std::mutex mutex;
    int asked = 0;                     // the player's piece, 0: none
    int answering = 0;                 // the piece the lines received belong to
    double writtenFrom = 0.0;          // leadIn, for the reading thread
    bool ready = false, ended = true, closed = false;
    juce::String note, error;          // the engine's status, and what went wrong
};

} // namespace pf::app
