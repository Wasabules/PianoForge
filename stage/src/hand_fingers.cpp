// SPDX-License-Identifier: AGPL-3.0-or-later

// Which finger plays which note (hands.hpp), and how long it stays there.
//
// Each choice has a price, as a pianist feels it: the hand carried along, spread or huddled, the thumb passing under a
// finger or a finger over the thumb, a finger that must jump from a key to another, the thumb on a black key, the weak
// fingers one after the other, the same key struck again too fast for one finger. The sequence that costs the least is
// played. The prices are set on what the methods teach: the scales and arpeggios of every key, the chromatic scale,
// trills, repeated notes (4-3-2-1 when they are fast), Alberti basses, thirds, octaves, chords (hands_test.cpp).
#include "hands.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace pf::stage {

namespace {

constexpr double kChord = 0.035; // seconds: struck within, one gesture of the hand
constexpr double kDown = 1e18;   // the end of a key still held
constexpr double kBroken = 0.085; // seconds between two parts of a chord that no hand strikes at once

// The hand over five neighbouring white keys, its place that of the middle finger: where each finger is, how far from
// there the hand may be on its thumb's side and on the other (the thumb opens, the others hardly).
constexpr float kRest[5] = { -2.02f, -0.98f, 0.0f, 0.96f, 1.88f };
constexpr float kInward[5] = { 0.60f, 0.55f, 0.55f, 0.50f, 0.60f };
constexpr float kOutward[5] = { 2.10f, 0.75f, 0.55f, 0.50f, 0.45f };

// How far apart two fingers strike without a strain, in white keys (the semitones of Parncutt and others, 1997: from the
// thumb what is still relaxed, between two long fingers what is still comfortable).
constexpr float kPart[4][5] = { { 0, 2.90f, 4.08f, 5.25f, 5.83f }, { 0, 0, 1.75f, 2.90f, 4.67f }, { 0, 0, 0, 1.45f, 2.90f }, { 0, 0, 0, 0, 1.75f } };

// How far apart two fingers can be that hold or play at the same time (between what is comfortable there and what is possible).
constexpr float kSpan[4][5] = { { 0, 5.25f, 6.40f, 7.60f, 8.20f }, { 0, 0, 2.40f, 3.60f, 5.30f }, { 0, 0, 0, 2.00f, 3.60f }, { 0, 0, 0, 0, 2.40f } };
constexpr float kAtMost = 0.75f; // and how much farther yet, struck at once: what is possible (a seventh from the index to the little finger)

/// Whether some of a hand's fingers, in their order, can take these keys at once (the thumb's side first): an octave and a third
/// are too far apart, and so are the bass and the octave of a tenth, which are not the thumb's.
bool atOnce(const std::vector<Note>& chord, int side)
{
    const std::size_t count = chord.size();
    const auto apart = [&](std::size_t i, std::size_t j) { return (float) side * (keyX(chord[j].key) - keyX(chord[i].key)); };
    if (count > 5) // (a finger takes two)
        return apart(0, count - 1) <= kSpan[0][4] + kAtMost;
    for (unsigned set = 0; set < 32; ++set) {
        std::array<std::size_t, 5> finger {};
        std::size_t n = 0;
        for (std::size_t f = 0; f < 5; ++f)
            if ((set >> f & 1) != 0)
                finger[n++] = f;
        bool can = n == count;
        for (std::size_t i = 0; can && i < count; ++i)
            for (std::size_t j = i + 1; can && j < count; ++j)
                can = apart(i, j) <= kSpan[finger[i]][finger[j]] + kAtMost;
        if (can)
            return true;
    }
    return false;
}

/// By how much a finger that holds a key cannot stay there while another plays (white keys; 0 or less: it can). One does not go
/// over the other, but for the thumb, which passes under.
float pastHolding(std::size_t held, float heldX, std::size_t other, float x)
{
    const float apart = other > held ? x - heldX : heldX - x;
    if (apart < 0.0f)
        return held == 0 || other == 0 ? -apart - 1.6f : 1.3f;
    return apart - kSpan[std::min(held, other)][std::max(held, other)];
}

/// Between which places the hand may be that has these fingers on these keys.
std::array<float, 2> placesFor(const float* x, const std::int8_t* finger, int count)
{
    float low = -1e9f, high = 1e9f;
    for (int i = 0; i < count; ++i) {
        const auto f = (std::size_t) finger[i];
        low = std::max(low, x[i] - kRest[f] - kInward[f]);
        high = std::min(high, x[i] - kRest[f] + kOutward[f]);
    }
    return { low, high };
}

/// How far an arm carries the hand between two strikes so many seconds apart (white keys), and how long it takes to go so far: half
/// of the way it sets off, half of it it stops, once the finger has left its key.
constexpr double kLeaves = 0.02;
double carriedIn(double seconds) { return 0.25 * kHurry * std::pow(std::max(0.0, seconds - kLeaves), 2.0); }
double timeFor(double far) { return far > 0.0 ? kLeaves + 2.0 * std::sqrt(far / kHurry) : 0.0; }

constexpr double kLatest = 0.12; // seconds: a finger is on its key by then, late as it may be
constexpr double kRushed = 1.2;  // what each key costs, in a leap, that the hand would have to go past what it can,
constexpr double kLeap = 4.0;    // and how far is one (white keys): nearer, the wrist and the fingers make up for it

constexpr double kPerFinger = 1.0; // what a line has yet to pay for each finger it has used, the thumb having to pass sooner

/// A chord's shape: how far its fingers are from their places, the hand where that is least.
double shapeOf(const float* x, const std::int8_t* finger, int count, float hand)
{
    if (count == 1)
        return 0.13 * std::fabs(x[0] - kRest[(std::size_t) finger[0]] - hand);
    double least = 1e9;
    for (int j = 0; j < count; ++j) {
        const float at = x[j] - kRest[(std::size_t) finger[j]];
        double sum = 0.0;
        for (int i = 0; i < count; ++i) {
            const float aside = x[i] - kRest[(std::size_t) finger[i]] - at;
            sum += (finger[i] == 0 && aside < 0.0f ? 0.20 : 0.55) * std::fabs(aside);
        }
        least = std::min(least, sum);
    }
    return least;
}

} // namespace

HandPlan::HandPlan(Hand which, int beam) : side(which == Hand::right ? 1 : -1), width((std::size_t) std::max(1, beam)) { clear(); }

void HandPlan::clear()
{
    done.clear();
    moments.clear();
    flights.clear();
    ways.clear();
    rests.clear();
    begins = ends = 0.0;
    for (auto& f : byFinger)
        f.clear();
    gripNow = gripBefore = {};
    lastChord = 0;
}

/// The best sequences with this chord played after them. `chord`: ascending for the hand (the thumb's side first).
void HandPlan::choose(const std::vector<Note>& chord, const std::vector<Step>& from, std::vector<Step>& to, float beside) const
{
    const int count = (int) std::min<std::size_t>(chord.size(), 12);
    float x[12] {};
    double start = chord.front().start;
    for (int i = 0; i < count; ++i) {
        x[i] = (float) side * keyX(chord[(std::size_t) i].key);
        start = std::min(start, chord[(std::size_t) i].start);
    }
    // More keys than fingers: the closest neighbours share one (two keys under a thumb).
    std::array<int, 12> group {};
    for (int i = 0; i < count; ++i)
        group[(std::size_t) i] = i;
    int groups = count;
    for (; groups > 5; --groups) {
        int best = 0;
        float gap = 1e9f;
        for (int i = 0; i + 1 < count; ++i)
            if (group[(std::size_t) i] != group[(std::size_t) i + 1] && x[i + 1] - x[i] < gap) {
                gap = x[i + 1] - x[i];
                best = i;
            }
        for (int i = best + 1; i < count; ++i)
            --group[(std::size_t) i];
    }

    to.clear();
    for (std::size_t p = 0; p < from.size(); ++p) {
        const Grip& g = from[p].grip;
        const double since = g.begun ? start - g.when : 10.0;
        double left = -1e9; // when the last stroke's keys come up
        bool held[5] {};
        for (std::size_t f = 0; f < 5 && g.begun; ++f) {
            if ((g.struck >> f & 1) != 0)
                left = std::max(left, g.end[f]);
            held[f] = g.end[f] > start + 0.03;
        }
        // How much this stroke is tied to the last one: a hand in the air, or with time, goes where it likes.
        const double tied = (0.30 + 0.70 * std::exp(-std::max(0.0, since - 0.12) / 0.35)) * (start - left > 0.09 ? 0.55 : 1.0);
        const bool alone = count == 1 && (g.struck & (g.struck - 1)) == 0; // a note after a note
        for (int set = 1; set < 32; ++set) { // which fingers, in the keys' order
            int fingers[5] {}, n = 0;
            for (int f = 0; f < 5; ++f)
                if ((set >> f & 1) != 0) {
                    if (n < 5)
                        fingers[n] = f;
                    ++n;
                }
            if (n != groups)
                continue;
            Step s;
            s.parent = (int) p;
            s.grip = g;
            double cost = 0.0;
            for (int i = 0; i < count; ++i) {
                const int f = fingers[group[(std::size_t) i]];
                s.fingers[(std::size_t) i] = (std::int8_t) f;
                cost += f == 3 ? 0.16 : f == 4 ? 0.12 : 0.0;
                if (isBlack(chord[(std::size_t) i].key))
                    cost += f == 0 ? (count > 1 ? 0.35 : 1.3) : f == 4 ? (count > 1 ? 0.10 : 0.55) : 0.0;
            }
            auto [low, high] = placesFor(x, s.fingers.data(), count);
            if (low > high) {
                cost += 2.2 * (low - high);
                low = high = 0.5f * (low + high);
            }
            for (int i = 0; i + 1 < count; ++i) { // struck together, two neighbours part no further than they can
                const auto a = (std::size_t) s.fingers[(std::size_t) i], b = (std::size_t) s.fingers[(std::size_t) i + 1];
                if (a < b)
                    cost += (a == 0 ? 0.5 : 0.8) * std::max(0.0f, x[i + 1] - x[i] - kPart[a][b]);
            }
            // The keys it still holds: with these if it can, else let go sooner than they are written (the pedal's). Those a
            // player holds are held by a finger for sure: that one is worth more.
            for (std::size_t f = 0; f < 5; ++f) {
                if (!held[f])
                    continue;
                const bool really = g.end[f] >= kDown;
                if ((set >> f & 1) != 0) {
                    bool again = false;
                    for (int i = 0; i < count; ++i)
                        again = again || ((std::size_t) s.fingers[(std::size_t) i] == f && chord[(std::size_t) i].key == g.key[f]);
                    cost += again ? 0.0 : really ? 4.5 : 2.6;
                    s.grip.end[f] = start;
                    continue;
                }
                float past = -9.0f;
                for (int i = 0; i < count; ++i)
                    past = std::max(past, pastHolding(f, g.x[f], (std::size_t) s.fingers[(std::size_t) i], x[i]));
                if (past > 0.0f) {
                    cost += (really ? 3.0 : 1.8) * std::min(1.0, (g.end[f] - start) / 0.25 + 0.3);
                    s.grip.end[f] = start;
                    continue;
                }
                cost += 1.3 * std::max(0.0f, past + 0.6f); // (hardly)
                const float ease = f == 0 ? 0.30f : 0.15f, a = g.x[f] - kRest[f] - kInward[f] - ease, b = g.x[f] - kRest[f] + kOutward[f] + (f == 0 ? 0.60f : ease);
                if (a <= high && b >= low) {
                    low = std::max(low, a);
                    high = std::min(high, b);
                }
            }
            double middle = 0.0;
            for (int i = 0; i < count; ++i)
                middle += (x[i] - kRest[(std::size_t) s.fingers[(std::size_t) i]]) / count;
            middle = std::clamp<double>(middle, low, high);
            bool again = false; // the same key by another finger: the fingers come to it, the hand stays
            if (g.begun) {
                for (std::size_t o = 0; o < 5; ++o)
                    again = again || (alone && since < 0.45 && (g.struck >> o & 1) != 0 && g.key[o] == chord[0].key && (std::size_t) s.fingers[0] != o);
                const float near = again ? g.at : std::clamp(g.at, low, high);
                s.grip.at = again ? g.at : (float) (near + 0.35 * (middle - near));
                if (!again) {
                    cost += 0.22 * std::fabs(near - g.at) * (0.6 + 0.4 * tied) + shapeOf(x, s.fingers.data(), count, s.grip.at);
                    cost += (alone ? 0.50 : 0.18) * std::max({ 0.0f, low - g.high, g.low - high }) * tied;
                    cost += kRushed * std::max(0.0, std::fabs(near - g.at) - kLeap - carriedIn(since)); // (no arm is there in time)
                }
                // What each finger that struck last makes of it.
                double passing = 0.0;
                for (int i = 0; i < count; ++i)
                    for (std::size_t o = 0; o < 5; ++o) {
                        if ((g.struck >> o & 1) == 0)
                            continue;
                        const auto f = (std::size_t) s.fingers[(std::size_t) i];
                        const float d = x[i] - g.x[o];
                        // (carried farther than a hand reaches, it comes down with whichever finger suits: the outer one, most often)
                        const double joined = tied * (1.0 - 0.9 * std::clamp((std::fabs(d) - 4.5) / 3.0, 0.0, 1.0));
                        double one = 0.0;
                        if (chord[(std::size_t) i].key == g.key[o]) {
                            if (f == o) // (one finger strikes five times a second and is at ease)
                                one = 24.0 * std::max(0.0, 0.20 - since);
                            else // another: the next toward the thumb, as they come one after the other
                                one = 0.9 * std::clamp((since - 0.05) / 0.2, 0.15, 1.6) + (f + 1 == o ? 0.0 : o <= 1 && f > o && f <= 3 ? 0.25 : 0.9);
                        } else if (f == o)
                            one = (4.2 + 0.25 * std::min(6.0f, std::fabs(d))) * joined;
                        else if ((d > 0.0f) != (f > o)) {
                            constexpr double under[5] = { 0.0, 2.35, 1.55, 1.80, 3.60 }; // the thumb under it, or it over the thumb
                            const bool thumb = std::min(f, o) == 0;
                            one = thumb ? under[std::max(f, o)] : 4.5;
                            if (thumb) { // from a black key it is easier, onto one harder
                                const bool thumbs = f == 0 ? isBlack(chord[(std::size_t) i].key) : isBlack(g.key[0]);
                                const bool others = f == 0 ? isBlack(g.key[o]) : isBlack(chord[(std::size_t) i].key);
                                one += thumbs ? 1.2 : others ? -0.45 : 0.0;
                            }
                            one *= joined;
                        } else if (std::min(f, o) >= 1) {
                            if (alone && since < 0.13 && std::min(f, o) >= 2) // the outer fingers in a hurry
                                one = 15.0 * (0.13 - since) * (std::min(f, o) == 3 ? 1.5 : 1.0);
                            // Two long fingers open by a third between neighbours; a fourth is the thumb's.
                            one += 1.6 * std::max(0.0f, std::fabs(d) - std::fabs(kRest[f] - kRest[o]) - 1.05f) * joined;
                        }
                        passing = alone ? passing + one : std::max(passing, 0.45 * one);
                    }
                cost += passing;
            } else {
                s.grip.at = (float) middle;
                cost += shapeOf(x, s.fingers.data(), count, s.grip.at);
            }
            // Two hands do not sit in the same place: the thumb next to the other one's.
            cost += 0.30 * std::clamp(beside + 0.9f - (s.grip.at + kRest[0]), 0.0f, 5.0f);
            s.grip.begun = true;
            s.grip.when = start;
            s.grip.struck = (std::uint8_t) set;
            s.grip.low = again ? g.low : low;
            s.grip.high = again ? g.high : high;
            for (int i = 0; i < count; ++i) {
                const auto f = (std::size_t) s.fingers[(std::size_t) i];
                const Note& note = chord[(std::size_t) i];
                s.grip.x[f] = x[i];
                s.grip.key[f] = note.key;
                s.grip.end[f] = note.end < note.start ? kDown : note.end;
            }
            s.cost = from[p].cost + cost;
            to.push_back(s);
        }
    }
    std::sort(to.begin(), to.end(), [](const Step& a, const Step& b) { return a.cost < b.cost; });
    // Of two that leave the hand alike, the better is enough: the beam holds what differs.
    const auto alike = [start](const Grip& a, const Grip& b) {
        if (a.struck != b.struck || std::fabs(a.at - b.at) > 0.4f)
            return false;
        for (std::size_t f = 0; f < 5; ++f) {
            const bool struck = (a.struck >> f & 1) != 0, downA = a.end[f] > start + 0.03, downB = b.end[f] > start + 0.03;
            if (struck ? a.key[f] != b.key[f] : downA != downB || (downA && a.key[f] != b.key[f]))
                return false;
        }
        return true;
    };
    std::size_t kept = 0;
    for (std::size_t i = 0; i < to.size() && kept < width; ++i) {
        const bool known = std::any_of(to.begin(), to.begin() + (std::ptrdiff_t) kept, [&](const Step& s) { return alike(s.grip, to[i].grip); });
        if (!known) {
            if (kept != i)
                to[kept] = to[i];
            ++kept;
        }
    }
    to.resize(kept);
}

/// A finger's time on its key. It leaves in time for the next one: the same key must come up first, and a hand that
/// strikes it again rises with it (from half of the time there is, at most a quarter of a second); another key, the
/// sooner the farther. And one that cannot stay down while others play goes before them.
void HandPlan::leaves(Fingered& n, double nextStart, float nextX, bool sameKey) const
{
    const double between = nextStart - n.start, far = std::fabs(nextX - n.x);
    const double before = sameKey ? letGoBefore(between) : std::min(0.050 + 0.022 * far, 0.50 * between);
    if (n.end < n.start || n.end > nextStart - before)
        n.end = std::max(n.start + (sameKey ? heldAtLeast(between) : std::min(0.05, 0.5 * between)), nextStart - before);
}

void HandPlan::place(const Note* notes, int count, const std::array<std::int8_t, 12>& fingers)
{
    for (int i = 0; i < count; ++i) {
        const Note& n = notes[i];
        const auto f = (std::size_t) fingers[(std::size_t) std::min(i, 11)];
        const float x = (float) side * keyX(n.key);
        auto& own = byFinger[f];
        if (!own.empty())
            if (Fingered& before = done[own.back()]; before.start < n.start - 1e-4)
                leaves(before, n.start, x, before.key == n.key);
        done.push_back({ n.start, n.end, x, 0.0f, std::pow((float) n.velocity / 127.0f, 1.4f), n.key, (std::uint8_t) f, isBlack(n.key), n.end });
        own.push_back(done.size() - 1);
    }
    // The other fingers still down: those that cannot stay while these play go, the sooner the farther the hand does.
    const std::size_t first = done.size() - (std::size_t) count;
    for (std::size_t f = 0; f < 5; ++f) {
        if (byFinger[f].empty() || byFinger[f].back() >= first)
            continue;
        Fingered& held = done[byFinger[f].back()];
        const double start = done[first].start;
        if (held.end >= held.start && held.end < start - 0.12)
            continue;
        float past = -9.0f;
        for (std::size_t i = first; i < done.size(); ++i)
            past = std::max(past, pastHolding(f, held.x, done[i].finger, done[i].x));
        if (past <= 0.0f)
            continue;
        // (tied to the next note as long as the hand's way there allows)
        const double before = past < 1.2f ? 0.012 : std::min(0.40, 0.055 + 0.036 * (double) past);
        if (held.end < held.start || held.end > start - before)
            held.end = std::max(held.start + std::min(0.05, 0.5 * (start - held.start)), start - before);
    }
}

float HandPlan::besideAt(const std::vector<Note>& notes, double time) const
{
    float nearest = -1000.0f;
    int far = 0; // (those struck long ago and still held are few)
    for (auto it = std::upper_bound(notes.begin(), notes.end(), time + 0.08, [](double t, const Note& n) { return t < n.start; }); it != notes.begin() && far < 64;) {
        const Note& n = *--it;
        ++far;
        if ((n.hand == Hand::right) != (side > 0) && (n.end < n.start || n.end > time - 0.08))
            nearest = std::max(nearest, (float) side * keyX(n.key));
    }
    return nearest;
}

void HandPlan::set(const std::vector<Note>& notes)
{
    clear();
    std::vector<Note> mine;
    for (const Note& n : notes)
        if ((n.hand == Hand::right) == (side > 0) && n.key >= 21 && n.key <= 108)
            mine.push_back(n);
    std::vector<std::vector<Note>> chords;
    struct Choice { int parent; std::array<std::int8_t, 12> fingers; };
    std::vector<std::vector<Choice>> steps;
    std::vector<Step> now(1), next;
    std::vector<Note> later;
    for (std::size_t i = 0; i < mine.size() || !later.empty();) {
        std::vector<Note> chord;
        if (!later.empty())
            chord.swap(later);
        else {
            for (const std::size_t first = i; i < mine.size() && (i == first || together(mine[first].start, mine[i - 1].start, mine[i].start)); ++i)
                chord.push_back(mine[i]);
            std::sort(chord.begin(), chord.end(), [this](const Note& a, const Note& b) { return side * a.key < side * b.key; });
            chord.erase(std::unique(chord.begin(), chord.end(), [](const Note& a, const Note& b) { return a.key == b.key; }), chord.end());
        }
        // More than a hand takes at once: it is broken, the bass first, where it is the widest open.
        if (!atOnce(chord, side)) {
            const auto open = [&](std::size_t k) { return std::fabs(keyX(chord[k].key) - keyX(chord[k - 1].key)); };
            std::size_t at = 1;
            for (std::size_t k = 2; k < chord.size(); ++k)
                if (side > 0 ? open(k) > open(at) : open(k) >= open(at))
                    at = k;
            const auto cut = chord.begin() + (std::ptrdiff_t) at, from = side > 0 ? cut : chord.begin(), to = side > 0 ? chord.end() : cut;
            later.assign(from, to);
            chord.erase(from, to);
            double first = chord.front().start;
            for (const Note& n : chord)
                first = std::max(first, n.start);
            const double after = std::min(kBroken, i < mine.size() ? 0.45 * (mine[i].start - first) : kBroken);
            for (Note& n : later) {
                n.start = std::max(n.start, first + after);
                n.end = n.end < n.start - after ? n.end : std::max(n.end, n.start + 0.04);
            }
        }
        choose(chord, now, next, besideAt(notes, chord.front().start));
        std::swap(now, next);
        steps.emplace_back();
        for (const Step& s : now)
            steps.back().push_back({ s.parent, s.fingers });
        chords.push_back(std::move(chord));
    }
    std::vector<int> best(steps.size());
    for (std::size_t i = steps.size(); i-- > 0;)
        best[i] = i + 1 == steps.size() ? 0 : steps[i + 1][(std::size_t) best[i + 1]].parent;
    done.reserve(mine.size());
    // A file need not be playable: what comes sooner than an arm can be there (a bass and the chord far above it, at once) waits for
    // the hand, a little.
    std::array<float, 2> was {};
    double struck = 0.0;
    for (std::size_t i = 0; i < steps.size(); ++i) {
        std::vector<Note>& chord = chords[i];
        const auto& fingers = steps[i][(std::size_t) best[i]].fingers;
        const auto starts = [](const std::vector<Note>& c) {
            const auto [first, last] = std::minmax_element(c.begin(), c.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
            return std::array { first->start, last->start };
        };
        float x[12] {};
        const int count = (int) std::min<std::size_t>(chord.size(), 12);
        for (int k = 0; k < count; ++k)
            x[k] = (float) side * keyX(chord[(std::size_t) k].key);
        std::array<float, 2> is = placesFor(x, fingers.data(), count);
        if (is[0] > is[1])
            is.fill(0.5f * (is[0] + is[1]));
        if (i > 0) {
            const double late = std::min({ kLatest, struck + timeFor(std::max(is[0] - was[1], was[0] - is[1])) - starts(chord)[0],
                                           i + 1 < steps.size() ? 0.45 * (starts(chords[i + 1])[0] - starts(chord)[1]) : kLatest });
            for (Note& n : chord)
                if (late > 0.0) {
                    n.start += late;
                    n.end = std::max(n.end, n.start + 0.04);
                }
        }
        was = is;
        struck = starts(chord)[1];
        place(chord.data(), (int) chord.size(), fingers);
    }
    for (Fingered& n : done)
        n.asked = n.end;
    gesture();
}

/// Nobody knows what a player will do next, but a hand is held for what most often comes: what came the last time, if this
/// passage has been heard; the line that goes on, the more surely the longer it has, in its key or on its chord; or the line
/// that turns back. As far as the other hand (`beside`).
std::vector<HandPlan::Guess> HandPlan::guesses(const std::vector<Note>& chord, float beside) const
{
    const std::size_t ahead = chord.size() > 1 ? 4 : 8; // strokes
    std::vector<Guess> all;
    const double start = chord.front().start;
    double rest = 1.0; // what is left for the others

    // The strokes heard, the latest last: from which note of `done`.
    std::vector<std::size_t> from;
    for (std::size_t i = done.size() > 120 ? done.size() - 120 : 0; i < done.size(); ++i)
        if (from.empty() || done[i].start - done[from.back()].start >= kChord)
            from.push_back(i);
    const std::size_t heard = from.size();
    const auto size = [&](std::size_t i) { return i == heard ? chord.size() : (i + 1 < heard ? from[i + 1] : done.size()) - from[i]; };
    const auto key = [&](std::size_t i, std::size_t n) { return i == heard ? chord[n].key : done[from[i] + n].key; };
    const auto when = [&](std::size_t i) { return i == heard ? start : done[from[i]].start; };
    const auto same = [&](std::size_t i, std::size_t j) {
        bool is = size(i) == size(j);
        for (std::size_t n = 0; is && n < size(i); ++n)
            is = key(i, n) == key(j, n);
        return is;
    };
    // The key it is in: the scale, major, harmonic or melodic, that has the most of what was heard lately; of several, the plainest.
    int times[12] {};
    for (const Note& n : chord)
        ++times[n.key % 12];
    for (std::size_t i = done.size(); i-- > 0 && done.size() - i <= 24 && done[i].start > start - 6.0;)
        ++times[done[i].key % 12];
    constexpr int scales[3] = { 0b101010110101, 0b100110101101, 0b101010101101 };
    constexpr int fifths[12] = { 0, 5, 7, 10, 2, 3, 9, 8, 4, 1, 11, 6 };
    int most = -1, in = 0; // (the keys of its scale, a bit each)
    for (const int scale : scales)
        for (const int first : fifths) {
            const int tonic = scale == scales[0] ? first : (first + 9) % 12, now = (scale << tonic | scale >> (12 - tonic)) & 0xfff;
            int sum = 0;
            for (int k = 0; k < 12; ++k)
                sum += (now >> k & 1) != 0 ? times[k] : 0;
            if (sum > most) {
                most = sum;
                in = now;
            }
        }
    const auto next = [](int note, int by, int keys) {
        do
            note += by;
        while ((keys >> ((note + 12) % 12) & 1) == 0);
        return note;
    };
    // The passage that ended as this one does, the longest and the latest: to the key, or higher or lower, its shape the same.
    const auto alike = [&](std::size_t i, std::size_t j) { // (the way from the stroke before)
        if (size(i) != size(j) || size(i - 1) != size(j - 1))
            return false;
        const int a = key(i, 0) - key(i - 1, 0), b = key(j, 0) - key(j - 1, 0);
        return (a > 0) == (b > 0) && (a < 0) == (b < 0) && std::abs(a - b) <= (std::max(std::abs(a), std::abs(b)) > 5 ? 2 : 1);
    };
    std::size_t longest = 0, at = 0;
    bool exact = false;
    for (std::size_t j = heard; j-- > 0;) {
        std::size_t to = 0, shape = 0;
        while (to < 12 && to <= j && same(j - to, heard - to))
            ++to;
        while (shape < 12 && shape < j && alike(j - shape, heard - shape))
            ++shape;
        const bool is = to >= 3;
        const std::size_t length = is ? to + 2 : shape;
        if (length > longest) {
            longest = length;
            at = j;
            exact = is;
        }
    }
    if (longest >= 4) {
        Guess again;
        // (how often it did go on so, by its length, in the 22 pieces of the library)
        again.likely = exact ? std::min(0.90, 0.55 + 0.07 * (double) (longest - 5)) : std::min(0.53, 0.35 + 0.025 * (double) (longest - 4));
        again.keep = exact ? 0.95 : 0.90;
        const int higher = exact ? 0 : key(heard, 0) - key(at, 0);
        double time = start;
        for (std::size_t k = 0; k < ahead; ++k) { // (what goes round, round again)
            const std::size_t i = at + 1 + k % (heard - at);
            time += std::clamp(when(i) - when(i - 1), 0.04, 0.6);
            std::vector<Note> stroke;
            for (std::size_t n = 0; n < size(i); ++n) {
                int now = key(i, n) + higher * (1 + (int) (k / (heard - at)));
                if (higher != 0 && (in >> ((now + 120) % 12) & 1) == 0)
                    now += (in >> ((now + 121) % 12) & 1) != 0 ? 1 : -1;
                if (now >= 21 && now <= 108)
                    stroke.push_back({ time, time + 0.1, (std::uint8_t) now, chord[0].velocity, chord[0].hand });
            }
            if (stroke.empty())
                break;
            again.strokes.push_back(std::move(stroke));
        }
        if (!again.strokes.empty()) {
            rest -= again.likely;
            all.push_back(std::move(again));
        }
    }
    if (chord.size() > 1)
        return all;

    // The line that comes to this note, the latest first: notes one by one, all up or all down.
    int line[6] { chord[0].key };
    std::size_t count = 1;
    double each = 0.2;
    for (std::size_t i = heard; i-- > 0 && count < 6; ++count) {
        const int by = line[count - 1] - key(i, 0);
        const double gap = when(i + 1) - when(i);
        if (size(i) > 1 || by == 0 || std::abs(by) > 6 || gap > 0.7 || (count > 1 && (by > 0) != (line[0] > line[1])))
            break;
        if (count == 1)
            each = gap;
        line[count] = key(i, 0);
    }
    if (count == 1 && heard > 0 && size(heard - 1) == 1 && key(heard - 1, 0) == line[0]) // (the same key, again and again)
        return all;
    const int by = count > 1 ? (line[0] > line[1] ? 1 : -1) : side;
    const bool chromatic = count > 2 && std::abs(line[0] - line[1]) == 1 && std::abs(line[1] - line[2]) == 1;
    // On a chord: its own notes, an octave after the other; of two notes, the third one is guessed.
    int notes = 0;
    if (count > 1 && std::abs(line[0] - line[1]) > 2 && (count == 2 || std::abs(line[1] - line[2]) > 2)) {
        for (std::size_t i = 0; i < std::min<std::size_t>(count, 4); ++i)
            notes |= 1 << line[i] % 12;
        if (count == 2)
            notes |= 1 << next(next(line[0], by, in), by, in) % 12;
    }
    const auto walk = [&](int way, std::size_t strokes, double likely) {
        Guess guess;
        guess.likely = likely;
        guess.way = side * way;
        guess.keep = 0.96;
        int k = line[0];
        for (std::size_t i = 1; i <= strokes; ++i) {
            const int leap = notes != 0 ? next(k, way, notes) : k;
            k = chromatic ? k + way : notes != 0 && std::abs(leap - k) < 6 ? leap : next(k, way, in);
            if (k < 21 || k > 108 || (float) side * keyX(k) < beside + 0.5f)
                break;
            guess.strokes.push_back({ { start + each * (double) i, start + each * (double) (i + 1), (std::uint8_t) k, chord[0].velocity, chord[0].hand } });
        }
        if (!guess.strokes.empty())
            all.push_back(std::move(guess));
    };
    // How surely it goes on after so many notes, by steps or on a chord. In the library's pieces, one time in two after two or
    // three, two in three after four steps, four in five from the fifth on; steps are given more here, a scale begun being worth
    // the thumb's passing in time.
    constexpr double on[2][7] = { { 0, 0.50, 0.50, 0.62, 0.86, 0.92, 0.95 }, { 0, 0.50, 0.50, 0.55, 0.60, 0.85, 0.90 } };
    const double goes = on[notes != 0 ? 1 : 0][count];
    walk(by, count > 2 ? ahead : count + 1, rest * goes);
    walk(-by, count > 1 ? 3 : 2, rest * (1.0 - goes));
    return all;
}

void HandPlan::add(const Note* notes, int count, float beside)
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
        gripNow = gripBefore;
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
    std::vector<Step> from(1), to;
    from[0].grip = gripNow;
    // Nobody knows when a key still down will be let go. In a line, the one before comes up as the next goes down: legato.
    const double start = chord.front().start;
    constexpr double kSoon = 1e-6; // (which tells it from one that had to go)
    const auto soon = [&](Grip& g, double until) {
        for (double& end : g.end)
            if (end >= kDown && &end - g.end.data() == std::countr_zero(g.struck) && std::has_single_bit(g.struck))
                end = until + kSoon;
    };
    if (chord.size() == 1 && start - gripNow.when < 0.6)
        soon(from[0].grip, start);
    choose(chord, from, to, beside);
    if (to.empty())
        return;
    // The choice is the one that costs the least with what may come after it.
    std::size_t best = 0;
    if (const std::vector<Guess> may = guesses(chord, beside); !may.empty()) {
        double least = 1e18;
        const double worst = to[0].cost + (chord.size() > 1 ? 3.0 : 7.0); // (no guess is worth more)
        std::vector<Step> now, later;
        for (std::size_t i = 0; i < to.size() && to[i].cost < std::min(least, worst); ++i) {
            double cost = to[i].cost;
            for (const Guess& guess : may) {
                now.assign(1, to[i]);
                now[0].cost = 0.0;
                soon(now[0].grip, guess.strokes[0][0].start);
                double weight = 1.0;
                for (const std::vector<Note>& stroke : guess.strokes) {
                    choose(stroke, now, later, beside);
                    weight *= guess.keep; // (the less the farther)
                    for (Step& s : later) {
                        const double before = now[(std::size_t) s.parent].cost;
                        s.cost = before + weight * (s.cost - before);
                    }
                    now.swap(later);
                }
                double after = 1e18;
                for (const Step& s : now) { // (and further on: the fingers it has left before the thumb must pass)
                    const int used = guess.way == 0 ? 0 : guess.way > 0 ? s.fingers[0] : 4 - s.fingers[0];
                    after = std::min(after, s.cost + weight * kPerFinger * used);
                }
                cost += guess.likely * after;
            }
            if (cost < least) {
                least = cost;
                best = i;
            }
        }
    }
    gripBefore = gripNow;
    gripNow = to[best].grip;
    for (std::size_t f = 0; f < 5; ++f) // (still down, for all we know: until it is let go, another finger plays what follows)
        if (gripBefore.end[f] >= kDown && gripNow.end[f] == start + kSoon)
            gripNow.end[f] = kDown;
    lastChord = done.size();
    place(chord.data(), (int) chord.size(), to[best].fingers);
    land(lastChord);
}

void HandPlan::release(std::uint8_t key, double start, double end)
{
    for (std::size_t i = done.size(); i-- > 0;)
        if (done[i].key == key && std::fabs(done[i].start - start) < 1e-4) { // (the key may have been struck again since)
            if (done[i].end < done[i].start)
                done[i].end = std::max(end, done[i].start);
            done[i].asked = std::max(end, done[i].start);
            const std::size_t f = done[i].finger;
            const auto& own = byFinger[f];
            for (const auto& [grip, before] : { std::pair { &gripNow, done.size() }, std::pair { &gripBefore, lastChord } })
                if (const auto next = std::lower_bound(own.begin(), own.end(), before); next != own.begin() && *(next - 1) == i)
                    grip->end[f] = std::min(grip->end[f], end);
            return;
        }
}

} // namespace pf::stage
