// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "OfflineRender.h"
#include "PipedProcess.h"

#include <pianoforge/stage_film.hpp>

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace pf::app {

/// A film of the 3D piano, with its sound, made beside what is being played: the sound first, rendered as an export's, then the
/// pictures, drawn by the stage's program (pianoforge-stage --job) and written with that sound by FFmpeg, which PianoForge does not
/// bring with it: it says whether it is there, and how to have it.
class VideoExport {
public:
    struct Job {
        SoundRender sound;   // (its format and its target are seen to here)
        pf::StageFilm film;  // (its files too)
        juce::File target;
    };
    struct Result {
        bool ok = false, stopped = false;
        juce::String trouble;
        juce::File file;
    };
    /// What there is on this computer to write one with.
    struct Tools {
        bool there = false;
        juce::String encoder; // "h264_nvenc"
    };

    ~VideoExport();

    /// Message thread. `done` is called there too, unless this has gone.
    void start(Job job, std::function<void(const Result&)> done);
    void stop() { cancel = true; }
    bool running() const noexcept { return busy.load(); }
    /// Where it is, 0 to 1, and in words: what is being made, and about how long it still takes.
    float progress() const noexcept { return share.load(); }
    juce::String words() const;

    /// The same, waited for here (a test).
    Result make(Job& job);

    /// Asked of the stage's program, in the background; `then` on the message thread.
    void lookForTools(std::function<void(const Tools&)> then);
    static Tools toolsHere(); // a second, waited for
    static juce::String howToInstall(); // FFmpeg, on this system

private:
    void say(const juce::String& text);

    std::thread worker, looker;
    std::atomic<bool> busy { false }, cancel { false };
    std::atomic<float> share { 0.0f };
    mutable std::mutex lock;
    juce::String now;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true); // (message thread)
};

} // namespace pf::app
