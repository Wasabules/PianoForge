// SPDX-License-Identifier: AGPL-3.0-or-later

// The virtual hands, without a graphics card: which finger plays which note, whether the fingers are on their keys when
// these go down, and whether a hand moves as one. The pieces of the MIDI library given are played whole.
#include "hand_skin.hpp"
#include "hands.hpp"
#include "session.hpp"

#include <pianoforge/midi_sequence.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

using namespace pf::stage;

namespace {

int failures = 0;
void check(bool ok, const std::string& what)
{
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

/// The fingers (1 the thumb) given to keys played one after the other, `each` seconds apart.
std::string fingersOf(const std::vector<int>& keys, Hand hand, double each = 0.25)
{
    std::vector<Note> notes;
    for (std::size_t i = 0; i < keys.size(); ++i)
        notes.push_back({ (double) i * each, (double) (i + 1) * each, (std::uint8_t) keys[i], 80, hand });
    HandPlan plan(hand);
    plan.set(notes);
    std::string s;
    for (const Fingered& f : plan.notes())
        s += (char) ('1' + f.finger);
    return s;
}

/// How two hands play a piece, a picture each 60th of a second: percentages of the notes, of the pictures, of the fingers.
struct Movement {
    std::size_t struck = 0;
    double beside = 0;  // a finger more than half a key off when its key goes down
    double unready = 0; // the hand still more than two keys from where it will play, a tenth of a second before (when it had 0.3 s)
    double jolts = 0;   // a knuckle whose speed changes by more than 0.45 key a picture from one picture to the next (0.65 m/s in 17 ms)
    double spread = 0;  // two fingers next to each other open by more than 38 degrees
    double crossed = 0; // two fingertips out of order, or into each other (the thumb apart, which passes under)
    double twisted = 0; // a finger turned aside by more than 38 degrees at its knuckle, the little one 55
    double ms = 0;
};
Movement movementOf(const std::vector<Note>& notes)
{
    Movement m;
    double instants = 0;
    const auto at = [](const HandShape& s, std::size_t f, std::size_t k) { return s.fingers[f][k]; };
    for (int h = 0; h < 2; ++h) {
        const Hand which = h == 1 ? Hand::right : Hand::left;
        const float side = h == 1 ? 1.0f : -1.0f;
        HandPlan plan(which);
        const auto began = std::chrono::steady_clock::now();
        plan.set(notes);
        m.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        double before = -10;
        for (const Fingered& f : plan.notes()) {
            const HandPlan::Aim there = plan.at(f.start + 0.012), early = plan.at(f.start - 0.10);
            const HandShape s = shapeOf(there, which, std::nanf(""), 0.0);
            ++m.struck;
            m.beside += std::fabs(s.fingers[f.finger][3][0] - keyX(f.key)) > 0.5f || std::fabs(s.fingers[f.finger][3][1] - there.tips[f.finger].y) > 0.35f ? 1 : 0;
            m.unready += f.start - before > 0.3 && std::fabs(there.x - early.x) > 2.0f ? 1 : 0;
            before = f.start;
        }
        std::array<float, 3> last {}, speed {};
        int seen = 0;
        const double end = plan.empty() ? 0.0 : std::min(notes.back().end, 120.0);
        for (double t = 0.0; t < end; t += 1.0 / 60.0) {
            const HandShape s = shapeOf(plan.at(t), which, std::nanf(""), t);
            if (s.colour[3] <= 0.0f) {
                seen = 0;
                continue;
            }
            ++instants;
            const auto k = at(s, 2, 0);
            const std::array<float, 3> now { k[0] - last[0], k[1] - last[1], k[2] - last[2] };
            if (seen >= 2)
                m.jolts += std::hypot(now[0] - speed[0], now[1] - speed[1], now[2] - speed[2]) > 0.45f ? 1 : 0;
            ++seen;
            speed = now;
            last = { k[0], k[1], k[2] };
            const auto turned = [&](std::size_t f) { // a finger's way seen from above, > 0 toward the little finger
                const auto a = at(s, f, 0), b = at(s, f, 3);
                return std::atan2(side * (b[0] - a[0]), a[2] - b[2]) * 57.3f;
            };
            const auto wrist = s.palm[1], knuckle = at(s, 2, 0);
            const float hand = std::atan2(side * (knuckle[0] - wrist[0]), wrist[2] - knuckle[2]) * 57.3f;
            for (std::size_t f = 1; f < 5; ++f) {
                m.twisted += std::fabs(turned(f) - hand) > (f == 4 ? 55.0f : 38.0f) ? 0.25 : 0;
                if (f < 4) {
                    m.spread += turned(f + 1) - turned(f) > 38.0f ? 0.3333 : 0;
                    m.crossed += side * (at(s, f + 1, 3)[0] - at(s, f, 3)[0]) < (std::fabs(at(s, f + 1, 3)[2] - at(s, f, 3)[2]) < 0.45f ? 0.38f : -0.25f) ? 0.3333 : 0; // (one on a black key may stand before the other)
                }
            }
        }
    }
    for (double* v : { &m.beside, &m.unready })
        *v *= 100.0 / (double) std::max<std::size_t>(1, m.struck);
    for (double* v : { &m.jolts, &m.spread, &m.crossed, &m.twisted })
        *v *= 100.0 / std::max(1.0, instants);
    return m;
}

} // namespace

int main(int argc, char** argv)
{
    // What every pianist learns first.
    const std::vector<int> up { 60, 62, 64, 65, 67, 69, 71, 72 }, down { 72, 71, 69, 67, 65, 64, 62, 60 };
    const std::string right = fingersOf(up, Hand::right), rightDown = fingersOf(down, Hand::right), left = fingersOf(up, Hand::left);
    check(right == "12312345", "C major up, the right hand: " + right);
    check(rightDown == "54321321", "and down: " + rightDown);
    check(left == "54321321", "up, the left hand: " + left);
    const std::string five = fingersOf({ 60, 62, 64, 65, 67, 65, 64, 62, 60 }, Hand::right);
    check(five == "123454321", "five notes under five fingers: " + five);
    const std::string trill = fingersOf({ 64, 65, 64, 65, 64, 65 }, Hand::right, 0.09);
    check(trill[0] != trill[1] && trill.substr(0, 2) == trill.substr(2, 2), "a trill with two fingers: " + trill);
    {
        std::vector<Note> notes;
        for (int k : { 60, 64, 67, 72 })
            notes.push_back({ 1.0, 2.0, (std::uint8_t) k, 90, Hand::right });
        HandPlan plan;
        plan.set(notes);
        std::string s;
        for (const auto& f : plan.notes())
            s += (char) ('1' + f.finger);
        check(s == "1235" || s == "1245", "a chord over an octave: " + s);
        // Its shape: the tips on the keys, no bone longer or shorter than itself.
        const auto aim = plan.at(1.05);
        const HandShape shape = shapeOf(aim, Hand::right, std::nanf(""), 0.0);
        float worst = 0;
        for (const auto& f : plan.notes())
            worst = std::max(worst, std::fabs(shape.fingers[f.finger][3][0] - keyX(f.key)));
        check(worst < 0.25f, "its fingers over its keys");
        check(plan.at(-3.0).presence == 0.0f && plan.at(1.5).presence == 1.0f && plan.at(9.0).presence == 0.0f, "the hand comes before its first note and leaves after its last");
    }
    // The left hand is the right one in a mirror.
    {
        std::vector<Note> r, l;
        const int keys[] = { 60, 64, 67, 62, 65, 69 };
        for (int i = 0; i < 6; ++i) {
            r.push_back({ i * 0.3, i * 0.3 + 0.28, (std::uint8_t) keys[i], 80, Hand::right });
            l.push_back({ i * 0.3, i * 0.3 + 0.28, (std::uint8_t) (124 - keys[i]), 80, Hand::left }); // D stays, C goes to E
        }
        HandPlan a(Hand::right), b(Hand::left);
        a.set(r);
        b.set(l);
        bool same = true;
        for (double t = -0.5; t < 2.5; t += 0.1) {
            const auto p = a.at(t), q = b.at(t);
            same = same && std::fabs((p.x - keyX(62)) + (q.x - keyX(62))) < 0.4f && std::fabs(p.z - q.z) < 0.15f;
        }
        check(same, "the left hand mirrors the right one");
    }
    // The hand of flesh: the scan goes where the bones go, on either side, and its fingertips lie on their keys.
    {
        std::ifstream in(PIANOFORGE_HAND_SCAN, std::ios::binary);
        const std::vector<char> bytes { std::istreambuf_iterator<char>(in), {} };
        std::vector<std::uint32_t> words((bytes.size() + 3) / 4);
        std::memcpy(words.data(), bytes.data(), bytes.size());
        HandScan scan;
        const bool whole = scan.read(words.data(), bytes.size());
        check(whole && !HandScan().read(words.data(), bytes.size() - 2), "the scan is read, and a cut one refused");
        for (Hand which : { Hand::right, Hand::left }) {
            if (!whole)
                break;
            std::vector<Note> notes;
            for (int k : { 60, 64, 67, 72 })
                notes.push_back({ 1.0, 2.0, (std::uint8_t) k, 90, which });
            HandPlan plan(which);
            plan.set(notes);
            const HandShape shape = shapeOf(plan.at(1.3), which, std::nanf(""), 0.0);
            const HandBones bones = bonesOf(shape, scan);
            float off = 0;
            for (std::size_t f = 0; f < 5; ++f)
                for (std::size_t k = 0; k < 3; ++k)
                    for (std::size_t end = 0; end < 2; ++end) {
                        const Vec3 p = moved(bones[6 + 3 * f + k], scan.skeleton[4 * f + k + end]);
                        const auto& q = shape.fingers[f][k + end];
                        off = std::max(off, std::hypot(p.x - q[0], p.y - q[1], p.z - q[2]));
                    }
            check(off < 0.01f, std::string("the skin's bones are the hand's, the ") + (which == Hand::left ? "left" : "right") + " one's");
            bool sums = true;
            std::array<float, 5> lowest;
            lowest.fill(99.0f);
            for (std::uint32_t i = 0; i < scan.pointCount; ++i) {
                const auto& s = scan.points[i];
                const Vec3 rest { (float) s.place[0] / 2048.0f, (float) s.place[1] / 2048.0f, (float) s.place[2] / 2048.0f };
                Vec3 p {};
                int sum = 0;
                for (std::size_t k = 0; k < 4; ++k) {
                    const Vec3 q = moved(bones[std::min<std::size_t>(s.bones[k], kHandBones - 1)], rest);
                    const float w = (float) s.weights[k] / 255.0f;
                    p = { p.x + q.x * w, p.y + q.y * w, p.z + q.z * w };
                    sum += s.weights[k];
                }
                sums = sums && sum == 255 && s.bones[0] < kHandBones;
                if (s.bones[0] >= 6 && s.skin[0] > 2.5f * 4096)
                    lowest[(s.bones[0] - 6u) / 3u] = std::min(lowest[(s.bones[0] - 6u) / 3u], p.y);
            }
            check(sums, "each of its points is held by its bones, whole");
            float worst_ = 0;
            for (const auto& n : plan.notes()) { // (white keys, down)
                const float top = -0.40f * shape.fingers[n.finger][3][2] / 6.38f;
                worst_ = std::max(worst_, std::fabs(lowest[(std::size_t) n.finger] - top));
            }
            std::printf("       the fingertips' skin at most %.2f of a key from the ivory\n", worst_);
            check(worst_ < 0.20f, "its fingertips are on the keys they press");
        }
    }
    // A player's: the choice made at each strike stands, and the hand is there within a moment.
    {
        LiveHand hand(Hand::right);
        std::vector<Note> notes;
        float late = 0;
        double t = 0;
        for (int i = 0; i < 24; ++i) {
            const int key = 60 + (int) (i * 7 % 19);
            notes.push_back({ t, t - 1.0, (std::uint8_t) key, 90, Hand::right });
            for (int k = 0; k < 18; ++k) {
                if (k == 15)
                    notes.back().end = t;
                hand.follow(notes);
                const auto aim = hand.at(t, 1.0 / 60.0);
                if (k == 8) {
                    const HandShape shape = shapeOf(aim, Hand::right, std::nanf(""), t);
                    float nearest = 100;
                    for (const auto& f : shape.fingers)
                        nearest = std::min(nearest, std::fabs(f[3][0] - keyX(key)));
                    late = std::max(late, nearest);
                }
                t += 1.0 / 60.0;
            }
        }
        check(late < 0.4f, "played live, a finger on the key within 0.13 s (at most " + std::to_string(late) + " key off)");
    }

    // Through the session, as the live service asks for them: the music's hands know what comes, its notes seen falling
    // or rising; sent to another passage, they go there without a jump.
    for (float motion : { 0.0f, 1.0f }) {
        std::vector<pf::StageNote> score;
        for (int i = 0; i < 40; ++i)
            score.push_back({ 1.0 + i, 1.4 + i, (std::uint8_t) (i % 2 == 0 ? 60 : 84), 90, 2, {} });
        Session session;
        pf::StageLook look;
        look.motion = motion;
        session.setLook(look);
        session.setScore(score);
        HandPlan::Aim left, right;
        std::vector<Layer> layers;
        View view;
        pf::StageTransport transport;
        transport.playing = 1;
        float before = 0, last = 0, fastest = 0;
        for (int i = 0; i < 60 * 9; ++i) {
            const double t = i / 60.0;
            if (i == 60 * 7) { // a click elsewhere in the piece
                transport.feedFrame = t * 48000;
                transport.song = 20.5;
            }
            session.setTransport(transport);
            session.at(t * 48000, 1.0 / 60.0, layers, view);
            session.handsAt(t * 48000, 1.0 / 60.0, left, right);
            for (int k = 0; i == 0 && k < 2000 && right.presence <= 0.0f && k < 400; ++k) { // (the plan is being made)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                session.handsAt(0, 1.0 / 60.0, left, right);
            }
            if (i == (int) (1.92 * 60))
                before = right.x; // C4 let go at 1.4, C6 to come at 2.0: two octaves to go
            if (i > 60 * 6.9)
                fastest = std::max(fastest, std::fabs(right.x - last));
            last = right.x;
        }
        check(before > keyX(84) - 4.0f, std::string("its notes ") + (motion > 0 ? "rising" : "falling") + ", the hand is there before a leap's note (" + std::to_string(keyX(84) - before) + " keys left)");
        check(fastest < 2.2f, "and glides to another passage (at most " + std::to_string(fastest) + " keys a picture)");
    }

    // Whole pieces.
    for (int i = 1; i < argc; ++i) {
        std::ifstream in(argv[i], std::ios::binary);
        const std::vector<char> bytes { std::istreambuf_iterator<char>(in), {} };
        std::string error, name = argv[i];
        name = name.substr(name.find_last_of('/') + 1);
        const auto sequence = pf::readMidiFile(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size(), error);
        if (sequence == nullptr) {
            check(false, name + ": " + error);
            continue;
        }
        const auto notes = withHands(notesOf(*sequence), {});
        const Movement m = movementOf(notes);
        std::printf("       %s: %zu notes; beside their key %.2f %%, hand not there 0.1 s before %.2f %%; pictures with a jolt %.2f %%, fingers spread %.2f %%, crossed %.2f %%, bent the wrong way or twisted %.2f %%; planned in %.0f ms\n",
                    name.c_str(), m.struck, m.beside, m.unready, m.jolts, m.spread, m.crossed, m.twisted, m.ms);
        check(m.beside < 2.0 && m.unready < 5.0 && m.jolts < 0.5 && m.spread < 2.0 && m.crossed < 2.0 && m.twisted < 1.0, name + ": the fingers on their keys, the hands' movement a pianist's");
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
