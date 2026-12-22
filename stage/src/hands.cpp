// SPDX-License-Identifier: AGPL-3.0-or-later

#include "hands.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pf::stage {

namespace {

constexpr double kChord = 0.035; // seconds: struck within, one gesture of the hand

float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }
float ease(float t) noexcept { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }
float mix(float a, float b, float t) noexcept { return a + (b - a) * t; }

Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
Vec3 operator*(Vec3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 unit(Vec3 a) { const float l = length(a); return l > 1e-6f ? a * (1.0f / l) : Vec3 { 0, 1, 0 }; }

// The hand at rest, about the middle finger's knuckle: x toward the little finger, y up, z toward the player.
using posture::kKnuckleHeight, posture::kKnuckleZ;
constexpr Vec3 kKnuckles[5] = { { -1.12f, -0.50f, 2.75f }, { -0.92f, -0.04f, 0.04f }, { 0, 0.04f, 0 }, { 0.86f, -0.05f, 0.18f }, { 1.62f, -0.22f, 0.52f } }; // the thumb's: its root
constexpr Vec3 kPalm[4] = { { -0.52f, -0.20f, 3.55f }, { -0.14f, -0.12f, 3.65f }, { 0.26f, -0.13f, 3.65f }, { 0.62f, -0.24f, 3.50f } };
constexpr float kBones[5][3] = { { 2.02f, 1.42f, 1.08f }, { 1.68f, 1.04f, 0.86f }, { 1.84f, 1.18f, 0.90f }, { 1.74f, 1.12f, 0.88f }, { 1.46f, 0.88f, 0.80f } };
constexpr float kFlesh[5][4] = { { 0.50f, 0.42f, 0.35f, 0.28f }, { 0.40f, 0.325f, 0.275f, 0.235f }, { 0.41f, 0.335f, 0.285f, 0.24f }, { 0.39f, 0.32f, 0.27f, 0.23f }, { 0.35f, 0.28f, 0.235f, 0.20f } };
constexpr float kBlackTop = 0.52f, kHover = 0.42f;

/// The spans between two fingers, in semitones, at ease (relaxed), comfortable and possible at all.
struct Span { int minPossible, minComfort, minEase, maxEase, maxComfort, maxPossible; };
constexpr Span kSpans[5][5] = {
    { {}, { -5, -3, 1, 5, 8, 10 }, { -4, -2, 3, 7, 10, 12 }, { -3, -1, 5, 9, 12, 14 }, { -1, 1, 7, 10, 13, 15 } },
    { {}, {}, { 1, 1, 1, 2, 3, 5 }, { 1, 1, 3, 4, 5, 7 }, { 2, 2, 5, 6, 8, 10 } },
    { {}, {}, {}, { 1, 1, 1, 2, 2, 4 }, { 1, 1, 3, 4, 5, 7 } },
    { {}, {}, {}, {}, { 1, 1, 1, 2, 3, 5 } },
    {},
};

/// How uncomfortable it is to have finger `a` on a pitch and `b` on another.
double strain(int a, int pitchA, int b, int pitchB)
{
    if (a == b)
        return pitchA == pitchB ? 0.0 : 11.0 + 0.4 * std::abs(pitchA - pitchB); // it must jump
    if (a > b) {
        std::swap(a, b);
        std::swap(pitchA, pitchB);
    }
    const Span& s = kSpans[a][b];
    const int d = pitchB - pitchA;
    const double ease = a == 0 ? 1.0 : 2.0;
    double cost = 0.0;
    cost += ease * std::max({ 0, s.minEase - d, d - s.maxEase });
    cost += 2.0 * std::max({ 0, s.minComfort - d, d - s.maxComfort });
    cost += 10.0 * std::max({ 0, s.minPossible - d, d - s.maxPossible });
    if (d < 0)
        cost += 3.0; // the thumb passes under, or the hand over it
    return cost;
}

/// Two fingers cannot hold these pitches together: the first key is let go (a pianist leaves it to the pedal).
bool parted(int a, int pitchA, int b, int pitchB)
{
    if (a > b) {
        std::swap(a, b);
        std::swap(pitchA, pitchB);
    }
    const int d = pitchB - pitchA;
    constexpr int most[5][5] = { { 0, 9, 10, 12, 13 }, { 0, 0, 4, 6, 8 }, { 0, 0, 0, 4, 6 }, { 0, 0, 0, 0, 4 }, {} };
    return a != b && (d > most[a][b] || d < std::min(0, kSpans[a][b].minComfort));
}

/// A finger's joints between its root and its tip: the tip there (or as near as it reaches), bent toward `out`.
void bend(const Vec3& root, Vec3& tip, const float* bones, float together, const Vec3& out, std::array<Vec3, 4>& joints)
{
    const float whole = bones[0] + bones[1] + bones[2];
    Vec3 way = tip - root;
    float far = length(way);
    way = unit(way);
    const float most = whole * 0.998f;
    if (far > most) {
        far = most;
        tip = root + way * far;
    }
    // Bent by `a` at its middle joint and `together` as much at the last, how far does it reach?
    const auto chain = [&](float a, float& x1, float& y1, float& x2, float& y2) {
        x1 = bones[0] + bones[1] * std::cos(a);
        y1 = -bones[1] * std::sin(a);
        x2 = x1 + bones[2] * std::cos(a * (1.0f + together));
        y2 = y1 - bones[2] * std::sin(a * (1.0f + together));
        return std::sqrt(x2 * x2 + y2 * y2);
    };
    float low = 0.0f, high = 2.1f, x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    for (int i = 0; i < 18; ++i) {
        const float a = 0.5f * (low + high);
        (chain(a, x1, y1, x2, y2) > far ? low : high) = a;
    }
    const float reach = std::max(1e-4f, chain(0.5f * (low + high), x1, y1, x2, y2));
    const Vec3 up = unit(out - way * dot(out, way));
    const float c = x2 / reach, s = -y2 / reach; // turned so that the tip is straight ahead
    const auto put = [&](float x, float y) { return root + way * (c * x - s * y) + up * (s * x + c * y); };
    joints = { root, put(bones[0], 0.0f), put(x1, y1), tip };
}

} // namespace

// --- Which finger ------------------------------------------------------------------------------------------------------

HandPlan::HandPlan(Hand which, int beam) : side(which == Hand::right ? 1 : -1), width((std::size_t) std::max(1, beam)) { clear(); }

void HandPlan::clear()
{
    done.clear();
    moments.clear();
    for (auto& f : byFinger)
        f.clear();
    last = beforeLast = {};
    lastChord = 0;
}

/// The best sequences with this chord played after them. `chord`: ascending for the hand (the thumb's side first).
void HandPlan::choose(const std::vector<Note>& chord, const std::vector<Step>& from, std::vector<Step>& to) const
{
    // More keys than fingers: the closest neighbours share one (two keys under a thumb).
    int count = (int) std::min<std::size_t>(chord.size(), 12);
    std::array<int, 12> group {}; // a note's group
    for (int i = 0; i < count; ++i)
        group[(std::size_t) i] = i;
    int groups = count;
    while (groups > 5) {
        int best = 0, gap = 1000;
        for (int i = 0; i + 1 < count; ++i)
            if (group[(std::size_t) i] != group[(std::size_t) i + 1]) {
                const int d = std::abs(chord[(std::size_t) i + 1].key - chord[(std::size_t) i].key);
                if (d < gap) {
                    gap = d;
                    best = i;
                }
            }
        for (int i = best + 1; i < count; ++i)
            --group[(std::size_t) i];
        --groups;
    }
    const double start = chord.front().start;
    to.clear();
    for (std::size_t p = 0; p < from.size(); ++p) {
        const Grip& g = from[p].grip;
        const double newest = *std::max_element(g.start.begin(), g.start.end());
        std::array<bool, 5> held {};
        int free = 5;
        for (std::size_t f = 0; f < 5; ++f)
            if (g.begun && g.end[f] > start + 0.03) {
                held[f] = true;
                --free;
            }
        for (int set = 1; set < 32; ++set) { // which fingers, in the keys' order
            int fingers[5] {}, n = 0, taken = 0;
            for (int f = 0; f < 5; ++f)
                if ((set >> f & 1) != 0) {
                    if (n < 5)
                        fingers[n] = f;
                    ++n;
                    taken += held[(std::size_t) f] ? 1 : 0;
                }
            if (n != groups)
                continue;
            Step s;
            s.parent = (int) p;
            double cost = (free >= groups ? 3.0 : 1.5) * taken; // (its key let go sooner, left to the pedal)
            float x[12] {};
            int of[12] {};
            for (int i = 0; i < count; ++i) {
                const Note& note = chord[(std::size_t) i];
                const int f = fingers[group[(std::size_t) i]], pitch = side * note.key;
                const bool black = isBlack(note.key);
                x[i] = (float) side * keyX(note.key);
                of[i] = f;
                s.fingers[(std::size_t) i] = (std::int8_t) f;
                cost += f == 3 ? 0.5 : f == 4 ? 0.3 : 0.0;
                if (black)
                    cost += f == 0 ? 1.5 : f == 4 ? (count > 1 ? 0.1 : 0.8) : 0.0;
                for (int j = 0; j < i; ++j)
                    if (of[j] != f) {
                        const int apart = pitch - side * chord[(std::size_t) j].key;
                        cost += 0.8 * strain(of[j], side * chord[(std::size_t) j].key, f, pitch);
                        if (of[j] == 0 && f == 3) // the outer finger for a wide chord
                            cost += 1.2 * std::max(0, apart - 6);
                    }
                for (std::size_t o = 0; g.begun && o < 5; ++o) {
                    if (g.end[o] <= 0.0 && g.start[o] <= 0.0 && g.pitch[o] == 0)
                        continue;
                    if (held[o]) { // (a key held out of reach is let go: a pity, no more)
                        cost += parted((int) o, g.pitch[o], f, pitch) ? 5.0 : strain((int) o, g.pitch[o], f, pitch);
                        continue;
                    }
                    // What a finger did lately counts less as time leaves the hand free to move.
                    const double gap = std::max(0.0, start - g.end[o]), since = start - g.start[o];
                    const double weight = std::exp(-gap / 0.35) * (g.start[o] < newest - kChord ? (o == (std::size_t) f ? 0.5 : 0.12) * std::exp(-since / 0.7) : 1.0);
                    if (weight > 0.02)
                        cost += weight * strain((int) o, g.pitch[o], f, pitch);
                }
            }
            float weight[12];
            std::fill_n(weight, 12, 1.0f);
            const posture::Fit shape = posture::fit(x, of, weight, count, side);
            const float at = shape.x;
            cost += 2.5 * shape.worst;
            double latest = 0.0;
            for (double e : g.end)
                latest = std::max(latest, e);
            if (g.begun)
                cost += 0.45 * std::fabs(at - g.x) * std::exp(-std::max(0.0, start - latest) / 0.8);
            s.grip = g;
            s.grip.x = at;
            s.grip.begun = true;
            for (int i = 0; i < count; ++i) {
                const auto f = (std::size_t) of[i];
                const Note& note = chord[(std::size_t) i];
                s.grip.pitch[f] = side * note.key;
                s.grip.start[f] = note.start;
                s.grip.end[f] = note.end < note.start ? 1e18 : note.end;
                for (std::size_t o = 0; o < 5; ++o)
                    if (held[o] && s.grip.end[o] > start && s.grip.start[o] < start - 1e-6 && parted((int) o, s.grip.pitch[o], of[i], side * note.key))
                        s.grip.end[o] = start;
            }
            s.cost = from[p].cost + cost;
            to.push_back(s);
        }
    }
    const std::size_t keep = std::min(width, to.size());
    std::partial_sort(to.begin(), to.begin() + (std::ptrdiff_t) keep, to.end(), [](const Step& a, const Step& b) { return a.cost < b.cost; });
    to.resize(keep);
}

void HandPlan::place(const Note* notes, int count, const std::array<std::int8_t, 12>& fingers)
{
    for (int i = 0; i < count; ++i) {
        const Note& n = notes[i];
        const auto f = (std::size_t) fingers[(std::size_t) std::min(i, 11)];
        done.push_back({ n.start, n.end, (float) side * keyX(n.key), isBlack(n.key) ? 3.3f : 5.0f, std::pow(n.velocity / 127.0f, 1.4f), n.key, (std::uint8_t) f, isBlack(n.key) });
        auto& own = byFinger[f];
        if (!own.empty()) { // a finger leaves a key for the next one
            Fingered& before = done[own.back()];
            if (before.start < n.start - 1e-4 && (before.end < before.start || before.end > n.start - 0.04))
                before.end = std::max(before.start + 0.02, n.start - 0.04);
        }
        own.push_back(done.size() - 1);
        for (std::size_t o = 0; o < 5; ++o) // and one that cannot stay on its key while this one is played leaves it
            if (o != f && !byFinger[o].empty()) {
                Fingered& other = done[byFinger[o].back()];
                if (other.start < n.start - kChord && (other.end < other.start || other.end > n.start - 0.05) && parted((int) o, side * other.key, (int) f, side * n.key))
                    other.end = std::max(other.start + 0.02, n.start - 0.05);
            }
    }
}

void HandPlan::set(const std::vector<Note>& notes)
{
    clear();
    std::vector<Note> mine;
    for (const Note& n : notes)
        if ((n.hand == Hand::right) == (side > 0) && n.key >= 21 && n.key <= 108)
            mine.push_back(n);
    std::vector<std::vector<Step>> steps;
    std::vector<std::vector<Note>> chords;
    std::vector<Step> now(1), next;
    for (std::size_t i = 0; i < mine.size();) {
        std::vector<Note> chord;
        for (const double start = mine[i].start; i < mine.size() && mine[i].start - start < kChord; ++i)
            chord.push_back(mine[i]);
        std::sort(chord.begin(), chord.end(), [this](const Note& a, const Note& b) { return side * a.key < side * b.key; });
        chord.erase(std::unique(chord.begin(), chord.end(), [](const Note& a, const Note& b) { return a.key == b.key; }), chord.end());
        choose(chord, now, next);
        now = next;
        steps.push_back(next);
        chords.push_back(std::move(chord));
    }
    std::vector<int> best(steps.size());
    for (std::size_t i = steps.size(); i-- > 0;)
        best[i] = i + 1 == steps.size() ? 0 : steps[i + 1][(std::size_t) best[i + 1]].parent;
    done.reserve(mine.size());
    for (std::size_t i = 0; i < steps.size(); ++i)
        place(chords[i].data(), (int) chords[i].size(), steps[i][(std::size_t) best[i]].fingers);
    leave();
    gesture();
}

void HandPlan::add(const Note* notes, int count)
{
    if (count <= 0)
        return;
    std::vector<Note> chord(notes, notes + count);
    // A chord's notes come one after the other: those struck a moment ago are chosen again with these.
    if (lastChord < done.size() && chord.front().start - done[lastChord].start < kChord) {
        for (std::size_t i = lastChord; i < done.size(); ++i)
            chord.push_back({ done[i].start, done[i].end, done[i].key, (std::uint8_t) std::lround(127.0f * std::pow(done[i].strength, 1.0f / 1.4f)), side > 0 ? Hand::right : Hand::left });
        done.resize(lastChord);
        for (auto& f : byFinger)
            while (!f.empty() && f.back() >= lastChord)
                f.pop_back();
        last = beforeLast;
    }
    // What was played long ago is forgotten.
    if (done.size() > 256) {
        const std::size_t drop = done.size() - 64;
        done.erase(done.begin(), done.begin() + (std::ptrdiff_t) drop);
        for (auto& f : byFinger) {
            std::vector<std::size_t> kept;
            for (std::size_t i : f)
                if (i >= drop)
                    kept.push_back(i - drop);
            f = std::move(kept);
        }
    }
    std::sort(chord.begin(), chord.end(), [this](const Note& a, const Note& b) { return side * a.key < side * b.key; });
    chord.erase(std::unique(chord.begin(), chord.end(), [](const Note& a, const Note& b) { return a.key == b.key; }), chord.end());
    double first = chord.front().start;
    for (const Note& n : chord)
        first = std::min(first, n.start);
    std::vector<Step> from(1), to;
    from[0].grip = last;
    choose(chord, from, to);
    if (to.empty())
        return;
    beforeLast = last;
    last = to.front().grip;
    lastChord = done.size();
    place(chord.data(), (int) chord.size(), to.front().fingers);
}

void HandPlan::release(std::uint8_t key, double end)
{
    for (std::size_t i = done.size(); i-- > 0;)
        if (done[i].key == key) {
            if (done[i].end < done[i].start)
                done[i].end = end;
            const std::size_t f = done[i].finger;
            for (Grip* g : { &last, &beforeLast })
                if (g->pitch[f] == side * key && g->end[f] > end)
                    g->end[f] = end;
            return;
        }
}

// --- Its bones ----------------------------------------------------------------------------------------------------------

HandShape shapeOf(const HandPlan::Aim& aim, Hand which, float across, double clock)
{
    HandShape s;
    const float side = which == Hand::right ? 1.0f : -1.0f;
    const float t = (float) std::fmod(clock, 6283.0);
    s.colour[3] = aim.presence;
    if (aim.presence <= 0.0f)
        return s;

    // As a right hand.
    Vec3 middle { side * aim.x, aim.y, aim.z };
    middle.x += 0.03f * std::sin(0.9f * t + side);
    middle.y += 0.035f * std::sin(1.7f * t + 2.0f * side);
    if (across == across) { // the other hand near: the right one goes over, the left one under
        const float near = 1.0f - ease((side * (aim.x - across) - 2.2f) / 2.6f);
        middle.y += near * (which == Hand::right ? 0.75f : -0.15f);
        middle.z += near * (which == Hand::right ? -0.5f : 0.4f);
    }
    // The arm comes from the side when it plays far away, and the wrist takes half of the turn back.
    const float body = side * 0.5f * kWhiteKeys;
    const Vec3 elbow { mix(middle.x, body + 8.5f, 0.42f) + 0.6f, 1.4f, middle.z + 14.5f };
    const float yaw = posture::yawAt(side * aim.x, aim.open, (int) side);
    std::array<Vec3, 5> tips;
    for (std::size_t f = 0; f < 5; ++f)
        tips[f] = { side * aim.tips[f].x, aim.tips[f].y, aim.tips[f].z };

    std::array<Vec3, 5> roots;
    Vec3 u {}, r {}, b {}; // the hand's own axes: its back, toward the little finger, toward the wrist
    const auto put = [&](Vec3 p) { return middle + r * p.x + u * p.y + b * p.z; };
    for (int pass = 0; pass < 3; ++pass) {
        const float slope = std::clamp(0.10f + 0.10f * (middle.y - kKnuckleHeight), -0.05f, 0.24f), roll = 0.07f;
        b = unit({ std::sin(yaw), -slope, std::cos(yaw) });
        r = unit(Vec3 { std::cos(yaw), -roll, -std::sin(yaw) });
        r = unit(r - b * dot(r, b));
        u = { b.y * r.z - b.z * r.y, b.z * r.x - b.x * r.z, b.x * r.y - b.y * r.x };
        const float spread = 1.0f + 0.10f * (aim.open - 1.0f);
        Vec3 pull {};
        float most = 0.0f;
        for (std::size_t f = 0; f < 5; ++f) {
            roots[f] = put({ kKnuckles[f].x * (f == 0 ? 1.0f : spread), kKnuckles[f].y, kKnuckles[f].z });
            // The last of a stretch: the hand leans toward the key a finger holds at its full length.
            const Vec3 way = tips[f] - roots[f];
            const float over = length(way) - 0.97f * (kBones[f][0] + kBones[f][1] + kBones[f][2]);
            if (aim.holds[f] > 0.0f && over > 0.0f) {
                pull = pull + unit(way) * (over * aim.holds[f]);
                most += aim.holds[f];
            }
        }
        if (most <= 0.0f)
            break;
        const Vec3 leans = pull * (1.0f / std::max(1.0f, most));
        middle = middle + leans;
        for (std::size_t f = 0; f < 5; ++f) // and takes along those that hold nothing
            tips[f] = tips[f] + leans * (1.0f - aim.holds[f]);
    }
    std::array<std::array<Vec3, 4>, 5> joints;
    for (std::size_t f = 0; f < 5; ++f) {
        const Vec3 out = f == 0 ? unit(r * -1.0f + u * 0.55f) : unit(u + r * (0.10f * ((float) f - 2.0f)));
        bend(roots[f], tips[f], kBones[f], f == 0 ? 0.5f : 0.35f, out, joints[f]);
    }

    // The scene's sides again, and the flesh.
    const auto point = [side](Vec3 p, float radius) { return HandShape::Point { side * p.x, p.y, p.z, radius }; };
    for (std::size_t f = 0; f < 5; ++f) {
        for (std::size_t j = 0; j < 4; ++j)
            s.fingers[f][j] = point(joints[f][j], kFlesh[f][j]);
        s.light[f] = { aim.lit[f], aim.age[f], aim.pressed[f], 0.0f };
    }
    for (std::size_t i = 0; i < 4; ++i)
        s.palm[i] = point(put(kPalm[i]), i == 0 || i == 3 ? 0.44f : 0.47f);
    const Vec3 wrist = put({ 0.08f, -0.24f, 4.35f }), along = unit(elbow - wrist), beside = unit(r - along * dot(r, along));
    const Vec3 far = wrist + along * 9.5f;
    s.arm = { point(wrist + beside * -0.36f, 0.47f), point(wrist + beside * 0.36f, 0.45f), point(far + beside * -0.55f, 0.85f), point(far + beside * 0.55f, 0.80f) };
    s.back = { side * u.x, u.y, u.z, side };

    const auto sphere = [](const HandShape::Point* p, std::size_t n, float more) {
        Vec3 low { 1e9f, 1e9f, 1e9f }, high { -1e9f, -1e9f, -1e9f };
        for (std::size_t i = 0; i < n; ++i) {
            low = { std::min(low.x, p[i][0]), std::min(low.y, p[i][1]), std::min(low.z, p[i][2]) };
            high = { std::max(high.x, p[i][0]), std::max(high.y, p[i][1]), std::max(high.z, p[i][2]) };
        }
        const Vec3 c = (low + high) * 0.5f;
        float radius = 0;
        for (std::size_t i = 0; i < n; ++i)
            radius = std::max(radius, length(Vec3 { p[i][0], p[i][1], p[i][2] } - c) + p[i][3]);
        return HandShape::Point { c.x, c.y, c.z, radius + more };
    };
    for (std::size_t f = 0; f < 5; ++f)
        s.bounds[f] = sphere(s.fingers[f].data(), 4, 0.05f);
    std::array<HandShape::Point, 8> rest;
    for (std::size_t i = 0; i < 4; ++i) {
        rest[i] = s.fingers[i + 1][0];
        rest[4 + i] = s.palm[i];
    }
    s.bounds[5] = sphere(rest.data(), rest.size(), 0.25f);
    return s;
}

void placeHands(Frame& out, const HandPlan::Aim& left, const HandPlan::Aim& right, const Look& look, double clock)
{
    out.hands = {};
    if (!(look.hands > 0.0f) || look.placed)
        return;
    const float none = std::numeric_limits<float>::quiet_NaN();
    out.hands[0] = shapeOf(left, Hand::left, right.presence > 0.0f ? right.x : none, clock);
    out.hands[1] = shapeOf(right, Hand::right, left.presence > 0.0f ? left.x : none, clock);
    for (std::size_t h = 0; h < 2; ++h) {
        const HandPlan::Aim& a = h == 0 ? left : right;
        Note n;
        n.hand = h == 0 ? Hand::left : Hand::right;
        n.key = 60;
        for (int key = 21; key <= 108; ++key) // the key under its middle (a rainbow's colour)
            if (!isBlack(key) && std::fabs(keyX(key) - a.x) <= 0.5f)
                n.key = (std::uint8_t) key;
        const Vec3 c = colourOf(n, look);
        out.hands[h].colour = { c.x, c.y, c.z, a.presence };
    }
}

} // namespace pf::stage
