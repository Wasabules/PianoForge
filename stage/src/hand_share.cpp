// SPDX-License-Identifier: AGPL-3.0-or-later

// Which hand takes each note of a piece known whole (hands.hpp): the sequence of choices, chord after chord, that costs
// two hands the least (obs/src/hand_share.hpp says what each costs), the best of them carried along together.
#include "hands.hpp"

#include "hand_share.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace pf::stage {

namespace {

constexpr std::size_t kBeam = 48;
constexpr float kLoose = 1.5f; // how firmly a note is its staff's hand's, where the hands would cross

/// Notes struck together, the lowest first, each key once.
struct Chord {
    std::vector<pfobs::TwoHands::Struck> keys;
    std::vector<std::size_t> of; // (the note of each key)
    std::size_t from, to;
    double start;
};

std::vector<Chord> chordsOf(const std::vector<Note>& notes, const std::vector<float>& firmly)
{
    std::vector<Chord> chords;
    std::array<double, 128> struckAt;
    struckAt.fill(-100.0);
    for (std::size_t i = 0; i < notes.size();) {
        Chord c;
        c.from = i;
        c.start = notes[i].start;
        for (; i < notes.size() && (i == c.from || together(c.start, notes[i - 1].start, notes[i].start)); ++i)
            c.of.push_back(i);
        c.to = i;
        std::stable_sort(c.of.begin(), c.of.end(), [&](std::size_t a, std::size_t b) { return notes[a].key < notes[b].key; });
        c.of.erase(std::unique(c.of.begin(), c.of.end(), [&](std::size_t a, std::size_t b) { return notes[a].key == notes[b].key; }), c.of.end());
        for (std::size_t k : c.of) {
            const Note& n = notes[k];
            const float firm = k < firmly.size() ? firmly[k] : 0.0f;
            c.keys.push_back({ n.key, n.end < n.start ? pfobs::TwoHands::kHeld : n.end, struckAt[n.key & 127], firm > 0.0f ? (n.hand == Hand::left ? pfobs::kLeftHand : pfobs::kRightHand) : pfobs::kNoHand, firm });
            struckAt[n.key & 127] = c.start;
        }
        chords.push_back(std::move(c));
    }
    return chords;
}

/// The `lower` lowest keys of a chord to the left hand, the others to the right one; or, `crossed`, the other way round.
struct Share { int lower = 0; bool crossed = false; };

bool isLeft(const Share& s, int key) noexcept { return (key < s.lower) != s.crossed; }

/// A chord as it is written, if its two parts are not one among the other: the share that gives the fewest of its notes to
/// the wrong hand, and how many.
Share asWritten(const Chord& c, const std::vector<Note>& notes, int& wrong)
{
    const int count = (int) c.keys.size();
    Share best;
    wrong = count + 1;
    for (const bool crossed : { false, true })
        for (int lower = crossed ? 1 : 0; lower <= (crossed ? count - 1 : count); ++lower) {
            int others = 0;
            for (int i = 0; i < count; ++i)
                others += isLeft({ lower, crossed }, i) != (notes[c.of[(std::size_t) i]].hand == Hand::left) ? 1 : 0;
            if (others < wrong && (!crossed || others == 0)) {
                wrong = others;
                best = { lower, crossed };
            }
        }
    return best;
}

/// The least costly sequence of shares, and what it costs. Hands cross within a chord only where they are written so.
double cheapest(const std::vector<Chord>& chords, const std::vector<Note>& notes, std::size_t beam, bool written, std::vector<Share>& shares)
{
    struct State { pfobs::TwoHands hands {}; double cost = 0; int parent = -1; Share share {}; };
    struct Choice { int parent; Share share; };
    std::vector<std::vector<Choice>> steps;
    std::vector<State> now(1), next;
    std::vector<std::size_t> order;
    for (const Chord& c : chords) {
        next.clear();
        const int count = (int) c.keys.size();
        int wrong = 1;
        const Share crossing = written ? asWritten(c, notes, wrong) : Share {};
        for (std::size_t p = 0; p < now.size(); ++p) {
            const auto with = [&](const Share& share) {
                State s = now[p];
                s.parent = (int) p;
                s.share = share;
                s.cost += s.hands.take(c.keys.data(), count, share.lower, c.start, share.crossed);
                next.push_back(std::move(s));
            };
            for (int lower = 0; lower <= count; ++lower)
                if (count > 10 || std::max(lower, count - lower) <= 5) // (five fingers a hand, as long as there are enough)
                    with({ lower, false });
            if (crossing.crossed)
                with(crossing);
        }
        order.resize(next.size()); // (their places, they are heavy to move about)
        std::iota(order.begin(), order.end(), std::size_t { 0 });
        std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return next[a].cost < next[b].cost; });
        now.clear();
        for (const std::size_t k : order) { // of two that leave the hands in the same places, the better is enough
            const State& s = next[k];
            const bool known = std::any_of(now.begin(), now.end(), [&](const State& o) {
                return o.share.lower == s.share.lower && o.share.crossed == s.share.crossed && std::fabs(o.hands.placeOf(0) - s.hands.placeOf(0)) < 0.75
                    && std::fabs(o.hands.placeOf(1) - s.hands.placeOf(1)) < 0.75;
            });
            if (!known)
                now.push_back(s);
            if (now.size() >= beam)
                break;
        }
        steps.emplace_back();
        for (const State& s : now)
            steps.back().push_back({ s.parent, s.share });
    }
    shares.assign(chords.size(), {});
    int best = 0;
    for (std::size_t i = steps.size(); i-- > 0;) {
        shares[i] = steps[i][(std::size_t) best].share;
        best = steps[i][(std::size_t) best].parent;
    }
    return now.front().cost;
}

} // namespace

float twoHandsIn(const std::vector<Note>& notes)
{
    if (std::all_of(notes.begin(), notes.end(), [&](const Note& n) { return n.hand == notes.front().hand; })) // one hand alone
        return 1.0f;
    const std::vector<Chord> chords = chordsOf(notes, {});
    pfobs::TwoHands hands(2.5); // (hands that cross are two hands)
    double written = 0.0;
    for (const Chord& c : chordsOf(notes, std::vector<float>(notes.size(), 2.0f))) {
        int wrong = 0;
        const Share share = asWritten(c, notes, wrong);
        written += hands.take(c.keys.data(), (int) c.keys.size(), share.lower, c.start, share.crossed);
    }
    std::vector<Share> shares;
    const double free = cheapest(chords, notes, 8, false, shares), more = (written - free) / (free + 0.6 * (double) chords.size());
    // (the 18 pieces of the library in two staves: at most 0.3; the same, their tune in one part and the rest in the other, or
    // their bass and the rest: from 0.96 to 10, but for a piece that has a single voice in each hand)
    const auto x = (float) std::clamp((more - 0.5) / 0.4, 0.0, 1.0);
    return 1.0f - x * x * (3.0f - 2.0f * x);
}

/// Where a hand would play among the other's notes, or past them, neither is the staff's any more than a voice's: one plays it
/// all, or each takes what is on its side, if that is simpler than to go over the other.
std::vector<float> loosened(const std::vector<Note>& notes, std::vector<float> firmly)
{
    constexpr double kAtOnce = 0.32, kAbout = 0.45; // seconds: hands are still there; and what goes with it
    constexpr int kPast = 3;                         // semitones: closer, they are side by side
    std::vector<std::pair<double, double>> knots;
    for (std::size_t i = 0; i < notes.size(); ++i)
        for (std::size_t k = i + 1; k < notes.size() && notes[k].start < notes[i].start + 1.5; ++k) {
            const Note &a = notes[i], &b = notes[k];
            const bool there = b.start < a.start + kAtOnce || a.end < a.start || b.start < std::min(a.end, a.start + 1.5) + 0.10;
            if (a.hand == b.hand || !there || (a.hand == Hand::left ? a.key - b.key : b.key - a.key) < kPast)
                continue;
            if (knots.empty() || a.start - kAbout > knots.back().second)
                knots.push_back({ a.start - kAbout, b.start + kAbout });
            else
                knots.back().second = std::max(knots.back().second, b.start + kAbout);
        }
    std::size_t k = 0;
    for (std::size_t i = 0; i < notes.size(); ++i) {
        for (; k < knots.size() && knots[k].second < notes[i].start; ++k) {}
        if (k < knots.size() && notes[i].start >= knots[k].first && i < firmly.size())
            firmly[i] = std::min(firmly[i], kLoose);
    }
    return firmly;
}

void shareOut(std::vector<Note>& notes, const std::vector<float>& given)
{
    const std::vector<float> firmly = loosened(notes, given);
    const std::vector<Chord> chords = chordsOf(notes, firmly);
    std::vector<Share> shares;
    cheapest(chords, notes, kBeam, std::any_of(firmly.begin(), firmly.end(), [](float f) { return f > 0.0f; }), shares);
    for (std::size_t i = 0; i < chords.size(); ++i) {
        const Chord& c = chords[i];
        for (std::size_t k = c.from; k < c.to; ++k) { // (two notes of a key at once are one hand's)
            const auto at = std::find_if(c.of.begin(), c.of.end(), [&](std::size_t o) { return notes[o].key == notes[k].key; }) - c.of.begin();
            notes[k].hand = isLeft(shares[i], (int) at) ? Hand::left : Hand::right;
        }
    }
}

} // namespace pf::stage
