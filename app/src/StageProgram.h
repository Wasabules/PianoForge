// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/stage_channel.hpp>

#include <juce_core/juce_core.h>

#include <memory>

namespace pf::app {

/// The drawing program (stage/, `pianoforge-stage`) on one of its channels: started when somebody asks for its pictures and nobody
/// makes them, never twice, less and less often when it cannot draw. It ends by itself once nobody watches. The 3D piano has one of
/// these, the 2D piano another.
class StageProgram {
public:
    StageProgram(pf::StageChannel& channel, juce::StringArray options, juce::String what) : link(channel), arguments(std::move(options)), name(std::move(what)) {}

    /// Message thread, a few times a second. `card`: the graphics card asked for, or nothing.
    void poll(const juce::String& card);
    /// Its state in words: starting, the graphics card and its pace, or what is wrong.
    juce::String status() const;

    /// The program, beside this one (or where the build puts it; PIANOFORGE_STAGE names another).
    static juce::File file();

private:
    void start(const juce::String& card);

    pf::StageChannel& link;
    juce::StringArray arguments;
    juce::String name, trouble;
    std::unique_ptr<juce::ChildProcess> process;
    double startedMs = 0.0;
    int failures = 0;
};

} // namespace pf::app
