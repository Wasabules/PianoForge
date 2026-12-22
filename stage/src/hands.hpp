// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "scene.hpp"

#include <array>
#include <vector>

namespace pf::stage {

/// The virtual hands: which finger plays which note, and where a hand and its joints are at an instant.
///
/// A right hand is what is reckoned with everywhere here; the left one is a right hand on a keyboard seen in a mirror
/// (x and the keys' order turned over), turned back at the end. Lengths are the scene's, in white keys (23.5 mm): a hand
/// of 19 cm is 8 of them.

inline constexpr float kBelowForHands = 1.6f; // what the camera shows of them under the keyboard (makeCamera)

/// A note and the finger given to it: 0 the thumb, 4 the little finger.
struct Fingered {
    double start = 0.0, end = 0.0;
    float x = 0, z = 0;       // where the finger lands on the key (x as the scene's)
    float strength = 0;       // of the strike, 0 to 1
    std::uint8_t key = 0, finger = 0;
    bool black = false;
};

/// What one hand has to do: its notes, a finger to each, and the way of the hand along the keyboard between them.
///
/// The fingers are chosen as a pianist would, by the discomfort of each choice: the spans between two fingers that are
/// at ease, possible or out of reach (Parncutt et al., "An ergonomic model of keyboard fingering for melodic
/// fragments", Music Perception 1997), the thumb and the little finger on black keys, the weak fingers, the hand
/// carried about. A beam of the best sequences goes along the piece; with a beam of one, the choice is made at once and
/// never changed: a player's, whose next note nobody knows.
class HandPlan {
public:
    explicit HandPlan(Hand which = Hand::right, int beam = 16);
    void clear();
    /// All the notes of a hand (those of `which` in the list), ascending starts.
    void set(const std::vector<Note>& notes);
    /// Notes played just now, after all those given before (live).
    void add(const Note* notes, int count);
    /// A note given before was let go.
    void release(std::uint8_t key, double end);

    const std::vector<Fingered>& notes() const noexcept { return done; }
    bool empty() const noexcept { return done.empty(); }

    /// The hand's aim at an instant (seconds of the notes, which go by `rate` as fast as time): a function of the
    /// instant alone.
    struct Aim {
        float x = 0, y = 0, z = 0, open = 1; // the middle knuckle; how spread the fingers are
        std::array<Vec3, 5> tips {};         // the middle of each finger's last round
        std::array<float, 5> pressed {};     // 1: it holds its key down
        std::array<float, 5> holds {};       // the same, but let go at once: what keeps the hand by that key
        std::array<float, 5> lit {};         // the light of what it plays...
        std::array<float, 5> age {};         // ...and the seconds since it struck (large: long ago)
        float presence = 0;                  // 0: no hand there
    };
    Aim at(double now, double rate = 1.0) const;

private:
    struct Grip { // the hand's fingers as a sequence of choices has left them
        std::array<int, 5> pitch {};
        std::array<double, 5> start {}, end {};
        float x = 0;
        bool begun = false;
    };
    struct Step { Grip grip; double cost = 0; int parent = -1; std::array<std::int8_t, 12> fingers {}; };
    struct Knot { double t = 0; std::array<float, 3> at {}, slope {}; float lift = 0; }; // x, z, open; how high it flies until the next

    void choose(const std::vector<Note>& chord, const std::vector<Step>& from, std::vector<Step>& to) const;
    void place(const Note* notes, int count, const std::array<std::int8_t, 12>& fingers);
    void way(); // the knots, from the notes and their fingers

    int side; // 1: right; -1: left, seen in the mirror
    std::size_t width;
    std::vector<Fingered> done;                         // x as the hand sees it (mirrored for the left one)
    std::array<std::vector<std::size_t>, 5> byFinger;
    std::vector<Knot> knots;
    Grip last, beforeLast;                              // live: as it is, and before the last chord (which may grow)
    std::size_t lastChord = 0;
};

/// The hand of a player, whose next note nobody knows: the plan's aim, which jumps at each strike, followed as fast as a
/// hand can.
class LiveHand {
public:
    explicit LiveHand(Hand which) : plan(which, 1), hand(which) {}
    void reset();
    /// The player's notes of late, both hands', as they are now.
    void follow(const std::vector<Note>& notes);
    HandPlan::Aim at(double now, double dt);

private:
    HandPlan plan;
    Hand hand;
    HandPlan::Aim shown;
    double seen = -1e18;
    bool begun = false;
};

/// A hand's joints, from its aim: the bones put in place from the wrist to the tips, each finger bent as its two last
/// joints bend together. `across`: where the other hand's middle knuckle is (NaN: no other), `clock`: for its breath.
HandShape shapeOf(const HandPlan::Aim& aim, Hand which, float across, double clock);

/// Both hands of a frame, coloured by the look.
void placeHands(Frame& out, const HandPlan::Aim& left, const HandPlan::Aim& right, const Look& look, double clock);

} // namespace pf::stage
