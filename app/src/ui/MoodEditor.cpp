// SPDX-License-Identifier: AGPL-3.0-or-later

#include "MoodEditor.h"

#include "LampPalette.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pf::app {

namespace {

using Number = pf::StageMoodNumber;
constexpr int kRow = 27, kHeading = 32, kLabel = 104;

juce::String sentence(const juce::String& word) { return word.substring(0, 1).toUpperCase() + word.substring(1); }

/// Those that say nothing as things are.
bool matters(const Number& n, const pf::StageMood& to)
{
    using M = pf::StageMood;
    if (n.of == &M::tintHue || n.of == &M::tintPale)
        return to.tint > 0.0f;
    if (n.of == &M::hueLeft || n.of == &M::hueRight || n.of == &M::saturation)
        return to.colours > 0.5f;
    if (n.of == &M::eyeHigh || n.of == &M::horizon || n.of == &M::seen)
        return to.place == M::kShader;
    if (n.of == &M::wander)
        return to.place >= M::kPicture;
    if (n.of == &M::videoFollows || n.of == &M::videoStart || n.of == &M::videoSpeed)
        return to.place == M::kVideo;
    if (n.of == &M::placePace && to.place == M::kVideo) // (it has a speed of its own)
        return false;
    if (n.of == &M::placeLight || n.of == &M::placeColour || n.of == &M::placeHue || n.of == &M::placePace || n.of == &M::placeBlur)
        return to.place != 0.0f;
    return true;
}

} // namespace

/// A number: its name, and what it is changed with.
struct MoodEditor::Row {
    const Number* number = nullptr; // (none: a heading, or a button)
    juce::String part;
    std::unique_ptr<juce::Label> label;
    std::unique_ptr<juce::Component> with;
    std::function<bool(const pf::StageMood&)> there; // of what is no number
};

class MoodEditor::Rows final : public juce::Component {
public:
    explicit Rows(MoodEditor& e) : editor(e)
    {
        const char* part = "";
        for (const Number& n : pf::kStageMoodNumbers) {
            if (std::strcmp(part, n.part) != 0) {
                if (std::strcmp(part, "The place behind") == 0)
                    addFiles();
                Row heading;
                heading.part = part = n.part;
                heading.label = std::make_unique<juce::Label>(juce::String(), heading.part);
                heading.label->setFont(theme::font(15.0f, true));
                rows.push_back(std::move(heading));
            }
            add(n);
        }
        addButton("Lamps of this mood...", "The light on the keys and the hands in this mood alone: up to three lamps, their colours, where they stand",
                  [this] {
                      juce::CallOutBox::launchAsynchronously(std::make_unique<LampPalette>(editor.stage, LampsOf::mood(editor.stage, editor.shown().key),
                                                                                           [safe = juce::Component::SafePointer<MoodEditor>(&editor)] { if (safe != nullptr) safe->refresh(); }),
                                                             rows.back().with->getScreenBounds(), nullptr);
                  },
                  part);
        for (auto& r : rows)
            for (auto* c : std::initializer_list<juce::Component*> { r.label.get(), r.with.get() })
                if (c != nullptr)
                    addAndMakeVisible(c);
    }

    /// The mood as it is now, in all of them.
    void show(const pf::StageMood& to, const pf::StageMood& made)
    {
        for (auto& r : rows) {
            if (r.number == nullptr)
                continue;
            const float v = to.*r.number->of;
            if (auto* slider = dynamic_cast<juce::Slider*>(r.with.get())) {
                slider->setDoubleClickReturnValue(true, made.*r.number->of);
                slider->setValue(v, juce::dontSendNotification);
            } else if (auto* box = dynamic_cast<juce::ComboBox*>(r.with.get()))
                box->setSelectedId(idOf(v), juce::dontSendNotification);
            else if (auto* toggle = dynamic_cast<juce::ToggleButton*>(r.with.get()))
                toggle->setToggleState(v > 0.5f, juce::dontSendNotification);
            r.label->setColour(juce::Label::textColourId, v == made.*r.number->of ? theme::text : theme::accent); // (what was changed is seen)
        }
        now = to;
        layOut();
    }

    void layOut()
    {
        int y = 4;
        for (auto& r : rows) {
            const bool heading = r.number == nullptr && r.with == nullptr, seen = heading || (r.number != nullptr ? matters(*r.number, now) : r.there(now));
            for (auto* c : std::initializer_list<juce::Component*> { r.label.get(), r.with.get() })
                if (c != nullptr)
                    c->setVisible(seen);
            if (!seen)
                continue;
            juce::Rectangle<int> area(8, y, getWidth() - 16, heading ? kHeading : kRow);
            y += area.getHeight();
            if (heading)
                r.label->setBounds(area.withTrimmedTop(6));
            else {
                if (r.label != nullptr)
                    r.label->setBounds(area.removeFromLeft(kLabel));
                r.with->setBounds(area.reduced(0, 2));
            }
        }
        setSize(getWidth(), y + 8);
    }

private:
    static int idOf(float v) { return (int) std::lround(v) + 2; } // (a list's ids start from 1, these from -1)

    void add(const Number& n)
    {
        Row r;
        r.number = &n;
        r.part = n.part;
        r.label = std::make_unique<juce::Label>(juce::String(), n.label);
        r.label->setFont(theme::font(13.0f));
        r.label->setMinimumHorizontalScale(0.8f);
        if (n.kind == Number::share || n.kind == Number::degrees || n.kind == Number::metres) {
            std::unique_ptr<juce::Slider> slider;
            const bool hue = n.kind == Number::degrees;
            if (hue && n.low >= 0.0f) // a colour: on those it goes through
                slider = std::make_unique<PaletteDial>(n.low, n.high, [](double v) { return juce::Colour::fromHSV((float) (v / 360.0), 0.85f, 1.0f, 1.0f); });
            else {
                slider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 20);
                slider->setRange(n.low, n.high, n.kind == Number::metres ? 0.1 : 1.0);
                slider->setTextValueSuffix(hue ? juce::String::fromUTF8("\xC2\xB0") : n.kind == Number::metres ? " m" : " %");
                if (n.low < 100.0f && n.high > 200.0f && n.kind == Number::share) // as it is made: in the middle of its way
                    slider->setSkewFactorFromMidPoint(100.0);
                else if (n.kind == Number::metres)
                    slider->setSkewFactorFromMidPoint(12.0);
            }
            slider->setTooltip(juce::String(n.help) + ". A double click: as it was");
            slider->setScrollWheelEnabled(false); // (the wheel goes through the list)
            slider->onValueChange = [this, s = slider.get(), &n] { editor.put(n, (float) s->getValue()); };
            r.with = std::move(slider);
        } else if (n.kind == Number::seconds || n.kind == Number::exact) { // to be written, or found by small steps
            auto slider = std::make_unique<juce::Slider>(juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft);
            slider->setIncDecButtonsMode(juce::Slider::incDecButtonsDraggable_Horizontal);
            slider->setTextBoxStyle(juce::Slider::TextBoxLeft, false, 96, 22);
            slider->setRange(n.low, n.high, 0.01);
            slider->setNumDecimalPlacesToDisplay(2);
            slider->setTextValueSuffix(n.kind == Number::seconds ? " s" : " %");
            slider->setTooltip(juce::String(n.help) + ". Written, or changed by hundredths with the two buttons (held, and dragged sideways: faster)");
            slider->setScrollWheelEnabled(false);
            slider->onValueChange = [this, s = slider.get(), &n] { editor.put(n, (float) s->getValue()); };
            r.with = std::move(slider);
        } else if (n.kind == Number::yes) {
            auto toggle = std::make_unique<juce::ToggleButton>();
            toggle->setTooltip(n.help);
            toggle->onClick = [this, t = toggle.get(), &n] { editor.put(n, t->getToggleState() ? 1.0f : 0.0f); };
            r.with = std::move(toggle);
        } else {
            auto box = std::make_unique<juce::ComboBox>();
            const auto moods = [&](float from) {
                const auto& all = editor.stage.moods().all();
                for (int m = (int) from; m < pf::kStageMoods; ++m)
                    if (m != pf::kStageTiles || n.kind == Number::place) // (nothing flies in the tiles; their lanes are a panel for any mood)
                        box->addItem(all[(std::size_t) m].name, idOf((float) m));
            };
            if (n.kind == Number::shape) {
                box->addItem("As the mood has it", idOf(0));
                for (int i = 1; i < (int) std::size(pf::kStageMoodShapes); ++i)
                    box->addItem(sentence(pf::kStageMoodShapes[i]), idOf((float) i));
            } else if (n.kind == Number::mood) {
                box->addItem("This one", idOf(-1));
                moods(0);
            } else {
                box->addItem("The mood's own", idOf(-1));
                box->addItem("None: a plain panel", idOf(0));
                box->addItem("A picture of yours...", idOf(pf::StageMood::kPicture));
                box->addItem("A video of yours...", idOf(pf::StageMood::kVideo));
                box->addItem("Programmed (GLSL)...", idOf(pf::StageMood::kShader));
                box->addSectionHeading("Of another mood");
                moods(1);
            }
            box->setTooltip(n.help);
            box->setScrollWheelEnabled(false);
            box->onChange = [this, b = box.get(), &n] {
                const float v = (float) (b->getSelectedId() - 2);
                if (n.kind == Number::place && v == pf::StageMood::kPicture)
                    editor.choosePicture();
                else if (n.kind == Number::place && v == pf::StageMood::kVideo)
                    editor.chooseVideo();
                else if (n.kind == Number::place && v == pf::StageMood::kShader)
                    editor.startPlace();
                else
                    editor.put(n, v);
            };
            r.with = std::move(box);
        }
        rows.push_back(std::move(r));
    }

    void addButton(const juce::String& name, const juce::String& help, std::function<void()> click, const juce::String& part, std::function<bool(const pf::StageMood&)> there = [](const auto&) { return true; })
    {
        Row r;
        r.part = part;
        auto button = std::make_unique<juce::TextButton>(name);
        button->setTooltip(help);
        button->onClick = std::move(click);
        r.with = std::move(button);
        r.there = std::move(there);
        rows.push_back(std::move(r));
    }

    void addFiles()
    {
        addButton("Another picture...", "A JPEG or a PNG, a photograph or a drawing. A copy of it goes with the mood", [this] { editor.choosePicture(); }, "The place behind",
                  [](const pf::StageMood& to) { return to.place == pf::StageMood::kPicture; });
        addButton("Another video...", "A wood fire that goes round and round, or a clip in step with the piece. It stays where it is on this computer: the mood only "
                                      "says where, and it is not sent with it. Needs FFmpeg", [this] { editor.chooseVideo(); }, "The place behind",
                  [](const pf::StageMood& to) { return to.place == pf::StageMood::kVideo; });
        addButton("Show place.glsl", "The text of the place, in its folder: open it with any text editor. Each time it is saved, it is shown here", [this] { editor.startPlace(); }, "The place behind",
                  [](const pf::StageMood& to) { return to.place == pf::StageMood::kShader; });
    }

    MoodEditor& editor;
    std::vector<Row> rows;
    pf::StageMood now;
};

MoodEditor::MoodEditor(Stage& s) : stage(s), rows(std::make_unique<Rows>(*this))
{
    view.setViewedComponent(rows.get(), false);
    view.setScrollBarsShown(true, false);
    addAndMakeVisible(view);
    name.setFont(theme::font(17.0f, true));
    name.setMinimumHorizontalScale(0.7f);
    about.setFont(theme::font(12.5f));
    about.setColour(juce::Label::textColourId, theme::dim);
    about.setJustificationType(juce::Justification::topLeft);
    about.setMinimumHorizontalScale(1.0f);
    save.setTooltip("Makes a mood of your own of this one, as it is now, under a name of yours: it comes in the list, and can be sent to others");
    save.onClick = [this] { saveAs(); };
    reset.setTooltip("Everything as it was in this mood");
    reset.onClick = [this] {
        const auto back = [safe = juce::Component::SafePointer<MoodEditor>(this)] {
            if (safe == nullptr)
                return;
            safe->stage.moods().reset(safe->shown().key);
            safe->stage.poll();
            safe->refresh();
        };
        if (shown().from != StageMoodEntry::From::own)
            back();
        else
            juce::AlertWindow::showAsync(juce::MessageBoxOptions {}.withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(shown().name)
                                             .withMessage("Put everything back as in the mood \"" + stage.moods().all()[(std::size_t) shown().base].name + "\", which it is made from? What you tuned in it is lost.")
                                             .withButton("Put back", 1).withButton("Cancel", 0).withAssociatedComponent(this),
                                         [back](int button) { if (button == 1) back(); });
    };
    more.setTooltip("Send this mood to somebody, open one you were sent, its name, its folder");
    more.onClick = [this] { showMenu(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &name, &about, &save, &reset, &more })
        addAndMakeVisible(c);
    reload();
}

MoodEditor::~MoodEditor() { view.setViewedComponent(nullptr, false); }

void MoodEditor::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);
    g.setColour(theme::panelEdge);
    g.drawVerticalLine(0, 0.0f, (float) getHeight());
}

void MoodEditor::resized()
{
    auto b = getLocalBounds().withTrimmedLeft(1);
    auto top = b.removeFromTop(118).reduced(8, 6);
    name.setBounds(top.removeFromTop(24));
    auto buttons = top.removeFromBottom(26);
    about.setBounds(top.withTrimmedBottom(4));
    const int each = (buttons.getWidth() - 12) / 3;
    save.setBounds(buttons.removeFromLeft(each));
    reset.setBounds(buttons.removeFromLeft(each + 12).reduced(6, 0));
    more.setBounds(buttons);
    view.setBounds(b);
    rows->setSize(b.getWidth() - view.getScrollBarThickness(), rows->getHeight());
    rows->layOut();
}

void MoodEditor::reload() { refresh(); }

void MoodEditor::refresh()
{
    const auto& m = shown();
    const auto& base = stage.moods().all()[(std::size_t) m.base];
    name.setText(m.name, juce::dontSendNotification);
    juce::String words;
    if (m.from != StageMoodEntry::From::stage) {
        words << "From " << base.name;
        if (m.author.isNotEmpty())
            words << ", by " << m.author;
        if (m.licence.isNotEmpty())
            words << " (" << m.licence << ")";
        words << ". " << m.about;
    } else
        words = "One of those that come with the 3D piano. What you change here is kept, for this mood alone.";
    about.setText(words, juce::dontSendNotification);
    about.setTooltip(words);
    reset.setEnabled(stage.moods().tuned(m));
    rows->show(stage.moods().numbers(m), m.from == StageMoodEntry::From::own ? pf::StageMood {} : m.made);
}

void MoodEditor::put(const Number& n, float value)
{
    auto to = stage.moods().numbers(shown());
    if (to.*n.of == value)
        return;
    to.*n.of = value;
    if (n.of == &pf::StageMood::tintHue && to.tint < 1.0f)
        to.tint = 60.0f;
    stage.tune(shown().key, to);
    refresh();
}

void MoodEditor::changedMood()
{
    stage.poll();
    refresh();
    if (onChange)
        onChange();
}

void MoodEditor::went(const juce::String& trouble)
{
    if (trouble.isNotEmpty())
        juce::AlertWindow::showAsync(juce::MessageBoxOptions {}.withIconType(juce::MessageBoxIconType::WarningIcon).withTitle("The 3D piano's moods").withMessage(trouble).withButton("OK", 0).withAssociatedComponent(this), nullptr);
}

void MoodEditor::saveAs(std::function<void()> then)
{
    auto* window = new juce::AlertWindow("A mood of your own", "Its name in the list:", juce::MessageBoxIconType::NoIcon, this);
    const auto& m = shown();
    window->addTextEditor("name", m.from == StageMoodEntry::From::own ? m.name : "My " + m.name.toLowerCase());
    window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    window->enterModalState(true, juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<MoodEditor>(this), window, then](int button) {
        if (safe == nullptr)
            return;
        if (button != 1) {
            safe->refresh(); // (a list may show what was not done)
            return;
        }
        juce::String key;
        const auto from = safe->shown().key;
        const auto trouble = safe->stage.moods().saveAs(from, window->getTextEditorContents("name"), key);
        if (trouble.isNotEmpty()) {
            safe->went(trouble);
            safe->refresh();
            return;
        }
        if (safe->shown().from != StageMoodEntry::From::own)
            safe->stage.moods().reset(from); // what was tuned is in the new one: that of the stage is itself again
        safe->stage.setMood(key);
        safe->changedMood();
        if (then)
            then();
    }), true);
}

void MoodEditor::needOwn(std::function<void()> then)
{
    if (shown().from == StageMoodEntry::From::own)
        then();
    else
        saveAs(std::move(then));
}

void MoodEditor::choosePicture()
{
    needOwn([safe = juce::Component::SafePointer<MoodEditor>(this)] {
        if (safe == nullptr)
            return;
        safe->chooser = std::make_unique<juce::FileChooser>("The picture behind the piano", juce::File::getSpecialLocation(juce::File::userPicturesDirectory), "*.jpg;*.jpeg;*.png");
        safe->chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](const juce::FileChooser& fc) {
            if (safe == nullptr)
                return;
            if (const auto file = fc.getResult(); file != juce::File()) {
                const auto trouble = safe->stage.moods().setPicture(safe->shown().key, file);
                if (trouble.isEmpty()) {
                    auto to = safe->stage.moods().numbers(safe->shown());
                    to.place = pf::StageMood::kPicture;
                    safe->stage.tune(safe->shown().key, to);
                }
                safe->went(trouble);
            }
            safe->refresh();
        });
    });
}

void MoodEditor::chooseVideo()
{
    needOwn([safe = juce::Component::SafePointer<MoodEditor>(this)] {
        if (safe == nullptr)
            return;
        safe->chooser = std::make_unique<juce::FileChooser>("The video behind the piano", juce::File::getSpecialLocation(juce::File::userMoviesDirectory), "*.mp4;*.mov;*.m4v;*.mkv;*.webm;*.avi;*.mpg;*.mpeg;*.ts;*.gif");
        safe->chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](const juce::FileChooser& fc) {
            if (safe == nullptr)
                return;
            if (const auto file = fc.getResult(); file != juce::File()) {
                Stage::Video is;
                auto trouble = Stage::lookAt(file, is);
                if (trouble.isEmpty())
                    trouble = safe->stage.moods().setVideo(safe->shown().key, file);
                if (trouble.isEmpty()) {
                    auto to = safe->stage.moods().numbers(safe->shown());
                    if (to.place != pf::StageMood::kVideo) {
                        // What lasts as long as a song is taken for a clip, in step with the piece; the rest goes round and round by itself.
                        to.videoFollows = is.seconds > 60.0 && is.seconds < 900.0 ? 1.0f : 0.0f;
                        to.wander = 0.0f; // (it moves already)
                        to.placeLight = 35.0f; // (as bright as it was filmed, a fire or a clip hides the notes in front of it)
                    }
                    to.place = pf::StageMood::kVideo;
                    safe->stage.tune(safe->shown().key, to);
                }
                safe->went(trouble);
            }
            safe->refresh();
        });
    });
}

void MoodEditor::startPlace()
{
    needOwn([safe = juce::Component::SafePointer<MoodEditor>(this)] {
        if (safe == nullptr)
            return;
        const auto trouble = safe->stage.moods().startPlace(safe->shown().key);
        if (trouble.isEmpty()) {
            auto to = safe->stage.moods().numbers(safe->shown());
            to.place = pf::StageMood::kShader;
            safe->stage.tune(safe->shown().key, to);
            safe->shown().folder.getChildFile("place.glsl").revealToUser();
        }
        safe->went(trouble);
        safe->refresh();
    });
}

void MoodEditor::showMenu()
{
    const bool mine = shown().from == StageMoodEntry::From::own;
    const auto run = [safe = juce::Component::SafePointer<MoodEditor>(this)](void (MoodEditor::*what)()) { return [safe, what] { if (safe != nullptr) (safe.getComponent()->*what)(); }; };
    juce::PopupMenu menu;
    menu.addItem("Open a mood (.pfmood)...", run(&MoodEditor::chooseFile));
    menu.addItem("Send this one: write it to a file...", run(&MoodEditor::exportFile));
    menu.addSeparator();
    menu.addItem("Its name, who made it...", mine, false, run(&MoodEditor::describe));
    menu.addItem("Its folder", shown().folder != juce::File(), false, [folder = shown().folder] { folder.getChildFile("mood.txt").revealToUser(); });
    menu.addItem("Delete it...", mine, false, run(&MoodEditor::removeMood));
    menu.addSeparator();
    menu.addItem("How to make one, and share it with everybody", [] { juce::URL("https://github.com/Wasabules/PianoForge/blob/main/moods/README.md").launchInDefaultBrowser(); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(more));
}

void MoodEditor::describe()
{
    const auto& m = shown();
    auto* window = new juce::AlertWindow("This mood", "What those you send it to will read:", juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor("name", m.name, "Name");
    window->addTextEditor("author", m.author, "Made by");
    window->addTextEditor("about", m.about, "In a few words");
    window->addComboBox("licence", { "Nothing said", "CC0-1.0", "CC-BY-4.0", "CC-BY-SA-4.0" }, "What others may do with it (licence)");
    if (auto* box = window->getComboBoxComponent("licence")) {
        if (m.licence.isNotEmpty() && box->getNumItems() > 0 && ![&] { for (int i = 0; i < box->getNumItems(); ++i) if (box->getItemText(i) == m.licence) return true; return false; }())
            box->addItem(m.licence, 100);
        box->setText(m.licence.isEmpty() ? "Nothing said" : m.licence, juce::dontSendNotification);
        box->setTooltip("CC0: anybody may do anything with it. CC BY: as long as your name is said. CC BY-SA: and what is made of it stays as free");
    }
    window->addButton("Keep", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    window->enterModalState(true, juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<MoodEditor>(this), window, key = m.key](int button) {
        if (safe == nullptr || button != 1)
            return;
        const auto* box = window->getComboBoxComponent("licence");
        safe->went(safe->stage.moods().describe(key, window->getTextEditorContents("name"), window->getTextEditorContents("author"),
                                                box == nullptr || box->getText() == "Nothing said" ? juce::String() : box->getText(), window->getTextEditorContents("about")));
        safe->changedMood();
    }), true);
}

void MoodEditor::exportFile()
{
    const auto to = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(juce::File::createLegalFileName(shown().name) + ".pfmood");
    chooser = std::make_unique<juce::FileChooser>("Send this mood", to, "*.pfmood");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                         [safe = juce::Component::SafePointer<MoodEditor>(this), key = shown().key](const juce::FileChooser& fc) {
                             if (safe != nullptr && fc.getResult() != juce::File())
                                 safe->went(safe->stage.moods().exportTo(key, fc.getResult().withFileExtension("pfmood")));
                         });
}

void MoodEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser>("Open a mood", juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads"), "*.pfmood;*.zip");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<MoodEditor>(this)](const juce::FileChooser& fc) {
        if (safe != nullptr && fc.getResult() != juce::File())
            safe->openFile(fc.getResult());
    });
}

void MoodEditor::openFile(const juce::File& file)
{
    auto parcel = std::make_shared<StageMoodParcel>();
    if (const auto trouble = Moods::open(file, *parcel); trouble.isNotEmpty()) {
        went(trouble);
        return;
    }
    const auto add = [safe = juce::Component::SafePointer<MoodEditor>(this), parcel](bool withPlace) {
        if (safe == nullptr)
            return;
        juce::String key;
        const auto trouble = safe->stage.moods().add(*parcel, withPlace, key);
        if (trouble.isEmpty())
            safe->stage.setMood(key);
        safe->went(trouble);
        safe->changedMood();
    };
    if (parcel->place.isEmpty()) {
        add(false);
        return;
    }
    const auto called = juce::String::fromUTF8(parcel->file.name.c_str());
    juce::AlertWindow::showAsync(juce::MessageBoxOptions {}.withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(called)
                                     .withMessage("The place behind the piano in \"" + called + "\" is a program for your graphics card, written by whoever made it. It can only colour the points of "
                                                  "the picture: it reads no file and goes nowhere. But a badly written one can slow the computer down, or freeze its screen for a moment. PianoForge "
                                                  "puts away one that is too heavy.\n\nUse it if you trust where it comes from.")
                                     .withButton("Use it", 1).withButton("Without its place", 2).withButton("Cancel", 0).withAssociatedComponent(this),
                                 [add](int button) { if (button == 1 || button == 2) add(button == 1); });
}

void MoodEditor::removeMood()
{
    juce::AlertWindow::showAsync(juce::MessageBoxOptions {}.withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(shown().name)
                                     .withMessage("Put the mood \"" + shown().name + "\" in the recycle bin?").withButton("Delete", 1).withButton("Cancel", 0).withAssociatedComponent(this),
                                 [safe = juce::Component::SafePointer<MoodEditor>(this), key = shown().key, base = shown().base](int button) {
                                     if (safe == nullptr || button != 1)
                                         return;
                                     if (!safe->stage.moods().remove(key))
                                         safe->went("This mood's folder could not be put in the recycle bin");
                                     else
                                         safe->stage.setMood(pf::kStageMoodNames[base]);
                                     safe->changedMood();
                                 });
}

} // namespace pf::app
