// SPDX-License-Identifier: AGPL-3.0-or-later

// PianoForge Stage, the program: what PianoForge plays, live, for OBS and PianoForge's window (--serve, started by
// PianoForge); or a MIDI file drawn to raw pictures (for ffmpeg), or timed.
#include "context.hpp"
#include "hands.hpp"
#include "mood_turn.hpp"
#include "renderer.hpp"
#include "serve.hpp"
#include "session.hpp"

#include <pianoforge/midi_sequence.hpp>
#include <pianoforge/skin_tints.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

using namespace pf::stage;

int main(int argc, char** argv)
{
    std::map<std::string, std::string> options;
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "--", 2) != 0)
            continue;
        std::string& value = options[argv[i] + 2];
        if (i + 1 < argc && std::strncmp(argv[i + 1], "--", 2) != 0)
            value = argv[++i];
    }
    const auto text = [&](const char* name, const char* fallback) { const auto it = options.find(name); return it == options.end() ? std::string(fallback) : it->second; };
    const auto number = [&](const char* name, double fallback) { const auto it = options.find(name); return it == options.end() ? fallback : std::atof(it->second.c_str()); };
    if (options.count("cards") != 0) {
        for (const auto& name : Context::cards())
            std::printf("%s\n", name.c_str());
        return 0;
    }
    if (options.count("serve") != 0)
        return serve(text("card", ""));
    const std::string midi = text("midi", "");
    if (midi.empty()) {
        std::fprintf(stderr, "pianoforge-stage --midi file.mid [--size 1080x1920] [--from s] [--seconds s] [--fps 60] [--samples n]\n"
                             "                 [--keys first-last] [--ahead s] [--pitch degrees] [--card name] [--rising] [--transparent]\n"
                             "                 [--mood glass|water|fire|nature|cosmos|storm|ice|gold|neon|blossom] [--left hue] [--right hue]\n"
                             "                 [--piano x,y,x,y,x,y,x,y (a real one's corners in the picture, 0 to 1: back left, back right, front right,\n"
                             "                  front left; --keys its keys) [--tilt degrees] [--height keys]]\n"
                             "                 [--hands 40 [--skin amber, or 50,45]] [--smoothing 0 to 4] [--live (as if someone were playing it)]\n"
                             "                 [--light 60 (the notes')] [--lamp candles, or shadows/power,warmth,hue,tint,side,height,nearness,softness,flicker/... (each mood's own)]\n"
                             "                 [--eye x,y,z --toward x,y,z [--lens degrees] [--beside left|right (that hand followed)]]\n"
                             "                 --raw - | --bench\npianoforge-stage --serve [--card name]\npianoforge-stage --cards\n");
        return 2;
    }
    std::ifstream in(midi, std::ios::binary);
    const std::vector<char> bytes { std::istreambuf_iterator<char>(in), {} };
    std::string error;
    const auto sequence = pf::readMidiFile(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size(), error);
    if (sequence == nullptr) {
        std::fprintf(stderr, "%s: %s\n", midi.c_str(), error.c_str());
        return 1;
    }
    int width = 1920, height = 1080;
    std::sscanf(text("size", "1920x1080").c_str(), "%dx%d", &width, &height);
    Look look;
    int firstKey = 21, lastKey = 108;
    std::sscanf(text("keys", "21-108").c_str(), "%d-%d", &firstKey, &lastKey);
    const auto keys = pfobs::viewOf(firstKey, lastKey);
    look.secondsAhead = (float) number("ahead", 3.0);
    look.pitch = (float) number("pitch", look.pitch);
    look.transparent = options.count("transparent") != 0;
    const auto moodNamed = [](const std::string& name, float otherwise) {
        for (int m = 0; m < kMoods; ++m)
            if (name == kMoodNames[m])
                return (float) m;
        return otherwise;
    };
    look.mood = moodNamed(text("mood", "glass"), 0.0f);
    look.moodLoud = moodNamed(text("loud", ""), -1.0f);
    look.moodForce = (float) number("force", look.moodForce);
    look.room = (float) number("room", 1.0);
    look.smoothing = (float) number("smoothing", look.smoothing);
    look.light = (float) number("light", look.light);
    look.flesh = options.count("skin") != 0 ? 1.0f : 0.0f; // --skin amber, or 50,45: hands of flesh, of that colour
    if (const std::string of = text("skin", ""); !of.empty() && std::sscanf(of.c_str(), "%f,%f", &look.skin, &look.undertone) < 1) {
        const auto named = std::find_if(std::begin(pf::kSkinTints), std::end(pf::kSkinTints), [&of](const pf::SkinTint& t) {
            return of.size() == std::strlen(t.name) && std::equal(of.begin(), of.end(), t.name, [](char a, char b) { return (a | 0x20) == (b | 0x20); });
        });
        if (named == std::end(pf::kSkinTints)) {
            std::fprintf(stderr, "no skin called \"%s\"; there are:", of.c_str());
            for (const pf::SkinTint& t : pf::kSkinTints)
                std::fprintf(stderr, " %s", t.name);
            std::fprintf(stderr, "\n");
            return 1;
        }
        look.skin = named->depth;
        look.undertone = named->undertone;
    }
    // --lamp candles, or the shades then up to three lamps (stage_lights.hpp, textOf).
    if (const std::string of = text("lamp", ""); !of.empty() && !pf::lightFrom(of.c_str(), look.lamp)) {
        const auto letters = [](const std::string& s) { std::string o; for (char c : s) if (c != ' ' && c != '-') o += (char) (c | 0x20); return o; };
        const auto named = std::find_if(std::begin(pf::kStageLights), std::end(pf::kStageLights), [&](const pf::NamedLight& n) { return letters(n.name) == letters(of); });
        if (named == std::end(pf::kStageLights)) {
            std::fprintf(stderr, "no light called \"%s\"; there are:", of.c_str());
            for (const pf::NamedLight& n : pf::kStageLights)
                std::fprintf(stderr, " %s,", n.name);
            std::fprintf(stderr, " or numbers, as the piano lamp's: %s\n", pf::textOf(pf::kStageLights[0].light).c_str());
            return 1;
        }
        look.lamp = named->light;
    }
    std::vector<std::pair<double, float>> changes; // --then fire@20,blossom@28.5: another mood from a second of the piece on
    for (std::string all = text("then", ""); !all.empty();) {
        const std::string one = all.substr(0, all.find(','));
        all = all.size() > one.size() ? all.substr(one.size() + 1) : std::string {};
        if (const auto at = one.find('@'); at != std::string::npos)
            changes.push_back({ std::atof(one.c_str() + at + 1), moodNamed(one.substr(0, at), look.mood) });
    }
    look.hueLeft = (float) number("left", look.hueLeft);
    look.hueRight = (float) number("right", look.hueRight);
    const Motion motion = options.count("rising") != 0 ? Motion::rising : Motion::falling;

    auto context = Context::make(text("card", ""), error);
    Renderer renderer;
    if (context == nullptr || !renderer.start(error) || !renderer.resize(width, height, look.smoothing, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    std::fprintf(stderr, "%s, %d x %d\n", (const char*) glGetString(GL_RENDERER), width, height);
    NoteList notes;
    notes.set(withHands(notesOf(*sequence), look));
    look.hands = options.count("hands") != 0 ? (float) std::clamp(number("hands", 40), 1.0, 100.0) : 0.0f; // (alone: as many as by default)
    if (look.hands == 1.0f && text("hands", "").empty())
        look.hands = 40.0f;
    // --live: as if someone were playing it now. Nobody knows the next note then, nor which hand will take it.
    const bool played = options.count("live") != 0;
    Session session;
    std::vector<pf::FeedEvent> events;
    HandPlan leftHand(Hand::left), rightHand(Hand::right);
    if (played) {
        pf::StageLook as = look;
        as.motion = 1.0f;
        session.setLook(as);
        for (const Note& n : notes.notes()) {
            events.push_back({ (std::uint64_t) (n.start * 48000.0), 0x90, n.key, n.velocity });
            events.push_back({ (std::uint64_t) (n.end * 48000.0), 0x80, n.key, 0 });
        }
        std::stable_sort(events.begin(), events.end(), [](const pf::FeedEvent& a, const pf::FeedEvent& b) { return a.frame != b.frame ? a.frame < b.frame : a.status < b.status; });
    } else if (look.hands > 0.0f) {
        leftHand.set(notes.notes());
        rightHand.set(notes.notes());
        HandPlan::makeWay(leftHand, rightHand);
    }
    Camera camera = makeCamera({ keys.first, keys.count }, look.pitch, width, height, look.hands > 0.0f ? (float) number("below", kBelowForHands) : 0.0f);
    if (options.count("piano") != 0) {
        pf::PianoPlacement piano;
        auto& c = piano.corners;
        piano.firstKey = (float) firstKey;
        piano.lastKey = (float) lastKey;
        piano.tilt = (float) number("tilt", 0.0);
        piano.height = (float) number("height", 0.0);
        if (std::sscanf(text("piano", "").c_str(), "%f,%f,%f,%f,%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6], &c[7]) != 8
            || !placedCamera(camera, piano, width, height)) {
            std::fprintf(stderr, "These corners make no keyboard\n");
            return 2;
        }
        look.placed = look.transparent = true;
    }
    // Another place to look at the hands from: --eye 30,4,16 --toward 26,1,6 (white keys: along, up, toward the player), --lens
    // its width in degrees, --beside right: these are counted from that hand, which the camera goes along with.
    const auto spot = [&](const char* name, Vec3 at) { std::sscanf(text(name, "").c_str(), "%f,%f,%f", &at.x, &at.y, &at.z); return at; };
    std::array<HandPlan::Aim, 2> hands; // at the picture's instant
    const auto lookFrom = [&] {
        const std::string beside = text("beside", "");
        const HandPlan::Aim hand = beside.empty() ? HandPlan::Aim {} : hands[beside == "left" ? 0 : 1];
        Vec3 eye = spot("eye", { 26, 10, 20 }), to = spot("toward", { 26, 0, 4 });
        eye.x += hand.pose.x;
        to.x += hand.pose.x;
        const auto unit = [](Vec3 v) { const float l = std::max(1e-6f, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z)); return Vec3 { v.x / l, v.y / l, v.z / l }; };
        const auto cross = [](Vec3 a, Vec3 b) { return Vec3 { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; };
        camera.eye = eye;
        camera.forward = unit({ to.x - eye.x, to.y - eye.y, to.z - eye.z });
        camera.right = unit(cross(camera.forward, std::fabs(camera.forward.y) > 0.98f ? Vec3 { 0, 0, -1 } : Vec3 { 0, 1, 0 }));
        camera.up = cross(camera.right, camera.forward);
        camera.tanX = std::tan((float) number("lens", 30) * 0.5f * 3.14159265f / 180.0f);
        camera.tanY = camera.tanX * (float) height / (float) width;
    };
    const bool elsewhere = options.count("eye") != 0;
    const double fps = number("fps", 60), from = number("from", 0), seconds = number("seconds", 5);
    Renderer::Quality quality;
    quality.samples = (int) number("samples", 1);
    quality.shutter = quality.samples > 1 ? 0.5 / fps : 0.0;
    quality.aperture = quality.samples > 1 ? (float) number("aperture", 0.05) : 0.0f;
    std::vector<Layer> layers;
    std::size_t next = 0;
    double until = std::max(0.0, from - 4.0);
    const auto play = [&](double t) { // the player, up to there
        for (View view; until < t + 1e-9; until += 1.0 / 60.0) {
            const std::size_t first = next;
            while (next < events.size() && (double) events[next].frame <= until * 48000.0)
                ++next;
            session.add(events.data() + first, (int) (next - first));
            session.at(until * 48000.0, 1.0 / 60.0, layers, view);
            session.handsAt(until * 48000.0, 1.0 / 60.0, hands[0], hands[1]);
        }
    };
    const auto build = [&](Frame& f, double t, const Look& l) {
        if (!played)
            hands = { leftHand.at(t), rightHand.at(t) };
        buildFrame(f, played ? layers : std::vector<Layer> { { &notes, t, 1.0, motion } }, t, l, camera);
        if (l.hands > 0.0f)
            placeHands(f, hands[0], hands[1], l, t);
    };
    if (options.count("moods") != 0) { // --moods: one picture of each, what is wrong with it if anything is, and how light it is
        std::vector<std::uint8_t> bytes((std::size_t) width * (std::size_t) height * 4);
        int bad = 0;
        double before = -1.0;
        for (int m = 0; m < kMoods; ++m)
            renderer.ready((Mood) m); // (asked for together)
        for (int m = 0; m < kMoods; ++m) {
            const auto start = std::chrono::steady_clock::now();
            Look one = look;
            one.mood = (float) m;
            renderer.draw(build, number("from", 0), one, camera, {});
            renderer.request();
            renderer.fetch(bytes.data(), true);
            double light = 0.0;
            int dark = 0;
            for (std::size_t tile = 0; tile < 48; ++tile) { // eight across, six down: a pixel that is no number blackens those around it
                int most = 0;
                for (std::size_t y = tile / 8 * (std::size_t) height / 6; y < (tile / 8 + 1) * (std::size_t) height / 6; ++y)
                    for (std::size_t x = tile % 8 * (std::size_t) width / 8; x < (tile % 8 + 1) * (std::size_t) width / 8; ++x) {
                        const std::uint8_t* p = &bytes[(y * (std::size_t) width + x) * 4];
                        most = std::max({ most, (int) p[0], (int) p[1], (int) p[2] });
                        light += p[0] + p[1] + p[2];
                    }
                dark += most > 8 ? 0 : 1;
            }
            light /= 3.0 * width * height;
            const bool right = dark == 0 && std::fabs(light - before) > 1e-6 && renderer.trouble().empty() && glGetError() == 0;
            before = light;
            bad += right ? 0 : 1;
            std::fprintf(stderr, "%s %-9s %.0f ms, light %.1f, %d dark parts of 48\n", right ? "right" : "WRONG", kMoodNames[m],
                         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), light, dark);
        }
        return bad;
    }
    MoodTurn mood;

    const bool bench = options.count("bench") != 0;
    const int frames = (int) (seconds * fps);
    std::vector<std::uint8_t> pixels((std::size_t) width * (std::size_t) height * 4);
    std::vector<double> card, whole;
    int written = 0;
    bool lost = false;
    const auto put = [&] {
        if (!bench && std::fwrite(pixels.data(), 1, pixels.size(), stdout) != pixels.size()) // BGRA
            lost = true; // the disk full, or who reads them gone
        ++written;
    };
    using Clock = std::chrono::steady_clock;
    const auto began = Clock::now();
    auto last = began;
    for (int i = 0; i < frames && !lost; ++i) {
        const double t = from + i / fps;
        for (const auto& [at, to] : changes)
            if (t >= at)
                look.mood = to;
        mood.follow(look, look.moodLoud >= -0.5f ? driveOf({ { &notes, t, 1.0, motion } }) : 0.0f, t,
                    played ? [&](Mood m) { return renderer.ready(m); } : std::function<bool(Mood)> {}); // (a video waits for it)
        if (played)
            play(t);
        else if (elsewhere)
            hands = { leftHand.at(t), rightHand.at(t) };
        if (elsewhere)
            lookFrom();
        Look shown = look;
        shown.mood = (float) (int) mood.mood();
        renderer.draw(build, t, shown, camera, quality, mood.from(), mood.progress());
        renderer.request();
        while (i - written >= 1 && renderer.fetch(pixels.data(), true)) // one picture behind: the card works while this one is copied
            put();
        const auto now = Clock::now();
        if (i > 8) {
            card.push_back(renderer.cardMs());
            whole.push_back(std::chrono::duration<double, std::milli>(now - last).count());
        }
        last = now;
    }
    while (renderer.fetch(pixels.data(), true))
        put();
    const auto at = [](std::vector<double> v, double q) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); return v[(std::size_t) (q * (double) (v.size() - 1))]; };
    std::fprintf(stderr, "%d pictures; the card: median %.2f ms, 99 %% under %.2f ms; whole, with the copy back: median %.2f ms, 99 %% under %.2f ms; %.1f s in all\n",
                 written, at(card, 0.5), at(card, 0.99), at(whole, 0.5), at(whole, 0.99), std::chrono::duration<double>(Clock::now() - began).count());
    if (std::fflush(stdout) != 0 || lost) {
        std::fprintf(stderr, "The pictures could not all be written\n");
        return 1;
    }
    return written == frames && glGetError() == 0 ? 0 : 1;
}
