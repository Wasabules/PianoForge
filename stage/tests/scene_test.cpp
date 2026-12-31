// SPDX-License-Identifier: AGPL-3.0-or-later

// The stage's scene, without a graphics card: where the notes and the keys are at an instant, the camera, and what
// the live session makes of the music to come and of the keys played.
#include "mood_turn.hpp"
#include "session.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

using namespace pf::stage;

namespace {

int failures = 0;
void check(bool ok, const std::string& what)
{
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

/// Where a point falls in the picture (-1 to 1, its middle 0).
struct Seen { float x, y; };
Seen seen(const Camera& c, float x, float y, float z)
{
    const auto m = c.viewProjection(0, 0, 0, 0);
    const auto row = [&](int r) { return m[(std::size_t) r] * x + m[(std::size_t) (4 + r)] * y + m[(std::size_t) (8 + r)] * z + m[(std::size_t) (12 + r)]; };
    return { row(0) / row(3), row(1) / row(3) };
}

const Box* noteAt(const Frame& f, float x)
{
    for (const Box& b : f.notes)
        if (std::fabs(b.centre[0] - x) < 0.01f)
            return &b;
    return nullptr;
}
float bottom(const Box& b) { return b.centre[1] - b.half[1]; }
/// A key's fall at an instant (the keys are the first boxes, from A0).
float fallOf(const Frame& f, int key) { return f.boxes[(std::size_t) (key - 21)].extra[0]; }

} // namespace

int main()
{
    // The keyboard.
    check(std::fabs(keyX(21) - 0.5f) < 1e-6f && std::fabs(keyX(108) - 51.5f) < 1e-6f && std::fabs(keyX(60) - 23.5f) < 1e-6f, "A0, C8 and middle C where a piano has them");
    bool ordered = true;
    for (int k = 22; k <= 108; ++k)
        ordered = ordered && keyX(k) > keyX(k - 1);
    check(ordered, "the keys in order");

    // The camera: the keys asked for across the picture, the keyboard at its bottom, in both formats.
    for (const auto& [w, h] : { std::pair { 1920, 1080 }, std::pair { 1080, 1920 } }) {
        const Camera c = makeCamera({ 14, 28 }, 26, w, h);
        const Seen left = seen(c, 14, 0, 3.4f), right = seen(c, 42, 0, 3.4f), front = seen(c, 28, -1.05f, 7.05f), top = seen(c, 28, c.top, kNotePlane);
        check(std::fabs(left.x + 1) < 0.01f && std::fabs(right.x - 1) < 0.01f, "the keys asked for fill the width");
        check(std::fabs(front.y + 1) < 0.01f, "the front of the keyboard at the bottom");
        check(std::fabs(top.y - 1) < 0.02f, "the notes enter at the top");
    }

    // Over a real piano: the corners pointed at are where the keys are drawn, whatever the camera (from the side, straight
    // on, a selfie's mirrored picture, a shorter keyboard), and up is up, the player's side nearer.
    {
        struct Seat { const char* what; pf::PianoPlacement piano; int w, h; bool mirrored; };
        const Seat seats[] = {
            { "a real piano from the side", { { 0.1727f, 0.5021f, 0.8052f, 0.8958f, 0.7708f, 1.0417f, 0.1089f, 0.5563f } }, 1920, 1440, false },
            { "a real piano straight on", { { 0.1865f, 0.6602f, 0.8117f, 0.6625f, 0.8424f, 0.7153f, 0.1596f, 0.7116f } }, 1920, 1080, false },
            { "a real piano in a mirrored picture", { { 0.8135f, 0.6602f, 0.1883f, 0.6625f, 0.1576f, 0.7153f, 0.8404f, 0.7116f } }, 1920, 1080, true },
            { "a real keyboard of 61 keys", { { 0.2f, 0.5f, 0.8f, 0.5f, 0.9f, 0.75f, 0.1f, 0.75f }, 36, 96 }, 1280, 720, false },
        };
        for (const Seat& s : seats) {
            Camera c;
            bool ok = placedCamera(c, s.piano, s.w, s.h) && c.placed && c.mirrored == s.mirrored;
            const float x0 = keyX((int) s.piano.firstKey) - 0.5f, x1 = keyX((int) s.piano.lastKey) + 0.5f;
            const auto off = [&](std::size_t corner, float x, float z) {
                const auto& m = c.projection;
                const auto row = [&](std::size_t r) { return m[r] * x + m[8 + r] * z + m[12 + r]; };
                return std::hypot((row(0) / row(3) * 0.5f + 0.5f) - s.piano.corners[2 * corner], (0.5f - row(1) / row(3) * 0.5f) - s.piano.corners[2 * corner + 1]);
            };
            ok = ok && off(0, x0, 0) < 1e-3f && off(1, x1, 0) < 1e-3f && off(2, x1, kKeyLength) < 1e-3f && off(3, x0, kKeyLength) < 1e-3f;
            ok = ok && c.up.y > 0.0f && c.eye.y > 0.0f && c.eye.z > 0.0f && c.fadeTo > kStrikeLine;
            check(ok, s.what);
        }
        Camera c;
        pf::PianoPlacement folded;
        std::swap(folded.corners[0], folded.corners[2]);
        std::swap(folded.corners[1], folded.corners[3]);
        check(!placedCamera(c, folded, 1920, 1080), "corners that make no keyboard are refused");
    }

    // Falling notes.
    Look look;
    const Camera camera = makeCamera({}, look.pitch, 1920, 1080);
    NoteList notes;
    notes.set({ { 10.0, 11.0, 60, 100, Hand::right }, { 10.5, 10.6, 61, 40, Hand::left } });
    Frame f;
    const auto at = [&](double t, Motion m = Motion::falling, double rate = 1.0) { buildFrame(f, { { &notes, t, rate, m } }, t, look, camera); };
    at(10.0 - look.secondsAhead);
    check(noteAt(f, keyX(60)) != nullptr && std::fabs(bottom(*noteAt(f, keyX(60))) - camera.top) < 0.01f, "a note enters as long before it plays as asked");
    at(10.0);
    check(noteAt(f, keyX(60)) != nullptr && std::fabs(bottom(*noteAt(f, keyX(60))) - kStrikeLine) < 0.01f, "it meets the keys when it plays");
    at(9.9);
    check(fallOf(f, 60) == 0.0f, "its key still up a tenth of a second before");
    at(10.3);
    const float held = fallOf(f, 60);
    const std::size_t sprites = f.sprites.size();
    check(held > 0.39f && fallOf(f, 62) == 0.0f, "down while it sounds, the others up");
    at(9.0);
    check(sprites > f.sprites.size() + 10, "sparks once struck");
    at(11.3);
    check(fallOf(f, 60) == 0.0f && noteAt(f, keyX(60)) == nullptr, "up again, and the note gone, after it ends");
    at(9.0, Motion::falling, 0.5);
    check(std::fabs(bottom(*noteAt(f, keyX(60))) - (kStrikeLine + 2.0f / look.secondsAhead * (camera.top - kStrikeLine))) < 0.02f,
          "at half the speed a second of music is two seconds high");
    at(10.6);
    const auto first = f.sprites;
    at(12.0);
    at(10.6);
    bool same = first.size() == f.sprites.size();
    for (std::size_t i = 0; same && i < first.size(); ++i)
        same = first[i].position[1] == f.sprites[i].position[1];
    check(same, "the same instant drawn again is the same picture");

    // Rising notes: held, they grow from the keys; let go, they leave.
    notes.set({ { 5.0, 4.0, 72, 90, Hand::right } });
    at(5.5, Motion::rising);
    check(noteAt(f, keyX(72)) != nullptr && std::fabs(bottom(*noteAt(f, keyX(72))) - kStrikeLine) < 0.01f && fallOf(f, 72) > 0.39f, "a key held live grows a note from it");
    notes.set({ { 5.0, 5.5, 72, 90, Hand::right } });
    at(6.0, Motion::rising);
    check(noteAt(f, keyX(72)) != nullptr && bottom(*noteAt(f, keyX(72))) > kStrikeLine + 0.5f, "let go, it rises away");
    at(6.0, Motion::keysOnly);
    check(f.notes.empty(), "no bar for a key played over falling notes");

    // A key struck again and again comes up in between, whatever the notes say and at any speed. Known in advance: all the way, and
    // it is down again as the hammer strikes.
    {
        const auto repeated = [](double every, double letGo, int velocity) {
            std::vector<Note> all;
            for (int i = 0; i < 9; ++i)
                all.push_back({ 1.0 + i * every, 1.0 + (i + 1) * every - letGo, 60, (std::uint8_t) velocity, Hand::right });
            return all;
        };
        float highest = 1.0f, atStrike = 1.0f, jump = 0.0f;
        for (const double every : { 0.5, 0.25, 0.125, 0.1 })
            for (const int velocity : { 40, 80, 120 }) {
                notes.set(repeated(every, 0.0, velocity));
                for (int i = 1; i < 8; ++i) {
                    float least = 1.0f, before = -1.0f;
                    for (double t = 1.0 + (i - 1) * every; t < 1.0 + i * every; t += 0.002) {
                        at(t);
                        const float down = fallOf(f, 60) / 0.40f;
                        least = std::min(least, down);
                        jump = std::max(jump, before < 0.0f ? 0.0f : std::fabs(down - before));
                        before = down;
                    }
                    highest = std::min(highest, 1.0f - least);
                    at(1.0 + i * every + 0.012);
                    atStrike = std::min(atStrike, fallOf(f, 60) / 0.40f);
                }
            }
        check(highest > 0.85f, "a repeated note: its key comes up between two strikes, up to ten a second (" + std::to_string(highest) + " of its way)");
        check(atStrike > 0.80f, "and is down as each one sounds (" + std::to_string(atStrike) + ")");
        check(jump < 0.20f, "without a jump (" + std::to_string(jump) + " in 2 ms)");

        // Live, each strike known once it is there: seen up in two pictures at the least, sixty a second, wherever they fall, and down
        // again in time.
        int fewest = 99;
        float late = 1.0f;
        for (const double every : { 0.3, 0.15, 0.1 })
            for (const double letGo : { 0.0, 0.015, 0.03, 0.05 })
                for (double phase = 0.0; phase < 1.0 / 60.0; phase += 0.002) {
                    const std::vector<Note> whole = repeated(every, letGo, 90);
                    const auto live = [&](double t) { // what is known of it then
                        std::vector<Note> known;
                        for (Note n : whole)
                            if (n.start <= t) {
                                n.end = n.end <= t ? n.end : n.start - 1.0;
                                known.push_back(n);
                            }
                        notes.set(known);
                        buildFrame(f, { { &notes, t, 1.0, Motion::rising, true } }, t, look, camera);
                        return fallOf(f, 60) / 0.40f;
                    };
                    int up = 0;
                    for (double t = 1.0 + 3 * every - 0.06 + phase; t < 1.0 + 3 * every + 0.09; t += 1.0 / 60.0)
                        up += live(t) < 0.62f ? 1 : 0;
                    fewest = std::min(fewest, up);
                    late = std::min(late, live(1.0 + 3 * every + std::min(0.078, every - letGo - 0.001)));
                }
        check(fewest >= 2, "live, a key struck again is seen to come up (in " + std::to_string(fewest) + " pictures at the least)");
        check(late > 0.90f, "and is down again 78 ms after it was struck at the latest (" + std::to_string(late) + ")");

        // Struck frankly it bounces a little, on its felt and back at the top; softly, not at all. Held on by another voice, it stays.
        const auto bounces = [&](int velocity, double from, double to, bool top) {
            notes.set({ { 1.0, 1.12, 60, (std::uint8_t) velocity, Hand::right } });
            float most = 0.0f;
            for (double t = from; t < to; t += 0.002) {
                at(t);
                most = std::max(most, top ? fallOf(f, 60) / 0.40f : 1.0f - fallOf(f, 60) / 0.40f);
            }
            return most;
        };
        const float bottom = bounces(120, 1.03, 1.10, false), top = bounces(120, 1.215, 1.30, true);
        check(bottom > 0.06f && bottom < 0.20f && top > 0.06f && top < 0.20f,
              "struck frankly, a key bounces a little (" + std::to_string(bottom) + " of its way at the bottom, " + std::to_string(top) + " at the top)");
        check(bounces(45, 1.05, 1.10, false) < 0.02f && bounces(45, 1.215, 1.30, true) < 0.02f, "pressed softly it does not");
        notes.set({ { 1.0, 3.0, 60, 80, Hand::right }, { 1.5, 1.7, 60, 80, Hand::left } });
        at(1.45);
        const float between = fallOf(f, 60) / 0.40f;
        at(2.5);
        check(between < 0.3f && fallOf(f, 60) > 0.39f, "struck again by another voice, a key held on comes up for it, and is held on");
    }

    // Many notes: the lights stay within what the shader takes.
    std::vector<Note> many;
    for (int i = 0; i < 300; ++i)
        many.push_back({ 1.0 + i * 0.005, 3.0 + i * 0.005, (std::uint8_t) (21 + i % 88), 80, Hand::left });
    notes.set(many);
    at(1.5);
    check((int) f.lights.size() <= kMaxLights && f.notes.size() > 200, "no more lights than the shaders take, every note drawn");

    // The live session.
    constexpr double rate = 48000.0;
    Session s;
    s.setRate(rate);
    pf::StageLook l;
    s.setLook(l);
    s.setScore({ { 1.0, 1.5, 40, 80, 1, {} }, { 1.0, 1.5, 76, 80, 2, {} }, { 4.0, 5.0, 52, 80, 0, {} } });
    std::vector<Layer> layers;
    View view;
    s.at(48000.0, 0.016, layers, view);
    check(!s.falling() && layers.size() == 1 && layers[0].motion == Motion::rising, "music loaded but not started: played live, notes rise");
    s.setTransport({ 96000.0, 0.5, 1.0, 1, 0 }); // at the feed's second 2, the music at 0.5
    check(s.falling() && std::fabs(s.songAt(96000.0 + 24000.0) - 1.0) < 1e-9, "the music's position from the feed's frame");
    const pf::FeedEvent chord[] = { { 120000, 0x90, 40, 80, 0, 0 }, { 120000, 0x90, 76, 80, 0, 0 }, { 120000, 0x90, 64, 70, 0, 0 } };
    s.add(chord, 3);
    s.at(121000.0, 0.016, layers, view);
    check(layers.size() == 2 && layers[0].motion == Motion::falling && layers[1].motion == Motion::keysOnly && layers[1].notes->notes().size() == 1
              && layers[1].notes->notes()[0].key == 64,
          "a key the music plays is the falling note's, another one the player's");
    s.setTransport({ 144000.0, 1.2, 1.0, 0, 0 });
    check(s.falling() && s.songAt(900000.0) == 1.2, "paused, the music hangs where it is");
    s.setTransport({ 144000.0, 1.0, 0.5, 1, 0 });
    check(std::fabs(s.songAt(144000.0 + 48000.0) - 1.5) < 1e-9, "at half speed");
    l.motion = 1;
    s.setLook(l);
    s.at(121000.0, 0.016, layers, view);
    check(layers.size() == 2 && layers[1].motion == Motion::rising && layers[1].notes->notes().size() == 3, "always rising: every key played");
    check(layers[0].motion == Motion::keysMove && layers[1].notes->notes()[0].foretold && !layers[1].notes->notes()[2].foretold,
          "and the keys of the music move as it was written, the player's as they are struck");
    const pf::FeedEvent up[] = { { 130000, 0x80, 64, 0, 0, 0 } };
    s.add(up, 1);
    s.at(140000.0, 0.016, layers, view);
    int open = 0;
    for (const Note& n : layers[1].notes->notes())
        open += n.end < n.start ? 1 : 0;
    check(open == 2, "a key let go ends its note");
    // Music known, its notes rising once they are heard: its keys are down as they sound, as the fingers that know it, where a player's
    // would still be on its way up. It is heard while it is being written: the same note four times, held until it is struck again.
    {
        Session known;
        known.setRate(rate);
        known.setLook(l);
        known.setScore({ { 1.0, 1.2, 60, 90, 2, {} }, { 1.2, 1.4, 60, 90, 2, {} }, { 1.4, 1.6, 60, 90, 2, {} }, { 1.6, 1.8, 60, 90, 2, {} } });
        known.setTransport({ 0.0, 0.0, 1.0, 1, 0 });
        std::vector<pf::FeedEvent> heard;
        for (int i = 0; i < 4; ++i) {
            const auto frame = (std::uint64_t) std::lround(rate * (1.0 + 0.2 * i));
            if (i > 0)
                heard.push_back({ frame, 0x80, 60, 0, 0, 0 });
            heard.push_back({ frame, 0x90, 60, 90, 0, 0 });
        }
        float before = 1.0f, sounding = 1.0f;
        std::size_t next = 0;
        for (double t = 0.9; t < 1.7; t += 0.004) {
            const std::size_t first = next;
            while (next < heard.size() && (double) heard[next].frame <= t * rate)
                ++next;
            known.add(heard.data() + first, (int) (next - first));
            known.at(t * rate, 0.004, layers, view);
            buildFrame(f, layers, t, look, camera);
            for (int i = 1; i < 4; ++i) {
                if (std::fabs(t - (1.0 + 0.2 * i) + 0.034) < 0.0021)
                    before = std::min(before, 1.0f - fallOf(f, 60) / 0.40f);
                if (std::fabs(t - (1.0 + 0.2 * i) - 0.014) < 0.0021)
                    sounding = std::min(sounding, fallOf(f, 60) / 0.40f);
            }
        }
        check(before > 0.7f && sounding > 0.8f, "music whose notes rise: its keys come up before a strike (" + std::to_string(before) + ") and are down as it sounds (" + std::to_string(sounding) + ")");
    }

    // The moods: each has its name, and is the same at the same instant however it was reached (a video's pictures are the
    // live ones).
    {
        const Camera wide = makeCamera({}, 26, 1920, 1080);
        const auto thrown = [&](Mood mood, std::vector<Note> played, double t, Frame& out) {
            NoteList list;
            list.set(std::move(played));
            Look dressed;
            dressed.mood = (float) mood;
            buildFrame(out, { { &list, t, 1.0, Motion::falling } }, t, dressed, wide);
            return out.sprites.size();
        };
        const std::vector<Note> chord { { 1.0, 2.0, 48, 110, Hand::left }, { 1.0, 2.0, 52, 110, Hand::left }, { 1.0, 2.0, 55, 110, Hand::left } };
        bool same = true, numbers = true;
        for (int m = 0; m < kMoods; ++m) {
            Frame first, again;
            thrown((Mood) m, chord, 1.12, first);
            thrown((Mood) m, chord, 0.4, again);
            thrown((Mood) m, chord, 1.12, again);
            same = same && first.sprites.size() == again.sprites.size() && first.notes.size() == again.notes.size();
            for (std::size_t i = 0; same && i < first.sprites.size(); ++i)
                same = std::memcmp(&first.sprites[i], &again.sprites[i], sizeof first.sprites[i]) == 0;
            for (const auto& s : first.sprites)
                numbers = numbers && std::isfinite(s.position[0] + s.position[1] + s.position[2] + s.size);
        }
        check(same, "every mood the same at the same instant");
        check(numbers, "and all of it somewhere");
        check(std::size(kMoodNames) == (std::size_t) kMoods, "a name for each");
    }

    // The places behind the piano: each mood but the two sober ones has one, the same at the same instant however it was reached;
    // one stands still enough in it, everything there is somewhere, a hard chord does something in it that a soft note does
    // not, and what happens there by itself is not what happened a while ago.
    {
        const Camera wide = makeCamera({}, 26, 1920, 1080);
        const auto at = [&](Mood mood, const std::vector<Note>& played, double t, Frame& out) {
            NoteList list;
            list.set(played);
            Look dressed;
            dressed.mood = (float) mood;
            buildFrame(out, { { &list, t, 1.0, Motion::rising } }, t, dressed, wide);
        };
        const auto bytes = [](const std::vector<Sprite>& a, const std::vector<Sprite>& b) { return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof a[0]) == 0); };
        const std::vector<Note> hard { { 20.0, 21.0, 40, 122, Hand::left }, { 20.0, 21.0, 47, 122, Hand::left }, { 20.0, 21.0, 52, 122, Hand::left } }, soft { { 20.0, 21.0, 40, 24, Hand::left } };
        Frame none;
        at(Mood::glass, hard, 20.3, none);
        bool nothing = none.scenery.nearby.empty() && none.scenery.distant.empty();
        at(Mood::tiles, hard, 20.3, none);
        nothing = nothing && none.scenery.nearby.empty() && none.scenery.distant.empty() && !none.sprites.empty();
        check(nothing, "no place behind the sober ones, the glass and the tiles");
        bool same = true, numbers = true, still = true, hears = true, anew = true;
        for (int m = 1; m < kMoods; ++m) {
            const auto mood = (Mood) m;
            if (sober(mood))
                continue;
            Frame first, again, quiet;
            at(mood, hard, 20.45, first);
            at(mood, soft, 3.0, again);
            at(mood, hard, 20.45, again);
            at(mood, soft, 20.45, quiet);
            const Scenery& a = first.scenery;
            const Scenery& b = again.scenery;
            const Scenery& c = quiet.scenery;
            same = same && bytes(a.distant, b.distant) && bytes(a.nearby, b.nearby) && a.happening == b.happening && std::memcmp(&a.eye, &b.eye, sizeof a.eye) == 0;
            const bool more = !bytes(a.distant, c.distant) || !bytes(a.nearby, c.nearby) || a.happening != c.happening;
            hears = hears && more && a.energy > c.energy + 0.1f;
            if (!more)
                std::printf("       %s: a hard chord changes nothing there\n", kMoodNames[(std::size_t) m]);
            Frame step, later;
            at(mood, {}, 0.0, step);
            Vec3 eye = step.scenery.eye;
            for (int i = 1; i < 1200; ++i) { // twenty seconds, every sixtieth
                at(mood, {}, i / 60.0, step);
                const Scenery& s = step.scenery;
                const float away = std::sqrt((s.eye.x - eye.x) * (s.eye.x - eye.x) + (s.eye.y - eye.y) * (s.eye.y - eye.y) + (s.eye.z - eye.z) * (s.eye.z - eye.z));
                still = still && away < 0.004f * std::max(20.0f, std::fabs(s.eye.y)) && s.tall > 0.3f && s.level > 0.0f && s.level < 1.0f;
                eye = s.eye;
                for (const auto* list : { &s.distant, &s.nearby })
                    for (const Sprite& p : *list)
                        numbers = numbers && std::isfinite(p.position[0] + p.position[1] + p.size + p.way[0] + p.way[1] + p.colour[0] + p.colour[1] + p.colour[2]) && p.size < 0.0f;
                for (const auto& h : s.happening)
                    numbers = numbers && std::isfinite(h[0] + h[1] + h[2] + h[3]);
            }
            bool other = mood == Mood::concert; // (which waits for the music)
            for (double t = 7.0; t < 27.0 && !other; t += 0.5) { // (two rounds of the comet, whose sky comes back the slowest)
                at(mood, {}, t, step);
                at(mood, {}, t + 166.0, later);
                other = !bytes(step.scenery.distant, later.scenery.distant) || !bytes(step.scenery.nearby, later.scenery.nearby) || step.scenery.happening != later.scenery.happening;
            }
            anew = anew && other;
            if (!other)
                std::printf("       %s: the same again\n", kMoodNames[(std::size_t) m]);
        }
        check(same, "every place the same at the same instant");
        check(numbers, "everything that flies there somewhere, for twenty seconds");
        check(still, "one moves in it without a jump");
        check(hears, "a hard chord does something there");
        check(anew, "and what happens by itself does not come back the same");
        // A note held for long: what is drawn along it is measured from what does not move, or it would slide as it is played.
        const std::vector<Note> held { { 1.0, 7.0, 60, 90, Hand::right } };
        NoteList list;
        list.set(held);
        Look dressed;
        dressed.mood = (float) Mood::festival;
        bool falls = true, rises = true;
        float whole = 0.0f;
        for (double t = 1.2; t < 6.5; t += 0.31) {
            Frame f;
            buildFrame(f, { { &list, t, 1.0, Motion::falling } }, t, dressed, wide);
            const Box* b = noteAt(f, keyX(60));
            falls = falls && b != nullptr && b->kind > 5.0f && (whole == 0.0f || std::fabs(b->kind - whole) < 1e-3f);
            whole = b != nullptr ? b->kind : whole;
            buildFrame(f, { { &list, t, 1.0, Motion::rising } }, t, dressed, wide);
            const Box* r = noteAt(f, keyX(60));
            rises = rises && r != nullptr && r->kind < 0.0f;
        }
        check(falls && rises, "a held note keeps its whole length, and knows which way it goes");
    }

    // The waves of the strikes: one from each, as strong as it; they grow and die out without a jump, however many there are;
    // and where two meet, something leaps up between them, at that instant and not before.
    {
        const Camera wide = makeCamera({}, 26, 1920, 1080);
        const auto at = [&](Mood mood, const std::vector<Note>& played, double t) {
            NoteList list;
            list.set(played);
            Look dressed;
            dressed.mood = (float) mood;
            Frame out;
            buildFrame(out, { { &list, t, 1.0, Motion::falling } }, t, dressed, wide);
            return out;
        };
        const auto one = [](int key, int velocity) { return Note { 1.0, 1.4, (std::uint8_t) key, (std::uint8_t) velocity, Hand::right }; };
        bool each = at(Mood::glass, { one(60, 100) }, 1.2).waves.empty() && at(Mood::tiles, { one(60, 100) }, 1.2).waves.empty(), dies = true, leaps = true;
        for (int m = 1; m < kMoods; ++m) {
            const auto mood = (Mood) m;
            if (sober(mood))
                continue;
            const Frame soft = at(mood, { one(60, 30) }, 1.3), loud = at(mood, { one(60, 120) }, 1.3);
            each = each && soft.waves.size() == 1 && loud.waves.size() == 1 && loud.waves[0].strength > 2.0f * soft.waves[0].strength && loud.waves[0].radius > 1.25f * soft.waves[0].radius;
            float radius = 0.0f, last = 0.0f;
            for (double t = 1.2; t < 5.0; t += 1.0 / 60.0) {
                const Frame f = at(mood, { one(60, 120) }, t);
                const float strength = f.waves.empty() ? 0.0f : f.waves[0].strength;
                dies = dies && (f.waves.empty() || f.waves[0].radius > radius) && last - strength < 0.09f && (t < 4.0 || f.waves.empty());
                radius = f.waves.empty() ? radius : f.waves[0].radius;
                last = strength;
            }
            // Two keys six apart, one a tenth of a second after the other: what there is of both that neither has alone.
            const Note a = one(60, 110), b { 1.1, 1.5, 71, 110, Hand::right };
            const float middle = 0.5f * (keyX(60) + keyX(71));
            const auto near = [&](const std::vector<Note>& played, double t) {
                const Frame f = at(mood, played, t);
                return (int) std::count_if(f.sprites.begin(), f.sprites.end(), [&](const Sprite& s) { return std::fabs(s.position[0] - middle) < 1.0f; });
            };
            const auto more = [&](double t) { return near({ a, b }, t) + near({}, t) - near({ a }, t) - near({ b }, t); };
            int early = 0, most = 0;
            for (double t = 1.0; t < 3.0; t += 0.05)
                (t < 1.12 ? early : most) = std::max(t < 1.12 ? early : most, std::abs(more(t)));
            leaps = leaps && early == 0 && most >= 4;
            if (early != 0 || most < 4)
                std::printf("       %s: %d before, %d at the most\n", kMoodNames[(std::size_t) m], early, most);
        }
        check(each, "a wave from each strike, the wider and the stronger the louder; none in the sober ones");
        check(dies, "it grows, and dies out without a jump");
        check(leaps, "where two of them meet something leaps up, once they do");
        // Which ones a wave stops against: the first on each side that comes head on and is hard enough. Not one struck where its
        // front had already been, which it carries on; and a soft one between two loud ones holds neither.
        const auto struck = [](double when, int key, int velocity) { return Note { when, when + 0.4, (std::uint8_t) key, (std::uint8_t) velocity, Hand::right }; };
        const auto besides = [&](const std::vector<Note>& played, double t) {
            std::vector<std::array<int, 2>> ones;
            for (const Wave& w : at(Mood::cosmos, played, t).waves)
                ones.push_back({ (int) w.beside[0], (int) w.beside[1] });
            return ones;
        };
        using Beside = std::vector<std::array<int, 2>>;
        const Beside three { { -1, 1 }, { 0, 2 }, { 1, -1 } }, none { { -1, -1 }, { -1, -1 } }, over { { -1, 2 }, { 0, 2 }, { 0, -1 } };
        check(besides({ struck(1.0, 48, 100), struck(1.0, 60, 100), struck(1.05, 72, 100) }, 1.6) == three, "each stands against its neighbours, on either side");
        check(besides({ struck(1.0, 60, 100), struck(1.3, 62, 100) }, 1.6) == none, "one struck in another's wake is carried on by it");
        check(besides({ struck(1.0, 48, 120), struck(1.0, 60, 25), struck(1.0, 72, 120) }, 1.6) == over, "a soft one between two loud ones holds neither");
        std::vector<Note> storm; // three notes each 25th of a second, loud and soft, all over the keyboard
        for (int i = 0; i < 240; ++i)
            storm.push_back({ 1.0 + 0.04 * (i / 3), 1.1 + 0.04 * (i / 3), (std::uint8_t) (24 + 37 * i % 80), (std::uint8_t) (30 + 41 * i % 97), Hand::right });
        std::size_t most = 0;
        float jump = 0.0f;
        std::vector<Wave> before;
        for (double t = 2.0; t < 3.5; t += 1.0 / 60.0) {
            const auto now = at(Mood::cosmos, storm, t).waves;
            most = std::max(most, now.size());
            for (const Wave& was : before) { // gone, or much weaker at once (a wave is known by its place, and goes on from there)
                float left = 0.0f;
                for (const Wave& w : now)
                    if (w.x == was.x && w.radius > was.radius && w.radius < was.radius + 1.6f)
                        left = std::max(left, w.strength);
                jump = std::max(jump, was.strength - left);
            }
            before = now;
        }
        check(most == (std::size_t) kMaxWaves && jump < 0.30f, "no more of them than the shaders take, and none that goes out at once for it");
    }

    // From a mood to another: in a second and a half, one at a time; by itself when it is played hard, for long enough.
    {
        MoodTurn turn;
        pf::StageLook l;
        l.mood = (float) Mood::water;
        turn.follow(l, 0.0f, 10.0);
        check(turn.mood() == Mood::water && turn.progress() == 1.0f, "the first mood is there at once");
        l.mood = (float) Mood::fire;
        turn.follow(l, 0.0f, 11.0);
        turn.follow(l, 0.0f, 11.75);
        check(turn.mood() == Mood::fire && turn.from() == Mood::water && std::fabs(turn.progress() - 0.5f) < 0.01f, "half-way from one mood to the next");
        l.mood = (float) Mood::ice;
        turn.follow(l, 0.0f, 12.0);
        const bool waits = turn.mood() == Mood::fire;
        turn.follow(l, 0.0f, 12.6);
        check(waits && turn.mood() == Mood::ice && turn.from() == Mood::fire, "a third one waits for the second to be there");

        NoteList soft, hard;
        std::vector<Note> a, b;
        for (int i = 0; i < 200; ++i) {
            a.push_back({ i * 0.25, i * 0.25 + 0.2, (std::uint8_t) (60 + i % 12), 45 });
            for (int k = 0; k < 4; ++k)
                b.push_back({ i * 0.25, i * 0.25 + 0.2, (std::uint8_t) (40 + 4 * k + i % 12), 112 });
        }
        soft.set(a);
        hard.set(b);
        const float calm = driveOf({ { &soft, 20.0, 1.0, Motion::falling } }), full = driveOf({ { &hard, 20.0, 1.0, Motion::falling } });
        std::printf("       drive: %.2f played softly, %.2f in loud chords\n", calm, full);
        check(driveOf({ { &hard, 20.0, 1.0, Motion::keysMove }, { &hard, 20.0, 1.0, Motion::rising, true } }) == full, "music whose notes rise is heard once, its keys moved apart");
        l.mood = (float) Mood::water;
        l.moodLoud = (float) Mood::storm;
        MoodTurn by;
        double t = 0.0;
        const auto play = [&](float drive, double seconds) { for (const double end = t + seconds; t < end; t += 0.02) by.follow(l, drive, t); };
        play(calm, 5.0);
        const bool stays = by.mood() == Mood::water;
        play(full, 0.3);
        play(calm, 1.0);
        const bool oneChord = by.mood() == Mood::water;
        play(full, 3.0);
        const bool taken = by.mood() == Mood::storm;
        play(calm, 3.0);
        const bool holds = by.mood() == Mood::storm;
        play(calm, 6.0);
        check(stays && oneChord && taken && holds && by.mood() == Mood::water, "the loud mood: not for a chord, not lost for a breath, gone when it is calm again");
    }

    // The room over a real piano: what drifts is spread through the whole picture, seen from anywhere.
    for (const pf::PianoPlacement& piano : { pf::PianoPlacement { { 0.1727f, 0.5021f, 0.8052f, 0.8958f, 0.7708f, 1.0417f, 0.1089f, 0.5563f } }, pf::PianoPlacement { { 0.1f, 0.70f, 0.9f, 0.70f, 0.92f, 0.82f, 0.08f, 0.82f } } }) {
        Camera c;
        Look snow;
        snow.mood = (float) Mood::ice;
        snow.placed = snow.transparent = true;
        Frame air;
        NoteList none;
        const bool there = placedCamera(c, piano, 1920, 1080);
        buildFrame(air, { { &none, 0.0, 1.0, Motion::falling } }, 5.0, snow, c);
        int quarter[4] {}, all = 0;
        for (const Sprite& s : air.sprites) {
            if (s.size >= 0.0f)
                continue;
            const auto& m = c.projection;
            const auto row = [&](std::size_t r) { return m[r] * s.position[0] + m[4 + r] * s.position[1] + m[8 + r] * s.position[2] + m[12 + r]; };
            if (row(3) > 0.0f && std::fabs(row(0)) < row(3) && std::fabs(row(1)) < row(3)) {
                ++quarter[(row(0) > 0.0f ? 1 : 0) + (row(1) > 0.0f ? 2 : 0)];
                ++all;
            }
        }
        std::printf("       snow in the room: %d flakes seen, %d %d %d %d by quarter\n", all, quarter[0], quarter[1], quarter[2], quarter[3]);
        check(there && all > 150 && std::min({ quarter[0], quarter[1], quarter[2], quarter[3] }) > all / 7, "the snow falls in the whole room");
    }

    // Which hand, for music that does not say.
    const auto hands = withHands({ { 0, 1, 36, 80, 0, {} }, { 0, 1, 43, 80, 0, {} }, { 0, 1, 76, 80, 0, {} }, { 0, 1, 84, 80, 0, {} } }, {});
    check(hands[0].hand == Hand::left && hands[1].hand == Hand::left && hands[2].hand == Hand::right && hands[3].hand == Hand::right, "a wide chord shared between the hands");

    // The view following the music to come.
    l = {};
    l.range = -1;
    s.setLook(l);
    s.setTransport({ 0.0, 0.2, 1.0, 1, 0 });
    for (int i = 0; i < 300; ++i)
        s.at(0.0, 0.016, layers, view);
    check(view.count < 40 && view.first <= 11 && view.first + view.count >= 33, "the view goes to the keys to come");

    // A mood whose shaders are not there yet: the one that is shown stays until they are.
    {
        MoodTurn turn;
        pf::StageLook l;
        l.mood = (float) Mood::water;
        turn.follow(l, 0.0f, 0.0);
        l.mood = (float) Mood::gold;
        turn.follow(l, 0.0f, 1.0, [](const auto&) { return false; });
        const bool waits = turn.mood() == Mood::water && turn.progress() == 1.0f;
        turn.follow(l, 0.0f, 1.5, [](const auto&) { return true; });
        check(waits && turn.mood() == Mood::gold && turn.progress() < 0.1f, "a mood that is not ready yet is waited for");
    }

    // A mood tuned. As it is made, nothing of it changes; and whatever is asked of it, what is drawn is still something: no number
    // out of its mind, no crowd that a card could not hold.
    {
        NoteList some;
        some.set({ { 9.2, 9.6, 48, 120, Hand::left }, { 9.6, 9.9, 60, 100, Hand::right }, { 9.7, 10.4, 72, 90, Hand::right } });
        const auto drawnAs = [&](const pf::StageLook& l, double t = 10.0) {
            Frame frame;
            const Look worn = wearing(l, { moodOf([&] { Look m; static_cast<pf::StageLook&>(m) = l; return m; }()), l.tuned });
            buildFrame(frame, { { &some, t, 1.0, Motion::falling } }, t, worn, camera);
            return frame;
        };
        const auto whole = [](const Frame& frame) {
            bool fine = frame.sprites.size() < 60000 && frame.scenery.distant.size() < 60000 && frame.scenery.nearby.size() < 60000;
            for (const auto* list : { &frame.sprites, &frame.scenery.distant, &frame.scenery.nearby })
                for (const Sprite& s : *list) {
                    const float* n = reinterpret_cast<const float*>(&s);
                    for (std::size_t i = 0; i < sizeof s / sizeof(float); ++i)
                        fine = fine && std::isfinite(n[i]);
                }
            return fine;
        };
        std::string wrong;
        for (int m = 0; m < kMoods; ++m)
            for (const pf::StageMoodNumber& n : pf::kStageMoodNumbers)
                for (const float v : { n.low, n.high }) {
                    pf::StageLook l;
                    l.mood = (float) m;
                    l.tuned.to.*n.of = v;
                    if (!whole(drawnAs(l)))
                        wrong += std::string(" ") + kMoodNames[m] + "/" + n.key;
                }
        check(wrong.empty(), "every mood, each of its numbers at both its ends, is something one can draw" + wrong);

        const auto tuned = [&](Mood m, const char* numbers) {
            pf::StageLook l;
            l.mood = (float) (int) m;
            pf::numbersFrom(numbers, l.tuned.to);
            return drawnAs(l);
        };
        const auto many = [](const Frame& frame, SpriteKind kind) {
            return std::count_if(frame.sprites.begin(), frame.sprites.end(), [&](const Sprite& s) { return (int) std::lround(s.kind) == (int) kind; });
        };
        const std::size_t as = tuned(Mood::fire, "").sprites.size(), none = tuned(Mood::fire, "thrown=0; trail=0; air=0").sprites.size(), more = tuned(Mood::fire, "thrown=300; trail=300").sprites.size();
        std::printf("       the fire: %zu sprites, %zu with nothing that flies, %zu with three times as much\n", as, none, more);
        check(none < as / 3 && more > as + as / 2, "less or more of what flies");
        check(many(tuned(Mood::fire, ""), SpriteKind::heart) == 0 && many(tuned(Mood::fire, "shape=heart"), SpriteKind::heart) > 5, "and of another shape");
        check(many(tuned(Mood::glass, ""), SpriteKind::flake) == 0 && many(tuned(Mood::glass, "air-shape=snowflake"), SpriteKind::flake) > 10, "snow in the glass, where nothing drifts by itself");
        check(tuned(Mood::fire, "place=none").scenery.distant.empty() && !tuned(Mood::fire, "").scenery.distant.empty() && !tuned(Mood::glass, "place=fire").scenery.distant.empty(), "a mood without its place, or with that of another");

        // Tuned while it is shown: what drifts goes on from where it is. And two made from the same mood are two.
        MoodTurn turn;
        pf::StageLook l;
        l.mood = (float) (int) Mood::ice;
        turn.follow(l, 0.0f, 100.0);
        const double was = airClock(wearing(l, turn.now()), 100.0);
        l.tuned.to.airPace = 250;
        turn.follow(l, 0.0f, 100.0);
        const double is = airClock(wearing(l, turn.now()), 100.0), later = airClock(wearing(l, turn.now()), 101.0);
        check(std::fabs(is - was) < 1e-3 && std::fabs(later - is - 2.5) < 1e-3 && turn.progress() == 1.0f, "tuned while it is shown, it goes on from where it is");
        l.tuned.id = 7;
        turn.follow(l, 0.0f, 102.0);
        check(turn.progress() < 0.1f && turn.now().tuned.id == 7, "two moods made from the same one: one goes, the other comes");
    }

    // The light of the place: written and read again, those that have a name are still themselves, and each mood has its own.
    {
        bool same = std::size(pf::kMoodLights) == (std::size_t) kMoods;
        pf::StageLight l;
        for (const pf::NamedLight& n : pf::kStageLights)
            same = same && pf::lightFrom(pf::textOf(n.light).c_str(), l) && l == n.light && pf::stageLightOf(l) == &n;
        for (pf::StageLight of : pf::kMoodLights) {
            same = same && of.own == 0.0f && pf::lightFrom(pf::textOf(of).c_str(), l) && l.own == 1.0f;
            of.own = 1.0f;
            same = same && l == of;
        }
        check(same, "a light for each mood, and those with a name, whole in writing");
        bool none = true;
        for (const char* text : { "", "candles", "50/", "50/40,x", "50/40,", "50 40", "50/40/40/40/40", "50/40,1,1,1,1,1,1,1,1,1" })
            none = none && !pf::lightFrom(text, l);
        check(none, "what is no light is not taken for one");
        check(pf::lightFrom("30/40,-10/20", l) && l.shadows == 30 && l.lamps[0].warmth == -10 && l.lamps[0].softness == pf::StageLamp {}.softness && l.lamps[1].power == 20 && l.lamps[2].power == 0,
              "and one half told is, the rest as a lamp is by itself");

        // As bright whatever its colour, but for the deepest; blue at one end and orange at the other.
        const auto bright = [](pf::LampColour c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; };
        float least = 9, most = 0;
        for (int w = -100; w <= 100; w += 5)
            for (int h = 0; h < 200; h += 20) { // (from red to the blues: past them, a screen's own are dark)
                const float b = bright(pf::lampColour((float) w, (float) h, 40));
                least = std::min(least, b);
                most = std::max(most, b);
            }
        const pf::LampColour sky = pf::lampColour(-100), white = pf::lampColour(0), candle = pf::lampColour(100);
        std::printf("       lamps: brightness %.2f to %.2f; red over blue %.2f, %.2f, %.1f\n", least, most, sky.r / sky.b, white.r / white.b, candle.r / std::max(candle.b, 1e-3f));
        check(least > 0.85f && most < 1.1f && sky.r < 0.7f * sky.b && std::fabs(white.r / white.b - 1) < 0.06f && candle.r > 5 * candle.b, "a lamp as bright whatever its warmth and its colour");

        // Far, the same on every key; near, on those about it. None when it is out; and one that flickers is never the same.
        const auto on = [](const pf::LitBy::Lamp& s, float x) {
            const float to[3] { s.at[0] - x * s.at[3], s.at[1] - 0.3f * s.at[3], s.at[2] - 3.5f * s.at[3] };
            return 1.0f / (to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        };
        pf::StageLight one { 1, 50, { { 50, 0, 0, 0, -70, 40, 0, 50, 0 } } };
        const pf::LitBy far = pf::litBy(one);
        one.lamps[0].nearness = 100;
        const pf::LitBy near = pf::litBy(one);
        check(far.count == 1 && std::fabs(on(far.lamps[0], 2) - on(far.lamps[0], 50)) < 1e-4f && std::fabs(on(near.lamps[0], 26) - 1) < 1e-3f && on(near.lamps[0], 2) > 3 * on(near.lamps[0], 50),
              "a lamp far away is the same on every key, a near one is not");
        one.lamps[0].power = 100;
        const float thrice = pf::litBy(one).lamps[0].light.g / near.lamps[0].light.g;
        one.lamps[0].flicker = 100;
        const bool trembles = pf::litBy(one, 1.0).lamps[0].light.g != pf::litBy(one, 1.1).lamps[0].light.g;
        one.lamps[0].power = 0;
        check(std::fabs(thrice - 3) < 0.02f && trembles && pf::litBy(one).count == 0 && pf::litBy(one).rest.g == 0, "its strength, its flicker, and nothing once it is out");
    }

    std::printf("%d failure(s)\n", failures);
    return failures;
}
