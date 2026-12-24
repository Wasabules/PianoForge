// SPDX-License-Identifier: AGPL-3.0-or-later

#include "VideoPanel.h"

#include "Theme.h"

#include <algorithm>

namespace pf::app {

namespace {

struct Format { const char* name; std::uint32_t width, height; };
constexpr Format kFormats[] = { { "Wide, 1080p (1920 x 1080)", 1920, 1080 }, { "Wide, 1440p (2560 x 1440)", 2560, 1440 }, { "Wide, 4K (3840 x 2160)", 3840, 2160 },
                                { "Upright (1080 x 1920): Shorts, TikTok, Reels", 1080, 1920 }, { "Square (1080 x 1080)", 1080, 1080 } };
constexpr int kPassages[] = { 0, 15, 30, 60, 180 };
constexpr double kBefore = 2.0, kAfter = 3.5; // seconds before the first note, and after the last
constexpr std::uint32_t kBlur = 6;            // pictures in one

juce::String clock(double seconds)
{
    const int s = std::max(0, juce::roundToInt(seconds));
    return juce::String(s / 60) + ":" + juce::String(s % 60).paddedLeft('0', 2);
}

} // namespace

VideoPanel::VideoPanel(Stage& s, AudioHost& h, juce::PropertiesFile& p) : stage(s), host(h), settings(p)
{
    juce::StringArray names;
    for (const auto& f : kFormats)
        names.add(f.name);
    addList(passage, "What", "videoPassage", 0, { "The whole piece", "15 seconds, from where the player is", "30 seconds, from where the player is", "1 minute, from where the player is", "3 minutes, from where the player is" },
            "All of the piece in the player, or a passage of it: put the player where it begins");
    addList(format, "Picture", "videoFormat", 0, names, "Upright, the view follows the music when all the keys are asked for: they would be too thin to see");
    addList(rate, "Smoothness", "videoRate", 0, { "60 pictures a second", "30 pictures a second" }, "Sixty: the notes glide. Thirty: half the time to make it, and a smaller file");
    addList(behind, "Background", "videoBehind", 0,
            { "The mood's place", "Transparent, for a video editor", "Green, for a video editor", "Blue, for a video editor", "Black, for a video editor" },
            "To put the piano over a film of yours in a video editor. Transparent (a .mov, ProRes 4444) is the best where it is taken: DaVinci Resolve, Premiere, Final Cut, "
            "Kdenlive, Shotcut. Green or blue for the others, with their \"chroma key\". Black for their \"screen\" blending, which keeps every glow, but lets the piano be seen through");
    blur.setTooltip("What moves fast leaves a trace on each picture, as when it is filmed: softer to the eye. Several times longer to make");
    blur.setToggleState(settings.getBoolValue("videoBlur", false), juce::dontSendNotification);
    blur.onClick = [this] { settings.setValue("videoBlur", blur.getToggleState()); };
    rows.push_back({ std::make_unique<juce::Label>(juce::String(), juce::String()), &blur });
    clip.setSliderStyle(juce::Slider::LinearHorizontal);
    clip.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 20);
    clip.setRange(0.0, 100.0, 1.0);
    clip.setTextValueSuffix(" %");
    clip.setValue(settings.getDoubleValue("videoClipSound", 0.0), juce::dontSendNotification);
    clip.setTooltip("How loud the sound of the video behind the piano is, under the piano. At 0, the piano alone");
    clip.onValueChange = [this] { settings.setValue("videoClipSound", clip.getValue()); };
    rows.push_back({ std::make_unique<juce::Label>(juce::String(), "Its sound"), &clip });
    for (auto& r : rows) {
        r.label->setFont(theme::font(13.5f));
        addAndMakeVisible(*r.label);
        addAndMakeVisible(r.with);
    }
    words.setFont(theme::font(13.0f));
    words.setJustificationType(juce::Justification::topLeft);
    words.setMinimumHorizontalScale(1.0f);
    addAndMakeVisible(words);
    addChildComponent(bar);
    go.onClick = [this] {
        if (video.running())
            video.stop();
        else if (looked && !tools.there)
            look();
        else
            chooseFile();
    };
    show.onClick = [this] { made.revealToUser(); };
    addAndMakeVisible(go);
    addChildComponent(show);
    setSize(560, 372);
    refresh();
}

void VideoPanel::addList(juce::ComboBox& box, const juce::String& name, const char* key, int fallback, const juce::StringArray& items, const juce::String& help)
{
    box.addItemList(items, 1);
    box.setSelectedId(juce::jlimit(1, items.size(), settings.getIntValue(key, fallback) + 1), juce::dontSendNotification);
    box.setTooltip(help);
    box.onChange = [this, &box, key] {
        settings.setValue(key, box.getSelectedId() - 1);
        outcome.clear();
        refresh();
    };
    rows.push_back({ std::make_unique<juce::Label>(juce::String(), name), &box });
}

double VideoPanel::length() const
{
    const auto file = host.filePlayer.sequence();
    return file == nullptr ? 0.0 : file->length / std::max(0.01, host.filePlayer.getSpeed());
}

juce::String VideoPanel::title() const
{
    const auto file = host.filePlayer.sequence();
    return file == nullptr ? juce::String() : juce::File::createFileWithoutCheckingPath(juce::String::fromUTF8(file->path.c_str())).getFileNameWithoutExtension();
}

void VideoPanel::look()
{
    if (looking)
        return;
    looking = true;
    video.lookForTools([this](const VideoExport::Tools& t) {
        tools = t;
        looked = true;
        looking = false;
        refresh();
    });
}

void VideoPanel::visibilityChanged()
{
    if (isVisible() && !(looked && tools.there))
        look();
}

void VideoPanel::timerCallback()
{
    if (!isShowing())
        return;
    refresh();
}

void VideoPanel::refresh()
{
    if (!isTimerRunning())
        startTimerHz(5);
    const bool runs = video.running();
    share = video.progress();
    bar.setVisible(runs);
    bar.setTextToDisplay(video.words());
    for (auto& r : rows)
        r.with->setEnabled(!runs);

    // The mood may bring a video, which has a sound or not: looked at once.
    const auto& mood = stage.mood();
    const auto numbers = stage.moods().numbers(mood);
    const auto its = numbers.place == pf::StageMood::kVideo && behind.getSelectedId() == 1 ? mood.video : juce::String();
    if (its != clipOf) {
        clipOf = its;
        Stage::Video is;
        clipHeard = its.isNotEmpty() && Stage::lookAt(juce::File(its), is).isEmpty() && is.sound;
        resized();
    }

    const double all = length();
    juce::String text;
    auto colour = theme::dim;
    if (runs)
        text = "The piano can be played meanwhile. The pictures are drawn one by one, none is skipped, however long each takes.";
    else if (outcome.isNotEmpty()) {
        text = outcome;
        colour = outcomeColour;
    } else if (looked && !tools.there) {
        text = "FFmpeg writes the videos: it is free, and is not on this computer yet.\n" + VideoExport::howToInstall() + "\nThen press the button.";
        colour = theme::busy;
    } else if (all <= 0.0) {
        text = "Open a MIDI file in the player first: your recorded takes and the autopilot's improvisations are files too.";
        colour = theme::busy;
    } else {
        const int only = kPassages[juce::jlimit(1, (int) std::size(kPassages), passage.getSelectedId()) - 1];
        const double from = host.filePlayer.position() / std::max(0.01, host.filePlayer.getSpeed()), lasts = only == 0 ? all + kBefore + kAfter : std::min((double) only, all - from + kAfter);
        text = title() + ", " + clock(lasts) + (only != 0 ? " from " + clock(from) : juce::String()) + ", in the mood \"" + mood.name + "\", with the piano as you hear it now.\n";
        const bool through = behind.getSelectedId() == 2;
        text << (through ? juce::String("A .mov with transparency (ProRes 4444): editors want it whole, some ") + (rate.getSelectedId() == 1 ? "4" : "2") + " GB a minute in 1080p, four times that in 4K."
                         : juce::String("An .mp4 (H.264, AAC), as YouTube asks for."));
        if (behind.getSelectedId() == 1 && clipOf.isNotEmpty())
            text << "\nThe video behind is that of somebody: if it is not yours, YouTube may keep yours from being seen.";
    }
    words.setText(text, juce::dontSendNotification);
    words.setColour(juce::Label::textColourId, colour);
    go.setButtonText(runs ? "Stop" : looked && !tools.there ? "Look for FFmpeg again" : "Make the video...");
    go.setEnabled(runs || (looked && (!tools.there || all > 0.0)));
    show.setVisible(!runs && made.existsAsFile() && outcome.isNotEmpty());
}

void VideoPanel::chooseFile()
{
    juce::File folder(settings.getValue("videoFolder"));
    if (!folder.isDirectory())
        folder = juce::File::getSpecialLocation(juce::File::userMoviesDirectory);
    if (!folder.isDirectory())
        folder = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
    const juce::String extension = behind.getSelectedId() == 2 ? ".mov" : ".mp4";
    const auto name = juce::File::createLegalFileName(title());
    chooser = std::make_unique<juce::FileChooser>("The video", folder.getChildFile((name.isEmpty() ? juce::String("piano") : name) + extension), "*" + extension);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                         [safe = juce::Component::SafePointer<VideoPanel>(this), extension](const juce::FileChooser& fc) {
                             if (const auto file = fc.getResult(); safe != nullptr && file != juce::File())
                                 safe->make(file.hasFileExtension(extension) ? file : file.getSiblingFile(file.getFileName() + extension));
                         });
}

void VideoPanel::make(const juce::File& target)
{
    VideoExport::Job job;
    juce::String error;
    job.target = target;
    job.film = stage.film();
    if (sound)
        job.sound = sound(error);
    double end = 0.0;
    for (const auto& n : job.film.notes)
        end = std::max(end, n.end);
    if (error.isEmpty() && end <= 0.0)
        error = "Nothing to film: no part of the file is played";
    if (error.isNotEmpty()) {
        outcome = error;
        outcomeColour = theme::busy;
        refresh();
        return;
    }
    settings.setValue("videoFolder", target.getParentDirectory().getFullPathName());

    auto& film = job.film;
    const auto& shape = kFormats[juce::jlimit(1, (int) std::size(kFormats), format.getSelectedId()) - 1];
    film.width = shape.width;
    film.height = shape.height;
    film.fps = rate.getSelectedId() == 2 ? 30 : 60;
    film.samples = blur.getToggleState() ? kBlur : 1;
    film.behind = (std::uint32_t) (behind.getSelectedId() - 1);
    film.look.smoothing = std::max(film.look.smoothing, 3.0f); // (nobody waits for it: the best edges)
    if (film.height > film.width && film.look.range > 76.5f)
        film.look.range = -1.0f;
    film.soundOfVideo = clipHeard ? (float) clip.getValue() / 100.0f : 0.0f;

    const int only = kPassages[juce::jlimit(1, (int) std::size(kPassages), passage.getSelectedId()) - 1];
    const double from = host.filePlayer.position();
    film.begin = only == 0 || from < 0.05 ? -kBefore * film.speed : from;
    film.seconds = (end - film.begin) / film.speed + kAfter;
    film.fadeIn = film.begin < 0.0 ? 0.5 : 0.3;
    film.fadeOut = film.seconds > only && only != 0 ? 1.0 : 1.5;
    if (only != 0) {
        film.seconds = std::min(film.seconds, (double) only);
        const double until = film.begin / film.speed + film.seconds; // (what comes after is not rendered)
        juce::MidiMessageSequence cut;
        for (const auto* e : job.sound.sequence)
            if (e->message.getTimeStamp() < until)
                cut.addEvent(e->message);
        job.sound.sequence = cut;
    }

    outcome.clear();
    made = juce::File();
    video.start(std::move(job), [this](const VideoExport::Result& r) {
        made = r.ok ? r.file : juce::File();
        outcome = r.ok ? r.file.getFileName() + " is there (" + juce::File::descriptionOfSizeInBytes(r.file.getSize()) + "), in " + r.file.getParentDirectory().getFullPathName()
                  : r.stopped ? juce::String("Stopped: nothing was kept.")
                              : "The video could not be made: " + r.trouble;
        outcomeColour = r.ok ? theme::good : r.stopped ? theme::busy : theme::bad;
        refresh();
        if (onDone)
            onDone(r);
    });
    refresh();
}

void VideoPanel::paint(juce::Graphics& g) { g.fillAll(theme::background); }

void VideoPanel::resized()
{
    auto b = getLocalBounds().reduced(16, 12);
    auto buttons = b.removeFromBottom(30);
    go.setBounds(buttons.removeFromLeft(190));
    buttons.removeFromLeft(10);
    show.setBounds(buttons.removeFromLeft(190));
    b.removeFromBottom(10);
    for (auto& r : rows) {
        const bool seen = r.with != &clip || clipHeard;
        r.label->setVisible(seen);
        r.with->setVisible(seen);
        if (!seen)
            continue;
        auto row = b.removeFromTop(32);
        r.label->setBounds(row.removeFromLeft(110));
        r.with->setBounds(row.reduced(0, 3));
    }
    b.removeFromTop(8);
    bar.setBounds(b.removeFromBottom(24));
    b.removeFromBottom(6);
    words.setBounds(b);
}

} // namespace pf::app
