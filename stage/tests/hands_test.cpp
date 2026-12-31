// SPDX-License-Identifier: AGPL-3.0-or-later

// The virtual hands, without a graphics card: which hand and which finger play each note, whether the fingers are on their
// keys when these go down, whether a hand moves as one, its joints as far as a pianist's go, and whether two of them keep
// out of each other. The pieces of the MIDI library given are played whole, known in advance, then as a player's.
#include "hand_skin.hpp"
#include "hands.hpp"
#include "session.hpp"

#include <pianoforge/midi_sequence.hpp>
#include <pianoforge/skin_tints.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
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

/// How keys are struck by a hand that is at any instant as `at` says: from how high a fingertip comes down on its key (mm, the key's
/// own way included), and how fast at the fastest (m/s); half of the strikes do more.
template <class At>
std::array<float, 2> strokesOf(const std::vector<Note>& notes, At&& at)
{
    std::vector<float> far, fast;
    for (const Note& n : notes) {
        const auto down = at(n.start + 0.06);
        std::size_t finger = 0; // the one that is on it
        for (std::size_t f = 1; f < 5; ++f)
            if (std::fabs(down.tips[f].x - keyX(n.key)) < std::fabs(down.tips[finger].x - keyX(n.key)))
                finger = f;
        float top = -1e9f, bottom = 1e9f, quickest = 0, last = 0;
        for (int i = -36; i <= 8; ++i) {
            const float y = at(n.start + i / 120.0).tips[finger].y;
            quickest = std::max(quickest, i > -36 ? (last - y) * 120.0f : 0.0f);
            (i <= 0 ? top : bottom) = i <= 0 ? std::max(top, y) : std::min(bottom, y);
            last = y;
        }
        far.push_back((top - bottom) * 23.5f);
        fast.push_back(quickest * 0.0235f);
    }
    for (auto* all : { &far, &fast })
        std::nth_element(all->begin(), all->begin() + (std::ptrdiff_t) all->size() / 2, all->end());
    return { far[far.size() / 2], fast[fast.size() / 2] };
}
/// Something to strike: a scale, up and down two octaves, `each` seconds a note.
std::vector<Note> scaleAt(double each)
{
    std::vector<Note> notes;
    for (int i = 0; i < 29; ++i) {
        const int step = i < 15 ? i : 28 - i;
        notes.push_back({ 1.0 + each * i, 1.0 + each * (i + 1), (std::uint8_t) (60 + 12 * (step / 7) + std::array { 0, 2, 4, 5, 7, 9, 11 }[(std::size_t) (step % 7)]), 80, Hand::right });
    }
    return notes;
}

/// The angle of a finger's bones at one of its two last joints, degrees (0: straight).
float bentAt(const HandShape& s, std::size_t f, std::size_t joint)
{
    const auto &a = s.fingers[f][joint - 1], &b = s.fingers[f][joint], &c = s.fingers[f][joint + 1];
    const float u[3] { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, v[3] { c[0] - b[0], c[1] - b[1], c[2] - b[2] };
    const float along = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
    return std::acos(std::clamp(along / (std::hypot(u[0], u[1], u[2]) * std::hypot(v[0], v[1], v[2])), -1.0f, 1.0f)) * 57.3f;
}
/// Between two round bones, from flesh to flesh (negative: one in the other).
float between(const HandShape::Point& a0, const HandShape::Point& a1, const HandShape::Point& b0, const HandShape::Point& b1)
{
    const auto from = [](const HandShape::Point& a, const HandShape::Point& b) { return Vec3 { b[0] - a[0], b[1] - a[1], b[2] - a[2] }; };
    const auto dot = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    const Vec3 u = from(a0, a1), v = from(b0, b1), w = from(b0, a0);
    const float a = std::max(1e-9f, dot(u, u)), b = dot(u, v), c = std::max(1e-9f, dot(v, v)), d = dot(u, w), e = dot(v, w);
    float i = std::clamp((b * e - c * d) / std::max(1e-9f, a * c - b * b), 0.0f, 1.0f), j = (b * i + e) / c;
    if (j < 0.0f || j > 1.0f) {
        j = std::clamp(j, 0.0f, 1.0f);
        i = std::clamp((b * j - d) / a, 0.0f, 1.0f);
    }
    return std::hypot(w.x + i * u.x - j * v.x, w.y + i * u.y - j * v.y, w.z + i * u.z - j * v.z) - (a0[3] + i * (a1[3] - a0[3])) - (b0[3] + j * (b1[3] - b0[3]));
}
/// What makes a hand look broken, by how much each is past what a pianist's does (0: it is not), from its joints alone and
/// seen from above, as whoever plays sees it. In degrees, but for the fingers in each other, and the thumb in one of them (keys).
enum Fault : std::size_t {
    kTurned,   // a finger that goes another way than its hand: an index past 26 toward the thumb, 14 the other way...
    kSplayed,  // two long fingers more open than they can
    kInOther,  // a finger over its neighbour, or in it
    kFolded,   // a long finger folded in two
    kThumb,    // a thumb broken at one of its joints
    kThrough,  // or that goes through a finger, instead of under it, by more than 2 mm
    kWrist,    // a hand that goes another way than its forearm, by more than 25
    kFaults
};
constexpr const char* kNames[kFaults] = { "a finger turned aside", "two too far apart", "one in the other", "one folded in two", "a broken thumb", "a thumb through a finger", "a wrist bent sideways" };
std::array<float, kFaults> faultsOf(const HandShape& s, float side)
{
    std::array<float, kFaults> by {};
    const HandShape::Point &wrist = s.palm[1], &middle = s.fingers[2][0];
    const float hx = middle[0] - wrist[0], hz = middle[2] - wrist[2], long_ = std::hypot(hx, hz);
    const auto across = [&](const HandShape::Point& p) { return side * (p[2] * hx - p[0] * hz) / long_; }; // toward the little finger
    const auto along = [&](const HandShape::Point& p) { return (p[0] * hx + p[2] * hz) / long_; };
    constexpr float least[5] = { -72, -26, -16, -13, -10 }, most[5] = { 40, 14, 16, 24, 45 }, apart[3] = { 28, 25, 36 };
    std::array<float, 5> turned;
    for (std::size_t f = 0; f < 5; ++f) {
        const auto& own = s.fingers[f];
        turned[f] = std::atan2(across(own[3]) - across(own[0]), std::max(0.4f, along(own[3]) - along(own[0]))) * 57.3f;
        by[kTurned] = std::max({ by[kTurned], least[f] - turned[f], turned[f] - most[f] });
        if (f > 0)
            by[kFolded] = std::max(by[kFolded], bentAt(s, f, 1) - 80.0f);
    }
    for (std::size_t f = 1; f < 4; ++f) {
        by[kSplayed] = std::max(by[kSplayed], turned[f + 1] - turned[f] - apart[f - 1]);
        for (std::size_t i = 1; i < 4; ++i) // each joint of the one, against the other finger as far from the wrist
            for (const bool second : { false, true }) {
                const auto& p = s.fingers[second ? f + 1 : f][i];
                const auto& other = s.fingers[second ? f : f + 1];
                for (std::size_t j = 0; j < 3; ++j) {
                    const float from = along(other[j]), to = along(other[j + 1]), here = along(p);
                    if ((here - from) * (here - to) > 0.0f || std::fabs(to - from) < 1e-3f)
                        continue;
                    const float there = across(other[j]) + (here - from) / (to - from) * (across(other[j + 1]) - across(other[j]));
                    by[kInOther] = std::max(by[kInOther], 0.36f - (second ? across(p) - there : there - across(p)));
                }
            }
    }
    by[kThumb] = std::max({ 0.0f, bentAt(s, 0, 1) - 42.0f, bentAt(s, 0, 2) - 34.0f });
    // (from the middle of its second bone: before it is the web that ties it to the hand)
    const auto &knuckle = s.fingers[0][1], &joint = s.fingers[0][2], &tip = s.fingers[0][3];
    const HandShape::Point half { 0.5f * (knuckle[0] + joint[0]), 0.5f * (knuckle[1] + joint[1]), 0.5f * (knuckle[2] + joint[2]), 0.5f * (knuckle[3] + joint[3]) };
    for (std::size_t f = 1; f < 5; ++f)
        for (std::size_t j = 0; j < 3; ++j)
            by[kThrough] = std::max(by[kThrough], -0.085f - std::min(between(half, joint, s.fingers[f][j], s.fingers[f][j + 1]), between(joint, tip, s.fingers[f][j], s.fingers[f][j + 1])));
    const float arm = std::atan2(side * (s.arm[0][0] + s.arm[1][0] - s.arm[2][0] - s.arm[3][0]), s.arm[2][2] + s.arm[3][2] - s.arm[0][2] - s.arm[1][2]);
    by[kWrist] = std::max(0.0f, std::fabs(std::atan2(side * hx, -hz) - arm) * 57.3f - 25.0f);
    return by;
}

/// Between two hands, from flesh to flesh, their arms with them.
float between(const HandShape& a, const HandShape& b)
{
    const auto bones = [](const HandShape& s) {
        std::vector<std::array<HandShape::Point, 2>> all;
        for (const auto& f : s.fingers)
            for (std::size_t k = 0; k < 3; ++k)
                all.push_back({ f[k], f[k + 1] });
        for (std::size_t k = 0; k < 4; ++k)
            all.push_back({ s.fingers[k + 1][0], s.palm[k] });
        all.push_back({ s.arm[0], s.arm[2] });
        all.push_back({ s.arm[1], s.arm[3] });
        return all;
    };
    if (std::fabs(a.fingers[2][0][0] - b.fingers[2][0][0]) > 9.0f)
        return 9.0f;
    float least = 9.0f;
    for (const auto& x : bones(a))
        for (const auto& y : bones(b))
            least = std::min(least, between(x[0], x[1], y[0], y[1]));
    return least;
}

/// How far one hand lies on the other, seen from above: its palm over the other's, or over its long fingers (keys; two thumbs
/// may pass by each other, and an arm goes over a hand where they are written crossed).
float stacked(HandShape a, HandShape b)
{
    if (a.colour[3] <= 0.0f || b.colour[3] <= 0.0f || std::fabs(a.fingers[2][0][0] - b.fingers[2][0][0]) > 9.0f)
        return 0.0f;
    for (HandShape* s : { &a, &b }) { // flat
        for (auto& f : s->fingers)
            for (auto& p : f)
                p[1] = 0.0f;
        for (auto& p : s->palm)
            p[1] = 0.0f;
    }
    float least = 9.0f;
    for (std::size_t k = 0; k < 4; ++k) {
        for (std::size_t m = 0; m < 4; ++m)
            least = std::min(least, between(a.fingers[k + 1][0], a.palm[k], b.fingers[m + 1][0], b.palm[m]));
        for (std::size_t f = 1; f < 5; ++f)
            for (std::size_t j = 0; j < 3; ++j)
                least = std::min({ least, between(a.fingers[k + 1][0], a.palm[k], b.fingers[f][j], b.fingers[f][j + 1]), between(b.fingers[k + 1][0], b.palm[k], a.fingers[f][j], a.fingers[f][j + 1]) });
    }
    return std::max(0.0f, -0.25f - least);
}

/// Whether a finger is on that key, down.
bool onKey(const HandPlan::Aim& aim, Hand hand, int key)
{
    const HandShape s = shapeOf(aim, hand, 0.0);
    for (std::size_t f = 0; f < 5; ++f)
        if (aim.holds[f] > 0.5f && std::fabs(s.fingers[f][3][0] - keyX(key)) < 0.55f)
            return true;
    return false;
}

/// How two hands play a piece, a picture each 60th of a second: percentages of the notes, of the pictures, of the fingers.
struct Movement {
    std::size_t struck = 0;
    double beside = 0;  // a finger more than half a key off when its key goes down
    double unready = 0; // the hand still more than two keys from where it will play, a tenth of a second before (when it had 0.3 s)
    double jolts = 0;   // a knuckle whose speed changes by more than 0.45 key a picture from one picture to the next (0.65 m/s in 17 ms)
    std::array<double, kFaults> faults {}; // a hand that looks broken
    double stacked = 0; // a hand on the other, seen from above
    double through = 0; // or in it, arms and thumbs too, by more than a third of a key
    double ms = 0;
    void look(const HandShape& s, float side)
    {
        const auto by = faultsOf(s, side);
        for (std::size_t k = 0; k < kFaults; ++k)
            faults[k] += by[k] > 0.0f ? 1 : 0;
    }
    void look(const HandShape& left, const HandShape& right)
    {
        stacked += ::stacked(left, right) > 0.0f ? 1 : 0;
        through += between(left, right) < -0.35f ? 1 : 0;
    }
    /// Sums made percentages: of the pictures of a hand, of those with both.
    void share(double instants, double both)
    {
        jolts *= 100.0 / std::max(1.0, instants);
        for (double& f : faults)
            f *= 100.0 / std::max(1.0, instants);
        for (double* v : { &stacked, &through })
            *v *= 100.0 / std::max(1.0, both);
    }
    std::string told() const
    {
        std::string all;
        char one[64];
        for (std::size_t k = 0; k < kFaults; ++k) {
            std::snprintf(one, sizeof one, "%s %.2f %%, ", kNames[k], faults[k]);
            all += one;
        }
        std::snprintf(one, sizeof one, "a hand on the other %.2f %%, in it %.2f %%", stacked, through);
        return all + one;
    }
    /// `leave`: percentages of the pictures that a thumb may look broken in, and a hand be in the other.
    bool whole(double thumb, double in) const
    {
        return faults[kTurned] < 0.2 && faults[kSplayed] < 0.2 && faults[kInOther] < 0.5 && faults[kFolded] < 0.8 && faults[kThumb] < thumb && faults[kThrough] < 0.02 && faults[kWrist] < 0.8 && stacked < 0.5 && through < in;
    }
};
/// A knuckle from one picture to the next.
struct Knuckle {
    std::array<float, 3> last {}, speed {};
    int seen = 0;
    /// By how much its speed changes, in keys a picture.
    float jolt(const HandShape& s)
    {
        const auto& k = s.fingers[2][0];
        const std::array<float, 3> now { k[0] - last[0], k[1] - last[1], k[2] - last[2] };
        const float by = seen >= 2 ? std::hypot(now[0] - speed[0], now[1] - speed[1], now[2] - speed[2]) : 0.0f;
        ++seen;
        speed = now;
        last = { k[0], k[1], k[2] };
        return by;
    }
};
Movement movementOf(const std::vector<Note>& notes)
{
    Movement m;
    HandPlan plans[2] { HandPlan(Hand::left), HandPlan(Hand::right) };
    const auto began = std::chrono::steady_clock::now();
    for (HandPlan& p : plans)
        p.set(notes);
    HandPlan::makeWay(plans[0], plans[1]);
    m.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    for (int h = 0; h < 2; ++h) {
        double before = -10;
        for (const Fingered& f : plans[h].notes()) {
            const HandPlan::Aim there = plans[h].at(f.start + 0.012), early = plans[h].at(f.start - 0.10);
            const HandShape s = shapeOf(there, h == 1 ? Hand::right : Hand::left, 0.0);
            ++m.struck;
            m.beside += std::fabs(s.fingers[f.finger][3][0] - keyX(f.key)) > 0.5f || std::fabs(s.fingers[f.finger][3][1] - there.tips[f.finger].y) > 0.35f ? 1 : 0;
            m.unready += f.start - before > 0.3 && std::fabs(there.pose.x - early.pose.x) > 2.0f ? 1 : 0;
            before = f.start;
        }
    }
    double instants = 0, both = 0;
    std::array<Knuckle, 2> knuckles;
    for (double t = 0.0, end = std::min(notes.back().end, 120.0); t < end; t += 1.0 / 60.0) {
        std::array<HandShape, 2> s;
        for (std::size_t h = 0; h < 2; ++h) {
            s[h] = shapeOf(plans[h].at(t), h == 1 ? Hand::right : Hand::left, t);
            if (s[h].colour[3] <= 0.0f) {
                knuckles[h] = {};
                continue;
            }
            ++instants;
            m.jolts += knuckles[h].jolt(s[h]) > 0.45f ? 1 : 0;
            m.look(s[h], h == 1 ? 1.0f : -1.0f);
        }
        if (s[0].colour[3] > 0.0f && s[1].colour[3] > 0.0f) {
            ++both;
            m.look(s[0], s[1]);
        }
    }
    for (double* v : { &m.beside, &m.unready })
        *v *= 100.0 / (double) std::max<std::size_t>(1, m.struck);
    m.share(instants, both);
    return m;
}

/// The same notes as they come, nothing known of the next ones: as someone would play them. `late`: how long after their
/// strike nine notes in ten have a finger over their key (seconds).
Movement livePlay(const std::vector<pf::StageNote>& notes, double seconds, double& late, float& worst)
{
    Movement m;
    std::vector<pf::FeedEvent> events;
    for (const auto& n : notes) {
        events.push_back({ (std::uint64_t) (n.start * 48000), 0x90, n.key, n.velocity });
        events.push_back({ (std::uint64_t) (n.end * 48000), 0x80, n.key, 0 });
    }
    std::stable_sort(events.begin(), events.end(), [](const auto& a, const auto& b) { return a.frame != b.frame ? a.frame < b.frame : a.status < b.status; });
    Session session;
    pf::StageLook look;
    look.motion = 1.0f;
    look.handAdaptive = 1.0f;
    session.setLook(look);
    std::vector<Layer> layers;
    View view;
    std::array<HandPlan::Aim, 2> aims;
    std::array<Knuckle, 2> knuckles;
    struct Strike { double at; int key; };
    std::vector<Strike> waiting;
    std::vector<double> after;
    std::size_t next = 0;
    double instants = 0, both = 0;
    worst = 0;
    for (double t = 0; t < std::min(notes.back().end, seconds); t += 1.0 / 60.0) {
        const std::size_t first = next;
        for (; next < events.size() && (double) events[next].frame <= t * 48000; ++next)
            if (events[next].status == 0x90)
                waiting.push_back({ (double) events[next].frame / 48000.0, events[next].data1 });
        session.add(events.data() + first, (int) (next - first));
        session.at(t * 48000, 1.0 / 60.0, layers, view);
        session.handsAt(t * 48000, 1.0 / 60.0, aims[0], aims[1]);
        const std::array<HandShape, 2> s { shapeOf(aims[0], Hand::left, t), shapeOf(aims[1], Hand::right, t) };
        for (std::size_t w = 0; w < waiting.size();) {
            bool there = false;
            for (std::size_t h = 0; h < 2; ++h)
                for (std::size_t f = 0; f < 5 && aims[h].presence > 0.0f; ++f)
                    there = there || std::fabs(s[h].fingers[f][3][0] - keyX(waiting[w].key)) < 0.45f;
            if (there || t - waiting[w].at > 0.5) {
                after.push_back(t - waiting[w].at);
                waiting.erase(waiting.begin() + (std::ptrdiff_t) w);
            } else
                ++w;
        }
        for (std::size_t h = 0; h < 2; ++h) {
            if (aims[h].presence < 0.5f) {
                knuckles[h] = {};
                continue;
            }
            ++instants;
            const float jolt = knuckles[h].jolt(s[h]);
            m.jolts += jolt > 0.45f ? 1 : 0;
            worst = std::max(worst, jolt);
            m.look(s[h], h == 1 ? 1.0f : -1.0f);
        }
        if (aims[0].presence > 0.5f && aims[1].presence > 0.5f) {
            ++both;
            m.look(s[0], s[1]);
        }
    }
    std::sort(after.begin(), after.end());
    late = after.empty() ? 0.0 : after[after.size() * 9 / 10];
    m.share(instants, both);
    return m;
}

} // namespace

int main(int argc, char** argv)
{
    // What every pianist learns first.
    const std::vector<int> up { 60, 62, 64, 65, 67, 69, 71, 72 }, down { 72, 71, 69, 67, 65, 64, 62, 60 };
    const std::string rightUp = fingersOf(up, Hand::right), rightDown = fingersOf(down, Hand::right), leftUp = fingersOf(up, Hand::left);
    check(rightUp == "12312345", "C major up, the right hand: " + rightUp);
    check(rightDown == "54321321", "and down: " + rightDown);
    check(leftUp == "54321321", "up, the left hand: " + leftUp);
    const std::string five = fingersOf({ 60, 62, 64, 65, 67, 65, 64, 62, 60 }, Hand::right);
    check(five == "123454321", "five notes under five fingers: " + five);
    const std::string trill = fingersOf({ 64, 65, 64, 65, 64, 65 }, Hand::right, 0.09);
    check(trill[0] != trill[1] && trill.substr(0, 2) == trill.substr(2, 2), "a trill with two fingers: " + trill);
    const std::string arpeggio = fingersOf({ 60, 64, 67, 72, 76, 79, 84 }, Hand::right), arpeggioDown = fingersOf({ 84, 79, 76, 72, 67, 64, 60 }, Hand::right);
    check(arpeggio == "1231235" && arpeggioDown == "5321321", "an arpeggio, the thumb passing under and the third finger over: " + arpeggio + ", " + arpeggioDown);
    const std::string calm = fingersOf(std::vector<int>(8, 72), Hand::right, 0.3), fast = fingersOf(std::vector<int>(8, 72), Hand::right, 0.09);
    check(calm == std::string(8, calm[0]), "a repeated note, one finger while it has time: " + calm);
    check(std::adjacent_find(fast.begin(), fast.end()) == fast.end(), "too fast for one, the fingers in turn: " + fast);
    { // the chords, struck together: the fingers that the methods give them (some have two), known in advance or not
        struct Chord { std::vector<int> keys; const char *left, *right; };
        const Chord chords[] = {
            { { 48, 52, 55 }, "531", "135" }, { { 52, 55, 60 }, "531", "125" }, { { 55, 60, 64 }, "521", "135" }, { { 48, 52, 55, 60 }, "5421", "1235" },
            { { 52, 55, 60, 64 }, "5421", "1245" }, { { 55, 60, 64, 67 }, "5321", "1245 1235" }, { { 48, 51, 55, 60 }, "5421", "1235" }, { { 50, 54, 57, 62 }, "5321 5421", "1235" },
            { { 56, 60, 63, 68 }, "5421 5321", "1235 1245" }, { { 48, 55, 60 }, "521", "135" }, { { 48, 53, 60 }, "531", "125" }, { { 60, 66, 70, 72 }, "5321", "1345 1245" },
            { { 48, 60 }, "51", "15" }, { { 48, 52, 55, 59, 62 }, "54321", "12345" } };
        std::string others;
        for (const Chord& c : chords)
            for (Hand hand : { Hand::left, Hand::right })
                for (const bool live : { false, true }) {
                    std::vector<Note> notes;
                    for (int key : c.keys)
                        notes.push_back({ 1.0, live ? 0.5 : 2.0, (std::uint8_t) key, 80, hand });
                    HandPlan plan(hand, live ? LiveHand::kBeam : 8);
                    if (live)
                        plan.add(notes.data(), (int) notes.size());
                    else
                        plan.set(notes);
                    std::string fingers(c.keys.size(), '?');
                    for (const Fingered& f : plan.notes())
                        fingers[(std::size_t) (std::find(c.keys.begin(), c.keys.end(), (int) f.key) - c.keys.begin())] = (char) ('1' + f.finger);
                    const std::string taught = hand == Hand::left ? c.left : c.right;
                    others += taught.find(fingers) == std::string::npos ? " " + std::to_string(c.keys[0]) + ":" + fingers : "";
                }
        check(others.empty(), "chords under the fingers that the methods give them" + others);
        // The left hand's wave in Chopin's study in C minor, op. 10 no. 12: it turns on the thumb, and no two long fingers
        // open by a fourth.
        const std::string wave = fingersOf({ 36, 43, 48, 50, 51, 50, 48, 43, 36, 43, 48, 50, 51, 50, 48, 43 }, Hand::left, 0.10);
        check(wave.substr(0, 8) == "52132312", "a wide arpeggio of the left hand turns on its thumb: " + wave);
    }
    { // every major scale, two octaves up and down, each hand
        int wrong = 0;
        std::string which;
        for (int tonic = 0; tonic < 12; ++tonic)
            for (Hand hand : { Hand::right, Hand::left }) {
                std::vector<int> keys;
                for (int i = 0; i < 15; ++i)
                    keys.push_back((hand == Hand::right ? 55 : 36) + tonic + 12 * (i / 7) + std::array { 0, 2, 4, 5, 7, 9, 11 }[(std::size_t) (i % 7)]);
                for (int i = 13; i >= 0; --i)
                    keys.push_back(keys[(std::size_t) i]);
                const std::string f = fingersOf(keys, hand, 0.15);
                int bad = 0;
                for (std::size_t i = 0; i < f.size(); ++i) {
                    bad += f[i] == '1' && isBlack(keys[i]) && i != 14 ? 1 : 0; // (where it turns back, it may end on one)
                    if (i == 0)
                        continue;
                    const bool out = (keys[i] > keys[i - 1]) == (hand == Hand::right); // toward the little finger
                    bad += f[i] == f[i - 1] || ((f[i] > f[i - 1]) != out && f[i] != '1' && f[i - 1] != '1') ? 1 : 0;
                }
                wrong += bad;
                which += bad > 0 ? " " + std::to_string(tonic) + f : "";
            }
        check(wrong == 0, "the major scales: no thumb on a black key, no finger over another but the thumb's" + which);
    }
    // The thumb passes under the hand, which goes on at an even pace; it never looks broken, nor any joint in these.
    {
        std::vector<Note> notes;
        for (std::size_t i = 0; i < 15; ++i)
            notes.push_back({ 1.0 + 0.16 * (double) i, 1.16 + 0.16 * (double) i, (std::uint8_t) (60 + 12 * (int) (i / 7) + std::array { 0, 2, 4, 5, 7, 9, 11 }[i % 7]), 80, Hand::right });
        HandPlan plan;
        plan.set(notes);
        bool under = true;
        int passes = 0;
        for (std::size_t i = 1; i < plan.notes().size(); ++i) {
            const Fingered& n = plan.notes()[i];
            if (n.finger != 0)
                continue;
            ++passes;
            const HandShape shape = shapeOf(plan.at(n.start - 0.02), Hand::right, 0.0);
            const float index = shape.fingers[1][3][0], thumb = shape.fingers[0][3][0];
            under = under && thumb > index - 0.2f && shape.fingers[0][3][1] < shape.fingers[1][0][1];
        }
        check(passes >= 3 && under, "a scale: the thumb under the hand before its key");
        float back = 0, quickest = 0, last = plan.at(1.0).pose.x;
        for (double t = 1.0 + 1.0 / 60.0; t < 3.24; t += 1.0 / 60.0) {
            const float x = plan.at(t).pose.x;
            back += std::max(0.0f, last - x);
            quickest = std::max(quickest, (x - last) * 60.0f);
            last = x;
        }
        check(back < 0.25f && quickest < 16.0f, "its hand gliding along (at most " + std::to_string(quickest) + " keys a second, " + std::to_string(back) + " of a key back in all)");
    }
    // The thumb goes under the others, never through one, at whatever speed the piece is played (how high it may go then is reckoned
    // for the speed it is written at): a scale up and down, and a left hand's wide figure, its index over the thumb.
    {
        std::vector<Note> notes = scaleAt(0.12);
        const double until = notes.back().end;
        constexpr std::array figure { 40, 47, 52, 56, 52, 47 };
        for (std::size_t i = 0; 1.0 + 0.143 * (double) i < until; ++i)
            notes.push_back({ 1.0 + 0.143 * (double) i, 1.143 + 0.143 * (double) i, (std::uint8_t) figure[i % 6], 80, Hand::left });
        std::sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
        std::string deepest;
        bool under = true;
        for (Hand which : { Hand::left, Hand::right }) {
            const float side = which == Hand::right ? 1.0f : -1.0f;
            HandPlan plan(which);
            plan.set(notes);
            LiveHand live(which);
            std::array<float, 4> in {}; // at half the speed, as written, at twice the speed, and live
            for (double t = 0.0; t < until; t += 1.0 / 60.0) {
                constexpr std::array rates { 0.5, 1.0, 2.0 };
                for (std::size_t k = 0; k < rates.size(); ++k)
                    in[k] = std::max(in[k], faultsOf(shapeOf(plan.at(t, rates[k]), which, t), side)[kThrough]);
                std::vector<Note> now;
                for (Note n : notes)
                    if (n.start <= t) {
                        n.end = n.end > t ? n.start - 1.0 : n.end;
                        now.push_back(n);
                    }
                live.follow(now);
                in[3] = std::max(in[3], faultsOf(shapeOf(live.at(t, 1.0 / 60.0), which, t), side)[kThrough]);
            }
            for (float v : in) {
                under = under && v <= 0.0f;
                deepest += " " + std::to_string((int) std::lround(23.5f * v));
            }
        }
        check(under, "the thumb passes under the others, never through one (mm, slower, as written, faster, live):" + deepest);
    }
    // Struck, not laid down: a finger comes from as high as a pianist's (26 mm the thumb, 22 the ring finger, the more the faster:
    // Dalla Bella and Palmer, 2011) and a little higher, being seen from further away, and falls on its key.
    {
        const auto notes = scaleAt(0.18);
        HandPlan plan;
        plan.set(notes);
        const auto [far, fast] = strokesOf(notes, [&plan](double t) { return plan.at(t); });
        check(far > 27.0f && far < 40.0f && fast > 0.55f, "each finger comes down on its key from " + std::to_string((int) std::lround(far)) + " mm, at " + std::to_string(fast) + " m/s");
    }
    // How hard a key is struck shows, known in advance or played live: soft, a finger hardly leaves the keys and presses them; loud,
    // it falls on them from high up, and in chords the whole hand does.
    {
        std::string told;
        bool shows = true;
        for (const bool chords : { false, true })
            for (const bool live : { false, true }) {
                std::array<std::array<float, 2>, 2> s {};
                std::array<float, 2> high {}; // the hand, at the highest
                for (std::size_t k = 0; k < 2; ++k) {
                    auto notes = scaleAt(0.22);
                    if (chords) {
                        notes.clear();
                        for (int i = 0; i < 8; ++i)
                            for (int key : { 60, 64, 67, 72 })
                                notes.push_back({ 1.0 + 0.5 * i, 1.3 + 0.5 * i, (std::uint8_t) key, 80, Hand::right });
                    }
                    for (Note& n : notes)
                        n.velocity = k == 0 ? 28 : 120;
                    HandPlan plan;
                    LiveHand hand(Hand::right);
                    std::vector<HandPlan::Aim> all;
                    if (!live)
                        plan.set(notes);
                    for (int i = 0; i / 120.0 < notes.back().end + 0.5; ++i) {
                        const double t = i / 120.0;
                        if (live) {
                            std::vector<Note> now;
                            for (Note n : notes)
                                if (n.start <= t) {
                                    n.end = n.end > t ? n.start - 1.0 : n.end;
                                    now.push_back(n);
                                }
                            hand.follow(now);
                        }
                        all.push_back(live ? hand.at(t, 1.0 / 120.0) : plan.at(t));
                        high[k] = std::max(high[k], t > notes.front().start + 0.4 ? all.back().pose.y * 23.5f : 0.0f);
                    }
                    s[k] = strokesOf(notes, [&all](double t) { return all[std::min(all.size() - 1, (std::size_t) std::lround(120.0 * t))]; });
                }
                shows = shows && s[1][0] > (live ? 1.6f : 1.9f) * s[0][0] && s[1][1] > (live ? 1.7f : 3.0f) * s[0][1] && (!chords || high[1] > high[0] + (live ? 6.0f : 15.0f));
                char line[160];
                std::snprintf(line, sizeof line, "%s%s: %.0f mm at %.2f m/s, %.0f at %.2f (the hand %.0f and %.0f mm high)", chords ? "; chords" : " a scale", live ? " live" : "", (double) s[0][0], (double) s[0][1], (double) s[1][0], (double) s[1][1], (double) high[0], (double) high[1]);
                told += (told.empty() || chords || !live ? "" : ";") + std::string(line);
            }
        check(shows, "pp and ff, a finger comes down from," + told);
    }
    // The same key again and again: the finger leaves it each time, the hand with it, and each stroke is a little its own.
    {
        std::vector<Note> notes;
        for (int i = 0; i < 12; ++i)
            notes.push_back({ 1.0 + 0.25 * i, 1.14 + 0.25 * i, 67, 85, Hand::right });
        HandPlan plan;
        plan.set(notes);
        float least = 1e9f, low = 1e9f, high = -1e9f;
        for (std::size_t i = 0; i + 1 < plan.notes().size(); ++i) {
            const auto finger = (std::size_t) plan.notes()[i].finger;
            const double at = plan.notes()[i].start;
            float top = -1e9f;
            for (double t = at + 0.02; t < at + 0.24; t += 0.01) {
                top = std::max(top, plan.at(t).tips[finger].y);
                low = std::min(low, plan.at(t).pose.y);
                high = std::max(high, plan.at(t).pose.y);
            }
            least = std::min(least, top - plan.at(at + 0.02).tips[finger].y);
        }
        check(least > 0.45f, "a repeated note: its finger rises between two strokes (" + std::to_string(least) + " of a key)");
        check(high - low > 0.08f && high - low < 1.2f, "and the hand with it (" + std::to_string(high - low) + ")");
    }
    // A leap: over the keys, there in time, and down without going past.
    {
        std::vector<Note> notes;
        for (int i = 0; i < 8; ++i)
            notes.push_back({ 1.0 + 0.5 * i, 1.25 + 0.5 * i, (std::uint8_t) (i % 2 == 0 ? 48 : 72), 85, Hand::left });
        HandPlan plan(Hand::left);
        plan.set(notes);
        float flight = 1e9f, off = 0;
        for (std::size_t i = 1; i < notes.size(); ++i) {
            float top = 0;
            for (double t = notes[i - 1].start + 0.1; t < notes[i].start; t += 0.01)
                top = std::max(top, plan.at(t).pose.y);
            flight = std::min(flight, top - plan.at(notes[i].start + 0.03).pose.y);
            const auto finger = (std::size_t) plan.notes()[i].finger;
            const HandShape early = shapeOf(plan.at(notes[i].start - 0.05), Hand::left, 0.0);
            off = std::max(off, std::fabs(early.fingers[finger][3][0] - keyX(notes[i].key)));
        }
        float peak = 1e9f, wait = 1e9f;
        for (std::size_t i = 1; i < notes.size(); ++i) { // from a key to the next, how much faster than evenly, and how long before it is due
            const float from = plan.at(notes[i - 1].start).pose.x, to = plan.at(notes[i].start).pose.x;
            float quickest = 0, last = from;
            double there = notes[i].start;
            for (double t = notes[i - 1].start + 0.01; t < notes[i].start; t += 0.01) {
                const float x = plan.at(t).pose.x;
                quickest = std::max(quickest, std::fabs(x - last));
                last = x;
                if (std::fabs(x - to) > 0.1f * std::fabs(from - to))
                    there = t;
            }
            peak = std::min(peak, quickest * 50.0f / std::fabs(from - to));
            wait = std::min(wait, (float) (notes[i].start - there));
        }
        check(peak > 2.0f && wait > 0.10f, "a leap is thrown, not drawn (" + std::to_string(peak) + " times an even pace, there " + std::to_string((int) std::lround(1000.0f * wait)) + " ms before)");
        check(flight > 0.35f, "a leap goes over the keys (" + std::to_string(flight) + " of a key high)");
        check(off < 1.0f, "and is over its key before it falls (" + std::to_string(off) + " off, 50 ms before)");
    }
    // A waltz, the left hand's: its bass under the little finger, then a chord two octaves above. The whole hand goes, turned as
    // its forearm is: no finger stretches out for what the hand has not reached.
    {
        std::vector<Note> notes;
        for (int bar = 0; bar < 8; ++bar) {
            const double at = 1.0 + 1.05 * bar;
            notes.push_back({ at, at + 0.25, (std::uint8_t) (bar % 2 == 0 ? 36 : 31), 90, Hand::left });
            for (int beat = 1; beat < 3; ++beat)
                for (int key : { 55, 60, 64 })
                    notes.push_back({ at + 0.35 * beat, at + 0.35 * beat + 0.2, (std::uint8_t) key, 60, Hand::left });
        }
        HandPlan plan(Hand::left);
        plan.set(notes);
        bool little = true;
        float off = 0.0f, turned = 0.0f, bent = 0.0f;
        for (const Fingered& n : plan.notes()) {
            if (n.key > 40)
                continue;
            little = little && n.finger == 4;
            const HandShape shape = shapeOf(plan.at(n.start + 0.012), Hand::left, 0.0);
            off = std::max(off, std::fabs(shape.fingers[n.finger][3][0] - keyX(n.key)));
            const auto by = faultsOf(shape, -1.0f);
            turned = std::max(turned, by[kTurned]);
            bent = std::max(bent, by[kWrist]);
        }
        check(little && off < 0.4f, "a waltz: the bass under the little finger (" + std::to_string(off) + " of a key off)");
        check(turned <= 0.0f && bent <= 0.0f, "and the whole hand there, turned as its forearm is");
    }
    // More than a hand holds, or sooner than an arm can be there: the chord is broken, the lowest first, or waits for the hand a
    // little, and each finger is on its key when its turn comes. Whenever that is: the gesture is reckoned sixty times a second,
    // and what falls between two of its moments, or on one, is not to be another gesture.
    {
        struct Played { float off = 0; double late = 0, first = 1e9, last = 0; int lowest = 127, begins = 0; }; // off: from its key, keys
        const auto play = [](const std::vector<Note>& notes, Hand hand) {
            HandPlan plan(hand);
            plan.set(notes);
            Played p;
            for (const Fingered& f : plan.notes()) {
                if (f.start < 5.0)
                    continue; // (what it played before)
                p.off = std::max(p.off, std::fabs(shapeOf(plan.at(f.start + 0.012), hand, 0.0).fingers[f.finger][3][0] - keyX(f.key)));
                p.begins = f.start < p.first ? f.key : p.begins;
                p.lowest = std::min(p.lowest, (int) f.key);
                p.first = std::min(p.first, f.start);
                p.last = std::max(p.last, f.start);
                for (const Note& n : notes)
                    p.late = n.key == f.key && n.start > 5.0 ? std::max(p.late, f.start - n.start) : p.late;
            }
            return p;
        };
        struct Wide { std::vector<int> keys; Hand hand; bool broken; };
        const Wide wide[] = { { { 36, 52, 60 }, Hand::left, true }, { { 34, 53, 58 }, Hand::left, true }, { { 60, 72, 84 }, Hand::right, true }, { { 48, 55, 60, 64 }, Hand::left, true },
            { { 48, 62 }, Hand::left, false }, { { 60, 74 }, Hand::right, false }, { { 72, 76, 79, 83, 86 }, Hand::right, false } };
        float off = 0;
        bool asIs = true;
        for (const Wide& w : wide)
            for (int phase = 0; phase < 12; ++phase) {
                const double at = 6.0 + phase / 720.0;
                std::vector<Note> notes { { 0.0, 0.4, (std::uint8_t) (w.keys[0] + 5), 80, w.hand } };
                for (int k : w.keys)
                    notes.push_back({ at, at + 1.5, (std::uint8_t) k, 80, w.hand });
                const Played p = play(notes, w.hand);
                off = std::max(off, p.off);
                asIs = asIs && (w.broken ? p.last - p.first > 0.03 && p.begins == p.lowest : p.last - p.first < 0.001);
            }
        check(off < 0.5f && asIs, "chords wider than a hand broken, a ninth at once, whenever they come (" + std::to_string(off) + " key off)");
        off = 0;
        double late = 0;
        for (const int leap : { 48, 53, 60, 65 }) // (from an octave to nearly two and a half)
            for (const double after : { 0.05, 0.08, 0.12, 0.17, 0.23 })
                for (int phase = 0; phase < 6; ++phase) {
                    const double at = 6.0 + phase / 360.0;
                    const Played p = play({ { 0.0, 0.4, 48, 80, Hand::left }, { at, at + 1.0, 36, 80, Hand::left }, { at + after, at + 1.5, (std::uint8_t) leap, 80, Hand::left },
                                              { at + after, at + 1.5, (std::uint8_t) (leap + 9), 80, Hand::left } }, Hand::left);
                    off = std::max(off, p.off);
                    late = std::max(late, p.late);
                }
        check(off < 0.5f && late < 0.125, "a leap as rushed as it may be, its keys struck, late if they must (" + std::to_string(off) + " key off, " + std::to_string((int) (1000.0 * late)) + " ms late)");
    }
    // What is written long is held long: octaves and chords one after the other, their outer keys black or white, each finger on
    // its key nearly to the end.
    {
        const std::vector<std::vector<int>> chords { { 60, 72 }, { 58, 65, 70 }, { 56, 60, 63, 68 }, { 62, 66, 69, 74 }, { 58, 65, 70 }, { 61, 73 }, { 59, 62, 67, 71 } };
        double least = 1.0;
        int where = 0;
        for (Hand hand : { Hand::left, Hand::right }) {
            std::vector<Note> notes;
            for (std::size_t i = 0; i < chords.size(); ++i)
                for (int k : chords[i])
                    notes.push_back({ 1.0 + 1.2 * (double) i, 2.1 + 1.2 * (double) i, (std::uint8_t) k, 80, hand });
            HandPlan plan(hand);
            plan.set(notes);
            for (const Note& n : notes) {
                int on = 0, all = 0;
                for (double t = n.start + 0.05; t < n.end; t += 0.01, ++all)
                    on += onKey(plan.at(t), hand, n.key) ? 1 : 0;
                if (const double held = (double) on / all; held < least) {
                    least = held;
                    where = n.key;
                }
            }
        }
        check(least > 0.80, "octaves and chords are held as long as they are written (" + std::to_string((int) std::lround(100.0 * least)) + " % of the time at least, key " + std::to_string(where) + ")");
    }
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
        const HandShape shape = shapeOf(aim, Hand::right, 0.0);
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
            same = same && std::fabs((p.pose.x - keyX(62)) + (q.pose.x - keyX(62))) < 0.4f && std::fabs(p.pose.z - q.pose.z) < 0.35f;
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
        if (whole) { // the hand a quarter as fine: each edge between two faces, and its faces the side the points show
            const std::vector<std::uint16_t> lighter = scan.lighter();
            std::vector<std::uint32_t> edges;
            bool out = lighter.size() * 4 == scan.indexCount;
            for (std::size_t i = 0; i + 2 < lighter.size(); i += 3) {
                std::array<Vec3, 3> p {};
                Vec3 n {};
                for (std::size_t k = 0; k < 3; ++k) {
                    const auto& s = scan.points[lighter[i + k]];
                    p[k] = { (float) s.place[0], (float) s.place[1], (float) s.place[2] };
                    n = { n.x + (float) s.normal[0], n.y + (float) s.normal[1], n.z + (float) s.normal[2] };
                    edges.push_back((std::uint32_t) lighter[i + k] << 16 | lighter[i + (k + 1) % 3]);
                }
                const Vec3 a { p[1].x - p[0].x, p[1].y - p[0].y, p[1].z - p[0].z }, b { p[2].x - p[0].x, p[2].y - p[0].y, p[2].z - p[0].z };
                out = out && (a.y * b.z - a.z * b.y) * n.x + (a.z * b.x - a.x * b.z) * n.y + (a.x * b.y - a.y * b.x) * n.z > 0.0f;
            }
            std::sort(edges.begin(), edges.end());
            std::size_t alone = 0;
            for (const std::uint32_t e : edges)
                alone += !std::binary_search(edges.begin(), edges.end(), e << 16 | e >> 16);
            const bool once = std::adjacent_find(edges.begin(), edges.end()) == edges.end();
            std::printf("       lighter: %zu triangles for %u, %zu open edges\n", lighter.size() / 3, scan.indexCount / 3, alone);
            check(out && once && alone < 64, "a hand a quarter as fine is found in it, whole and the right side out");
        }
        for (Hand which : { Hand::right, Hand::left }) {
            if (!whole)
                break;
            std::vector<Note> notes;
            for (int k : { 60, 64, 67, 72 })
                notes.push_back({ 1.0, 2.0, (std::uint8_t) k, 90, which });
            HandPlan plan(which);
            plan.set(notes);
            const HandShape shape = shapeOf(plan.at(1.3), which, 0.0);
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
        // The thumb passing under the hand, the skin between it and the index gives way: nowhere does it fold sharply for long (seven
        // keys of creases, when that skin went with the one or the other: a hand that looks cut there), nor turn inside out.
        if (whole) {
            const auto at = [&scan](std::uint32_t i) { const auto& p = scan.points[i].place; return Vec3 { (float) p[0] / 2048.0f, (float) p[1] / 2048.0f, (float) p[2] / 2048.0f }; };
            const auto less = [](Vec3 a, Vec3 b) { return Vec3 { a.x - b.x, a.y - b.y, a.z - b.z }; };
            const auto dot = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
            const Vec3 root = scan.skeleton[0], thumb = scan.skeleton[1], index = scan.skeleton[4];
            std::vector<std::array<std::uint32_t, 3>> web; // its triangles, and the edges that two of them share
            std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::size_t>> edges;
            for (std::uint32_t i = 0; i < scan.indexCount; i += 3) {
                const std::array<std::uint32_t, 3> t { scan.indices[i], scan.indices[i + 1], scan.indices[i + 2] };
                const float x = (at(t[0]).x + at(t[1]).x + at(t[2]).x) / 3.0f, z = (at(t[0]).z + at(t[1]).z + at(t[2]).z) / 3.0f;
                if (x > index.x + 0.4f || x < thumb.x - 0.8f || z < index.z - 0.2f || z > root.z + 0.8f)
                    continue;
                for (std::size_t k = 0; k < 3; ++k)
                    edges[std::minmax(t[k], t[(k + 1) % 3])].push_back(web.size());
                web.push_back(t);
            }
            std::vector<Note> notes;
            for (int i = 0; i < 13; ++i)
                notes.push_back({ 1.0 + 0.2 * i, 1.2 + 0.2 * i, (std::uint8_t) std::array { 60, 64, 67, 72, 76, 79, 84, 79, 76, 72, 67, 64, 60 }[(std::size_t) i], 80, Hand::right });
            HandPlan plan;
            plan.set(notes);
            float longest = 0, mean = 0;
            int pictures = 0;
            for (double t = 1.0; t < 3.5; t += 0.04, ++pictures) {
                const HandBones bones = bonesOf(shapeOf(plan.at(t), Hand::right, 0.0), scan);
                std::vector<Vec3> placed(scan.pointCount), face(web.size());
                for (std::uint32_t i = 0; i < scan.pointCount; ++i)
                    for (std::size_t k = 0; k < 4; ++k) {
                        const Vec3 p = moved(bones[scan.points[i].bones[k]], at(i));
                        const float w = (float) scan.points[i].weights[k] / 255.0f;
                        placed[i] = { placed[i].x + w * p.x, placed[i].y + w * p.y, placed[i].z + w * p.z };
                    }
                for (std::size_t i = 0; i < web.size(); ++i) {
                    const Vec3 a = less(placed[web[i][1]], placed[web[i][0]]), b = less(placed[web[i][2]], placed[web[i][0]]);
                    const Vec3 n { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
                    const float size = std::max(1e-9f, std::sqrt(dot(n, n)));
                    face[i] = { n.x / size, n.y / size, n.z / size };
                }
                float folded = 0;
                for (const auto& [ends, sides] : edges)
                    if (sides.size() == 2 && dot(face[sides[0]], face[sides[1]]) < 0.5f) // by more than 60 degrees
                        folded += std::sqrt(dot(less(placed[ends.first], placed[ends.second]), less(placed[ends.first], placed[ends.second])));
                longest = std::max(longest, folded);
                mean += folded;
            }
            mean /= (float) pictures;
            check(web.size() > 1000 && longest < 3.0f && mean < 0.5f, "an arpeggio: the skin between the thumb and the index is not cut (" + std::to_string(mean) + " keys of sharp folds, " + std::to_string(longest) + " at most)");
        }
    }
    // Its colours: each of those with a name darker than the one before; and what a skin leans to does not change how light it is.
    {
        const auto light = [](float depth, float undertone) { const auto c = pf::skinColour(depth, undertone); return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; };
        bool darker = true, found = pf::skinTintOf(28.0f, 0.0f) == nullptr;
        float before = 1.0f, change = 0.0f;
        for (const pf::SkinTint& t : pf::kSkinTints) {
            found = found && pf::skinTintOf(t.depth, t.undertone) == &t;
            darker = darker && light(t.depth, t.undertone) < before;
            before = light(t.depth, t.undertone);
            for (float u = -100.0f; u <= 100.0f; u += 20.0f)
                change = std::max(change, std::fabs(light(t.depth, u) / light(t.depth, 0.0f) - 1.0f));
        }
        check(darker && found, "the skins' names, from the fairest to the darkest");
        check(change < 0.05f, "rose or golden, a skin is as light (within " + std::to_string((int) std::ceil(100.0f * change)) + " %)");
    }
    // Which hand plays what. A staff is a hand's, but where it would go over the other for nothing; two parts that no two hands
    // would play are not.
    {
        using Notes = std::vector<pf::StageNote>;
        const std::uint8_t l = pf::StageNote::leftHand, r = pf::StageNote::rightHand;
        const auto shared = [](const Notes& from) {
            pf::StageLook look;
            look.handAdaptive = 1.0f;
            return withHands(from, look);
        };
        const auto kept = [&](const Notes& from) {
            const auto to = shared(from);
            std::size_t same = 0;
            for (std::size_t i = 0; i < to.size(); ++i)
                same += (to[i].hand == Hand::left) == (from[i].hand == pf::StageNote::leftHand) ? 1 : 0;
            return same == to.size();
        };
        Notes alone, melody;
        for (int i = 0; i < 24; ++i)
            alone.push_back({ 0.5 * i, 0.5 * i + 0.3, (std::uint8_t) (i % 2 == 0 ? 60 : 84), 80, r, {} });
        check(kept(alone), "a piece for the right hand alone leaves the left one out of it, leaps and all");
        // The left hand's written now below the right one's figure, now above it. As near as this, the right one takes what is
        // above and leaves its lowest note to the left one: no hand has to go over the other. Two octaves past it, one does.
        const auto figure = [&](int top) {
            Notes notes;
            for (int i = 0; i < 64; ++i) {
                notes.push_back({ 0.2 * i, 0.2 * i + 0.18, (std::uint8_t) std::array { 60, 67, 64, 67 }[(std::size_t) (i % 4)], 60, r, {} });
                if (i % 4 == 0)
                    notes.push_back({ 0.2 * i, 0.2 * i + 0.4, (std::uint8_t) (i % 8 == 0 ? 43 : top), 90, l, {} });
            }
            return notes;
        };
        int crossings = 0;
        const auto near = shared(figure(79));
        for (const Note& a : near)
            for (const Note& b : near)
                crossings += a.hand == Hand::left && b.hand == Hand::right && a.key > b.key && std::fabs(a.start - b.start) < 0.3 ? 1 : 0;
        check(crossings == 0, "written crossed, but side by side is as easy: so they play (" + std::to_string(crossings) + " crossings left)");
        check(kept(figure(91)), "the left hand goes over the right one for what is far past it, as it is written");
        for (int i = 0; i < 32; ++i) { // the tune in one part; the bass and full chords in the other
            melody.push_back({ 0.5 * i, 0.5 * i + 0.45, (std::uint8_t) std::array { 76, 74, 72, 74 }[(std::size_t) (i % 4)], 90, r, {} });
            for (int k : { 36, 60, 64, 67 })
                melody.push_back({ 0.5 * i, 0.5 * i + 0.45, (std::uint8_t) k, 60, l, {} });
        }
        std::stable_sort(melody.begin(), melody.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
        const auto hands = shared(melody);
        bool playable = true;
        for (const Note& n : hands)
            playable = playable && (n.hand == Hand::left) == (n.key < 50);
        check(playable, "a tune in one part, bass and chords in the other: shared as two hands can");
    }
    // Two hands in the same place: whoever has nothing to play leaves it; if both play, one is over the other.
    {
        std::vector<Note> away, cross;
        for (int i = 0; i < 5; ++i) {
            away.push_back({ 0.2 * i, 0.2 * i + 0.2, (std::uint8_t) (57 + i), 80, Hand::left });
            away.push_back({ 0.2 * i, 0.2 * i + 0.2, (std::uint8_t) (76 + i), 80, Hand::right });
        }
        for (int i = 0; i < 12; ++i)
            away.push_back({ 2.0 + 0.2 * i, 2.2 + 0.2 * i, (std::uint8_t) (57 + i % 5), 80, Hand::right });
        away.push_back({ 6.0, 6.5, 48, 80, Hand::left });
        for (int i = 0; i < 32; ++i) {
            cross.push_back({ 0.2 * i, 0.2 * i + 0.18, (std::uint8_t) std::array { 60, 67, 64, 67 }[(std::size_t) (i % 4)], 60, Hand::right });
            if (i % 8 == 0 || i % 8 == 4)
                cross.push_back({ 0.2 * i, 0.2 * i + 0.4, (std::uint8_t) (i % 8 == 0 ? 43 : 79), 90, Hand::left });
        }
        const auto nearest = [](const std::vector<Note>& notes, double from, double to) {
            HandPlan a(Hand::left), b(Hand::right);
            a.set(notes);
            b.set(notes);
            HandPlan::makeWay(a, b);
            float least = 9.0f;
            for (double t = from; t < to; t += 1.0 / 60.0)
                least = std::min(least, between(shapeOf(a.at(t), Hand::left, t), shapeOf(b.at(t), Hand::right, t)));
            return least;
        };
        const float free = nearest(away, 2.2, 4.4), over = nearest(cross, 1.0, 6.0);
        check(free > -0.05f, "the hand that has nothing to play leaves its place to the other (" + std::to_string(free) + " of a key between them)");
        check(over > -0.45f, "crossed, one is over the other (" + std::to_string(over) + ")");
    }
    // Nothing to play for a while, the other hand going on, and coming its way: it does not go along. It waits in the middle of its
    // own side, still; or it leaves, for a long rest; and it is back on its key in time.
    {
        const auto piece = [](double rest, int top) { // the right hand, a rest, the right hand again; the left one all along, up to `top` and back
            std::vector<Note> notes;
            for (int i = 0; i < 8; ++i) {
                notes.push_back({ 0.25 * i, 0.25 * i + 0.24, (std::uint8_t) (72 + i % 5), 80, Hand::right });
                notes.push_back({ 2.0 + rest + 0.25 * i, 2.0 + rest + 0.25 * i + 0.24, (std::uint8_t) (67 + i % 5), 80, Hand::right });
            }
            const int count = (int) ((rest + 4.0) / 0.25);
            for (int i = 0; i < count; ++i) {
                const double up = std::sin(3.14159 * std::clamp((0.25 * i - 2.0) / rest, 0.0, 1.0));
                notes.push_back({ 0.25 * i, 0.25 * i + 0.24, (std::uint8_t) (45 + i % 4 + std::lround((top - 48) * up)), 70, Hand::left });
            }
            std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
            return notes;
        };
        struct Seen { float still = 0, place = 0, away = 1, there = 0, fastest = 0, apart = 9, off = 0; };
        const auto seen = [&](const std::vector<Note>& notes, double rest, const Idle& idle) {
            HandPlan a(Hand::left), b(Hand::right);
            a.set(notes);
            b.set(notes);
            HandPlan::makeWay(a, b);
            std::vector<char> bytes; // (and all of it goes through a web page's worker)
            b.write(bytes);
            const char* from = bytes.data();
            HandPlan again(Hand::right);
            check(again.read(from, bytes.data() + bytes.size()) && again.at(2.0 + 0.5 * rest, 1.0, idle).pose.x == b.at(2.0 + 0.5 * rest, 1.0, idle).pose.x, "a plan with its rests, written and read again");
            Seen s;
            s.place = b.at(2.0 + 0.5 * rest, 1.0, idle).pose.x;
            float before = b.at(1.0, 1.0, idle).pose.x;
            for (double t = 1.0; t < 3.8 + rest; t += 1.0 / 60.0) {
                const auto l = a.at(t, 1.0, idle), r = b.at(t, 1.0, idle);
                s.still += std::fabs(r.pose.x - before) < 0.002f && std::fabs(r.pose.x - s.place) < 0.05f ? 1.0f / 60.0f : 0.0f;
                s.fastest = r.presence > 0.1f ? std::max(s.fastest, 60.0f * std::fabs(r.pose.x - before)) : s.fastest;
                before = r.pose.x;
                s.away = std::min(s.away, r.presence);
                if (r.presence > 0.3f)
                    s.apart = std::min(s.apart, between(shapeOf(l, Hand::left, t), shapeOf(r, Hand::right, t)));
                s.there = std::fabs(t - (1.8 + rest)) < 0.01 ? r.presence : s.there; // (0.2 s before it plays again)
            }
            const auto first = b.at(2.0 + rest + 0.05, 1.0, idle);
            for (const Note& n : notes)
                if (n.hand == Hand::right && std::fabs(n.start - 2.0 - rest) < 0.01) {
                    s.off = 9.0f;
                    for (std::size_t f = 0; f < 5; ++f)
                        s.off = first.pressed[f] > 0.5f ? std::min(s.off, std::fabs(first.tips[f].x - keyX(n.key))) : s.off;
                }
            return s;
        };
        const auto told = [](const Seen& s) {
            char text[200];
            std::snprintf(text, sizeof text, " (at key %.1f, still for %.1f s, at most %.0f keys a second, %.2f of it there at the least, %.2f of a key between them, %.2f off its next key)",
                          s.place, s.still, s.fastest, s.away, s.apart, s.off);
            return std::string(text);
        };
        const Seen five = seen(piece(5.0, 66), 5.0, {}), ten = seen(piece(10.0, 66), 10.0, {}), always = seen(piece(10.0, 66), 10.0, { Idle::kNever }), never = seen(piece(5.0, 66), 5.0, { 0.0f }),
                   full = seen(piece(5.0, 100), 5.0, {}), narrow = seen(piece(5.0, 57), 5.0, { 6.0f, 14.0f, 29.0f });
        const auto well = [](const Seen& s) { return s.there > 0.99f && s.off < 0.35f && s.apart > 0.0f && s.fastest < 45.0f; };
        check(well(five) && std::fabs(five.place - 39.0f) < 0.1f && five.still > 1.6f && five.away > 0.99f, "a rest of five seconds: it waits on its side" + told(five));
        check(well(ten) && ten.away <= 0.0f, "of ten: it leaves, and comes back" + told(ten));
        check(well(always) && always.away > 0.99f && always.still > 6.5f, "told to wait however long, it does" + told(always));
        check(well(never) && never.away <= 0.0f, "told not to wait, it leaves" + told(never));
        check(well(full) && full.away <= 0.0f, "no room on its side, the other hand plays there: it leaves" + told(full));
        check(well(narrow) && std::fabs(narrow.place - 35.75f) < 0.1f && narrow.away > 0.99f, "fewer keys shown: it waits in the middle of their right half" + told(narrow));
        const Seen two = seen(piece(2.0, 57), 2.0, {});
        check(well(two) && two.away > 0.99f && std::fabs(two.place - 32.0f) < 6.0f, "a rest of two seconds is nothing: it stays by its keys" + told(two));

        // A player's: nobody knows when the next note comes.
        for (const float after : { 6.0f, Idle::kNever, 0.0f }) {
            const auto notes = piece(10.0, 66);
            LiveHand left(Hand::left), right(Hand::right);
            LiveHand::Meeting meeting;
            float shown[3] {}, wandered = 0.0f, apart = 9.0f, last = 0.0f, off = 9.0f;
            for (int i = 0; i < 60 * 13; ++i) {
                const double t = i / 60.0;
                std::vector<Note> now;
                for (const Note& n : notes)
                    if (n.start <= t) {
                        now.push_back(n);
                        now.back().end = n.end <= t ? n.end : n.start - 1.0;
                    }
                left.follow(now);
                right.follow(now);
                meeting = LiveHand::meet(left, right, t, meeting);
                const auto l = left.at(t, 1.0 / 60.0, meeting, { after }), r = right.at(t, 1.0 / 60.0, meeting, { after });
                if (t > 5.0 && t < 11.9)
                    wandered = r.presence > 0.0f ? wandered + std::fabs(r.pose.x - last) : wandered;
                last = r.pose.x;
                if (r.presence > 0.3f && l.presence > 0.3f)
                    apart = std::min(apart, between(shapeOf(l, Hand::left, t), shapeOf(r, Hand::right, t)));
                shown[0] = i == 60 * 6 ? r.presence : shown[0];
                shown[1] = i == 60 * 11 ? r.presence : shown[1];
                shown[2] = i == (int) (60 * 12.2) ? r.presence : shown[2];
                if (i == (int) (60 * 12.17))
                    for (std::size_t f = 0; f < 5; ++f)
                        off = r.pressed[f] > 0.5f ? std::min(off, std::fabs(r.tips[f].x - keyX(67))) : off;
            }
            const bool wanted = after <= 0.0f ? shown[0] <= 0.0f && shown[1] <= 0.0f : after < Idle::kNever ? shown[0] > 0.99f && shown[1] <= 0.0f : shown[0] > 0.99f && shown[1] > 0.99f;
            char text[200];
            std::snprintf(text, sizeof text, "played live, told %.0f s: there %.1f after four seconds without a note, %.1f after nine; %.2f of a key wandered meanwhile, %.2f between them, %.2f off its key when it plays again",
                          after, shown[0], shown[1], wandered, apart, off);
            check(wanted && wandered < 0.6f && apart > 0.0f && shown[2] > 0.99f && off < 0.45f, text);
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
                    const HandShape shape = shapeOf(aim, Hand::right, t);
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
    // Struck there too, and faster: that a key goes down is known once it does.
    {
        const auto notes = scaleAt(0.18);
        LiveHand hand(Hand::right);
        std::vector<HandPlan::Aim> all;
        for (int i = 0; i < (int) (120.0 * (notes.back().start + 0.5)); ++i) {
            const double t = i / 120.0;
            std::vector<Note> now;
            for (Note n : notes)
                if (n.start <= t) {
                    n.end = n.end > t ? n.start - 1.0 : n.end; // (held)
                    now.push_back(n);
                }
            hand.follow(now);
            all.push_back(hand.at(t, 1.0 / 120.0));
        }
        const auto [far, fast] = strokesOf(notes, [&all](double t) { return all[(std::size_t) std::lround(120.0 * t)]; });
        check(far > 24.0f && far < 40.0f && fast > 1.0f, "a scale played live: each finger down on its key from " + std::to_string((int) std::lround(far)) + " mm, at " + std::to_string(fast) + " m/s");
    }
    // The same key struck again as it has just come up, and held: the finger stays on it, what was let go was the first stroke.
    {
        LiveHand hand(Hand::right);
        std::vector<Note> notes;
        int off = 0;
        for (int i = 0; i < 110; ++i) {
            const double t = i / 60.0;
            if (i == 0)
                notes.push_back({ t, t - 1.0, 67, 80, Hand::right });
            if (i == 20) {
                notes.back().end = t;
                notes.push_back({ t, t - 1.0, 67, 90, Hand::right });
            }
            hand.follow(notes);
            off += !onKey(hand.at(t, 1.0 / 60.0), Hand::right, 67) && i > 32 ? 1 : 0;
        }
        check(off == 0, "struck again at once and held, live: a finger stays on it (" + std::to_string(off) + " pictures without)");
    }

    // The fingers chosen one note at a time, as a pianist's who does not know the piece: the prelude in C minor of Bach's first
    // book, whose right hand turns about; and a scale, which most often goes on.
    {
        const auto live = [](const std::vector<int>& keys, bool firstStays = false) {
            HandPlan plan(Hand::right, LiveHand::kBeam);
            std::string s;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                const Note n { 0.12 * (double) i, 0.12 * (double) i - 1.0, (std::uint8_t) keys[i], 80, Hand::right };
                plan.add(&n, 1);
                s += (char) ('1' + plan.notes().back().finger);
                if (i > (firstStays ? 1 : 0))
                    plan.release((std::uint8_t) keys[i - 1], 0.12 * (double) (i - 1), n.start + 0.01);
            }
            return s;
        };
        const std::vector<int> turning { 72, 63, 62, 63, 60, 63, 62, 63, 68, 65, 64, 65, 60, 65, 64, 65 };
        const std::string turns = live(turning), scale = live({ 60, 62, 64, 65, 67, 69, 71, 72 });
        int over = 0; // (a long finger over another)
        for (std::size_t i = 1; i < turning.size(); ++i)
            over += turns[i] != '1' && turns[i - 1] != '1' && std::abs(turning[i] - turning[i - 1]) < 8 && (turns[i] > turns[i - 1]) != (turning[i] > turning[i - 1]) ? 1 : 0;
        check(over == 0, "a prelude as it comes, no long finger over another: " + turns);
        check(scale.find("1", 1) != std::string::npos && scale.find("5") >= 6, "a scale as it comes, the thumb passing under: " + scale);
        const std::string under = live({ 60, 64, 67, 65, 64, 65, 67, 64 }, true);
        check(under.find(under[0], 1) == std::string::npos, "a key held under a line keeps its finger, the others play: " + under);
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
        float before = 0, last = 0, fastest = 0, there = 0, from = 0;
        bool other = false;
        for (int i = 0; i < 60 * 9; ++i) {
            const double t = i / 60.0;
            if (i == 60 * 7) { // a click elsewhere in the piece, where the hand is two octaves higher
                transport.feedFrame = t * 48000;
                transport.song = 21.95;
                from = right.pose.x;
            }
            session.setTransport(transport);
            session.at(t * 48000, 1.0 / 60.0, layers, view);
            session.handsAt(t * 48000, 1.0 / 60.0, left, right);
            for (int k = 0; i == 0 && right.presence <= 0.0f && k < 400; ++k) { // (the plan is being made)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                session.handsAt(0, 1.0 / 60.0, left, right);
            }
            other = other || left.presence > 0.0f;
            if (i == (int) (1.92 * 60))
                before = right.pose.x; // C4 let go at 1.4, C6 to come at 2.0: two octaves to go
            if (i >= 60 * 7 && i < 60 * 7 + 30)
                fastest = std::max(fastest, std::fabs(right.pose.x - last));
            if (i == 60 * 7 + 12)
                there = right.pose.x;
            last = right.pose.x;
        }
        check(before > keyX(84) - 4.0f, std::string("its notes ") + (motion > 0 ? "rising" : "falling") + ", the hand is there before a leap's note (" + std::to_string(keyX(84) - before) + " keys left)");
        check(there - from > 4.0f && fastest < 2.2f, "and glides to another passage (" + std::to_string(there - from) + " keys in 0.2 s, at most " + std::to_string(fastest) + " a picture)");
        check(!other, "the other hand, which has nothing to play in the whole piece, does not show");
    }

    // A long piece started at once: the hands are there for its first notes, well before the whole of it is reckoned, and they go
    // from the one plan to the other without a jump.
    {
        std::vector<pf::StageNote> piece;
        for (int i = 0; i < 6000; ++i)
            piece.push_back({ 1.0 + 0.1 * i, 1.09 + 0.1 * i, (std::uint8_t) (60 + std::array { 0, 4, 7, 12, 7, 4, 2, 5, 9, 14, 9, 5 }[(std::size_t) (i % 12)]), 80, 2, {} });
        Session session;
        session.setLook({});
        session.setScore(piece);
        pf::StageTransport transport;
        transport.playing = 1;
        std::vector<Layer> layers;
        View view;
        HandPlan::Aim left, right;
        const auto began = std::chrono::steady_clock::now();
        const auto since = [&began] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(); };
        double there = -1.0;
        float last = 0.0f, fastest = 0.0f;
        for (int i = 0; i < 60 * 4; ++i) {
            const double t = i / 60.0;
            session.setTransport(transport);
            session.at(t * 48000, 1.0 / 60.0, layers, view);
            session.handsAt(t * 48000, 1.0 / 60.0, left, right);
            if (there < 0.0 && right.presence > 0.0f)
                there = since();
            else if (there >= 0.0)
                fastest = std::max(fastest, std::fabs(right.pose.x - last));
            last = right.pose.x;
            std::this_thread::sleep_for(std::chrono::milliseconds(there < 0.0 ? 2 : 10)); // (sooner than it is played, but for the whole to come)
        }
        const double all = since();
        std::vector<Note> notes;
        for (const auto& n : piece)
            notes.push_back({ n.start, n.end, n.key, n.velocity, Hand::right });
        HandPlan whole;
        whole.set(notes);
        const double alone = since() - all;
        check(there >= 0.0 && there < std::max(0.3, 0.5 * alone), "a long piece started at once: its hand is there in " + std::to_string((int) (1000.0 * there)) + " ms (the whole takes " + std::to_string((int) (1000.0 * alone)) + ")");
        check(fastest < 1.0f, "and goes on without a jump once the whole is known (" + std::to_string(fastest) + " keys a picture at most)");
        transport.feedFrame = 4.0 * 48000;
        transport.song = 595.0; // (near its end, which the first plan did not know)
        session.setTransport(transport);
        right.pose.x = 0.0f;
        double notYet = 0.0;
        for (int k = 0; k < 2000 && (right.presence <= 0.0f || std::fabs(right.pose.x - whole.at(595.0).pose.x) > 0.5f); ++k, notYet += 0.005) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            session.handsAt(4.0 * 48000, 1.0 / 60.0, left, right);
        }
        check(right.presence > 0.0f && notYet < 9.0, "and its end is known too");
    }

    // The autopilot writes a few seconds ahead of what is heard, note by note, and forgets what is long over: the same music all
    // along. Its hands stay there, a note keeps the hand it was seen with, and when it stops they leave from where they are.
    {
        std::vector<pf::StageNote> piece; // chords broken in the bass and a tune: nobody says whose hands'
        constexpr int kRoots[4] = { 48, 45, 41, 43 }, kTune[8] = { 76, 79, 84, 83, 81, 77, 79, 74 };
        for (int i = 0; i < 64; ++i) {
            const int root = kRoots[i / 8 % 4], step[4] = { 0, 7, 12, 7 };
            piece.push_back({ 0.5 + 0.25 * i, 0.5 + 0.25 * i + 0.24, (std::uint8_t) (root + step[i % 4]), 60, 0, {} });
            if (i % 4 == 0)
                piece.push_back({ 0.5 + 0.25 * i, 0.5 + 0.25 * i + 0.95, (std::uint8_t) kTune[i / 4 % 8], 85, 0, {} });
        }
        Session session;
        pf::StageLook look;
        look.motion = 0.0f;
        look.handAdaptive = 1.0f;
        session.setLook(look);
        HandPlan::Aim hands[2], last[2];
        std::vector<Layer> layers;
        View view;
        pf::StageTransport transport;
        std::map<std::pair<double, int>, Hand> given;
        int gone = 0, changed = 0;
        float fastest = 0.0f, leaving = 0.0f;
        const auto began = std::chrono::steady_clock::now();
        for (int i = 0; i < 60 * 16; ++i) {
            const double t = i / 60.0;
            const bool playing = t < 14.5;
            if (i % 6 == 0) { // ten times a second, as the application
                std::vector<pf::StageNote> now;
                for (const auto& n : piece)
                    if (playing && n.start < t + 8.0 && n.end > t - 3.0)
                        now.push_back(n);
                session.setScore(now);
            }
            transport.playing = playing ? 1 : 0;
            transport.song = playing ? t : 0.0;
            transport.feedFrame = t * 48000;
            session.setTransport(transport);
            session.at(t * 48000, 1.0 / 60.0, layers, view);
            for (const Layer& l : layers)
                for (const Note& n : l.notes->notes())
                    if (playing && l.motion == Motion::falling && n.start > t && n.start < t + 2.0) {
                        const auto [seen, first] = given.insert({ { n.start, n.key }, n.hand });
                        changed += !first && seen->second != n.hand ? 1 : 0;
                    }
            session.handsAt(t * 48000, 1.0 / 60.0, hands[0], hands[1]);
            for (int h = 0; h < 2; ++h) {
                const float moved = std::fabs(hands[h].pose.x - last[h].pose.x);
                if (t > 3.0 && playing) {
                    gone += hands[h].presence < 0.9f ? 1 : 0;
                    fastest = std::max(fastest, moved);
                } else if (!playing && hands[h].presence > 0.0f)
                    leaving = std::max(leaving, moved);
                last[h] = hands[h];
            }
            std::this_thread::sleep_until(began + std::chrono::microseconds((i + 1) * 5556)); // (three times as fast as it is heard)
        }
        check(gone == 0 && fastest < 1.0f, "the autopilot's hands are there all along (" + std::to_string(gone) + " pictures without), and never jump (" + std::to_string(fastest) + " keys a picture at most)");
        check(changed == 0 && given.size() > 60, "a note of its keeps the hand it was seen with (" + std::to_string(changed) + " changed, of " + std::to_string(given.size()) + ")");
        check(hands[0].presence <= 0.0f && hands[1].presence <= 0.0f && leaving < 1.0f, "it stops: they leave from where they are (" + std::to_string(leaving) + " keys a picture)");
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
        const auto score = notesOf(*sequence);
        const auto notes = withHands(score, {});
        const Movement m = movementOf(notes);
        std::printf("       %s: %zu notes; beside their key %.2f %%, hand not there 0.1 s before %.2f %%; pictures with a jolt %.2f %%; %s; planned in %.0f ms\n",
                    name.c_str(), m.struck, m.beside, m.unready, m.jolts, m.told().c_str(), m.ms);
        check(m.beside < 2.0 && m.unready < 5.0 && m.jolts < 0.5, name + ": the fingers on their keys, the hands' movement a pianist's");
        check(m.whole(1.5, 3.0), name + ": no hand that looks broken, none on the other");
        if (!score.empty() && (score[0].hand == pf::StageNote::leftHand || score[0].hand == pf::StageNote::rightHand)) {
            auto hidden = score;
            for (auto& n : hidden)
                n.hand = pf::StageNote::unknownHand;
            pf::StageLook look;
            look.handAdaptive = 1.0f;
            const auto guessed = withHands(hidden, look);
            double asWritten = 0, found = 0;
            for (std::size_t k = 0; k < score.size(); ++k) {
                asWritten += (notes[k].hand == Hand::left) == (score[k].hand == pf::StageNote::leftHand) ? 1 : 0;
                found += (guessed[k].hand == Hand::left) == (score[k].hand == pf::StageNote::leftHand) ? 1 : 0;
            }
            asWritten *= 100.0 / (double) score.size();
            found *= 100.0 / (double) score.size();
            std::printf("       a hand plays %.1f %% of what is written for it; the staves hidden, %.1f %%\n", asWritten, found);
            check(asWritten > 90.0 && found > 70.0, name + ": to each hand its notes, but for those it would go over the other for");
        }
        double late = 0;
        float worst = 0;
        const Movement live = livePlay(score, 60.0, late, worst);
        std::printf("       as a player's: nine notes in ten have their finger within %.0f ms; jolts %.2f %% (at most %.2f); %s\n", 1000.0 * late, live.jolts, worst, live.told().c_str());
        check(late < 0.12 && live.jolts < 7.0 && worst < 1.2f, name + ": played live, hands that hurry without a jolt");
        check(live.whole(2.5, 4.0), name + ": nor there any that looks broken, or is on the other");
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
