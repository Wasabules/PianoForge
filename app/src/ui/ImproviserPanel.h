// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../Improviser.h"
#include "Theme.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <mutex>

namespace pf::app {

/// Player > Autopilot: the engine that improvises (any of those the folders hold: Improvisers.h), what it goes on from,
/// how it plays (followed while it plays), and the engines' installation, with their licence shown before anything is
/// downloaded.
class ImproviserPanel final : public juce::Component, private juce::Timer {
public:
    enum class From { lastPlayed = 1, midiFile, nothing };

    ImproviserPanel(Improviser& improviser, juce::PropertiesFile& settings);
    ~ImproviserPanel() override;

    /// What to go on from, asked of the application when starting; `error` filled when there is nothing.
    std::function<Improviser::Prompt(From from, juce::String& error)> onPrompt;
    std::function<void()> onStarted;

    void refreshEngines();     // the folders read again
    void toggle();             // start, or stop (the menu's shortcut)

    void paint(juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    void timerCallback() override;
    void showEngine();
    const ImproviserInfo* selected() const;
    void begin();
    void say(const juce::String& text, juce::Colour colour);
    Improviser::Controls controls() const;
    void installOrRemove();
    void runManager(const juce::String& action, const ImproviserInfo& engine);

    Improviser& improviser;
    juce::PropertiesFile& settings;
    std::vector<ImproviserInfo> engines;
    juce::StringArray problems;

    juce::ComboBox engineList, from;
    juce::Label engineLabel { {}, "Engine" }, fromLabel { {}, "Goes on from" }, description, license, status, note;
    juce::TextButton install { "Install..." }, folder { "Engines folder" }, again { "Refresh" };
    juce::HyperlinkButton homepage { "Its page", {} };
    struct Dial {
        juce::Label label, low, high;
        juce::Slider slider;
    };
    std::array<Dial, 3> dials; // density, loudness, variety
    juce::TextButton start { "Start" }, finish { "Finish" }, stop { "Stop" };
    juce::Rectangle<int> engineArea, playArea;

    // manage.py at work.
    std::unique_ptr<PipedProcess> manager;
    juce::String managedName;
    std::mutex managerMutex;   // what follows, written by its reading thread
    juce::String managerText, managerError;
    double managerProgress = -1.0;
    bool managerDone = false;
    double progress = -1.0;
    juce::ProgressBar progressBar { progress };
    juce::String fixedStatus;  // an error, until the next start
    juce::Colour fixedColour;
};

} // namespace pf::app
