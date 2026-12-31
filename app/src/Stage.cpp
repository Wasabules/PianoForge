// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Stage.h"

#include "OwnLocation.h"

#include <scene.hpp> // stage/: the notes of a file, a hand to each

namespace pf::app {

namespace {

struct Known {
    const char* key;
    double fallback;
};
constexpr Known kSettings[] = { { "stageRange", 88 }, { "stageSecondsAhead", 3.0 }, { "stagePitch", 26.0 }, { "stageAlwaysRise", 0 }, { "stageMood", 0 }, { "stageMoodLoud", -1 }, { "stageMoodForce", 50 }, { "stageMoodTour", 4294967295.0 }, { "stageHands", 0 }, { "stageHandsBody", 40 }, { "stageHandsOf", 1 }, { "stageSkin", 25 }, { "stageUndertone", 0 }, { "stageSmoothing", 3 }, { "stageLamp", 0 }, { "stageHandsIdle", 6 } };
constexpr const char* kLight = "stageLight"; // the one chosen, in writing
// Beside the numbers of the stage's moods: the moods that are not the stage's, by their keys.
constexpr const char *kMood = "stageMoodKey", *kLoud = "stageMoodLoudKey", *kNotInTour = "stageMoodTourWithout";

} // namespace

Stage::Stage(juce::PropertiesFile& s, AudioHost& h, StreamLook& l) : settings(s), host(h), look(l), link(h.stageChannel()), library(s) {}

double Stage::get(Setting s) const { return settings.getDoubleValue(kSettings[(int) s].key, kSettings[(int) s].fallback); }

void Stage::set(Setting s, double value)
{
    settings.setValue(kSettings[(int) s].key, value);
    poll();
}

pf::StageLight Stage::light() const
{
    if (get(Setting::lamp) < 0.5) {
        auto its = lightOf(mood());
        its.own = 0.0f; // (the mood's, even when somebody gave it those lamps)
        return its;
    }
    pf::StageLight l;
    return pf::lightFrom(settings.getValue(kLight).toRawUTF8(), l) ? l : pf::kStageLights[0].light;
}

void Stage::setLight(const pf::StageLight& l)
{
    settings.setValue(kLight, juce::String(pf::textOf(l)));
    set(Setting::lamp, 1.0);
}

const StageMoodEntry& Stage::mood() const
{
    if (const auto* e = library.find(settings.getValue(kMood)); e != nullptr)
        return *e;
    return library.all()[(std::size_t) juce::jlimit(0, pf::kStageMoods - 1, (int) get(Setting::mood))];
}

const StageMoodEntry* Stage::loud() const
{
    if (get(Setting::moodLoud) < -0.5)
        return nullptr;
    if (const auto* e = library.find(settings.getValue(kLoud)); e != nullptr)
        return e;
    return &library.all()[(std::size_t) juce::jlimit(0, pf::kStageMoods - 1, (int) get(Setting::moodLoud))];
}

void Stage::setMood(const juce::String& key)
{
    if (const auto* e = library.find(key)) {
        settings.setValue(kMood, e->from == StageMoodEntry::From::stage ? juce::String() : key);
        ++serial;
        set(Setting::mood, e->base);
    }
}

void Stage::setLoud(const juce::String& key)
{
    const auto* e = library.find(key);
    settings.setValue(kLoud, e == nullptr || e->from == StageMoodEntry::From::stage ? juce::String() : key);
    ++serial;
    set(Setting::moodLoud, e != nullptr ? e->base : -1);
}

void Stage::tune(const juce::String& key, const pf::StageMood& to)
{
    library.tune(key, to);
    poll();
}

pf::StageLight Stage::lightOf(const StageMoodEntry& e) const
{
    const auto lamp = library.numbers(e).lamp;
    return lamp.own > 0.5f ? lamp : pf::moodLight(e.base);
}

void Stage::setLightOf(const juce::String& key, const pf::StageLight& l)
{
    if (const auto* e = library.find(key)) {
        auto to = library.numbers(*e);
        to.lamp = l.own > 0.5f ? l : pf::StageLight {};
        settings.setValue(kSettings[(int) Setting::lamp].key, 0.0); // (one light for them all would hide it)
        tune(key, to);
    }
}

bool Stage::inTour(const StageMoodEntry& e) const
{
    if (e.from == StageMoodEntry::From::stage)
        return ((std::uint32_t) get(Setting::moodTour) >> e.base & 1u) != 0;
    return !juce::StringArray::fromTokens(settings.getValue(kNotInTour), "|", {}).contains(e.key);
}

void Stage::setInTour(const StageMoodEntry& e, bool in)
{
    if (e.from == StageMoodEntry::From::stage) {
        const auto bits = (std::uint32_t) get(Setting::moodTour), bit = 1u << e.base;
        set(Setting::moodTour, (double) (in ? bits | bit : bits & ~bit));
        return;
    }
    auto without = juce::StringArray::fromTokens(settings.getValue(kNotInTour), "|", {});
    without.removeString(e.key);
    if (!in)
        without.add(e.key);
    without.removeEmptyStrings();
    settings.setValue(kNotInTour, without.joinIntoString("|"));
}

void Stage::stepMood(int way)
{
    const auto& all = library.all();
    const int count = (int) all.size(), now = (int) (&mood() - all.data());
    for (int i = 1; i <= count; ++i)
        if (const auto& next = all[(std::size_t) (((now + way * i) % count + count) % count)]; inTour(next)) {
            setMood(juce::String(next.key));
            return;
        }
}

pf::StageLook Stage::lookNow() const
{
    const auto& v = look.values();
    const auto f = [&v](const char* key) { return (float) v.get(key); };
    pf::StageLook l;
    l.colourMode = f("color_mode");
    l.hueLeft = f("hue_left");
    l.hueRight = f("hue_right");
    l.hueWhite = f("hue_white");
    l.hueBlack = f("hue_black");
    l.hue = f("hue");
    l.saturation = f("saturation");
    l.light = f("glow");
    l.bloom = f("bloom");
    l.reflection = f("reflection");
    l.sparkles = f("sparkles");
    l.handAdaptive = f("hand_adaptive");
    l.handSplit = f("hand_split");
    l.range = (float) get(Setting::range);
    l.secondsAhead = (float) get(Setting::secondsAhead);
    l.pitch = (float) get(Setting::pitch);
    l.motion = get(Setting::alwaysRise) > 0.5 ? 1.0f : 0.0f;
    const auto& shown = mood();
    l.mood = (float) shown.base;
    l.tuned = library.forStage(shown);
    if (const auto* other = loud()) {
        l.moodLoud = (float) other->base;
        l.tunedLoud = library.forStage(*other);
    } else
        l.moodLoud = -1.0f;
    l.moodForce = (float) get(Setting::moodForce);
    l.hands = get(Setting::hands) > 0.5 ? (float) std::clamp(get(Setting::handsBody), 1.0, 100.0) : 0.0f;
    l.flesh = get(Setting::handsOf) > 0.5 ? 1.0f : 0.0f;
    l.skin = (float) std::clamp(get(Setting::skin), 0.0, 100.0);
    l.undertone = (float) std::clamp(get(Setting::undertone), -100.0, 100.0);
    l.handsIdle = (float) std::clamp(get(Setting::handsIdle), 0.0, 100.0);
    l.smoothing = (float) std::clamp(get(Setting::smoothing), 0.0, 4.0);
    if (get(Setting::lamp) > 0.5) // (else the stage gives each mood its own, as it comes and goes)
        l.lamp = light();
    return l;
}

void Stage::poll()
{
    if (!link.isOpen())
        return;
    link.appIsHere();
    if (library.poll({ mood().key, loud() != nullptr ? loud()->key : juce::String() }))
        ++serial;
    if (const auto now = lookNow(); !everSent || !(now == sent)) {
        sent = now;
        everSent = true;
        link.setLook(now);
    }

    // The music to come: the autopilot's while it plays, else the file's, as it is played.
    if (host.improviser.isPlaying()) {
        std::vector<pf::StageNote> notes;
        if (!fromImproviser)
            improvised = 0;
        if (host.improviser.notes(improvised, notes) || !fromImproviser)
            link.setScore(notes);
        fromImproviser = true;
    } else {
        const auto file = host.filePlayer.sequence();
        std::uint64_t on[2] {};
        for (int p = 0; file != nullptr && p < (int) file->parts.size() && p < 128; ++p)
            on[p >> 6] |= (std::uint64_t) (host.filePlayer.partEnabled(p) ? 1 : 0) << (p & 63);
        const int shift = host.filePlayer.getTranspose();
        if (fromImproviser || file != sequence || on[0] != parts[0] || on[1] != parts[1] || shift != transpose) {
            fromImproviser = false;
            sequence = file;
            parts[0] = on[0];
            parts[1] = on[1];
            transpose = shift;
            link.setScore(file != nullptr ? pf::stage::notesOf(*file, [this](int p) { return host.filePlayer.partEnabled(p); }, shift)
                                          : std::vector<pf::StageNote> {});
        }
    }

    // The program: there when someone watches.
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (process != nullptr && !process->isRunning()) {
        if (now - startedMs < 3000.0 && link.wanted(1.0)) // it could not draw, or crashed
            ++failures;
        else
            failures = 0;
        process.reset();
    }
    if (process == nullptr && link.wanted(1.0) && !link.stageIsHere() && now - startedMs > (failures == 0 ? 500.0 : failures < 4 ? 3000.0 : 30000.0))
        start();
}

pf::StageFilm Stage::film() const
{
    pf::StageFilm f;
    f.look = lookNow();
    f.speed = host.filePlayer.getSpeed();
    if (const auto file = host.filePlayer.sequence())
        f.notes = pf::stage::notesOf(*file, [this](int p) { return host.filePlayer.partEnabled(p); }, host.filePlayer.getTranspose());
    settings.getValue("stageCard").copyToUTF8(f.card, sizeof f.card);
    return f;
}

juce::String Stage::lookAt(const juce::File& video, Video& out)
{
    out = {};
    juce::ChildProcess asked;
    if (!program().existsAsFile() || !asked.start(juce::StringArray { program().getFullPathName(), "--video-is", video.getFullPathName() }, juce::ChildProcess::wantStdOut))
        return "The 3D piano's program (pianoforge-stage) is not beside PianoForge";
    const auto said = asked.readAllProcessOutput().trim();
    if (said.startsWith("wrong "))
        return "This video cannot be used: " + said.fromFirstOccurrenceOf(" ", false, false);
    const auto words = juce::StringArray::fromTokens(said, false);
    if (words.size() < 6 || words[0] != "video")
        return "This video cannot be used";
    out = { words[1].getIntValue(), words[2].getIntValue(), words[3].getDoubleValue(), words[4].getDoubleValue(), words[5] == "sound" };
    return {};
}

juce::File Stage::program()
{
    if (const auto named = juce::SystemStats::getEnvironmentVariable("PIANOFORGE_STAGE", {}); named.isNotEmpty())
        return juce::File(named);
#if JUCE_WINDOWS
    const juce::String name = "pianoforge-stage.exe";
#else
    const juce::String name = "pianoforge-stage";
#endif
    const auto here = executableFolder();
    if (const auto beside = here.getChildFile(name); beside.existsAsFile())
        return beside;
    // A build folder: <build>/app/PianoForgeApp_artefacts/<configuration>/ and <build>/stage/ (macOS: inside the .app), or
    // <build>/stage/<configuration>/ (Visual Studio's).
    auto up = here;
    for (int i = 0; i < 7; ++i, up = up.getParentDirectory())
        for (const auto& built : { up.getChildFile("stage/" + name), up.getChildFile("stage/" + here.getFileName() + "/" + name) })
            if (built.existsAsFile())
                return built;
    return {};
}

void Stage::start()
{
    startedMs = juce::Time::getMillisecondCounterHiRes();
    const auto file = program();
    if (!file.existsAsFile()) {
        trouble = "The 3D piano's program (pianoforge-stage) is not beside PianoForge";
        failures = 4;
        return;
    }
    trouble.clear();
    juce::StringArray command { file.getFullPathName(), "--serve" };
    if (const auto card = settings.getValue("stageCard"); card.isNotEmpty())
        command.addArray({ "--card", card });
    process = std::make_unique<juce::ChildProcess>();
    if (!process->start(command, 0)) {
        process.reset();
        trouble = "The 3D piano's program does not start";
        ++failures;
    }
}

juce::String Stage::status() const
{
    if (!link.isOpen())
        return "Another PianoForge is running: the 3D piano shows that one";
    if (trouble.isNotEmpty())
        return trouble;
    float ms = 0.0f;
    const auto text = juce::String::fromUTF8(link.status(ms).c_str());
    if (!link.stageIsHere())
        return text.startsWith("Cannot") ? text : juce::String("Starting...");
    return ms > 0.0f ? text + "  -  " + juce::String(ms, 1) + " ms a picture" : text;
}

} // namespace pf::app
