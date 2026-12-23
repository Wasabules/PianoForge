// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../AudioHost.h"
#include "../Stage.h"
#include "../VideoExport.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace pf::app {

/// "Make a video": the player's file as the 3D piano shows it and as it is heard, in one file, for YouTube, for an upright
/// screen, or for a video editor (nothing behind, or one colour). It is made in the background, whatever is played meanwhile.
class VideoPanel final : public juce::Component, private juce::Timer {
public:
    VideoPanel(Stage& stage, AudioHost& host, juce::PropertiesFile& settings);

    /// The player's file as it is heard now (the engine, its settings, the room), or why not.
    std::function<SoundRender(juce::String& error)> sound;
    std::function<void(const VideoExport::Result&)> onDone;

    bool running() const noexcept { return video.running(); }
    float progress() const noexcept { return video.progress(); }
    void stop() { video.stop(); }
    /// What the button does once the file is chosen: made as the window is set.
    void make(const juce::File& target);

    void resized() override;
    void paint(juce::Graphics&) override;
    void visibilityChanged() override;

private:
    struct Row { std::unique_ptr<juce::Label> label; juce::Component* with; };
    void timerCallback() override;
    void addList(juce::ComboBox&, const juce::String& name, const char* key, int fallback, const juce::StringArray& items, const juce::String& help);
    void look();
    void refresh();
    void chooseFile();
    double length() const; // of the piece as it is played, seconds; 0: nothing to film
    juce::String title() const;

    Stage& stage;
    AudioHost& host;
    juce::PropertiesFile& settings;
    VideoExport video;
    VideoExport::Tools tools;
    bool looked = false, looking = false;
    std::vector<Row> rows;
    juce::ComboBox format, rate, behind, passage;
    juce::ToggleButton blur { "Motion blur, as a camera's" };
    juce::Slider clip;
    juce::String clipOf; // the video of the mood, as it was looked at
    bool clipHeard = false;
    juce::Label words;
    double share = 0.0;
    juce::ProgressBar bar { share };
    juce::TextButton go { "Make the video..." }, show { "Show it in its folder" };
    juce::File made;
    juce::String outcome;
    juce::Colour outcomeColour;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace pf::app
