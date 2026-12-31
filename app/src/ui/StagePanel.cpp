// SPDX-License-Identifier: AGPL-3.0-or-later

#include "StagePanel.h"

#include "Theme.h"

#include <pianoforge/audio_feed.hpp>

#include <cmath>
#include <cstring>

namespace pf::app {

/// The picture. The feed's clock is read here as any reader of it would: the picture asked for shows the instant of the
/// sound at the display's next refresh.
class StagePanel::View final : public juce::Component {
public:
    explicit View(StagePanel& p) : panel(p)
    {
        setOpaque(true);
        setWantsKeyboardFocus(true);
    }

    int shape = 0; // 0 the window's, 1 16:9, 2 9:16

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::black);
        if (!image.isValid())
            return;
        // One pixel of the picture on one of the screen when the picture was made for this view, else fitted.
        const float scale = displayScale();
        const auto area = placed();
        const float s = std::min((float) area.getWidth() / (float) image.getWidth(), (float) area.getHeight() / (float) image.getHeight());
        const bool same = std::abs(s * scale - 1.0f) < 0.004f;
        const float used = same ? 1.0f / scale : s;
        const float w = (float) image.getWidth() * used, h = (float) image.getHeight() * used;
        g.setImageResamplingQuality(same ? juce::Graphics::lowResamplingQuality : juce::Graphics::mediumResamplingQuality);
        g.drawImageTransformed(image, juce::AffineTransform::scale(used).translated(std::round(((float) getWidth() - w) * 0.5f * scale) / scale,
                                                                                    std::round(((float) getHeight() - h) * 0.5f * scale) / scale));
    }

    void mouseDoubleClick(const juce::MouseEvent&) override { panel.toggleFullScreen(); }

private:
    float displayScale() const
    {
        const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        return d != nullptr ? (float) d->scale : 1.0f;
    }

    juce::Rectangle<int> placed() const
    {
        const auto b = getLocalBounds();
        if (shape == 0)
            return b;
        const double r = shape == 1 ? 16.0 / 9.0 : 9.0 / 16.0;
        const int w = std::min(b.getWidth(), (int) (b.getHeight() * r)), h = std::min(b.getHeight(), (int) (b.getWidth() / r));
        return b.withSizeKeepingCentre(w, h);
    }

    void refresh()
    {
        if (!isShowing())
            return;
        auto& channel = panel.stage.channel();
        pf::StageChannel::Picture p;
        if (channel.newest(serial, p)) {
            if (image.getWidth() != (int) p.width || image.getHeight() != (int) p.height)
                image = juce::Image(juce::Image::RGB, (int) p.width, (int) p.height, false, juce::SoftwareImageType());
            juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);
            const auto* from = p.pixels;
            for (int y = 0; y < data.height; ++y) {
                auto* to = data.getLinePointer(y);
                for (int x = 0; x < data.width; ++x, from += 4, to += data.pixelStride)
                    std::memcpy(to, from, 3); // blue, green, red: JUCE's order on every desktop system but the Mac's
#if JUCE_MAC
                to = data.getLinePointer(y);
                for (int x = 0; x < data.width; ++x, to += data.pixelStride)
                    std::swap(to[0], to[2]);
#endif
            }
            repaint();
        }

        // The feed's clock, smoothed: the audio device gives its blocks by bursts.
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, dt = juce::jlimit(0.0, 0.1, now - last);
        last = now;
        if (!feed.isOpen())
            feed.open();
        pf::AudioFeedReader::Format format;
        std::uint64_t frames = 0, ns = 0;
        if (feed.isOpen() && feed.format(format) && feed.clock(frames, ns)) {
            const double rate = format.sampleRate, there = (double) frames + (double) (pf::feedClockNs() - ns) * 1e-9 * rate;
            clock += dt * rate;
            clock += (std::abs(there - clock) > 0.05 * rate ? 1.0 : 0.05) * (there - clock);
        }
        const float scale = displayScale();
        const auto area = placed();
        // (Past the channel's most pixels, a smaller picture of the same shape.)
        const double wide = area.getWidth() * scale, tall = area.getHeight() * scale;
        const double fit = std::min(1.0, std::sqrt((double) pf::StageChannel::kMaxPixels / std::max(1.0, wide * tall)));
        pf::StageChannel::Request ask;
        ask.width = (std::uint32_t) (wide * fit);
        ask.height = (std::uint32_t) (tall * fit);
        ask.feedFrame = clock;
        channel.ask(pf::StageChannel::window, ask);
    }

    StagePanel& panel;
    juce::Image image;
    std::uint64_t serial = 0;
    pf::AudioFeedReader feed;
    double clock = 0.0, last = 0.0;
    juce::VBlankAttachment vblank { this, [this] { refresh(); } };
};

StagePanel::StagePanel(Stage& s) : stage(s), view(std::make_unique<View>(*this)), editor(s), skin(s), lamp(s)
{
    addAndMakeVisible(*view);
    mood.setTooltip("What the notes are made of, what a strike throws up, and the place behind the keyboard. The colours of the two hands stay "
                    "the stream look's. In OBS too");
    mood.onChange = [this] {
        stage.setMood(keys[mood.getSelectedId() - 1]);
        reload();
    };
    customise.setTooltip("Tunes the mood shown, beside its picture: what flies, the waves, the place behind, the lights. Makes one of your own of it, with a "
                         "picture of yours if you like, to keep or to send");
    customise.setClickingTogglesState(true);
    customise.onClick = [this] { editMood(customise.getToggleState()); };
    editor.onChange = [this] { reload(); };
    addChildComponent(editor);
    loud.setTooltip("Another mood that takes over by itself while you play hard, and leaves once it is calm again: water that turns to storm, "
                    "a comet that turns to aura. The dial beside it says how hard");
    loud.onChange = [this] {
        stage.setLoud(loud.getSelectedId() == 1000 ? juce::String() : keys[loud.getSelectedId() - 1]);
        force.setEnabled(loud.getSelectedId() != 1000);
    };
    force.setSliderStyle(juce::Slider::LinearHorizontal);
    force.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    force.setRange(0.0, 100.0, 1.0);
    force.setTooltip("How hard it must be played for the other mood to come: to the left, a lively passage is enough; to the right, only the loudest");
    force.onValueChange = [this] { stage.set(Stage::Setting::moodForce, force.getValue()); };
    tour.setTooltip("The moods that Page Down and Page Up go through here, and the two piano gestures (Keyboard > Piano gestures) from the piano itself");
    tour.onClick = [this] { chooseTour(); };
    reload();
    range.addItem("88 keys", 89);
    range.addItem("76 keys", 77);
    range.addItem("61 keys", 62);
    range.addItem("49 keys", 50);
    range.addItem("37 keys", 38);
    range.addItem("Following the music", 1000);
    const int r = (int) stage.get(Stage::Setting::range);
    range.setSelectedId(r < 0 ? 1000 : r + 1, juce::dontSendNotification);
    range.setTooltip("The keys across the picture. Following the music, the view glides to the keys to come, or to those played lately: "
                     "the one for an upright picture");
    range.onChange = [this] { stage.set(Stage::Setting::range, range.getSelectedId() == 1000 ? -1.0 : range.getSelectedId() - 1.0); };
    shape.addItemList({ "The window's shape", "Wide (16:9)", "Upright (9:16)" }, 1);
    shape.setSelectedId(1, juce::dontSendNotification);
    shape.setTooltip("The picture's shape here. In OBS, the source has its own");
    shape.onChange = [this] { view->shape = shape.getSelectedId() - 1; view->repaint(); };
    addDial(ahead, aheadLabel, "Seen ahead", Stage::Setting::secondsAhead, 1.0, 8.0, 0.1, " s",
            "How long a note takes from the top of the picture to its key: less, the notes fall faster and stand further apart");
    addDial(pitch, pitchLabel, "Camera", Stage::Setting::pitch, 12.0, 50.0, 1.0, juce::String::fromUTF8("\xC2\xB0"), "How far the camera looks down on the keys");
    rise.setTooltip("Off: the notes of a file or of the autopilot fall to their keys, those played live rise from them. On: they always rise, as in "
                    "the keyboard of the OBS plugin");
    rise.setToggleState(stage.get(Stage::Setting::alwaysRise) > 0.5, juce::dontSendNotification);
    rise.onClick = [this] { stage.set(Stage::Setting::alwaysRise, rise.getToggleState() ? 1.0 : 0.0); };
    hands.setTooltip("Two hands that play what is heard: a file or the autopilot, whose notes are known, with the fingers a pianist would take; "
                     "played live, they follow your keys as they go down. Seen best with the camera higher: it is raised when they are asked for. "
                     "In OBS too, but not on your own filmed piano, where yours are");
    hands.setToggleState(stage.get(Stage::Setting::hands) > 0.5, juce::dontSendNotification);
    hands.onClick = [this] {
        stage.set(Stage::Setting::hands, hands.getToggleState() ? 1.0 : 0.0);
        showHands();
        if (hands.getToggleState() && pitch.getValue() < 38.0) // looked at from the front, the fingers are behind the knuckles
            pitch.setValue(42.0, juce::sendNotificationSync);
    };
    handsBody.setSliderStyle(juce::Slider::LinearHorizontal);
    handsBody.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    handsBody.setRange(1.0, 100.0, 1.0);
    handsBody.setValue(stage.get(Stage::Setting::handsBody), juce::dontSendNotification);
    handsBody.setTooltip("How much of a body the hands have: to the left, clear glass through which the keys are seen; to the right, full hands");
    handsBody.onValueChange = [this] { stage.set(Stage::Setting::handsBody, handsBody.getValue()); };
    handsOf.addItem("of glass", 1);
    handsOf.addItem("of skin", 2);
    handsOf.setSelectedId(stage.get(Stage::Setting::handsOf) > 0.5 ? 2 : 1, juce::dontSendNotification);
    handsOf.setTooltip("What the hands are made of: glass with light in its bones, that each mood makes its own; or skin, with its nails and the "
                       "folds of its joints, lit by the notes");
    handsOf.onChange = [this] {
        stage.set(Stage::Setting::handsOf, handsOf.getSelectedId() - 1.0);
        showHands();
    };
    constexpr double kIdle[] = { 6.0, 100.0, 0.0 }; // (seconds: StageLook::handsIdle)
    handsIdle.addItem("wait, then leave", 1);
    handsIdle.addItem("wait at their side", 2);
    handsIdle.addItem("leave", 3);
    handsIdle.setSelectedId(stage.get(Stage::Setting::handsIdle) >= 100.0 ? 2 : stage.get(Stage::Setting::handsIdle) < 1.0 ? 3 : 1, juce::dontSendNotification);
    handsIdle.setTooltip("What a hand does that has nothing to play while the other one goes on. \"Wait, then leave\": it waits in the middle of its own side when its "
                         "next notes come within six seconds, and leaves for longer; it is back before they do. The two others: it always waits there, or it always leaves");
    handsIdle.onChange = [this, kIdle] { stage.set(Stage::Setting::handsIdle, kIdle[std::max(0, handsIdle.getSelectedId() - 1)]); };
    skin.setTooltip("The skin's colour: twelve to choose from, or one of your own between them");
    skin.onClick = [this] {
        juce::CallOutBox::launchAsynchronously(std::make_unique<SkinPalette>(stage, [safe = juce::Component::SafePointer<SkinButton>(&skin)] {
            if (safe != nullptr)
                safe->repaint();
        }), skin.getScreenBounds(), nullptr);
    };
    lamp.setTooltip("The light on the keys and on the hands: each mood's own, or yours, of up to three lamps. The strength of each, its colour, from a "
                    "candle's to the moon's, and where it stands: the shades of the fingers fall the other way. In OBS too");
    lamp.onClick = [this] {
        juce::CallOutBox::launchAsynchronously(std::make_unique<LampPalette>(stage, LampsOf::all(stage), [safe = juce::Component::SafePointer<LampButton>(&lamp)] {
            if (safe != nullptr)
                safe->repaint();
        }), lamp.getScreenBounds(), nullptr);
    };
    smoothing.addItem("off", 1);
    smoothing.addItem("outlines, 4x", 2);
    smoothing.addItem("outlines, 8x", 3);
    smoothing.addItem("everything, 4x", 4);
    smoothing.addItem("everything, 8x", 5);
    smoothing.setSelectedId((int) stage.get(Stage::Setting::smoothing) + 1, juce::dontSendNotification);
    smoothing.setTooltip("Anti-aliasing: how smooth the edges are. \"Outlines\" smooths the edges of the keys and of the hands; \"everything\" also what is drawn "
                         "inside them, thin lines of light, reflections and notes, which no longer crawl: up to twice (4x) or four times (8x) the "
                         "graphics card's work. In OBS too. A card that cannot follow falls back to \"outlines, 4x\" by itself, and says so here");
    smoothing.onChange = [this] { stage.set(Stage::Setting::smoothing, smoothing.getSelectedId() - 1.0); };
    colours.setTooltip("The colours, lights, bloom, reflections and sparkles are the stream look's, shared with the OBS keyboard");
    colours.onClick = [this] { if (onColours) onColours(); };
    film.setTooltip("The file in the player, as it is shown here and as it is heard, in a video: for YouTube, upright for Shorts, or with nothing behind the piano, for "
                    "a video editor");
    film.onClick = [this] { if (onVideo) onVideo(); };
    full.setTooltip("The picture alone over the whole screen (F11, or a double click on it); Escape to come back");
    full.onClick = [this] { toggleFullScreen(); };
    status.setColour(juce::Label::textColourId, theme::dim);
    status.setFont(theme::font(12.0f));
    for (juce::Component* c : std::initializer_list<juce::Component*> { &moodLabel, &mood, &customise, &loudLabel, &loud, &force, &tour, &rangeLabel, &range, &shape, &rise, &hands, &handsOf, &handsIdle, &handsBody, &skin, &smoothingLabel, &smoothing, &lampLabel, &lamp, &colours, &film, &full, &status })
        addAndMakeVisible(c);
    showHands();
    setSize(1100, 700);
    startTimerHz(3);
}

StagePanel::~StagePanel() = default;

void StagePanel::addDial(juce::Slider& s, juce::Label& l, const juce::String& name, Stage::Setting setting, double low, double high, double step,
                         const juce::String& suffix, const juce::String& help)
{
    l.setText(name, juce::dontSendNotification);
    s.setSliderStyle(juce::Slider::LinearHorizontal);
    s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 20);
    s.setRange(low, high, step);
    s.setTextValueSuffix(suffix);
    s.setValue(stage.get(setting), juce::dontSendNotification);
    s.setTooltip(help);
    s.onValueChange = [this, &s, setting] { stage.set(setting, s.getValue()); };
    addAndMakeVisible(l);
    addAndMakeVisible(s);
}

void StagePanel::toggleFullScreen()
{
    auto& desktop = juce::Desktop::getInstance();
    auto* window = getTopLevelComponent();
    bare = desktop.getKioskModeComponent() == nullptr;
    desktop.setKioskModeComponent(bare ? window : nullptr, false);
    resized();
    view->grabKeyboardFocus();
}

bool StagePanel::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::F11Key || (bare && key == juce::KeyPress::escapeKey)) {
        toggleFullScreen();
        return true;
    }
    if (key == juce::KeyPress::pageDownKey || key == juce::KeyPress::pageUpKey) {
        stage.stepMood(key == juce::KeyPress::pageDownKey ? 1 : -1);
        reload();
        return true;
    }
    return false;
}

void StagePanel::listMoods()
{
    keys.clear();
    for (const auto& m : stage.moods().all())
        keys.add(m.key);
    for (auto* box : { &mood, &loud }) {
        box->clear(juce::dontSendNotification);
        if (box == &loud)
            box->addItem("the same", 1000);
        auto from = StageMoodEntry::From::stage;
        for (int i = 0; i < keys.size(); ++i) {
            const auto& m = stage.moods().all()[(std::size_t) i];
            if (i == 0)
                box->addSectionHeading("Matter");
            if (i == 10)
                box->addSectionHeading("Drawn, as an animated film");
            if (m.from != from)
                box->addSectionHeading((from = m.from) == StageMoodEntry::From::gallery ? "From the gallery" : "Yours");
            box->addItem(m.name, i + 1);
        }
    }
}

void StagePanel::reload()
{
    listMoods();
    listed = stage.moodSerial();
    mood.setSelectedId(keys.indexOf(stage.mood().key) + 1, juce::dontSendNotification);
    const auto* l = stage.loud();
    loud.setSelectedId(l == nullptr ? 1000 : keys.indexOf(l->key) + 1, juce::dontSendNotification);
    force.setValue(stage.get(Stage::Setting::moodForce), juce::dontSendNotification);
    force.setEnabled(l != nullptr);
    lamp.repaint(); // (it may be the mood's)
    if (editor.isVisible())
        editor.reload();
}

void StagePanel::editMood(bool open)
{
    customise.setToggleState(open, juce::dontSendNotification);
    editor.setVisible(open);
    if (open)
        editor.reload();
    resized();
}

void StagePanel::filesDropped(const juce::StringArray& files, int, int)
{
    editMood(true);
    editor.openFile(juce::File(files[0]));
}

void StagePanel::showHands()
{
    const bool on = hands.getToggleState(), flesh = handsOf.getSelectedId() == 2;
    handsOf.setEnabled(on);
    handsBody.setEnabled(on);
    skin.setEnabled(on);
    handsIdle.setEnabled(on);
    handsBody.setVisible(!bare && !flesh);
    skin.setVisible(!bare && flesh);
}

void StagePanel::chooseTour()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("Gone through by the gestures and Page Up / Down");
    for (const auto& m : stage.moods().all())
        menu.addItem(juce::PopupMenu::Item(m.name).setTicked(stage.inTour(m)).setAction([safe = juce::Component::SafePointer<StagePanel>(this), key = m.key] {
            if (safe != nullptr) {
                if (const auto* e = safe->stage.moods().find(key))
                    safe->stage.setInTour(*e, !safe->stage.inTour(*e));
                safe->chooseTour(); // several at a time
            }
        }));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(tour));
}

void StagePanel::timerCallback()
{
    if (!isShowing())
        return;
    status.setText(stage.status(), juce::dontSendNotification);
    if (listed != stage.moodSerial())
        reload();
}

void StagePanel::paint(juce::Graphics& g) { g.fillAll(theme::background); }

void StagePanel::resized()
{
    auto b = getLocalBounds();
    for (juce::Component* c : std::initializer_list<juce::Component*> { &moodLabel, &mood, &customise, &loudLabel, &loud, &force, &tour, &rangeLabel, &range, &shape, &rise, &hands, &handsOf, &handsIdle, &smoothingLabel, &smoothing, &lampLabel, &lamp, &colours, &film, &full, &status, &ahead, &aheadLabel,
                                                                        &pitch, &pitchLabel })
        c->setVisible(!bare);
    showHands();
    if (!bare) {
        auto bar = b.removeFromBottom(98).reduced(8, 4);
        auto first = bar.removeFromTop(30), second = bar.removeFromTop(30), third = bar.removeFromTop(30);
        for (auto* row : { &first, &second, &third })
            row->reduce(0, 1);
        moodLabel.setBounds(first.removeFromLeft(46));
        mood.setBounds(first.removeFromLeft(140).reduced(0, 2));
        customise.setBounds(first.removeFromLeft(92).reduced(4, 2));
        first.removeFromLeft(8);
        loudLabel.setBounds(first.removeFromLeft(76));
        loud.setBounds(first.removeFromLeft(140).reduced(0, 2));
        force.setBounds(first.removeFromLeft(80));
        first.removeFromLeft(4);
        tour.setBounds(first.removeFromLeft(64).reduced(0, 2));
        first.removeFromLeft(12);
        full.setBounds(first.removeFromRight(90).reduced(0, 2));
        first.removeFromRight(6);
        colours.setBounds(first.removeFromRight(150).reduced(0, 2));
        first.removeFromRight(6);
        film.setBounds(first.removeFromRight(116).reduced(0, 2));
        hands.setBounds(third.removeFromLeft(72));
        handsOf.setBounds(third.removeFromLeft(96).reduced(0, 1));
        const auto dial = third.removeFromLeft(110);
        handsBody.setBounds(dial);
        skin.setBounds(dial.reduced(2, 1));
        third.removeFromLeft(4);
        handsIdle.setBounds(third.removeFromLeft(142).reduced(0, 1));
        third.removeFromLeft(12);
        smoothingLabel.setBounds(third.removeFromLeft(78));
        smoothing.setBounds(third.removeFromLeft(140).reduced(0, 1));
        third.removeFromLeft(12);
        rise.setBounds(third.removeFromLeft(124));
        third.removeFromLeft(12);
        status.setBounds(third);
        rangeLabel.setBounds(second.removeFromLeft(42));
        range.setBounds(second.removeFromLeft(150).reduced(0, 1));
        second.removeFromLeft(8);
        shape.setBounds(second.removeFromLeft(150).reduced(0, 1));
        second.removeFromLeft(12);
        aheadLabel.setBounds(second.removeFromLeft(82));
        ahead.setBounds(second.removeFromLeft(170));
        second.removeFromLeft(12);
        pitchLabel.setBounds(second.removeFromLeft(62));
        pitch.setBounds(second.removeFromLeft(170));
        second.removeFromLeft(12);
        lampLabel.setBounds(second.removeFromLeft(50));
        lamp.setBounds(second.removeFromLeft(134).reduced(0, 1));
    }
    editor.setVisible(customise.getToggleState() && !bare);
    if (editor.isVisible())
        editor.setBounds(b.removeFromRight(MoodEditor::kWidth));
    view->setBounds(b);
}

} // namespace pf::app
