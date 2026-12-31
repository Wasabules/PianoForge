// SPDX-License-Identifier: AGPL-3.0-or-later

// PianoForge Stage, the program: what PianoForge plays, live, for OBS and PianoForge's window (--serve, started by
// PianoForge); a film, with its sound (--job, asked by PianoForge; --film); or a MIDI file drawn to raw pictures, or timed.
#include "context.hpp"
#include "film.hpp"
#include "hands.hpp"
#include "mood_turn.hpp"
#include "renderer.hpp"
#include "serve.hpp"
#include "session.hpp"

#include <pianoforge/midi_sequence.hpp>
#include <pianoforge/skin_tints.hpp>
#include <pianoforge/stream_look.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <thread>

using namespace pf::stage;

namespace {

/// A mood by its name, or by the folder that somebody made one in (mood.txt, and beside it place.glsl, picture.ppm).
bool moodCalled(const std::string& name, Worn& out, std::string& error)
{
    for (int m = 0; m < kMoods; ++m)
        if (name == kMoodNames[m]) {
            out = {};
            out.mood = (Mood) m;
            return true;
        }
    namespace fs = std::filesystem;
    std::error_code ignored;
    const fs::path folder = fs::is_directory(name, ignored) ? fs::path(name) : fs::path(name).parent_path();
    std::ifstream in(folder / "mood.txt", std::ios::binary);
    if (!in) {
        error = "no mood called \"" + name + "\", nor a folder with a mood.txt";
        return false;
    }
    pf::StageMoodFile file;
    if (!pf::moodFrom({ std::istreambuf_iterator<char>(in), {} }, file, error)) {
        error = (folder / "mood.txt").string() + ": " + error;
        return false;
    }
    for (const std::string& line : file.strange)
        std::fprintf(stderr, "%s: not understood: %s\n", (folder / "mood.txt").string().c_str(), line.c_str());
    out = {};
    out.mood = (Mood) file.base;
    out.tuned.to = file.to;
    out.tuned.id = 1u;
    for (const char c : fs::absolute(folder).lexically_normal().string())
        out.tuned.id = (out.tuned.id ^ (unsigned char) c) * 16777619u;
    const auto beside = [&](const char* what, char (&to)[sizeof out.tuned.place]) {
        const std::string name = what;
        const fs::path at = folder / fs::path(std::u8string(name.begin(), name.end()));
        const auto path = fs::absolute(at).u8string();
        if (!name.empty() && path.size() < sizeof to && fs::exists(at, ignored))
            std::copy(path.begin(), path.end(), to);
    };
    beside("place.glsl", out.tuned.place);
    if (file.to.place == pf::StageMood::kVideo) // (where it says, or beside it)
        beside(file.video.c_str(), out.tuned.picture);
    else
        beside("picture.ppm", out.tuned.picture);
    return true;
}

} // namespace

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
    if (options.count("mood-numbers") != 0) { // what a mood.txt may say, for its guide (moods/README.md)
        const char* part = "";
        for (const pf::StageMoodNumber& n : pf::kStageMoodNumbers) {
            if (std::strcmp(part, n.part) != 0)
                std::printf("\n#### %s\n\n| Key | Goes | As made | What it does |\n|---|---|---|---|\n", part = n.part);
            const auto asMade = (double) (pf::StageMood {}.*n.of);
            const std::string help = std::string(n.help) + (std::string(n.help).back() == '.' ? "" : ".");
            const bool counted = n.kind == pf::StageMoodNumber::share || n.kind == pf::StageMoodNumber::degrees || n.kind == pf::StageMoodNumber::metres
                || n.kind == pf::StageMoodNumber::seconds || n.kind == pf::StageMoodNumber::exact;
            if (counted)
                std::printf("| `%s` | %g to %g | %g | %s |\n", n.key, (double) n.low, (double) n.high, asMade, help.c_str());
            else
                std::printf("| `%s` | %s | %s | %s |\n", n.key,
                            n.kind == pf::StageMoodNumber::yes ? "`yes`, `no`" : n.kind == pf::StageMoodNumber::shape ? "a shape" : n.kind == pf::StageMoodNumber::mood ? "a mood" : "a mood, `none`, `picture`, `video`, `shader`",
                            n.kind == pf::StageMoodNumber::yes ? "`no`" : "`own`", help.c_str());
        }
        return 0;
    }
    if (options.count("serve") != 0)
        return options.count("flat") != 0 ? serveFlat(text("card", "")) : serve(text("card", ""));
    if (options.count("film-tools") != 0)
        return filmTools();
    if (options.count("video-is") != 0)
        return filmLooksAt(text("video-is", ""));
    if (options.count("job") != 0) {
        pf::StageFilm film;
        if (!pf::readFilm(text("job", ""), film)) {
            std::printf("wrong this is no film to make\n");
            return 1;
        }
        return makeFilm(film);
    }
    const std::string midi = text("midi", "");
    if (midi.empty()) {
        std::fprintf(stderr, "pianoforge-stage --midi file.mid [--size 1080x1920] [--from s] [--seconds s] [--fps 60] [--samples n]\n"
                             "                 [--keys first-last] [--ahead s] [--pitch degrees] [--card name] [--rising] [--transparent]\n"
                             "                 [--mood glass|water|fire|nature|cosmos|storm|ice|gold|neon|blossom|summer|festival|comet|tide|magic|aura|concert, or the folder of\n"
                             "                  one's own (moods/README.md)] [--tune \"thrown=200; shape=petal\"] [--left hue] [--right hue]\n"
                             "                 [--piano x,y,x,y,x,y,x,y (a real one's corners in the picture, 0 to 1: back left, back right, front right,\n"
                             "                  front left; --keys its keys) [--tilt degrees] [--height keys]]\n"
                             "                 [--hands 40 [--skin amber, or 50,45 [--lighter-hands]] [--idle 6 (seconds a hand that has nothing to play waits at its side,\n"
                             "                  a longer rest and it leaves: 0 always, 100 never)]] [--smoothing 0 to 4] [--live (as if someone were playing it)]\n"
                             "                 [--light 60 (the notes')] [--lamp candles, or shadows/power,warmth,hue,tint,side,height,nearness,softness,flicker/... (each mood's own)]\n"
                             "                 [--eye x,y,z --toward x,y,z [--lens degrees] [--beside left|right (that hand followed)]]\n"
                             "                 --raw - | --bench | --moods [folder] (each mood drawn once: which are wrong)\n"
                             "                 | --film out.mp4 [--sound piano.wav] [--background place|transparent|green|blue|black] [--speed 1] [--video-sound 0 to 1]\n"
                             "                  (--from -2: two seconds before the music; the whole piece without --seconds; needs FFmpeg)\n"
                             "                 --flat [tiles, or another style of the stream look] [--look \"fall=1; lanes=60\"] [--live] --raw - | --bench (the 2D piano)\n"
                             "pianoforge-stage --film-tools\npianoforge-stage --video-is file\npianoforge-stage --mood-numbers\npianoforge-stage --serve [--flat] [--card name]\npianoforge-stage --cards\n");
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
    if (options.count("flat") != 0) { // the 2D piano: --flat tiles, or the number or the name of another of the stream look's styles
        FlatJob job;
        job.notes = notesOf(*sequence);
        const std::string style = text("flat", "");
        const auto& all = pf::look::styles();
        const auto same = [&style](const std::string& name) { return style.size() <= name.size() && std::equal(style.begin(), style.end(), name.begin(), [](char a, char b) { return (a | 0x20) == (b | 0x20); }); };
        const auto known = std::find_if(all.begin(), all.end(), [&](const auto& s) { return !style.empty() && same(s.label); });
        if (!style.empty() && known == all.end()) {
            std::fprintf(stderr, "no style called \"%s\"; there are:", style.c_str());
            for (const auto& s : all)
                std::fprintf(stderr, " %s,", s.label.c_str());
            std::fprintf(stderr, " as the stream look's window names them\n");
            return 1;
        }
        job.style = known == all.end() ? (int) pf::look::kPianoForge : known->value;
        job.look = text("look", ""); // --look "fall=1; lanes=60"
        std::replace(job.look.begin(), job.look.end(), ';', '\n');
        job.look.erase(std::remove(job.look.begin(), job.look.end(), ' '), job.look.end());
        job.card = text("card", "");
        job.width = width;
        job.height = height;
        job.from = number("from", 0);
        job.seconds = number("seconds", 5);
        job.fps = number("fps", 60);
        job.played = options.count("live") != 0;
        job.transparent = options.count("transparent") != 0;
        const bool bench = options.count("bench") != 0;
        const int code = drawFlat(job, [bench](const std::vector<std::uint8_t>& bytes) { return bench || std::fwrite(bytes.data(), 1, bytes.size(), stdout) == bytes.size(); });
        return std::fflush(stdout) == 0 ? code : 1;
    }
    Look look;
    int firstKey = 21, lastKey = 108;
    std::sscanf(text("keys", "21-108").c_str(), "%d-%d", &firstKey, &lastKey);
    const auto keys = pfobs::viewOf(firstKey, lastKey);
    look.secondsAhead = (float) number("ahead", 3.0);
    look.pitch = (float) number("pitch", look.pitch);
    look.transparent = options.count("transparent") != 0;
    const auto wear = [&](const std::string& name, float& mood, pf::StageMoodTuned& tuned) {
        Worn worn;
        if (!moodCalled(name, worn, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return false;
        }
        mood = (float) (int) worn.mood;
        tuned = worn.tuned;
        return true;
    };
    if (!wear(text("mood", "glass"), look.mood, look.tuned) || (options.count("loud") != 0 && !wear(text("loud", ""), look.moodLoud, look.tunedLoud)))
        return 1;
    if (options.count("tune") != 0) { // over what it is
        pf::StageMoodFile tuned;
        std::string lines = std::string("name = tuned\nbase = glass\n") + pf::textOf(look.tuned.to) + ";" + text("tune", "");
        std::replace(lines.begin(), lines.end(), ';', '\n');
        if (!pf::moodFrom(lines, tuned, error) || !tuned.strange.empty()) {
            std::fprintf(stderr, "--tune: %s\n", error.empty() ? tuned.strange.front().c_str() : error.c_str());
            return 1;
        }
        look.tuned.to = tuned.to;
    }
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
    std::vector<std::pair<double, Worn>> changes; // --then fire@20,blossom@28.5: another mood from a second of the piece on
    for (std::string all = text("then", ""); !all.empty();) {
        const std::string one = all.substr(0, all.find(','));
        all = all.size() > one.size() ? all.substr(one.size() + 1) : std::string {};
        if (const auto at = one.find('@'); at != std::string::npos)
            if (Worn worn; moodCalled(one.substr(0, at), worn, error))
                changes.push_back({ std::atof(one.c_str() + at + 1), worn });
    }
    look.hueLeft = (float) number("left", look.hueLeft);
    look.hueRight = (float) number("right", look.hueRight);
    const Motion motion = options.count("rising") != 0 ? Motion::rising : Motion::falling;
    look.hands = options.count("hands") != 0 ? (float) std::clamp(number("hands", 40), 1.0, 100.0) : 0.0f; // (alone: as many as by default)
    if (look.hands == 1.0f && text("hands", "").empty())
        look.hands = 40.0f;
    look.handsIdle = std::max(0.0f, (float) number("idle", look.handsIdle));

    if (options.count("film") != 0) {
        pf::StageFilm film;
        film.width = (std::uint32_t) std::max(0, width);
        film.height = (std::uint32_t) std::max(0, height);
        film.fps = (std::uint32_t) std::max(1.0, number("fps", 60));
        film.samples = (std::uint32_t) std::max(1.0, number("samples", 1));
        film.speed = number("speed", 1.0);
        film.begin = number("from", -2.0);
        film.notes = notesOf(*sequence);
        double end = 0.0;
        for (const pf::StageNote& n : film.notes)
            end = std::max(end, n.end);
        const bool all = options.count("seconds") == 0;
        film.seconds = number("seconds", (end - film.begin) / std::max(0.01, film.speed) + 3.0);
        film.soundOfVideo = (float) number("video-sound", 0.0);
        const std::string behind = text("background", look.transparent ? "transparent" : "place");
        const auto known = std::find(std::begin(pf::StageFilm::kBehind), std::end(pf::StageFilm::kBehind), behind);
        if (known == std::end(pf::StageFilm::kBehind)) {
            std::fprintf(stderr, "no background called \"%s\"\n", behind.c_str());
            return 2;
        }
        film.behind = (std::uint32_t) (known - std::begin(pf::StageFilm::kBehind));
        film.fadeIn = film.behind == pf::StageFilm::place ? 0.5 : 0.0;
        film.fadeOut = film.behind == pf::StageFilm::place && all ? 1.5 : 0.0;
        film.look = look;
        film.look.motion = motion == Motion::rising ? 1.0f : 0.0f;
        film.look.range = options.count("keys") == 0 ? 88.0f : text("keys", "") == "follow" ? -1.0f : 0.0f;
        film.look.rangeFirst = (float) firstKey;
        film.look.rangeLast = (float) lastKey;
        const auto place = [&](const std::string& name, char* to, std::size_t size) {
            const auto path = std::filesystem::absolute(std::filesystem::path(name)).u8string();
            if (path.size() < size)
                std::copy(path.begin(), path.end(), to);
        };
        if (!text("film", "").empty())
            place(text("film", ""), film.file, sizeof film.file);
        if (options.count("sound") != 0)
            place(text("sound", ""), film.sound, sizeof film.sound);
        std::snprintf(film.card, sizeof film.card, "%s", text("card", "").c_str());
        return makeFilm(film);
    }

    auto context = Context::make(text("card", ""), error);
    Renderer renderer;
    if (context == nullptr || !renderer.start(error) || !renderer.resize(width, height, look.smoothing, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    std::fprintf(stderr, "%s, %d x %d\n", (const char*) glGetString(GL_RENDERER), width, height);
    renderer.patient = !options.count("live");
    renderer.lighterHands = options.count("lighter-hands") != 0;
    NoteList notes;
    notes.set(withHands(notesOf(*sequence), look));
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
    const Idle idle { look.handsIdle, keys.first, keys.count };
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
            hands = { leftHand.at(t, 1.0, idle), rightHand.at(t, 1.0, idle) };
        buildFrame(f, played ? layers : std::vector<Layer> { { &notes, t, 1.0, motion } }, t, l, camera);
        if (l.hands > 0.0f)
            placeHands(f, hands[0], hands[1], l, t);
    };
    if (options.count("moods") != 0) { // --moods: one picture of each, what is wrong with it if anything is, and how light it is
        std::vector<std::uint8_t> bytes((std::size_t) width * (std::size_t) height * 4);
        int bad = 0;
        double before = -1.0;
        std::vector<std::pair<std::string, Worn>> all;
        if (const std::string folder = text("moods", ""); folder.empty())
            for (int m = 0; m < kMoods; ++m)
                all.push_back({ kMoodNames[m], { (Mood) m, {} } });
        else { // those made there, a folder each
            std::error_code ignored;
            for (const auto& entry : std::filesystem::directory_iterator(folder, ignored))
                if (Worn worn; std::filesystem::exists(entry.path() / "mood.txt", ignored)) {
                    if (moodCalled(entry.path().string(), worn, error))
                        all.push_back({ entry.path().filename().string(), worn });
                    else {
                        std::fprintf(stderr, "WRONG %s\n", error.c_str());
                        ++bad;
                    }
                }
            std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            bad += all.empty() ? 1 : 0;
        }
        for (const auto& [name, worn] : all)
            renderer.ready(worn); // (asked for together)
        for (const auto& [name, worn] : all) {
            const auto start = std::chrono::steady_clock::now();
            while (!renderer.ready(worn))
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            Look one = wearing(look, worn);
            renderer.dress(one);
            const std::string note = renderer.note(one);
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
            const bool right = dark == 0 && std::fabs(light - before) > 1e-6 && renderer.trouble().empty() && note.empty() && glGetError() == 0;
            before = light;
            bad += right ? 0 : 1;
            std::fprintf(stderr, "%s %-9s %.0f ms, light %.1f, %d dark parts of 48%s%s\n", right ? "right" : "WRONG", name.c_str(),
                         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), light, dark, note.empty() ? "" : "; ", note.c_str());
        }
        return bad;
    }
    MoodTurn mood;
    std::string noted; // of what the mood brings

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
            if (t >= at) {
                look.mood = (float) (int) to.mood;
                look.tuned = to.tuned;
            }
        mood.follow(look, look.moodLoud >= -0.5f ? driveOf({ { &notes, t, 1.0, motion } }) : 0.0f, t,
                    [&](const Worn& m) { while (!played && !renderer.ready(m)) std::this_thread::sleep_for(std::chrono::milliseconds(5)); return renderer.ready(m); }); // (a video waits for it)
        if (played)
            play(t);
        else if (elsewhere)
            hands = { leftHand.at(t, 1.0, idle), rightHand.at(t, 1.0, idle) };
        if (elsewhere)
            lookFrom();
        Look shown = wearing(look, mood.now()), former = wearing(look, mood.before());
        for (Look* l : { &former, &shown }) {
            l->music = t;
            l->clock = i / fps;
            l->transparent = look.transparent;
            l->placed = look.placed;
            l->room = look.room;
            renderer.dress(*l);
        }
        if (const std::string note = renderer.note(shown); note != noted)
            std::fprintf(stderr, "%s\n", (noted = note).c_str());
        renderer.draw(build, t, shown, camera, quality, &former, mood.progress());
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
