// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../Stage.h"
#include "LampPalette.h"
#include "SkinPalette.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace pf::app {

/// The "3D piano" window: the stage's pictures, asked for at the display's pace and at the view's size in the screen's
/// own pixels (while OBS asks too, OBS's pictures, fitted), over a bar with the settings of its own. A double click
/// (or F11) fills the screen, the bar put away; Escape comes back. Nothing is drawn while it is hidden.
class StagePanel final : public juce::Component, private juce::Timer {
public:
    explicit StagePanel(Stage& stage);
    ~StagePanel() override;

    std::function<void()> onColours; // the button to the colours and lights (the stream look's)

    void resized() override;
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void reload(); // the mood changed elsewhere (a piano gesture)

private:
    class View;
    void timerCallback() override; // the status line
    void toggleFullScreen();
    void chooseTour();
    void showHands(); // the dial of what they are made of
    void addDial(juce::Slider& s, juce::Label& l, const juce::String& name, Stage::Setting setting, double low, double high, double step,
                 const juce::String& suffix, const juce::String& help);

    Stage& stage;
    std::unique_ptr<View> view;
    juce::ComboBox mood, loud, range, shape, handsOf, smoothing;
    juce::Label moodLabel { {}, "Mood" }, loudLabel { {}, "When loud" }, rangeLabel { {}, "Keys" }, aheadLabel, pitchLabel, smoothingLabel { {}, "Smoothing" }, lampLabel { {}, "Lamps" }, status;
    juce::Slider ahead, pitch, force, handsBody;
    SkinButton skin;
    LampButton lamp;
    juce::ToggleButton rise { "Always rising" }, hands { "Hands" };
    juce::TextButton colours { "Colours and lights..." }, tour { "Tour..." }, full { "Full screen" };
    bool bare = false; // full screen: the picture alone
};

} // namespace pf::app
