// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../Stage.h"
#include "Palette.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace pf::app {

/// The mood shown, taken apart beside its picture: every number it can be tuned by (pianoforge/stage_mood.hpp has the table, by
/// headings), each seen at once in the picture; and what makes it one of one's own: saved under a name, a picture or a place put in it,
/// sent to others in a file, or one of theirs opened.
class MoodEditor final : public juce::Component {
public:
    explicit MoodEditor(Stage& stage);
    ~MoodEditor() override;

    std::function<void()> onChange; // another mood is shown, or its name

    void reload();
    void resized() override;
    void paint(juce::Graphics&) override;

    /// Opens a mood somebody made (a .pfmood file); asks first when it brings a program for the graphics card.
    void openFile(const juce::File&);
    static bool isMoodFile(const juce::String& name) { return name.endsWithIgnoreCase(".pfmood") || name.endsWithIgnoreCase(".zip"); } // (a site may take only the second)

    static constexpr int kWidth = 336;

private:
    struct Row;
    class Rows;
    void put(const pf::StageMoodNumber&, float value);
    void refresh();
    void saveAs(std::function<void()> then = {});
    void needOwn(std::function<void()> then); // what brings files has to be one's own
    void showMenu();
    void describe();
    void exportFile();
    void chooseFile();
    void choosePicture();
    void chooseVideo();
    void startPlace();
    void removeMood();
    void went(const juce::String& trouble); // said, when there is one
    void changedMood();
    const StageMoodEntry& shown() const { return stage.mood(); }

    Stage& stage;
    std::unique_ptr<Rows> rows;
    juce::Viewport view;
    juce::Label name, about;
    juce::TextButton save { "Save as..." }, reset { "Original" }, more { "More..." };
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace pf::app
