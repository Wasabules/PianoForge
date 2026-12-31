// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "scene.hpp"

#include <array>
#include <future>
#include <vector>

namespace pf::stage {

/// The virtual hands: which finger plays which note, and where a hand and its joints are at an instant.
///
/// A right hand is what is reckoned with everywhere here; the left one is a right hand on a keyboard seen in a mirror
/// (x and the keys' order turned over), turned back at the end. Lengths are the scene's, in white keys (23.5 mm): a hand
/// of 19 cm is 8 of them.

/// How a hand is held in the air, and what its fingers reach from there. Its own axes: x toward the little finger, y out of
/// its back, z toward the wrist, from the middle finger's knuckle.
namespace posture {
struct Pose {
    float x = 0, y = 0, z = 0;          // the middle knuckle
    float yaw = 0, pitch = 0, roll = 0; // radians: the wrist aside, toward the little finger's side; the knuckles above the wrist; the little finger's side down
    float open = 1;                     // how spread the fingers are: 1 over five neighbouring keys, about 1.8 over an octave
};
/// A finger as its knuckle sees it (the thumb: its root, by the wrist): the way it points, > 0 toward the little finger, and
/// how far its tip is in a straight line.
struct Reach { float aside = 0, length = 0; };

inline constexpr float kKnuckleHeight = 1.85f, kKnuckleZ = 7.0f; // over white keys
inline constexpr float kSlope = 0.10f;                            // the pitch of a hand that plays
/// Where a finger leaves the hand, and the wrist, in the hand's own axes.
Vec3 knuckleOf(int finger, float open) noexcept;
Vec3 wristOf() noexcept;
Reach restOf(int finger, float open) noexcept;
float wholeOf(int finger) noexcept; // its length, stretched out
/// How far a finger turns aside at its knuckle, whatever it would reach (radians, > 0 toward the little finger), of a hand
/// spread so; and how far two long fingers side by side, `finger` and the next, part.
struct Turn { float least, most; };
Turn turnOf(int finger, float open) noexcept;
float partOf(int finger) noexcept;
/// Five fingers brought to what a hand can do: each within its turn, two neighbours neither farther from each other than they
/// part nor one in the other's place. The less a finger is on its key (`firm`, 0 to 1), the more of it is its to do.
void settle(std::array<Reach, 5>& fingers, const Pose& pose, const std::array<float, 5>& firm) noexcept;
/// A finger's root, and its tip at a height `y`.
Vec3 rootOf(int finger, const Pose& pose) noexcept;
Vec3 tipAt(int finger, const Pose& pose, Reach reach, float y) noexcept;
Reach reachOf(int finger, const Pose& pose, Vec3 tip) noexcept;
/// A finger's joints from its root to its tip, which is there, or as near as it reaches.
std::array<Vec3, 4> jointsOf(int finger, const Pose& pose, Vec3 tip) noexcept;
/// How high the thumb's tip may be over the place where it is before it touches a finger, coming up from `lowest`: what is over a
/// thumb that passes under the hand (kNoRoof: nothing up to where it is).
inline constexpr float kNoRoof = 9.0f;
inline constexpr float kBeside = 0.85f; // (its tip so far aside of a finger, seen from above, no part of it is under that finger)
float roofOver(const Pose& pose, const std::array<Vec3, 5>& tips, float lowest) noexcept;
/// Where along the keys the elbow goes with a hand there: half of the way with it, from the body before the middle of the
/// keyboard; and which way the hand points then, on where the forearm goes, when nothing asks for another.
float elbowAt(float x, int side) noexcept;
float yawFrom(float elbow, float x) noexcept;
float forearmAt(float elbow, float x) noexcept; // (the forearm itself: a wrist gives a little)
/// The same, all three at rest; and where the elbow goes for a hand that points elsewhere, to spare its wrist.
float yawAt(float x, int side) noexcept;
float elbowOf(float x, float yaw, int side) noexcept;
} // namespace posture

/// How what takes long is reckoned: beside the drawing; in a web page, which has no threads (they need headers that GitHub Pages
/// cannot send), there and then.
#if defined(__EMSCRIPTEN__)
inline constexpr auto kAside = std::launch::deferred;
#else
inline constexpr auto kAside = std::launch::async;
#endif
inline constexpr float kBelowForHands = 1.6f; // what the camera shows of them under the keyboard (makeCamera)
inline constexpr float kHurry = 2100.0f;      // keys/s^2: how fast an arm sets off and stops, at most (some 50 m/s^2)

/// What becomes of a hand that has nothing to play while the other one goes on. It does not stay by it, pushed along by whatever
/// comes its way, as if it were following: it waits in the middle of its own half of the keys that are shown, still, or, when it is not
/// needed for long, it goes away, toward the player, and is back in time.
struct Idle {
    float after = 6.0f;                  // for how long it waits, seconds: a longer rest, and it leaves (0: it always does)
    float first = 0.0f, count = kWhiteKeys; // the keys shown
    bool open = false;                   // the music is known a few seconds ahead only (the autopilot's): it has to wait to know
    /// It always waits, however long: from there on.
    static constexpr float kNever = 100.0f;
    static constexpr double kRest = 3.0;     // seconds of the music: a shorter rest is nothing, the hand stays by its keys
    static constexpr double kAbsence = 4.5;  // seconds: it does not leave for less, unless there is no room for it
    /// Its place, and how far from the middle it may go, as that hand sees them (hands.hpp's mirror).
    float place(int side) const noexcept { return side > 0 ? first + 0.75f * count : -(first + 0.25f * count); }
    float edge(int side) const noexcept { return side > 0 ? first + count - 3.0f : -(first + 3.0f); }
};

/// A note and the finger given to it: 0 the thumb, 4 the little finger.
struct Fingered {
    double start = 0.0, end = 0.0; // the finger's own: it leaves a key it can no longer hold (the pedal keeps its sound)
    float x = 0, z = 0;            // where the finger lands on the key (x as the hand sees it)
    float strength = 0;       // of the strike, 0 to 1
    std::uint8_t key = 0, finger = 0;
    bool black = false;
    double asked = 0.0;        // the end it would have, if the hand stayed by it; live, when the key itself was let go
    float raise = 0, lead = 0; // how high the finger goes before it strikes, and how long before it is there (known music)
};

/// Struck together: at once, or one after the other as a rolled chord is.
inline bool together(double first, double before, double next) noexcept { return next - first < 0.035 || (next - before < 0.022 && next - first < 0.16); }

/// What one hand has to do: its notes, a finger to each, and the way of the hand along the keyboard between them.
///
/// The fingers are chosen as a pianist would, by the discomfort of each choice: the spans between two fingers that are
/// at ease, possible or out of reach (Parncutt et al., "An ergonomic model of keyboard fingering for melodic
/// fragments", Music Perception 1997), the thumb and the little finger on black keys, the weak fingers, the hand
/// carried about. A beam of the best sequences goes along the piece. A player's notes are given theirs as they come, once
/// and for all: each the finger that costs the least with what may come after it (`guesses`).
class HandPlan {
public:
    explicit HandPlan(Hand which = Hand::right, int beam = 16);
    void clear();
    /// All the notes of a hand (those of `which` in the list), ascending starts.
    void set(const std::vector<Note>& notes);
    /// Notes played just now, after all those given before (live). `beside`: the other hand's nearest key, as this one sees it.
    void add(const Note* notes, int count, float beside = -1000.0f);
    /// A note given before, struck at `start`, was let go.
    void release(std::uint8_t key, double start, double end);

    const std::vector<Fingered>& notes() const noexcept { return done; }
    bool empty() const noexcept { return done.empty(); }

    /// The hand's aim at an instant (seconds of the notes, which go by `rate` as fast as time): a function of the
    /// instant alone. Known music (set) is a gesture reckoned whole, before and after the instant; a player's (add), the
    /// place the hand should take now, which LiveHand goes to.
    struct Aim {
        posture::Pose pose;
        float elbow = 0;                 // along the keys
        float over = 0;                  // over the other hand (1), under it (-1)
        std::array<Vec3, 5> tips {};     // the middle of each finger's last round
        std::array<float, 5> pressed {}; // 1: it holds its key down
        std::array<float, 5> holds {};   // the same, but let go at once: what keeps the hand by that key
        std::array<float, 5> least {};   // no finger is in the key it is on: how high the middle of its last round is there
        std::array<float, 5> lit {};     // the light of what it plays...
        std::array<float, 5> age {};     // ...and the seconds since it struck (large: long ago)
        float missing = 0;               // how far from its key a finger is kept, the hand not being near enough
        float presence = 0;              // 0: no hand there
        float waits = 0, gone = 0;       // having nothing to play: it is where it waits (1), it is away (1)
    };
    Aim at(double now, double rate = 1.0, const Idle& idle = {}) const;
    /// What a hand does for the other one's sake: its middle knuckle brought to `to` (x as it sees it), how firmly; 1, over it,
    /// -1, under it; and its thumb, if it plays nothing, no nearer than `room`.
    struct Way { float to = 0, firm = 0, over = 0, room = -1000; };

    /// Two hands that would be in the same place: reckoned again together, side by side, each reaching what it plays there with
    /// the fingers on that side; where they are written crossed, one goes over to the other's side (known music). And the rests of
    /// each while the other plays, for which it is not there at all (Idle).
    static void makeWay(HandPlan& left, HandPlan& right);

    /// The plan as bytes, for this very program running elsewhere (a web page reckons it in a worker of its own), and back.
    void write(std::vector<char>& out) const;
    bool read(const char*& at, const char* end);

private:
    friend class LiveHand;
    struct Grip { // the hand as a sequence of choices has left it
        std::array<float, 5> x {};           // the key each finger struck last...
        std::array<std::uint8_t, 5> key {};
        std::array<double, 5> end {};        // ...and until when it is on it
        float at = 0;                        // the hand: where its middle finger would be at rest
        float low = 0, high = 0;             // and between where the last stroke lets it be
        double when = -10.0;
        std::uint8_t struck = 0;             // the last stroke's fingers, a bit each
        bool begun = false;
    };
    struct Step { Grip grip; double cost = 0; int parent = -1; std::array<std::int8_t, 12> fingers {}; };
    /// The gesture at one instant: where the hand is and how it is held, each finger from it. `wrist`: how much higher than its
    /// knuckles ask; `force`: how loud it is playing (0 to 1), which is seen in how far from the keys it stays; `ready`: how high its
    /// free fingers wait (0: near the keys), when nobody knows which one comes next, and `next`, the one that seems to (-1: none
    /// does). `roof`: how high over its knuckles the thumb may go, that passes under the others.
    /// `calm`: how far it is from playing (1: it waits), where no flight between two strokes holds it up.
    struct Moment { float x = 0, z = 0, yaw = 0, open = 1, level = 0, roll = 0, lift = 0, over = 0, elbow = 0, wrist = 0, force = 0.4f, ready = 0, roof = posture::kNoRoof, calm = 0; int next = -1; std::array<posture::Reach, 5> fingers {}; };
    /// The hand in the air between two strokes.
    struct Flight { double from = 0, to = 0; float height = 0; };
    /// A rest long enough to go and wait elsewhere: from the last key let go to the next one struck (none: kLater), and how far from
    /// the middle it has to be, all along, for the other hand to play as if it were alone.
    struct Rest { double from = 0, to = 0; float clear = -1000; };
    static constexpr double kLater = 1e18;

    /// `beside`: where the other hand is then, as this one sees it (its nearest key): fingers that leave room for it are best.
    void choose(const std::vector<Note>& chord, const std::vector<Step>& from, std::vector<Step>& to, float beside) const;
    float besideAt(const std::vector<Note>& notes, double time) const; // (`notes`: both hands')
    void place(const Note* notes, int count, const std::array<std::int8_t, 12>& fingers);
    /// What may come after what a player has just struck, a stroke after the other, how likely it is, and where it would go on
    /// to: toward the little finger (1), toward the thumb (-1), nobody knows (0).
    struct Guess { std::vector<std::vector<Note>> strokes; double likely = 0, keep = 1; int way = 0; };
    std::vector<Guess> guesses(const std::vector<Note>& chord, float beside) const;
    void leaves(Fingered& n, double nextStart, float nextX, bool sameKey) const;
    /// The whole movement, from the notes and their fingers (hand_gesture.cpp), as it is being reckoned: begun, its arm brought
    /// nearer at each pass to what is asked of it, and finished.
    struct Making;
    void begin(Making& m);
    void glide(Making& m, int pass);
    void finish(Making& m);
    void gesture();
    void land(std::size_t first);
    double restAt(double now) const;
    double quietAt(double now) const;
    int seemsNext() const;
    float keyAt(const Fingered& n, double now, double rate) const; // how far down its key is, by all that strikes it
    Moment momentAt(double now) const;
    static Moment mixed(const Moment& a, const Moment& b, float t) noexcept;
    Moment waitingAt(float x) const;                           // where it waits, still
    void findRests(const HandPlan& other);
    float awayAt(const Rest& r, double now) const;             // how far it is from the keys it plays, in that rest (1: it is there)
    bool restsAt(double now) const;                            // it is there
    static void sideBySide(HandPlan& left, HandPlan& right);
    static float flying(const Flight& f, double t) noexcept;
    Moment reach(double now) const { return reach(now, Way()); }
    Moment reach(double now, const Way& beside) const;         // without a gesture: where the hand should be
    Aim aimOf(const Moment& m, double now, double rate) const; // with what rises and falls
    float roofAt(const Aim& aim) const;                        // over its thumb, as it is there (from its knuckles' height)
    float roofAlong(const Aim& from, const Aim& to) const;     // or all the way from there to here
    void passUnder();

    int side; // 1: right; -1: left, seen in the mirror
    std::size_t width;
    std::vector<Fingered> done;                         // x as the hand sees it (mirrored for the left one)
    std::array<std::vector<std::size_t>, 5> byFinger;
    double origin = 0;            // the gesture's first moment, and one every kStep seconds from it
    std::vector<Moment> moments;
    std::vector<Flight> flights;
    std::vector<Way> ways;        // (empty: the other hand is never near)
    std::vector<Rest> rests;
    double begins = 0, ends = 0;  // the music, both hands'
    Grip gripNow, gripBefore;     // live: as it is, and before the last chord (which may grow)
    std::size_t lastChord = 0;
};

/// The hand of a player, whose next note nobody knows: the plan's aim, which jumps at each strike, followed as fast as a
/// hand can.
class LiveHand {
public:
    static constexpr int kBeam = 12; // the choices followed through what may come after a note (HandPlan::guesses)
    explicit LiveHand(Hand which) : plan(which, kBeam), hand(which) {}
    void reset();
    /// The player's notes of late, both hands', as they are now.
    void follow(const std::vector<Note>& notes);
    /// Two hands that would be in the same place go each to its side, whoever has less to do there the more; `crossed`: the left
    /// one is at the other's right.
    struct Meeting {
        std::array<HandPlan::Way, 2> ways {};
        bool crossed = false;
        std::array<double, 2> quiet {};                       // for how long each has played nothing, seconds
        std::array<float, 2> clear { -1000.0f, -1000.0f };    // where each is out of the other's way, as it sees it
    };
    static Meeting meet(const LiveHand& left, const LiveHand& right, double now, const Meeting& before);
    HandPlan::Aim at(double now, double dt, const Meeting& meeting, const Idle& idle = {});
    HandPlan::Aim at(double now, double dt) { return at(now, dt, Meeting()); }

private:
    HandPlan plan;
    Hand hand;
    HandPlan::Moment moment;        // the hand as it is...
    HandPlan::Moment wished;        // ...and where its own notes would have it
    HandPlan::Aim shown;
    std::array<float, 29> speed {}; // of what moves: its place, its turn, its spread, its height, its fingers, its elbow, its roll, its wrist
    double seen = -1e18;
    bool begun = false;
    bool waiting = false, leaving = false; // having nothing to play while the other hand does
    float waitsAt = 0, middle = 0;         // where; and where it would, were it alone, when that was decided
    float calm = 0;                        // 1: it takes its time
};

/// Which hand takes each note of a piece known whole (ascending starts): the sequence of choices that asks the least of
/// both. `firmly`: how much a note is the hand's it was given (0: not at all, it was not known).
void shareOut(std::vector<Note>& notes, const std::vector<float>& firmly);
/// Whether the two parts these notes were given to are two hands' (1), or something else (0: a melody and all that goes with
/// it): what they would ask of two hands, against what the same notes would shared freely.
float twoHandsIn(const std::vector<Note>& notes);

/// A hand's joints, from its aim: the bones put in place from the wrist to the tips, each finger bent as its two last
/// joints bend together. `clock`: for its breath.
HandShape shapeOf(const HandPlan::Aim& aim, Hand which, double clock);

/// Both hands of a frame, coloured by the look.
void placeHands(Frame& out, const HandPlan::Aim& left, const HandPlan::Aim& right, const Look& look, double clock);

} // namespace pf::stage
