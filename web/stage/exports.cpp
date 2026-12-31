// SPDX-License-Identifier: AGPL-3.0-or-later

// The piano in 3D in a web page: what serve.cpp is to the application, as a few functions for site/stage-worker.js. The notes
// played and where the music is come from the audio worklet, in its own frames; the page asks for each picture as its canvas is
// about to be shown, for the frame that is heard then.
#include "mood_turn.hpp"
#include "renderer.hpp"
#include "session.hpp"

#include <pianoforge/audio_feed.hpp>
#include <pianoforge/midi_sequence.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace pf::stage {
void* webGL(const char* name); // gl_web.cpp
}

namespace {

using namespace pf::stage;

struct Stage {
    Renderer renderer;
    Session session;
    MoodTurn mood;
    pf::StageLook look;
    std::shared_ptr<const pf::MidiSequence> music;
    std::vector<bool> parts;
    int transpose = 0;
    std::vector<Layer> layers;
    View view;
    bool lookChanged = true, scoreChanged = true, begun = false;
    // The hands of the music are reckoned by another worker (site/stage-planner.js): the notes it is asked for, as bytes, and what
    // waits for them.
    std::vector<char> asked;
    std::promise<Session::Plans> awaited;
};
std::unique_ptr<Stage> g_stage;
std::string g_error;

/// The numbers of the look that a page may set, by their names there.
struct Named { const char* name; float pf::StageLook::* number; };
constexpr Named kNamed[] = {
    { "mood", &pf::StageLook::mood }, { "hands", &pf::StageLook::hands }, { "flesh", &pf::StageLook::flesh }, { "skin", &pf::StageLook::skin },
    { "undertone", &pf::StageLook::undertone }, { "smoothing", &pf::StageLook::smoothing }, { "motion", &pf::StageLook::motion },
    { "handsIdle", &pf::StageLook::handsIdle },
    { "range", &pf::StageLook::range }, { "rangeFirst", &pf::StageLook::rangeFirst }, { "rangeLast", &pf::StageLook::rangeLast },
    { "pitch", &pf::StageLook::pitch }, { "secondsAhead", &pf::StageLook::secondsAhead }, { "light", &pf::StageLook::light },
    { "bloom", &pf::StageLook::bloom }, { "reflection", &pf::StageLook::reflection }, { "sparkles", &pf::StageLook::sparkles },
};

} // namespace

extern "C" {

const char* pfs_error() { return g_error.c_str(); }

/// On the current WebGL context: asks for the shaders. 0, or 1 (pfs_error() says why).
int pfs_ask()
{
    g_error.clear();
    if (!loadGL(webGL)) {
        g_error = "this browser's WebGL lacks something";
        return 1;
    }
    g_stage = std::make_unique<Stage>();
    g_stage->renderer.ask();
    g_stage->session.planner = [s = g_stage.get()](std::vector<Note> notes) {
        const auto* from = reinterpret_cast<const char*>(notes.data());
        s->asked.assign(from, from + notes.size() * sizeof(Note));
        s->awaited = {};
        return s->awaited.get_future();
    };
    return 0;
}

/// Whether they are there: pfs_start() then waits for nothing.
int pfs_arrived() { return g_stage->renderer.arrived() ? 1 : 0; }
int pfs_start() { return g_stage->renderer.start(g_error) ? 0 : 1; }

/// The notes whose hands are to be reckoned elsewhere, and how many bytes that is (0: none): to be taken once.
const char* pfs_asked() { return g_stage->asked.data(); }
int pfs_asked_size() { return (int) g_stage->asked.size(); }
void pfs_asked_taken() { g_stage->asked.clear(); }
/// And what came of them (pfs_plan's, there).
void pfs_planned(const char* data, int size)
{
    Session::Plans made { HandPlan(Hand::left), HandPlan(Hand::right) };
    const char* const end = data + size;
    if (made[0].read(data, end) && made[1].read(data, end))
        g_stage->awaited.set_value(std::move(made));
}

/// In the other worker, where nothing is drawn: the hands of those notes. The size of what is at pfs_plan_at().
std::vector<char> g_plan;
int pfs_plan(const char* data, int size)
{
    std::vector<Note> notes((std::size_t) size / sizeof(Note));
    std::memcpy(notes.data(), data, notes.size() * sizeof(Note));
    const Session::Plans made = Session::plansOf(notes);
    g_plan.clear();
    made[0].write(g_plan);
    made[1].write(g_plan);
    return (int) g_plan.size();
}
const char* pfs_plan_at() { return g_plan.data(); }

void pfs_rate(double framesPerSecond)
{
    g_stage->session.setRate(framesPerSecond);
    g_stage->session.reset();
}

/// 0, or 1 when there is no such number.
int pfs_set(const char* name, float value)
{
    for (const Named& n : kNamed)
        if (std::strcmp(n.name, name) == 0) {
            g_stage->look.*n.number = value;
            g_stage->lookChanged = true;
            return 0;
        }
    if (std::strcmp(name, "lighterHands") == 0) {
        g_stage->renderer.lighterHands = value > 0.5f;
        return 0;
    }
    if (std::strcmp(name, "transpose") == 0) {
        g_stage->transpose = (int) value;
        g_stage->scoreChanged = true;
        return 0;
    }
    return 1;
}

/// The music to come: a MIDI file's bytes (none: played live). 0, or 1.
int pfs_midi(const unsigned char* data, int size)
{
    Stage& s = *g_stage;
    s.music = nullptr;
    s.parts.clear();
    s.transpose = 0;
    s.scoreChanged = true;
    if (data == nullptr || size <= 0)
        return 0;
    g_error.clear();
    s.music = pf::readMidiFile(data, (std::size_t) size, g_error);
    if (s.music == nullptr)
        return 1;
    for (const auto& part : s.music->parts)
        s.parts.push_back(!part.drums);
    return 0;
}

void pfs_part(int part, int on)
{
    if (part >= 0 && part < (int) g_stage->parts.size()) {
        g_stage->parts[(std::size_t) part] = on != 0;
        g_stage->scoreChanged = true;
    }
}

/// What reached the engine: four numbers each, its frame, its status, its two data.
void pfs_events(const double* numbers, int count)
{
    std::vector<pf::FeedEvent> events((std::size_t) std::max(0, count));
    for (std::size_t i = 0; i < events.size(); ++i, numbers += 4)
        events[i] = { (std::uint64_t) numbers[0], (std::uint8_t) numbers[1], (std::uint8_t) numbers[2], (std::uint8_t) numbers[3], 0, 0 };
    g_stage->session.add(events.data(), (int) events.size());
}

void pfs_transport(double frame, double song, double speed, int playing)
{
    g_stage->session.setTransport({ frame, song, speed, playing != 0 ? 1u : 0u, 0u });
}

/// The picture of the frame heard as it is seen, on the canvas. `since`: seconds since the last one; `clock`: those that pass.
/// 0; 1: the mood is being prepared, another one is shown; 2: nothing is yet; -1: it cannot be drawn (pfs_error()).
int pfs_draw(double feedFrame, double since, double clock, int width, int height)
{
    Stage& s = *g_stage;
    if (s.lookChanged) {
        s.session.setLook(s.look);
        s.lookChanged = false;
    }
    if (s.scoreChanged) {
        s.session.setScore(s.music != nullptr ? notesOf(*s.music, [&s](int p) { return p < (int) s.parts.size() && s.parts[(std::size_t) p]; }, s.transpose)
                                              : std::vector<pf::StageNote> {});
        s.scoreChanged = false;
    }
    const unsigned with = s.look.hands <= 0.0f ? 0u : s.look.flesh > 0.5f ? Renderer::someFlesh : Renderer::someGlassHands;
    const bool hands = s.renderer.has(with), place = s.begun || s.renderer.ready(Worn { moodOf({ s.look }), s.look.tuned });
    if (!s.begun && !(hands && place)) // (all of it asked for at once)
        return 2;
    s.begun = true;
    if (!s.renderer.resize(width, height, std::min(s.look.smoothing, 2.0f), g_error)) // (each point of a pixel for itself: not there)
        return -1;
    s.session.at(feedFrame, since, s.layers, s.view);
    const Camera camera = makeCamera(s.view, s.look.pitch, width, height, s.look.hands > 0.0f ? kBelowForHands : 0.0f);
    HandPlan::Aim left, right; // (none, until there is what to draw them with)
    if (with != 0 && hands)
        s.session.handsAt(feedFrame, std::min(since, 0.25), left, right);
    s.mood.follow(s.look, 0.0f, clock, [&s](const Worn& m) { return s.renderer.ready(m); });
    const auto dressed = [&](const Worn& worn) {
        Look l = wearing(s.look, worn);
        l.music = s.session.songAt(feedFrame);
        l.clock = clock;
        s.renderer.dress(l);
        return l;
    };
    const Look former = dressed(s.mood.before()), drawn = dressed(s.mood.now());
    s.renderer.draw([&](Frame& f, double, const Look& l) {
        buildFrame(f, s.layers, clock, l, camera);
        placeHands(f, left, right, l, clock);
    }, clock, drawn, camera, {}, &former, s.mood.progress());
    s.renderer.show();
    if (!s.renderer.trouble().empty()) {
        g_error = s.renderer.trouble();
        return -1;
    }
    return s.mood.waits() ? 1 : 0;
}

} // extern "C"
