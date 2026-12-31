// SPDX-License-Identifier: AGPL-3.0-or-later

#include "FlatPanel.h"

#include "Theme.h"

#include <pianoforge/stream_look.hpp>

#include <cmath>

namespace pf::app {

namespace {

const pf::look::Entry* entryOf(const char* key)
{
    return &pf::look::entries()[(std::size_t) pf::look::indexOf(key)];
}

} // namespace

FlatPanel::FlatPanel(FlatPiano& p) : piano(p), view(p.channel())
{
    addAndMakeVisible(view);
    view.onDoubleClick = [this] { toggleFullScreen(); };
    const auto words = [](const char* key) { return juce::String::fromUTF8(entryOf(key)->help); };
    const auto choices = [this, words](juce::ComboBox& box, const char* key, int without) {
        const auto& all = entryOf(key)->choices;
        for (int i = 0; i < (int) all.size(); ++i)
            if (all[(std::size_t) i].value != without)
                box.addItem(juce::String::fromUTF8(all[(std::size_t) i].label.c_str()), i + 1);
        box.setTooltip(words(key));
        box.onChange = [this, &box, key] {
            if (const int at = box.getSelectedId() - 1; at >= 0)
                set(key, entryOf(key)->choices[(std::size_t) at].value);
        };
    };
    for (const auto& s : pf::look::styles())
        style.addItem(juce::String::fromUTF8(s.label.c_str()), s.value + 1);
    style.setTooltip("A whole look at once: its colours, its lights, how its notes are. \"Tiles\" is that of the videos people learn a piece from. It is the stream "
                     "look: a keyboard synchronised with it in OBS takes it too");
    style.onChange = [this] {
        if (const int chosen = style.getSelectedId() - 1; chosen > pf::look::kCustom) {
            pf::look::Values values = piano.look().values();
            pf::look::applyStyle(values, chosen);
            piano.look().setAll(values);
            show();
        }
    };
    choices(notes, "note_shape", -100);
    choices(range, "range", 0); // (from one key to another: two more lists, in the look's own page)
    fall.setTooltip(words("fall"));
    fall.onClick = [this] { set("fall", fall.getToggleState() ? 1.0 : 0.0); };
    const auto dial = [this, words](juce::Slider& s, const char* key, double high, const juce::String& help) {
        const auto* e = entryOf(key);
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        s.setRange(e->min, high, e->step);
        s.setTextValueSuffix(juce::String::fromUTF8(e->suffix));
        s.setTooltip(help.isEmpty() ? words(key) : help);
        s.onValueChange = [this, &s, key] { set(key, s.getValue()); };
    };
    dial(lanes, "lanes", 100.0, {});
    dial(ahead, "trail_seconds", 10.0, "How long a note takes across the picture, down to its key or up from it: less, and the notes go faster and stand further apart");
    shape.addItemList({ "The window's shape", "Wide (16:9)", "Upright (9:16)" }, 1);
    shape.setSelectedId(1, juce::dontSendNotification);
    shape.setTooltip("The picture's shape here. In OBS, the source has its own");
    shape.onChange = [this] { view.shape = shape.getSelectedId() - 1; view.repaint(); };
    look.setTooltip("All the settings of the stream look: the colours of the hands, the lights, the pedals, the chords, the sparkles");
    look.onClick = [this] { if (onLook) onLook(); };
    full.setTooltip("The picture alone over the whole screen (F11, or a double click on it); Escape to come back");
    full.onClick = [this] { toggleFullScreen(); };
    status.setColour(juce::Label::textColourId, theme::dim);
    status.setFont(theme::font(12.0f));
    for (juce::Component* c : std::initializer_list<juce::Component*> { &styleLabel, &style, &fall, &notesLabel, &notes, &lanesLabel, &lanes, &rangeLabel, &range, &aheadLabel, &ahead, &shape, &look, &full, &status })
        addAndMakeVisible(c);
    show();
    setSize(1100, 640);
    startTimerHz(3);
}

void FlatPanel::set(const char* key, double value)
{
    piano.look().set((std::size_t) pf::look::indexOf(key), value);
    style.setSelectedId(pf::look::styleOf(piano.look().values()) + 1, juce::dontSendNotification);
    shown = piano.look().changedMs();
}

void FlatPanel::show()
{
    const auto& v = piano.look().values();
    shown = piano.look().changedMs();
    style.setSelectedId(pf::look::styleOf(v) + 1, juce::dontSendNotification);
    const auto choose = [&v](juce::ComboBox& box, const char* key) {
        const auto& all = entryOf(key)->choices;
        int id = 0;
        for (int i = 0; i < (int) all.size(); ++i)
            if (all[(std::size_t) i].value == (int) std::lround(v.get(key)))
                id = i + 1;
        box.setSelectedId(box.indexOfItemId(id) >= 0 ? id : 0, juce::dontSendNotification);
    };
    choose(notes, "note_shape");
    choose(range, "range");
    range.setTextWhenNothingSelected("a range of your own");
    fall.setToggleState(v.get("fall") >= 0.5, juce::dontSendNotification);
    lanes.setValue(v.get("lanes"), juce::dontSendNotification);
    ahead.setValue(v.get("trail_seconds"), juce::dontSendNotification);
}

void FlatPanel::toggleFullScreen()
{
    auto& desktop = juce::Desktop::getInstance();
    bare = desktop.getKioskModeComponent() == nullptr;
    desktop.setKioskModeComponent(bare ? getTopLevelComponent() : nullptr, false);
    resized();
    view.grabKeyboardFocus();
}

bool FlatPanel::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::F11Key || (bare && key == juce::KeyPress::escapeKey)) {
        toggleFullScreen();
        return true;
    }
    return false;
}

void FlatPanel::timerCallback()
{
    if (!isShowing())
        return;
    status.setText(piano.status(), juce::dontSendNotification);
    if (shown != piano.look().changedMs()) // changed in the look's own page, or in OBS
        show();
}

void FlatPanel::paint(juce::Graphics& g) { g.fillAll(theme::background); }

void FlatPanel::resized()
{
    auto b = getLocalBounds();
    for (juce::Component* c : std::initializer_list<juce::Component*> { &styleLabel, &style, &fall, &notesLabel, &notes, &lanesLabel, &lanes, &rangeLabel, &range, &aheadLabel, &ahead, &shape, &look, &full, &status })
        c->setVisible(!bare);
    if (!bare) {
        auto bar = b.removeFromBottom(68).reduced(8, 4);
        auto first = bar.removeFromTop(30), second = bar.removeFromTop(30);
        first.reduce(0, 1);
        second.reduce(0, 1);
        styleLabel.setBounds(first.removeFromLeft(46));
        style.setBounds(first.removeFromLeft(210).reduced(0, 2));
        first.removeFromLeft(12);
        fall.setBounds(first.removeFromLeft(80));
        first.removeFromLeft(8);
        notesLabel.setBounds(first.removeFromLeft(66));
        notes.setBounds(first.removeFromLeft(90).reduced(0, 2));
        first.removeFromLeft(12);
        lanesLabel.setBounds(first.removeFromLeft(50));
        lanes.setBounds(first.removeFromLeft(160));
        full.setBounds(first.removeFromRight(90).reduced(0, 2));
        first.removeFromRight(6);
        look.setBounds(first.removeFromRight(130).reduced(0, 2));
        rangeLabel.setBounds(second.removeFromLeft(46));
        range.setBounds(second.removeFromLeft(210).reduced(0, 1));
        second.removeFromLeft(12);
        aheadLabel.setBounds(second.removeFromLeft(82));
        ahead.setBounds(second.removeFromLeft(170));
        second.removeFromLeft(12);
        shape.setBounds(second.removeFromLeft(150).reduced(0, 1));
        second.removeFromLeft(12);
        status.setBounds(second);
    }
    view.setBounds(b);
}

} // namespace pf::app
