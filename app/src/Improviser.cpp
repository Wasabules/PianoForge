// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Improviser.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace pf::app {

namespace {

constexpr double kUnloadAfterMs = 300000.0;

juce::var object(std::initializer_list<std::pair<const char*, juce::var>> properties)
{
    auto* o = new juce::DynamicObject;
    for (const auto& [name, value] : properties)
        o->setProperty(name, value);
    return juce::var(o);
}

juce::var controlsMessage(const Improviser::Controls& c)
{
    return object({ { "density", c.density }, { "loudness", c.loudness }, { "variety", c.variety } });
}

struct PromptNote {
    double t, duration;
    int key, velocity;
};

/// The notes (cut at the prompt's length) and the sustain pedal's moves of a prompt.
void readPrompt(const Improviser::Prompt& prompt, std::vector<PromptNote>& notes, std::vector<std::pair<double, int>>& pedals)
{
    std::map<int, PromptNote> down;
    const auto close = [&](int key, double t) {
        if (const auto it = down.find(key); it != down.end()) {
            it->second.duration = std::min(t, prompt.length) - it->second.t;
            if (it->second.duration > 0.0)
                notes.push_back(it->second);
            down.erase(it);
        }
    };
    for (const auto* e : prompt.sequence) {
        const auto& m = e->message;
        const double t = std::max(0.0, m.getTimeStamp());
        if (m.isNoteOnOrOff())
            close(m.getNoteNumber(), t);
        if (t >= prompt.length)
            continue;
        if (m.isNoteOn())
            down[m.getNoteNumber()] = { t, 0.0, m.getNoteNumber(), m.getVelocity() };
        else if (m.isControllerOfType(64))
            pedals.emplace_back(t, m.getControllerValue());
    }
    while (!down.empty())
        close(down.begin()->first, prompt.length);
    std::sort(notes.begin(), notes.end(), [](const auto& a, const auto& b) { return a.t < b.t; });
}

} // namespace

juce::File Improviser::logFile()
{
    return Improvisers::dataFolder().getChildFile("engine.log");
}

juce::var Improviser::promptMessage(const Prompt& prompt, double seconds)
{
    std::vector<PromptNote> notes;
    std::vector<std::pair<double, int>> pedals;
    readPrompt(prompt, notes, pedals);
    const double begin = std::max(0.0, prompt.length - seconds);
    juce::Array<juce::var> n, p;
    for (const auto& e : notes)
        if (e.t >= begin)
            n.add(juce::Array<juce::var> { e.t - begin, e.duration, e.key, e.velocity });
    int before = 0;
    for (const auto& [t, value] : pedals) {
        if (t < begin) {
            before = value;
            continue;
        }
        if (p.isEmpty() && before > 0)
            p.add(juce::Array<juce::var> { 0.0, before });
        p.add(juce::Array<juce::var> { t - begin, value });
    }
    return object({ { "type", "start" }, { "notes", n }, { "pedals", p }, { "length", prompt.length - begin } });
}

juce::String Improviser::start(const ImproviserInfo& engine, const Prompt& prompt, const Controls& controls, int seed)
{
    if (!engine.ready)
        return engine.installable ? engine.name + " is not installed yet" : juce::String("Python 3.11 or later was not found: this engine needs it");
    auto message = promptMessage(prompt);
    if (engine.needsStart && message["notes"].size() == 0)
        return engine.name + " only continues something: play a few bars first, or open a MIDI file";
    player.stop();

    if (process == nullptr || !process->running() || running.id != engine.id || running.command != engine.command) {
        shutdown();
        running = engine;
        logFile().getParentDirectory().createDirectory();
        PipedProcess::Options o;
        o.command = engine.command;
        o.environment = Improvisers::environment();
        o.log = logFile();
        o.onLine = [this](const juce::String& line) { received(line); };
        o.onEnd = [this] {
            const std::scoped_lock lock(mutex);
            closed = true;
            if (error.isEmpty() && !ended)
                error = "the engine stopped by itself";
            player.end(asked); // what it had written plays to its end
            ended = true;
        };
        process = std::make_unique<PipedProcess>();
        if (const auto problem = process->start(std::move(o)); problem.isNotEmpty()) {
            process.reset();
            return problem;
        }
    }

    const int piece = player.begin();
    leadIn = prompt.heard ? prompt.length : 0.0;
    if (prompt.heard) {
        std::vector<PromptNote> notes;
        std::vector<std::pair<double, int>> pedals;
        readPrompt(prompt, notes, pedals);
        for (const auto& e : notes)
            player.note(piece, e.t, e.duration, e.key, e.velocity);
        for (const auto& [t, value] : pedals)
            player.pedal(piece, t, value);
        player.pedal(piece, leadIn, 0);
        player.written(piece, leadIn);
    }
    {
        const std::scoped_lock lock(mutex);
        asked = piece;
        writtenFrom = leadIn;
        ended = false;
        error.clear();
    }
    finishAsked = false;
    sent = controls;
    auto* o = message.getDynamicObject();
    o->setProperty("piece", piece);
    o->setProperty("seed", seed);
    o->setProperty("ahead", ImproviserPlayer::kMostAhead);
    o->setProperty("controls", controlsMessage(controls));
    if (!send(message)) {
        stop();
        return running.name + " does not answer (its log: " + logFile().getFullPathName() + ")";
    }
    startTimerHz(5);
    return {};
}

void Improviser::stop()
{
    player.stop();
    {
        const std::scoped_lock lock(mutex);
        asked = 0;
        ended = true;
    }
    finishAsked = false;
    send(object({ { "type", "stop" } }));
    idleSince = juce::Time::getMillisecondCounterHiRes();
}

void Improviser::finish()
{
    if (!player.isPlaying() || !running.ending) {
        stop();
        return;
    }
    finishAsked = true;
    send(object({ { "type", "finish" } }));
}

void Improviser::setControls(const Controls& c)
{
    if (c == sent)
        return;
    sent = c;
    send(object({ { "type", "set" }, { "controls", controlsMessage(c) } }));
}

void Improviser::shutdown()
{
    stopTimer();
    player.stop();
    if (process != nullptr) {
        process->write("{\"type\":\"quit\"}");
        process.reset();
    }
    const std::scoped_lock lock(mutex);
    asked = answering = 0;
    ready = closed = false;
    ended = true;
    note.clear();
    error.clear();
}

bool Improviser::send(const juce::var& message)
{
    return process != nullptr && process->write(juce::JSON::toString(message, true));
}

void Improviser::received(const juce::String& line)
{
    const auto m = juce::JSON::parse(line);
    const auto type = m["type"].toString();
    const std::scoped_lock lock(mutex);
    if (type == "begin")
        answering = (int) m["piece"];
    else if (type == "ready")
        ready = true;
    else if (type == "status")
        note = m["text"].toString().substring(0, 200);
    else if (type == "error")
        error = m["text"].toString().substring(0, 400);
    if (answering != asked || asked == 0)
        return; // a piece dropped since
    if (type == "note") {
        player.note(asked, writtenFrom + (double) m["t"], (double) m["d"], (int) m["k"], (int) m["v"]);
    } else if (type == "pedal") {
        player.pedal(asked, writtenFrom + (double) m["t"], (int) m["v"]);
    } else if (type == "written") {
        player.written(asked, writtenFrom + (double) m["t"]);
    } else if (type == "end") {
        player.end(asked);
        ended = true;
    }
}

void Improviser::refresh()
{
    if (player.isPlaying()) {
        idleSince = juce::Time::getMillisecondCounterHiRes();
        send(object({ { "type", "position" }, { "t", std::max(0.0, player.position() - leadIn) } }));
    } else if (process != nullptr && juce::Time::getMillisecondCounterHiRes() - idleSince > kUnloadAfterMs) {
        shutdown(); // its memory given back
    }
}

Improviser::State Improviser::state() const
{
    const std::scoped_lock lock(mutex);
    if (!player.isPlaying())
        return error.isNotEmpty() ? State::failed : State::off;
    if (player.isWaiting())
        return !ready ? State::loading : player.waits() > 0 ? State::waiting : State::writing;
    return finishAsked ? State::finishing : State::playing;
}

juce::String Improviser::status() const
{
    const auto now = state();
    const std::scoped_lock lock(mutex);
    const auto time = [](double t) { return juce::String((int) t / 60) + ":" + juce::String((int) t % 60).paddedLeft('0', 2); };
    const double at = player.position() - leadIn;
    switch (now) {
    case State::off: return process != nullptr && ready ? running.name + " is ready" : juce::String();
    case State::loading: return running.name + ": " + (note.isNotEmpty() ? note : juce::String("starting..."));
    case State::writing: return "Writing the first seconds...";
    case State::waiting: return "Waiting for " + running.name + ": it writes more slowly than the music goes. Fewer notes, or a lighter engine, would help.";
    case State::failed: return running.name + ": " + error;
    case State::finishing: return "Coming to its end...";
    case State::playing: break;
    }
    if (at < 0.0)
        return "Playing the start; " + running.name + " takes over in " + juce::String((int) std::ceil(-at)) + " s";
    juce::String text = running.name + " is playing: " + time(at);
    if (ended)
        text << (error.isNotEmpty() ? "; " + error : juce::String(", its last notes"));
    else
        text << ", " << juce::String(std::max(0.0, player.writtenTo() - player.position()), 0) << " s written ahead";
    if (player.waits() > 0)
        text << " (waited " << player.waits() << (player.waits() == 1 ? " time)" : " times)");
    return text;
}

} // namespace pf::app
