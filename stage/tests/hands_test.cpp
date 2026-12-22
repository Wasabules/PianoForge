// SPDX-License-Identifier: AGPL-3.0-or-later

// The virtual hands, without a graphics card: which finger plays which note, whether the fingers are on their keys when
// these go down, and whether a hand moves as one. The pieces of the MIDI library given are played whole.
#include "hands.hpp"
#include "session.hpp"

#include <pianoforge/midi_sequence.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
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

float apart(const HandShape::Point& a, const Vec3& b) { return std::hypot(a[0] - b.x, a[1] - b.y, a[2] - b.z); }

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
        check(worst < 0.1f, "its fingers over its keys");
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
            same = same && std::fabs((p.x - keyX(62)) + (q.x - keyX(62))) < 0.05f && std::fabs(p.z - q.z) < 0.01f;
        }
        check(same, "the left hand mirrors the right one");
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
        check(late < 0.3f, "played live, a finger on the key within 0.13 s (at most " + std::to_string(late) + " key off)");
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
        HandPlan plans[2] { HandPlan(Hand::left), HandPlan(Hand::right) };
        std::size_t struck = 0, off = 0, wide = 0, sudden = 0, instants = 0, stretched = 0;
        for (int h = 0; h < 2; ++h) {
            plans[h].set(notes);
            for (const Fingered& f : plans[h].notes()) {
                if (f.end - f.start < 0.03)
                    continue;
                const auto aim = plans[h].at(f.start + 0.015);
                const HandShape s = shapeOf(aim, h == 1 ? Hand::right : Hand::left, std::nanf(""), 0.0);
                ++struck;
                const float dx = std::fabs(s.fingers[f.finger][3][0] - keyX(f.key));
                off += dx > 0.45f ? 1 : 0;
                wide += dx > 1.5f ? 1 : 0;
            }
            HandShape before {};
            const double end = std::min(notes.back().end, 90.0);
            for (double t = 0.0; t < end; t += 1.0 / 60.0) {
                const auto aim = plans[h].at(t);
                const HandShape s = shapeOf(aim, h == 1 ? Hand::right : Hand::left, std::nanf(""), t);
                if (s.colour[3] <= 0.0f)
                    continue;
                ++instants;
                for (std::size_t f = 0; f < 5; ++f)
                    stretched += aim.holds[f] > 0.9f && apart(s.fingers[f][3], aim.tips[f]) > 0.25f ? 1 : 0;
                if (before.colour[3] > 0.0f) // the knuckle's way in a picture: over 1.6 keys, 2.3 m a second
                    sudden += std::hypot(s.fingers[2][0][0] - before.fingers[2][0][0], s.fingers[2][0][1] - before.fingers[2][0][1], s.fingers[2][0][2] - before.fingers[2][0][2]) > 1.6f ? 1 : 0;
                before = s;
            }
        }
        std::printf("       %s: %zu notes, %.2f %% beside their key, %.2f %% far from it; %.3f %% of the pictures with a jump, %.2f %% of the fingers short\n", name.c_str(), struck,
                    100.0 * (double) off / (double) std::max<std::size_t>(1, struck), 100.0 * (double) wide / (double) std::max<std::size_t>(1, struck),
                    100.0 * (double) sudden / (double) std::max<std::size_t>(1, instants), 20.0 * (double) stretched / (double) std::max<std::size_t>(1, instants));
        check((double) off < 0.02 * (double) struck && (double) sudden < 0.01 * (double) instants, name + ": the fingers on their keys, the hands without jumps");
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
