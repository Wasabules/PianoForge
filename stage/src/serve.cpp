// SPDX-License-Identifier: AGPL-3.0-or-later

#include "serve.hpp"

#include "context.hpp"
#include "renderer.hpp"
#include "mood_turn.hpp"
#include "session.hpp"

#include <pianoforge/audio_feed.hpp>
#include <pianoforge/stage_channel.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

#if defined(_WIN32)
extern "C" __declspec(dllimport) unsigned __stdcall timeBeginPeriod(unsigned); // winmm: sleeps to the millisecond
#endif

namespace pf::stage {

namespace {

constexpr double kIdleSeconds = 6.0; // nobody asked, or PianoForge silent, for so long: the end

/// PianoForge's feed: its rate, and the events of the keys, into the session.
class FeedFollower {
public:
    void follow(Session& session)
    {
        const std::uint64_t now = pf::feedClockNs();
        if (!feed.isOpen()) {
            if (now - lastTry < 500'000'000ull)
                return;
            lastTry = now;
            if (!feed.open())
                return;
        }
        pf::AudioFeedReader::Format format;
        if (!feed.format(format) || format.sampleRate == 0)
            return;
        if (format.session != current) { // the device opened again: another clock
            current = format.session;
            session.setRate(format.sampleRate);
            session.reset();
            next = feed.eventsWritten();
        }
        pf::FeedEvent events[256];
        for (int guard = 0; guard < 32; ++guard) {
            const int n = feed.readEvents(next, events, 256);
            if (n < 0) { // fell behind (the machine slept): from now on
                session.reset();
                next = feed.eventsWritten();
                continue;
            }
            session.add(events, n);
            next += (std::uint64_t) n;
            if (n < 256)
                break;
        }
    }

private:
    pf::AudioFeedReader feed;
    std::uint64_t lastTry = 0, current = ~0ull, next = 0;
};

} // namespace

int serve(const std::string& card)
{
#if defined(_WIN32)
    timeBeginPeriod(1);
#endif
    pf::StageChannel channel;
    if (!channel.open()) {
        std::fprintf(stderr, "no shared memory\n");
        return 1;
    }
    channel.setStatus("Starting...", 0.0f);
    std::string error;
    const auto context = Context::make(card, error);
    Renderer renderer;
    if (context == nullptr || !renderer.start(error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        channel.setStatus("Cannot draw: " + error, 0.0f);
        channel.stageLeaves();
        return 1;
    }
    std::string name = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    name = name.substr(0, name.find("/PCIe"));
    std::fprintf(stderr, "drawing on %s\n", name.c_str());

    Session session;
    MoodTurn mood;
    FeedFollower feed;
    pf::StageLook look;
    std::uint32_t lookSerial = 0, scoreSerial = 0;
    std::vector<pf::StageNote> score;
    std::vector<Layer> layers;
    View view;
    std::uint64_t answered = 0, statusNs = 0;
    double interval = 1.0 / 60.0; // between demands, as they come
    float ms = 0.0f;
    std::string wrong; // with what the mood brings
    // A smoothing the card cannot follow is given up for the lightest, until it is chosen again or the picture's size changes.
    float asked = -1.0f, granted = 0.0f, busy = 0.0f;
    std::uint32_t askedWidth = 0, askedHeight = 0;
    int measured = 0, heavy = 0; // (heavy: how many in a row took three times what there is)

    using namespace std::chrono_literals;
    for (;;) {
        const std::uint64_t now = pf::feedClockNs();
        if (now - statusNs > 300'000'000ull) {
            if (!channel.wanted(kIdleSeconds) || !channel.appAlive(kIdleSeconds))
                break;
            channel.setStatus(!wrong.empty() ? wrong : name + (mood.waits() ? ", preparing the mood" : granted < asked ? ", smoothing reduced: it could not follow" : ""), ms);
            statusNs = now;
        }
        pf::StageChannel::Request request;
        pf::StageChannel::Viewer from;
        if (!channel.demand(request, from)) {
            std::this_thread::sleep_for(5ms);
            continue;
        }
        if (request.ns == answered) {
            // The next demand is due an interval after the last: asleep until just before, then watching for it.
            const double due = interval - (double) (now - request.ns) * 1e-9;
            std::this_thread::sleep_for(due > 0.004 ? std::chrono::microseconds((int) ((due - 0.003) * 1e6)) : std::chrono::microseconds(500));
            continue;
        }
        const double since = answered != 0 && request.ns > answered ? (double) (request.ns - answered) * 1e-9 : interval;
        answered = request.ns;
        if (since < 0.2)
            interval += 0.1 * (std::clamp(since, 0.002, 0.05) - interval);

        if (channel.look(lookSerial, look))
            session.setLook(look);
        if (channel.score(scoreSerial, score))
            session.setScore(score);
        pf::StageTransport transport;
        if (channel.transport(transport))
            session.setTransport(transport);
        feed.follow(session);

        if (look.smoothing != asked || request.width != askedWidth || request.height != askedHeight) {
            asked = granted = look.smoothing;
            askedWidth = request.width;
            askedHeight = request.height;
            measured = heavy = 0;
            busy = 0.0f;
        }
        if (!renderer.resize((int) request.width, (int) request.height, granted, error)) {
            channel.setStatus("Cannot draw: " + error, 0.0f);
            channel.stageLeaves();
            return 1;
        }
        session.at(request.feedFrame, since, layers, view);
        Camera camera;
        const bool placed = request.placed != 0 && placedCamera(camera, request.piano, renderer.width(), renderer.height());
        if (!placed) // (corners that make no keyboard: the 3D one, which shows something is to be set)
            camera = makeCamera(view, look.pitch, renderer.width(), renderer.height(), look.hands > 0.0f ? kBelowForHands : 0.0f);
        HandPlan::Aim left, right;
        if (look.hands > 0.0f && !placed)
            session.handsAt(request.feedFrame, std::min(since, 0.25), left, right);
        const double clock = (double) (request.ns % 3'600'000'000'000ull) * 1e-9;
        if (look.moodLoud >= -0.5f) { // the one that may take over: made as it is chosen, not once it is played hard
            Look loud;
            loud.mood = look.moodLoud;
            renderer.keepReady({ moodOf(loud), look.tunedLoud });
        }
        mood.follow(look, look.moodLoud >= -0.5f ? driveOf(layers) : 0.0f, clock, [&](const Worn& m) { return renderer.ready(m); });
        const auto dressed = [&](const Worn& worn) {
            Look l = wearing(look, worn);
            l.transparent = placed || request.transparent != 0;
            l.placed = placed;
            l.room = request.room;
            l.music = session.songAt(request.feedFrame);
            l.clock = clock;
            renderer.dress(l);
            return l;
        };
        const Look former = dressed(mood.before()), drawn = dressed(mood.now());
        wrong = renderer.note(drawn);
        renderer.draw([&](Frame& f, double, const Look& l) {
            buildFrame(f, layers, clock, l, camera);
            placeHands(f, left, right, l, clock);
        }, clock, drawn, camera, {}, &former, mood.progress());
        renderer.request();
        if (std::uint8_t* pixels = channel.begin(request.width, request.height); pixels != nullptr && renderer.fetch(pixels, true))
            channel.publish(request.feedFrame);
        const float most = std::max(14.0f, (float) (interval * 900.0)); // ms of the card's time a picture may take
        if (++measured > 30) { // (past the first pictures, which wait for the shaders)
            busy += (busy == 0.0f ? 1.0f : 0.01f) * ((float) renderer.cardMs() - busy);
            if (measured > 300 && granted > 1.0f && busy > most)
                granted = 1.0f;
        }
        // Far beyond the card, the three hundred pictures of a fair judgement would take over a minute (265 ms each were seen, with every
        // point drawn eight times), and the whole desktop waits for that card: a few are enough.
        heavy = (float) renderer.cardMs() > 3.0f * most ? heavy + 1 : 0;
        if (heavy >= 8 && granted > 1.0f)
            granted = 1.0f;
        const float took = (float) ((double) (pf::feedClockNs() - now) * 1e-6);
        ms += (ms == 0.0f ? 1.0f : 0.05f) * (took - ms);
    }
    channel.stageLeaves();
    return 0;
}

} // namespace pf::stage
