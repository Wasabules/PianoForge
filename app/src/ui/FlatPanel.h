// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../FlatPiano.h"
#include "PictureView.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace pf::app {

/// The "2D piano" window: the flat keyboard and its notes, as the OBS plugin draws them, without OBS; over a bar with what one changes
/// most of the stream look, which the two share (the whole of it is a button away). A double click (or F11) fills the screen, the bar
/// put away; Escape comes back. Nothing is drawn while it is hidden.
class FlatPanel final : public juce::Component, private juce::Timer {
public:
    explicit FlatPanel(FlatPiano& piano);

    std::function<void()> onLook; // the button to all of the look (the stream look's page)

    void resized() override;
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void timerCallback() override; // the status line, and the look when it was changed elsewhere
    void toggleFullScreen();
    void show();                   // the controls brought to the look
    void set(const char* key, double value);

    FlatPiano& piano;
    PictureView view;
    juce::Label styleLabel { {}, "Style" }, notesLabel { {}, "Notes of" }, lanesLabel { {}, "Lanes" }, rangeLabel { {}, "Keys" }, aheadLabel { {}, "Seen ahead" }, status;
    juce::ComboBox style, notes, range, shape;
    juce::ToggleButton fall { "Falling" };
    juce::Slider lanes, ahead;
    juce::TextButton look { "All of the look..." }, full { "Full screen" };
    std::uint64_t shown = 0; // the look's last edit that the controls show
    bool bare = false;       // full screen: the picture alone
};

} // namespace pf::app
