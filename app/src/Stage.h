// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "AudioHost.h"
#include "Moods.h"
#include "StreamLook.h"

#include <pianoforge/stage_channel.hpp>
#include <pianoforge/stage_film.hpp>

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
    enum class Setting { range, secondsAhead, pitch, alwaysRise, mood, moodLoud, moodForce, moodTour, hands, handsBody, handsOf, skin, undertone, smoothing, lamp, handsIdle };
    double get(Setting s) const;
    void set(Setting s, double value);

    /// The light of the place (pianoforge/stage_lights.hpp): the one chosen (Setting::lamp at 1), or, its `own` at 0, that of
    /// the mood.
    pf::StageLight light() const;
    void setLight(const pf::StageLight&); // chosen, and shown

    /// The moods there are: the stage's, the gallery's, one's own; and those in use, by their keys (Moods.h). The settings keep the
    /// stage's mood they are made from beside them (Setting::mood, moodLoud): a mood that is no longer there leaves that one.
    Moods& moods() noexcept { return library; }
    const StageMoodEntry& mood() const;
    const StageMoodEntry* loud() const; // that comes when it is played hard; none: the same
    void setMood(const juce::String& key);
    void setLoud(const juce::String& key); // nothing: the same
    /// Tunes one, shown at once.
    void tune(const juce::String& key, const pf::StageMood& to);
    /// The light a mood has of its own: that of the stage's mood it is, or the lamps it was given.
    pf::StageLight lightOf(const StageMoodEntry& mood) const;
    void setLightOf(const juce::String& key, const pf::StageLight&); // `own` at 0: the stage's again
    /// It counts the changes of the moods, whoever made them (a file written by hand, a gesture).
    int moodSerial() const noexcept { return serial; }

    /// The tour: the moods the gestures and the keys go through (the stage's: a bit each in Setting::moodTour).
    bool inTour(const StageMoodEntry& mood) const;
    void setInTour(const StageMoodEntry& mood, bool in);
    /// To the next one of the tour (+1) or the one before (-1).
    void stepMood(int way);

    /// The program, beside this one (or where the build puts it; PIANOFORGE_STAGE names another).
    static juce::File program();
    /// Its state in words, for the window: starting, the graphics card and its pace, or what is wrong.
    juce::String status() const;
    pf::StageChannel& channel() noexcept { return link; }

    /// What a film of the player's file would show (VideoExport.h): its notes, its speed, the look as it is now.
    pf::StageFilm film() const;
    /// What a video file is, asked of the program (a tenth of a second); what is wrong with it, or nothing.
    struct Video { int width = 0, height = 0; double fps = 0.0, seconds = 0.0; bool sound = false; };
    static juce::String lookAt(const juce::File& video, Video& out);

private:
    void start();
    pf::StageLook lookNow() const;

    juce::PropertiesFile& settings;
    AudioHost& host;
    StreamLook& look;
    pf::StageChannel& link;
    Moods library;
    int serial = 0;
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
