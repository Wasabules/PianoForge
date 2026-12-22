// SPDX-License-Identifier: AGPL-3.0-or-later

#include "ImproviserPanel.h"

namespace pf::app {

namespace {

struct DialText {
    const char *key, *label, *low, *high, *tooltip;
};
constexpr DialText kDials[] = {
    { "autopilotDensity", "Notes", "calm", "dense", "How many notes: from one per second or so to a dozen. Followed while it plays, within a few seconds." },
    { "autopilotLoudness", "Loudness", "soft", "loud", "How loud it plays. Followed while it plays, within a few seconds." },
    { "autopilotVariety", "Variety", "expected", "surprising", "How far from the most likely notes the engine may go." },
};

} // namespace

ImproviserPanel::ImproviserPanel(Improviser& i, juce::PropertiesFile& s) : improviser(i), settings(s)
{
    from.addItem("What was just played", (int) From::lastPlayed);
    from.addItem("The MIDI file open in the player", (int) From::midiFile);
    from.addItem("Nothing: a piece of its own", (int) From::nothing);
    from.setSelectedId(juce::jlimit(1, 3, settings.getIntValue("autopilotFrom", 1)), juce::dontSendNotification);
    from.setTooltip("What was just played: the last minute and a half, on the keyboard or by the autopilot itself. The MIDI file: from where it "
                    "is playing; at its start, its first half minute is played, then the engine takes over.");
    from.onChange = [this] { settings.setValue("autopilotFrom", from.getSelectedId()); };
    engineList.onChange = [this] {
        if (const auto* e = selected())
            settings.setValue("autopilotEngine", e->id);
        showEngine();
    };
    for (auto* l : { &description, &license, &note }) {
        l->setFont(theme::font(12.5f));
        l->setColour(juce::Label::textColourId, theme::dim);
        l->setJustificationType(juce::Justification::topLeft);
        l->setMinimumHorizontalScale(1.0f);
    }
    status.setJustificationType(juce::Justification::topLeft);
    status.setMinimumHorizontalScale(1.0f);
    note.setText("The notes go to the piano as if played: they are recorded, and Ctrl+S saves them. You can play along.", juce::dontSendNotification);
    homepage.setFont(theme::font(12.5f), false, juce::Justification::centredLeft);
    for (std::size_t k = 0; k < dials.size(); ++k) {
        auto& d = dials[k];
        const auto& t = kDials[k];
        d.label.setText(t.label, juce::dontSendNotification);
        d.low.setText(t.low, juce::dontSendNotification);
        d.high.setText(t.high, juce::dontSendNotification);
        d.low.setJustificationType(juce::Justification::centredRight);
        for (auto* l : { &d.low, &d.high }) {
            l->setFont(theme::font(12.0f));
            l->setColour(juce::Label::textColourId, theme::dim);
        }
        d.slider.setSliderStyle(juce::Slider::LinearHorizontal);
        d.slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        d.slider.setRange(0.0, 1.0);
        d.slider.setTooltip(t.tooltip);
        d.slider.setTitle(t.label);
        d.slider.setValue(settings.getDoubleValue(t.key, k == 0 ? 0.4 : 0.5), juce::dontSendNotification);
        d.slider.setDoubleClickReturnValue(true, 0.5);
        d.slider.onValueChange = [this, k] {
            settings.setValue(kDials[k].key, dials[k].slider.getValue());
            improviser.setControls(controls());
        };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &d.label, &d.low, &d.high, &d.slider })
            addAndMakeVisible(c);
    }
    start.onClick = [this] { begin(); };
    finish.onClick = [this] { improviser.finish(); };
    finish.setTooltip("The engine brings the piece to its end, rather than stopping at once");
    stop.onClick = [this] { improviser.stop(); fixedStatus.clear(); };
    install.onClick = [this] { installOrRemove(); };
    folder.setTooltip("Each folder there is an engine: put one in to add it, take it out to remove it, then Refresh. What a folder holds is in "
                      "improvisers/README.md. An engine is a program that runs with your rights: add those you trust.");
    folder.onClick = [] {
        Improvisers::userEngines().createDirectory();
        Improvisers::userEngines().revealToUser();
    };
    again.onClick = [this] { refreshEngines(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &engineList, &from, &engineLabel, &fromLabel, &description, &license, &status, &note,
                                                                        &install, &folder, &again, &homepage, &start, &finish, &stop })
        addAndMakeVisible(c);
    addChildComponent(progressBar);
    setSize(620, 520);
    refreshEngines();
}

ImproviserPanel::~ImproviserPanel()
{
    stopTimer();
    manager.reset();
}

void ImproviserPanel::refreshEngines()
{
    problems.clear();
    engines = Improvisers::scan(&problems);
    engineList.clear(juce::dontSendNotification);
    const auto wanted = settings.getValue("autopilotEngine");
    int chosen = 0;
    for (int k = 0; k < (int) engines.size(); ++k) {
        const auto& e = engines[(size_t) k];
        engineList.addItem(e.name + (e.ready ? "" : e.installable ? "  (not installed)" : "  (needs Python)"), k + 1);
        if (e.id == wanted || (chosen == 0 && e.ready && wanted.isEmpty()))
            chosen = k + 1;
    }
    engineList.setTextWhenNothingSelected(engines.empty() ? "No engine found" : "Choose an engine");
    engineList.setSelectedId(chosen, juce::dontSendNotification);
    showEngine();
    if (!problems.isEmpty())
        say(problems.joinIntoString("\n"), theme::busy);
}

const ImproviserInfo* ImproviserPanel::selected() const
{
    const int k = engineList.getSelectedId() - 1;
    return k >= 0 && k < (int) engines.size() ? &engines[(size_t) k] : nullptr;
}

void ImproviserPanel::showEngine()
{
    const auto* e = selected();
    description.setText(e != nullptr ? e->description : juce::String(), juce::dontSendNotification);
    license.setText(e == nullptr ? juce::String()
                                 : (e->author.isNotEmpty() ? "By " + e->author + ". " : juce::String()) + "Licence: "
                                       + (e->license.isNotEmpty() ? e->license : juce::String("not stated"))
                                       + (e->commercial ? "" : ". Not for commercial use."),
                    juce::dontSendNotification);
    license.setColour(juce::Label::textColourId, e != nullptr && !e->commercial ? theme::busy : theme::dim);
    homepage.setVisible(e != nullptr && e->homepage.startsWith("http"));
    if (e != nullptr)
        homepage.setURL(juce::URL(e->homepage));
    const bool has[] = { e != nullptr && e->density, e != nullptr && e->loudness, e != nullptr && e->variety };
    for (std::size_t k = 0; k < dials.size(); ++k)
        for (juce::Component* c : std::initializer_list<juce::Component*> { &dials[k].label, &dials[k].low, &dials[k].high, &dials[k].slider })
            c->setEnabled(has[k]);
    from.setItemEnabled((int) From::nothing, e == nullptr || !e->needsStart);
    if (e != nullptr && e->needsStart && from.getSelectedId() == (int) From::nothing)
        from.setSelectedId((int) From::lastPlayed, juce::sendNotificationSync);
    timerCallback();
}

Improviser::Controls ImproviserPanel::controls() const
{
    return { (float) dials[0].slider.getValue(), (float) dials[1].slider.getValue(), (float) dials[2].slider.getValue() };
}

void ImproviserPanel::say(const juce::String& text, juce::Colour colour)
{
    fixedStatus = text;
    fixedColour = colour;
    timerCallback();
}

void ImproviserPanel::toggle()
{
    if (const auto s = improviser.state(); s == Improviser::State::off || s == Improviser::State::failed)
        begin();
    else
        improviser.stop();
}

void ImproviserPanel::begin()
{
    const auto* e = selected();
    if (e == nullptr)
        return say("Choose an engine first", theme::busy);
    fixedStatus.clear();
    juce::String error;
    Improviser::Prompt prompt;
    if (const auto what = (From) from.getSelectedId(); what != From::nothing && onPrompt)
        prompt = onPrompt(what, error);
    if (error.isNotEmpty())
        return say(error, theme::busy);
    if (error = improviser.start(*e, prompt, controls(), juce::Random::getSystemRandom().nextInt(1 << 30)); error.isNotEmpty())
        return say(error, theme::busy);
    settings.saveIfNeeded();
    if (onStarted)
        onStarted();
    timerCallback();
}

void ImproviserPanel::installOrRemove()
{
    if (manager != nullptr) { // at work: stopped (a file half downloaded is begun again next time)
        manager.reset();
        progressBar.setVisible(false);
        say("Stopped", theme::busy);
        refreshEngines();
        return;
    }
    const auto* chosen = selected();
    if (chosen == nullptr || !chosen->installable)
        return;
    const auto engine = *chosen;
    juce::MessageBoxOptions options = juce::MessageBoxOptions().withAssociatedComponent(this).withButton(engine.ready ? "Remove" : "Install", 1).withButton("Cancel", 0);
    if (engine.ready)
        options = options.withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Remove " + engine.name + "?").withMessage(
            "Its model is deleted from this computer, and its Python packages when no other engine uses them. It can be installed again later.");
    else
        options = options.withIconType(juce::MessageBoxIconType::InfoIcon).withTitle("Install " + engine.name + "?").withMessage(
            juce::String("It is not part of PianoForge: it is downloaded from its authors (") + engine.sources.joinIntoString(", ") + "), and its Python packages from pypi.org, pytorch.org and github.com.\n\n"
            + "Its model: " + juce::String(engine.downloadSize / 1.0e9, 1) + " GB. The first engine also brings PyTorch: some 3 GB more to download, 6 on the disk, with an NVIDIA card; much less without.\n\n"
            + "Licence: " + engine.license + (engine.commercial ? "" : "\nIts model may not be used commercially: check what this means for the music before publishing any for money.")
            + "\n\nAn engine is a program that runs on your computer with your rights.");
    juce::AlertWindow::showAsync(options, [safe = juce::Component::SafePointer<ImproviserPanel>(this), engine](int button) {
        if (safe != nullptr && button == 1)
            safe->runManager(engine.ready ? "remove" : "install", engine);
    });
}

void ImproviserPanel::runManager(const juce::String& action, const ImproviserInfo& engine)
{
    const auto command = Improvisers::manage(action, engine.id);
    if (command.isEmpty())
        return say("Python 3.11 or later is needed to install engines, and was not found on this computer", theme::bad);
    if (manager != nullptr)
        return;
    if (improviser.engineId() == engine.id)
        improviser.shutdown();
    {
        const std::scoped_lock lock(managerMutex);
        managerText = action == "install" ? "Installing..." : "Removing...";
        managerError.clear();
        managerProgress = -1.0;
        managerDone = false;
    }
    managedName = engine.name;
    fixedStatus.clear();
    PipedProcess::Options o;
    o.command = command;
    o.log = Improvisers::dataFolder().getChildFile("install.log");
    Improvisers::dataFolder().createDirectory();
    o.onLine = [this](const juce::String& line) {
        const auto m = juce::JSON::parse(line);
        const std::scoped_lock lock(managerMutex);
        if (m["type"].toString() == "error") {
            managerError = m["text"].toString();
        } else if (m["type"].toString() == "progress") {
            managerText = m["text"].toString();
            managerProgress = m["progress"].isDouble() || m["progress"].isInt() ? (double) m["progress"] : -1.0;
        }
    };
    o.onEnd = [this] {
        const std::scoped_lock lock(managerMutex);
        managerDone = true;
    };
    manager = std::make_unique<PipedProcess>();
    if (const auto problem = manager->start(std::move(o)); problem.isNotEmpty()) {
        manager.reset();
        return say(problem, theme::bad);
    }
    timerCallback();
}

void ImproviserPanel::visibilityChanged()
{
    startTimerHz(isShowing() ? 8 : 2);
}

void ImproviserPanel::timerCallback()
{
    const auto* e = selected();
    if (manager != nullptr) {
        juce::String text, error;
        bool done;
        {
            const std::scoped_lock lock(managerMutex);
            text = managerText;
            error = managerError;
            progress = managerProgress;
            done = managerDone;
        }
        if (done) {
            manager.reset();
            progressBar.setVisible(false);
            refreshEngines();
            say(error.isNotEmpty() ? managedName + ": " + error : text, error.isNotEmpty() ? theme::bad : theme::good);
            return;
        }
        progressBar.setVisible(true);
        status.setText(managedName + ": " + text, juce::dontSendNotification);
        status.setColour(juce::Label::textColourId, theme::text);
    } else {
        const auto now = improviser.state();
        const auto text = improviser.status();
        const bool quiet = now == Improviser::State::off || now == Improviser::State::failed;
        const bool fixed = fixedStatus.isNotEmpty() && quiet;
        status.setText(fixed ? fixedStatus : text, juce::dontSendNotification);
        status.setColour(juce::Label::textColourId, fixed ? fixedColour : now == Improviser::State::failed ? theme::bad
                                                            : now == Improviser::State::waiting ? theme::busy : theme::text);
    }
    const auto state = improviser.state();
    const bool busy = state != Improviser::State::off && state != Improviser::State::failed;
    start.setButtonText(busy ? "Start again" : "Start");
    start.setEnabled(manager == nullptr && e != nullptr && e->ready);
    stop.setEnabled(busy);
    finish.setEnabled(busy && state != Improviser::State::finishing && e != nullptr && e->id == improviser.engineId() && e->ending);
    install.setVisible(manager != nullptr || (e != nullptr && e->installable));
    install.setButtonText(manager != nullptr ? "Stop the installation" : e != nullptr && e->ready ? "Remove..." : "Install...");
}

void ImproviserPanel::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);
    theme::drawCard(g, engineArea, "Engine");
    theme::drawCard(g, playArea, "Improvisation");
}

void ImproviserPanel::resized()
{
    auto area = getLocalBounds().reduced(12);
    engineArea = area.removeFromTop(200);
    area.removeFromTop(10);
    playArea = area.removeFromTop(182);
    area.removeFromTop(10);

    auto inner = engineArea.reduced(12, 8).withTrimmedTop(20);
    auto line = inner.removeFromTop(26);
    engineLabel.setBounds(line.removeFromLeft(100));
    install.setBounds(line.removeFromRight(150));
    line.removeFromRight(8);
    engineList.setBounds(line);
    inner.removeFromTop(6);
    line = inner.removeFromBottom(24);
    folder.setBounds(line.removeFromLeft(130));
    line.removeFromLeft(8);
    again.setBounds(line.removeFromLeft(80));
    line.removeFromLeft(14);
    homepage.setBounds(line.removeFromLeft(80));
    inner.removeFromBottom(4);
    license.setBounds(inner.removeFromBottom(36));
    description.setBounds(inner);

    inner = playArea.reduced(12, 8).withTrimmedTop(20);
    line = inner.removeFromTop(26);
    fromLabel.setBounds(line.removeFromLeft(100));
    from.setBounds(line);
    inner.removeFromTop(8);
    for (auto& d : dials) {
        line = inner.removeFromTop(26);
        d.label.setBounds(line.removeFromLeft(100));
        d.low.setBounds(line.removeFromLeft(74));
        d.high.setBounds(line.removeFromRight(84));
        d.slider.setBounds(line);
    }
    inner.removeFromTop(4);
    note.setBounds(inner);

    line = area.removeFromTop(30);
    start.setBounds(line.removeFromLeft(130));
    line.removeFromLeft(8);
    finish.setBounds(line.removeFromLeft(100));
    line.removeFromLeft(8);
    stop.setBounds(line.removeFromLeft(100));
    area.removeFromTop(6);
    progressBar.setBounds(area.removeFromBottom(16));
    area.removeFromBottom(2);
    status.setBounds(area);
}

} // namespace pf::app
