// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "AudioHost.h"
#include "StreamLook.h"

#include <pianoforge/stage_channel.hpp>

#include <juce_data_structures/juce_data_structures.h>

#include <cstdint>
#include <memory>

namespace pf::app {

/// The 3D piano's side here (stage/, a program of its own beside this one: pianoforge-stage): what it needs of the
/// music and of the look goes into its channel, and it is started whenever someone asks for its pictures (the window
/// of the View, the OBS plugin's source). It ends by itself when nobody does.
class Stage {
public:
    Stage(juce::PropertiesFile& settings, AudioHost& host, StreamLook& look);

    ~Stage() { link.appLeaves(); }

    /// Message thread, ten times a second.
    void poll();

    /// The settings of its own (beside the stream look's colours and lights), kept in the application's.
    enum class Setting { range, secondsAhead, pitch, alwaysRise, mood, moodLoud, moodForce, moodTour, hands, handsBody, handsOf, skin, undertone, smoothing, lamp };
    double get(Setting s) const;
    void set(Setting s, double value);

    /// The light of the place (pianoforge/stage_lights.hpp): the one chosen (Setting::lamp at 1), or, its `own` at 0, that of
    /// the mood.
    pf::StageLight light() const;
    void setLight(const pf::StageLight&); // chosen, and shown

    /// The moods, in the order of the stage's own list (stage/src/scene.hpp, Mood).
    static const juce::StringArray& moodNames();
    /// The tour: the moods the gestures and the keys go through (a bit each in Setting::moodTour).
    bool inTour(int mood) const;
    void setInTour(int mood, bool in);
    /// To the next one of the tour (+1) or the one before (-1).
    void stepMood(int way);

    /// The program, beside this one (or where the build puts it; PIANOFORGE_STAGE names another).
    static juce::File program();
    /// Its state in words, for the window: starting, the graphics card and its pace, or what is wrong.
    juce::String status() const;
    pf::StageChannel& channel() noexcept { return link; }

private:
    void start();
    pf::StageLook lookNow() const;

    juce::PropertiesFile& settings;
    AudioHost& host;
    StreamLook& look;
    pf::StageChannel& link;
    pf::StageLook sent;
    bool everSent = false;
    // What the score sent was made of.
    std::shared_ptr<const pf::MidiSequence> sequence;
    std::uint64_t parts[2] {};
    int transpose = 0, improvised = 0;
    bool fromImproviser = false;
    std::unique_ptr<juce::ChildProcess> process;
    double startedMs = 0.0;
    int failures = 0;
    juce::String trouble;
};

} // namespace pf::app
