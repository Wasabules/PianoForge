// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <thread>

namespace pf::app {

/// Another program run beside PianoForge, talked to line by line: what it prints comes as lines on a thread of its own,
/// lines are written to its input (juce::ChildProcess only reads). What it says on its error output goes to a log file.
/// It ends with PianoForge: its input closes, and it is killed, with the programs it started, when this goes.
class PipedProcess {
public:
    struct Options {
        juce::StringArray command;                    // the program (a path, or a name looked up in PATH), its arguments
        juce::StringPairArray environment;            // added to PianoForge's own
        juce::File log;                               // its error output (written over); none: dropped
        std::function<void(const juce::String&)> onLine; // each line, on the reading thread
        std::function<void()> onEnd;                  // its output closed (it ended), on the reading thread
    };

    PipedProcess();
    ~PipedProcess(); // kills it if it still runs, and waits for the reading thread
    /// Starts it, below PianoForge's own priority. Returns an error, or an empty string.
    juce::String start(Options options);
    /// Writes a line to its input; false when it takes none any more. One thread at a time.
    bool write(const juce::String& line);
    void kill();
    bool running() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    std::thread reader;
};

} // namespace pf::app
