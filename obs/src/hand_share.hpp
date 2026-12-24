// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

// Which hand plays which key: what it costs a pianist's two hands to take a chord between them, after what they have just
// done. One chord at a time, the choice made at once, for what is played live (HandEstimator, overlay.hpp); over a piece
// known whole, the sequence of choices that costs the least (the 3D piano's hand_share.cpp).
//
// The weights are those that best give the notes of the MIDI library's 18 pieces in two staves back to the hand whose staff
// they are written on, the staves hidden: 91.8 % of them when the piece is known, 90.1 % as they come (a hand that only takes
// what is nearest to it: 86 %). What is left is mostly what two pianists would not share alike.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace pfobs {

enum Hand : int { kNoHand = 0, kLeftHand = 1, kRightHand = 2 };

class TwoHands {
public:
    static constexpr double kHeld = 1e12; // the end of a key still down
    /// A key of a chord: when it comes up, when it was struck last (seconds), whose hand it is written for, if it is, and
    /// how firmly.
    struct Struck {
        int key = 60;
        double end = kHeld, before = -100.0;
        int written = kNoHand;
        double firmly = 0.0;
    };

    /// `asWritten`: what it costs at most to be over the other hand, where it is written so.
    explicit TwoHands(double asWritten_ = 9.0) : asWritten(asWritten_) { reset(); }
    void reset()
    {
        for (One& h : hands)
            h = {};
        hands[0].place = 48.0;
        hands[1].place = 72.0;
        ofTheRight = {};
    }

    /// The `lower` lowest of these keys (ascending, `count` of them) to the left hand, the others to the right one, at
    /// `time`: what it costs. They are taken. `crossed`: the lowest to the right hand, the others to the left one, over it.
    double take(const Struck* keys, int count, int lower, double time, bool crossed = false)
    {
        const One left = hands[0], right = hands[1];
        const int lows = crossed ? 1 : 0;
        double cost = play(lows, lows == 0 ? right : left, keys, lower, time) + play(1 - lows, lows == 0 ? left : right, keys + lower, count - lower, time);
        bool own = true; // each hand what is written for it
        for (int i = 0; i < count; ++i)
            own = own && keys[i].firmly > 0.0 && keys[i].written == ((i >= lower) != crossed ? kRightHand : kLeftHand);
        const double elbows = 0.20 * std::max(0.0, 6.5 - (hands[1].place - hands[0].place)); // one against the other (not "near": Windows' headers have that one)
        cost += own ? std::min(elbows, 1.0) : elbows;
        if (crossed)
            cost += 2.0;
        if (count >= 4)
            cost += 0.18 * std::abs(count - 2 * lower); // a full chord is both hands'
        for (int i = 0; i < count; ++i) {
            const bool toTheRight = (i >= lower) != crossed;
            // What a hand did a moment ago it does again.
            std::uint64_t& keysOf = ofTheRight[(std::size_t) (keys[i].key >> 6 & 1)];
            const std::uint64_t key = std::uint64_t { 1 } << (keys[i].key & 63);
            if (toTheRight != ((keysOf & key) != 0))
                cost += 0.6 * std::exp(-std::max(0.0, time - keys[i].before) / 2.5);
            keysOf = toTheRight ? keysOf | key : keysOf & ~key;
            if (keys[i].written != kNoHand && (keys[i].written == kRightHand) != toTheRight)
                cost += keys[i].firmly;
        }
        return cost;
    }
    /// The least costly way to take them, taken: how many go to the left hand.
    int takeBest(const Struck* keys, int count, double time)
    {
        TwoHands best = *this;
        double least = 1e18;
        int chosen = 0;
        for (int lower = std::max(0, count > 10 ? count / 2 : count - 5); lower <= (count > 10 ? count / 2 : std::min(count, 5)); ++lower) {
            TwoHands so = *this;
            const double cost = so.take(keys, count, lower, time);
            if (cost < least) {
                least = cost;
                best = so;
                chosen = lower;
            }
        }
        *this = best;
        return chosen;
    }
    /// A key came up.
    void release(int key, double time)
    {
        for (One& h : hands)
            for (int i = 0; i < h.count; ++i)
                if (h.keys[(std::size_t) i].key == key)
                    h.keys[(std::size_t) i].end = std::min(h.keys[(std::size_t) i].end, time);
    }
    /// About where a hand is (0 the left one): a key.
    double placeOf(int hand) const noexcept { return hands[(std::size_t) hand].place; }

private:
    struct Key {
        int key = 0;
        double end = 0.0, start = 0.0;
        /// Down at `time`, or let go since that. One that has been down for long says nothing any more of where the hand is: the
        /// pedal holds it, or nobody heard it come up.
        bool about(double time, double since) const noexcept { return end > since && time - start < 5.0; }
    };
    struct One {
        double place = 60.0, last = -100.0;
        std::array<Key, 6> keys {};    // struck lately, or held
        int count = 0;
        int lowest = 0, highest = 0;   // of its last strike
        bool visiting = false;         // which was written for the other hand
    };

    double play(int which, const One& other, const Struck* keys, int count, double time)
    {
        if (count <= 0)
            return 0.0;
        One& hand = hands[(std::size_t) which];
        const int low = keys[0].key, high = keys[count - 1].key;
        const double middle = 0.5 * (low + high), since = std::max(0.0, time - hand.last);
        // Carried: five semitones about its place are under its fingers, those past them ask it to move, the more in a hurry.
        constexpr double kUnder = 6.0;
        const double out = std::max({ 0.0, high - (hand.place + kUnder), (hand.place - kUnder) - low });
        double cost = out * (0.12 + 0.12 / (0.15 + since)) + 0.03 * std::fabs(middle - hand.place);
        // (no arm goes faster than that, at some 30 m/s^2: what the other hand has time to go over for is not for this one)
        const bool theirs = std::any_of(keys, keys + count, [which](const Struck& k) { return k.written == 2 - which && k.firmly > 0.0; });
        const double tooFast = theirs || hand.visiting ? 0.5 * std::max(0.0, out - 550.0 * std::max(0.0, since - 0.04) * std::max(0.0, since - 0.04)) : 0.0;
        // Spread, with what it still holds.
        int lowest = low, highest = high;
        for (int i = 0; i < hand.count; ++i)
            if (const Key& k = hand.keys[(std::size_t) i]; k.about(time, time + 0.04)) {
                lowest = std::min(lowest, k.key);
                highest = std::max(highest, k.key);
            }
        const auto spread = [](int span) { return 0.30 * std::max(0, span - 12) + 3.8 * std::max(0, span - 15); };
        double stretched = spread(highest - lowest) - spread(high - low);
        // (what it holds, it can let go. And what is written for it is no less its own for being far, nor for what it would have
        // to let go: some pieces are made of leaps, and the pedal is there)
        const bool own = std::all_of(keys, keys + count, [which](const Struck& k) { return k.written == which + 1 && k.firmly > 0.0; });
        stretched = std::min(stretched, own ? 3.0 : 8.0);
        if (own)
            cost = std::min(cost, 3.0);
        cost += tooFast;
        cost += spread(high - low) + stretched;
        cost += 0.25 * std::max(0, count - 3) + 8.0 * std::max(0, count - 5);
        // Over the other one, among the keys it holds or has just left.
        int over = -1;
        for (int i = 0; i < other.count; ++i)
            if (const Key& k = other.keys[(std::size_t) i]; k.about(time, time - kJustNow))
                over = std::max(over, which == 0 ? high - k.key : k.key - low);
        if (over >= 0) // (well past it, as written, it is free again: only its arm goes over)
            cost += own ? std::min(0.5 + 1.05 * over, std::max(2.5, asWritten - (asWritten - 2.5) * std::max(0, over - 14) / 7.0)) : 0.5 + 1.05 * over;
        cost += 0.05 * std::max(0.0, which == 0 ? middle - 60.0 : 60.0 - middle); // on the other's side of the keyboard
        // A line stays in the hand that began it.
        const auto nearest = [&](const One& of) {
            int d = 99;
            for (int i = 0; time - of.last < 0.34 && i < count; ++i)
                d = std::min({ d, std::abs(keys[i].key - of.lowest), std::abs(keys[i].key - of.highest) });
            return d;
        };
        if (const int away = nearest(other); away <= 4 && away < nearest(hand))
            cost += 0.58;

        // As it is after: moved as little as covers these keys, and some of the way to their middle.
        One next;
        for (int i = 0; i < hand.count; ++i)
            if (hand.keys[(std::size_t) i].about(time, time - kJustNow))
                next.keys[(std::size_t) next.count++] = hand.keys[(std::size_t) i];
        for (int i = 0; i < count; ++i) {
            if (next.count == (int) next.keys.size())
                *std::min_element(next.keys.begin(), next.keys.end(), [](const Key& a, const Key& b) { return a.end < b.end; }) = { keys[i].key, keys[i].end, time };
            else
                next.keys[(std::size_t) next.count++] = { keys[i].key, keys[i].end, time };
        }
        const double covers = std::clamp(hand.place, high - kUnder, std::max(high - kUnder, low + kUnder));
        next.place = covers + 0.35 * (middle - covers);
        next.last = time;
        next.visiting = theirs;
        next.lowest = low;
        next.highest = high;
        hand = next;
        return cost;
    }

    static constexpr double kJustNow = 0.30; // seconds a key let go still counts as the hand's

    double asWritten;
    std::array<One, 2> hands {};
    std::array<std::uint64_t, 2> ofTheRight {}; // the keys the right hand struck last, a bit each
};

} // namespace pfobs
