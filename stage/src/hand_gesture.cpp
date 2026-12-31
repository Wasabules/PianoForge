// SPDX-License-Identifier: AGPL-3.0-or-later

// How a virtual hand moves (hands.hpp): the whole gesture of a piece known in advance, and a player's hand.
//
// A pianist's hand does not go from note to note: it glides through them, leaves before the next position, and the fingers
// fall from it. So the arm comes first. Seen from above a hand is its wrist, the way it points and how spread it is; these
// move together along the smoothest way there is (the least jerk, as measured on arms: Flash and Hogan, "The coordination
// of arm movements", 1985) that keeps each finger within its ease on the key it plays. The wrist is the slowest: in a
// scale it goes at an even pace while the hand turns about the thumb that passes under it. Being solved over the whole
// piece at once, each moment knows what comes as well as what was. The fingers follow in the same manner, from the hand:
// on their key while they hold it, over the next one before it, else at rest.
//
// What goes up and down is not a glide but a series of strokes: the hand that leaves the keys rises, the higher the farther
// it goes and the longer it has, falls on the next ones and gives with them; the wrist leads when there is time, stays
// when there is none.
#include "hands.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <future>
#include <type_traits>

namespace pf::stage {

namespace {

constexpr double kStep = 1.0 / 60.0; // between two moments of a gesture
constexpr double kChord = 0.035;     // struck within, live: one gesture (as in hand_fingers.cpp)
constexpr float kBlackTop = 0.52f;
constexpr float kOverBlack = 0.60f;  // how much higher the hand is that plays black keys: their height, and the fingers' room between them
constexpr float kTipFlesh[5] = { 0.28f, 0.235f, 0.24f, 0.23f, 0.20f };

float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }
float ease(float t) noexcept { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }
float mix(float a, float b, float t) noexcept { return a + (b - a) * t; }

// A stroke is no glide: what strikes goes faster and faster until the key stops it, and what leaves a key springs off it.
float struck(float t) noexcept { t = clamp01(t); return t * t * std::sqrt(t); }
float sprung(float t) noexcept { t = 1.0f - clamp01(t); return 1.0f - t * t * std::sqrt(t); }
// How hard a key is struck is seen in all that a hand does. Soft, a finger hardly leaves the keys, comes down slowly on its own
// and presses it; loud, it goes up high, falls the faster, and the arm with it, the hand gives under the blow and springs back.
// (On pianists, a finger goes up the higher the louder the note, r = 0.73, by some 22 to 26 mm at half of what a keyboard
// tells, and turns down the later, r = -0.47: Dalla Bella and Palmer, "Rate effects on timing, key velocity, and finger
// kinematics in piano performance", PLoS ONE 2011.) From pp to ff (a velocity of 28, of 120), a finger goes up four times as high.
float raiseOf(float strength) noexcept { return 0.08f + 1.22f * std::pow(strength, 0.8f); }
/// How long it takes at the most to come down, seconds; and how it does: laid on its key, or thrown at it.
float dropOf(float strength) noexcept { return mix(0.120f, 0.058f, std::sqrt(strength)); }
float strikes(float t, float strength) noexcept { return mix(ease(t), struck(t), std::min(1.0f, 1.6f * strength)); }
/// How high the free fingers wait, beside what they do at a middling force.
float nearKeys(float force) noexcept { return 0.45f + 0.85f * clamp01(force); }
/// How far the forearm rolls toward the finger that strikes (-2 the thumb, 2 the little finger), less toward the thumb, which a
/// hand leaning on it would fold.
float leanOf(float finger) noexcept { return (finger < 0.0f ? 0.026f : 0.038f) * finger; }
/// From one place to another at ease: the least jerk, still at both ends.
float smoothly(float t) noexcept { t = clamp01(t); return t * t * t * (t * (6.0f * t - 15.0f) + 10.0f); }
// A hand that has nothing to play (Idle): how long after its last note it sets off, and how long before the next one it is back;
// how far toward the player it is once away, keys (out of the picture, seen from where it is played); and how far its middle knuckle is from the
// other hand's for that one to play as if it were alone.
constexpr double kLeaves = 0.35, kBack = 0.30;
constexpr float kBackward = 9.0f, kClear = 5.6f;
/// What a stroke leaves in the hand: it gives, comes back past where it was, and is still (seconds since; 1 at the most).
float given(float t) noexcept { return t <= 0.0f || t > 0.6f ? 0.0f : 1.65f * std::exp(-t / 0.085f) * std::sin(t * 31.4f); }

/// Some things that move together, each as smoothly as it can, near what they are asked: the least of the sum of
/// w (row . state - asked)^2 and of (seconds / kStep)^6 times the square of each one's third difference. The equations
/// hold their neighbours three moments away: solved in one pass down and one up.
template <std::size_t kWays> class Smooth {
public:
    using State = std::array<double, kWays>;
    explicit Smooth(std::size_t count) : n(count * kWays), a(n), b(n) { clear(); }
    void clear()
    {
        for (std::size_t i = 0; i < n; ++i) {
            a[i].fill(0.0);
            a[i][0] = 1e-7;
            b[i] = 0.0;
        }
    }
    void pull(std::size_t moment, const State& row, double asked, double w)
    {
        for (std::size_t p = 0; p < kWays; ++p) {
            if (row[p] == 0.0)
                continue;
            const std::size_t i = moment * kWays + p;
            b[i] += w * asked * row[p];
            for (std::size_t q = p; q < kWays; ++q)
                a[i][q - p] += w * row[p] * row[q];
        }
    }
    void pull(std::size_t moment, double asked, double w) requires(kWays == 1)
    {
        a[moment][0] += w;
        b[moment] += w * asked;
    }
    /// `seconds`: how slowly each moves; `worth`: what a unit of it weighs; `haste`: how little jerks count, from a moment to
    /// the third after it (0: as much as anywhere, 1: not at all).
    void solve(const State& seconds, const State& worth, std::vector<State>& out, const std::vector<float>& haste = {})
    {
        constexpr double d[4] = { -1.0, 3.0, -3.0, 1.0 };
        for (std::size_t way = 0; way < kWays; ++way) {
            const double stiff = std::pow(seconds[way] / kStep, 6.0) * worth[way] * worth[way];
            for (std::size_t i = way; i + 3 * kWays < n; i += kWays) {
                const double here = haste.empty() ? stiff : stiff * (1.0 - haste[i / kWays]);
                for (std::size_t p = 0; p < 4; ++p)
                    for (std::size_t q = p; q < 4; ++q)
                        a[i + p * kWays][(q - p) * kWays] += here * d[p] * d[q];
            }
        }
        for (std::size_t i = 0; i < n; ++i) // Cholesky (L D L'), the band only
            for (std::size_t k = 1; k < kBand && i + k < n; ++k) {
                const double f = a[i][k] / a[i][0];
                if (f == 0.0)
                    continue;
                for (std::size_t q = k; q < kBand; ++q)
                    a[i + k][q - k] -= f * a[i][q];
                b[i + k] -= f * b[i];
            }
        out.resize(n / kWays);
        for (std::size_t i = n; i-- > 0;) {
            double v = b[i];
            for (std::size_t k = 1; k < kBand && i + k < n; ++k)
                v -= a[i][k] * b[i + k];
            b[i] = v / a[i][0];
            out[i / kWays][i % kWays] = b[i];
        }
    }

private:
    static constexpr std::size_t kBand = 3 * kWays + 1;
    std::size_t n;
    std::vector<std::array<double, kBand>> a;
    std::vector<double> b;
};
using Line = Smooth<1>;
void follow(Line& line, double seconds, std::vector<float>& out)
{
    std::vector<Line::State> v;
    line.solve({ seconds }, { 1.0 }, v);
    out.resize(v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
        out[i] = (float) v[i][0];
}

// --- What a key asks of the hand -----------------------------------------------------------------------------------------

/// A hand seen from above.
enum : std::size_t { kWristX, kWristZ, kYaw, kOpen };
using Arm = Smooth<4>::State;
constexpr Arm kWorth { 1.0, 1.0, 7.4, 1.0 }; // a turn moves the fingertips, seven keys and a half from the wrist

/// How far a finger is from its ease on a key (keys): aside, > 0 toward the little finger, and out, > 0 stretched; and how
/// both change with the hand.
struct Asked { double aside, out; Arm byAside, byOut; };

/// Along the keys, how far a finger at rest is from its root, over the keys it plays. `up`: how much higher its root is over
/// this one than over a white key, the hand that plays black ones being raised (`Making::up`).
double farOf(int f, double open, double up = 0.0)
{
    const double down = posture::kKnuckleHeight - 0.40 * std::max(0.0, open - 1.0) + posture::knuckleOf(f, 1.0f).y - 0.94 * kTipFlesh[(std::size_t) f] + up;
    const double l = posture::restOf(f, (float) open).length;
    return std::sqrt(std::max(1.0, l * l - down * down));
}

Asked ask(int f, const Arm& arm, double keyX, double keyZ, double up)
{
    const double c = std::cos(arm[kYaw]), s = std::sin(arm[kYaw]), x = keyX - arm[kWristX], z = keyZ - arm[kWristZ];
    const Vec3 root = posture::knuckleOf(f, (float) arm[kOpen]), wrist = posture::wristOf();
    const double px = c * x - s * z + wrist.x - root.x, pz = s * x + c * z + wrist.z - root.z; // from the root, in the hand's axes
    const double far = std::max(1.0, std::hypot(px, pz)), way = std::clamp(std::atan2(px, -pz), -1.3, 1.3), sw = std::sin(way), cw = std::cos(way);
    const double rest = farOf(f, arm[kOpen], up), less = arm[kOpen] - 0.05, more = arm[kOpen] + 0.05;
    const double aside = posture::restOf(f, (float) arm[kOpen]).aside;
    Asked a;
    a.aside = rest * (way - aside);
    a.out = far - rest;
    const double dpx[3] = { -c, s, -s * x - c * z }, dpz[3] = { -s, -c, c * x - s * z };
    for (std::size_t k = 0; k < 3; ++k) {
        a.byAside[k] = rest / far * (cw * dpx[k] + sw * dpz[k]);
        a.byOut[k] = sw * dpx[k] - cw * dpz[k];
    }
    a.byAside[kOpen] = -rest * (posture::restOf(f, (float) more).aside - posture::restOf(f, (float) less).aside) / 0.1;
    a.byOut[kOpen] = -(farOf(f, more, up) - farOf(f, less, up)) / 0.1;
    return a;
}

/// How far from its place a finger goes at ease: on the thumb's side, on the other, folded, stretched.
struct Ease {
    double inward, outward, folded, stretched;
    /// The same for a finger that has to go so far past it (aside, out).
    Ease with(const std::array<double, 2>& past) const noexcept
    {
        return { inward - std::min(0.0, past[0]), outward + std::max(0.0, past[0]), folded - std::min(0.0, past[1]), stretched + std::max(0.0, past[1]) };
    }
};
constexpr Ease kEase[5] = { { 1.70, 0.70, 0.22, 0.12 }, { 0.55, 0.50, 0.80, 0.28 }, { 0.50, 0.50, 0.85, 0.32 }, { 0.50, 0.50, 0.80, 0.28 }, { 0.45, 0.75, 0.50, 0.12 } };
constexpr double kDeepest = 4.4 + 4.35; // no wrist further in: its fingers would be in the fallboard

/// The same for a hand that is already open: its rest is then nearer to how far each finger turns at all.
Ease easeOf(int f, double open, double up)
{
    Ease e = kEase[(std::size_t) f];
    const posture::Turn turn = posture::turnOf(f, (float) open);
    const double aside = posture::restOf(f, (float) open).aside, far = farOf(f, open, up);
    e.inward = std::clamp(far * (aside - turn.least), 0.05, e.inward);
    e.outward = std::clamp(far * (turn.most - aside), 0.05, e.outward);
    return e;
}
/// How far the thumb goes under the hand when it must (keys from its rest).
double underOf(double open, double up) { return farOf(0, open, up) * (posture::turnOf(0, (float) open).most - posture::restOf(0, (float) open).aside); }

/// How deep on its key a finger lands: where it is at its ease for a hand there, on the part of the key that is played.
double depthOf(int f, const Arm& arm, double keyX, bool black, double up)
{
    const double c = std::cos(arm[kYaw]), s = std::sin(arm[kYaw]);
    const Vec3 root = posture::knuckleOf(f, (float) arm[kOpen]), wrist = posture::wristOf();
    const double lx = root.x - wrist.x, lz = root.z - wrist.z, aside = keyX - (arm[kWristX] + c * lx + s * lz), rest = farOf(f, arm[kOpen], up);
    const double z = arm[kWristZ] - s * lx + c * lz - std::sqrt(std::max(0.36 * rest * rest, rest * rest - aside * aside));
    if (black)
        return std::clamp(z, 1.4, f == 0 || f == 4 ? 3.78 : 3.66);
    // Between the black keys there is little room: a finger goes there, but not willingly (more so if others play those).
    const double shy = 1.9 + 8.0 * std::clamp(up, 0.0, 0.6);
    return z > 4.25 ? std::min(z, 5.98) : 4.25 - shy * (1.0 - std::exp(-(4.25 - z) / shy));
}

/// Where across a key a finger lands, at that depth: a white key is whole before the black ones, and what they leave of it
/// between them.
float acrossKey(int key, int side, float wished, float z)
{
    const float x = keyX(key);
    if (isBlack(key))
        return std::clamp(wished, (float) side * x - 0.09f, (float) side * x + 0.09f);
    float low = x - 0.5f, high = x + 0.5f;
    const float in = ease((4.75f - z) / 0.5f);
    if (key > 21 && isBlack(key - 1))
        low = mix(low, std::max(low, keyX(key - 1) + 0.29f), in);
    if (key < 108 && isBlack(key + 1))
        high = mix(high, std::min(high, keyX(key + 1) - 0.29f), in);
    const float centre = (float) side * 0.5f * (low + high), room = std::max(0.0f, 0.5f * (high - low) - 0.29f);
    return std::clamp(wished, centre - room, centre + room);
}

/// No two strokes of a hand are quite the same: something between -1 and 1 that depends on which it is, always the same for
/// the same one.
float chance(std::uint32_t which, std::uint32_t of) noexcept
{
    std::uint32_t h = which * 0x9e3779b1u + of * 0x85ebca77u;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return (float) ((h ^ (h >> 15)) & 0xffffu) / 32767.5f - 1.0f;
}
/// The same, but which goes slowly from one thing to another: a turn each second of `t`.
float wander(double t, std::uint32_t of) noexcept
{
    const double at = std::floor(t);
    const auto k = (std::uint32_t) (std::int64_t) at;
    return mix(chance(k, of), chance(k + 1, of), ease((float) (t - at)));
}

/// What a hand does for the other one's sake: over it, higher and further in, its wrist raised; under it, lower and nearer to
/// the player.
float upFor(float over) noexcept { return (over > 0.0f ? 0.95f : 0.12f) * over; }
float inFor(float over) noexcept { return (over > 0.0f ? -0.55f : -0.35f) * over; }

/// The hand of these ways, its wrist's place turned into its middle knuckle's.
posture::Pose poseOf(const Arm& arm, float level)
{
    const Vec3 w = posture::wristOf();
    const auto yaw = (float) arm[kYaw];
    const float c = std::cos(yaw), s = std::sin(yaw);
    posture::Pose p;
    p.x = (float) arm[kWristX] - c * w.x - s * w.z;
    p.z = (float) arm[kWristZ] + s * w.x - c * w.z;
    p.yaw = yaw;
    p.open = (float) arm[kOpen];
    p.pitch = posture::kSlope;
    p.y = posture::kKnuckleHeight - 0.40f * std::max(0.0f, p.open - 1.0f) + level;
    return p;
}

/// Where the thumb of a hand that has another one beside it is along its own fingers, short of the other's (`room`).
float tuckedIn(const posture::Pose& p, float length, float room)
{
    const Vec3 root = posture::rootOf(0, p);
    const float down = root.y - kTipFlesh[0], far = std::sqrt(std::max(1.0f, length * length - down * down));
    return std::min(std::asin(std::clamp((room - root.x) / far, -0.95f, 0.95f)) + p.yaw, 0.45f);
}

/// How low a free thumb goes: by the keys, over the black ones where they are.
float lowestAt(float z) noexcept { return kTipFlesh[0] + 0.03f + kBlackTop * ease((4.55f - z) / 0.7f); }

/// Fingertips brought to where such a hand has them (posture::settle): one that would not leave its key, or be on it already,
/// and cannot, comes with the hand. It slides along its key if that is enough, else it lets it go. x as the hand sees it;
/// `touches`: how much each is on its key.
void settle(const posture::Pose& p, std::array<Vec3, 5>& tips, const std::array<float, 5>& touches)
{
    std::array<posture::Reach, 5> asked, held;
    for (int f = 0; f < 5; ++f) {
        const auto o = (std::size_t) f;
        asked[o] = posture::reachOf(f, p, tips[o]);
        held[o] = asked[o];
        const float whole = posture::wholeOf(f);
        held[o].length = std::clamp(asked[o].length, (f == 0 ? 0.90f : 0.70f) * whole, 0.995f * whole); // (a thumb hardly bends)
    }
    posture::settle(held, p, touches);
    for (int f = 0; f < 5; ++f) {
        const auto o = (std::size_t) f;
        if (std::fabs(held[o].aside - asked[o].aside) < 1e-4f && std::fabs(held[o].length - asked[o].length) < 1e-4f)
            continue;
        const Vec3 was = tips[o];
        Vec3 tip = posture::tipAt(f, p, held[o], was.y);
        tip.y += 0.5f * touches[o] * ease((std::fabs(tip.x - was.x) - 0.30f) / 0.7f);
        tips[o] = tip;
    }
}

// --- At rest over some keys -----------------------------------------------------------------------------------------------

/// A key under a finger, as the hand sees it: where (z, how deep: 0, wherever the finger falls), how much higher the finger's
/// root is over it than over a white one, and how much it counts (1: struck now; less: held, or let go a moment ago; 0: none).
struct Under {
    double x = 0, z = 0, up = 0, much = 0;
    bool black = false;
    double depth(int f, const Arm& arm) const { return z > 0.0 ? z : depthOf(f, arm, x, black, up); }
};

/// The hand the most at ease over them: the least of what it costs, from a hand over its keys already as open as they ask,
/// downhill all the way (Levenberg and Marquardt): there are other hollows, where a finger has given up.
Arm restOver(const std::array<Under, 5>& keys, int side, const HandPlan::Way& beside = {})
{
    const Vec3 w = posture::wristOf();
    const double home = posture::kKnuckleZ + w.z;
    const auto place = [](int f, double open) { return posture::knuckleOf(f, (float) open).x + farOf(f, open) * std::sin(posture::restOf(f, (float) open).aside); };
    int least = 4, most = 0; // of the fingers that strike together
    for (int f = 0; f < 5; ++f)
        if (keys[(std::size_t) f].much >= 1.0) {
            least = std::min(least, f);
            most = std::max(most, f);
        }
    double spread = 1.0, x = 0.0, count = 0.0;
    if (most > least)
        for (double less = 0.9, more = 2.1; more - less > 0.01;) {
            spread = 0.5 * (less + more);
            (place(most, spread) - place(least, spread) < keys[(std::size_t) most].x - keys[(std::size_t) least].x ? less : more) = spread;
        }
    for (int f = 0; f < 5; ++f)
        if (const Under& k = keys[(std::size_t) f]; k.much >= 1.0 || (most < least && k.much > 0.0)) {
            x += k.x - place(f, spread);
            count += 1.0;
        }
    x /= std::max(1.0, count);

    const auto knuckleOf = [&](const Arm& arm) { return arm[kWristX] - std::cos(arm[kYaw]) * w.x - std::sin(arm[kYaw]) * w.z; };
    Smooth<4> still(1);
    const auto costOf = [&](const Arm& arm, bool asks) {
        double cost = 0.0;
        if (asks)
            still.clear();
        const auto pull = [&](double value, const Arm& by, double wished, double much) { // much (value(arm) - wished)^2
            cost += much * (value - wished) * (value - wished);
            if (!asks)
                return;
            double asked = wished - value;
            for (std::size_t k = 0; k < 4; ++k)
                asked += by[k] * arm[k];
            still.pull(0, by, asked, much);
        };
        const auto within = [&](double value, const Arm& by, double low, double high, double much) {
            if (value < low || value > high)
                pull(value, by, std::clamp(value, low, high), much);
        };
        const double yaw = posture::yawAt((float) knuckleOf(arm), side);
        pull(arm[kWristZ], { 0, 1, 0, 0 }, home, 0.03);
        within(arm[kWristZ], { 0, 1, 0, 0 }, kDeepest, home + 1.0, 100.0);
        pull(arm[kYaw] - yaw, { 0, 0, 1, 0 }, 0.0, 0.30 * kWorth[kYaw] * kWorth[kYaw]);
        within(arm[kYaw] - yaw, { 0, 0, 1, 0 }, -0.30, 0.30, 100.0 * kWorth[kYaw] * kWorth[kYaw]);
        pull(arm[kOpen], { 0, 0, 0, 1 }, 1.0, 0.10);
        within(arm[kOpen], { 0, 0, 0, 1 }, 0.88, 2.15, 100.0);
        if (beside.firm > 0.0f)
            pull(knuckleOf(arm), { 1.0, 0.0, std::sin(arm[kYaw]) * w.x - std::cos(arm[kYaw]) * w.z, 0.0 }, beside.to, beside.firm);
        for (int f = 0; f < 5; ++f) {
            const Under& k = keys[(std::size_t) f];
            if (k.much <= 0.0)
                continue;
            const Asked q = ask(f, arm, k.x, k.depth(f, arm), k.up);
            const Ease e = easeOf(f, arm[kOpen], k.up);
            const double firm = k.much >= 1.0 ? 20.0 : 3.0 * k.much;
            pull(q.aside, q.byAside, 0.0, f == 0 && q.aside < 0.0 ? 0.15 * k.much : 0.30 * k.much);
            pull(q.out, q.byOut, 0.0, 0.30 * k.much);
            within(q.aside, q.byAside, -e.inward, e.outward, firm);
            within(q.out, q.byOut, -e.folded, e.stretched, firm);
        }
        return cost;
    };
    const double way = posture::yawAt((float) x, side);
    Arm arm { x + std::cos(way) * w.x + std::sin(way) * w.z, home, way, spread };
    double cost = costOf(arm, true), held = 0.02;
    std::vector<Arm> next;
    for (int pass = 0; pass < 40 && held < 1e4; ++pass) {
        for (std::size_t k = 0; k < 4; ++k) {
            Arm one {};
            one[k] = 1.0;
            still.pull(0, one, arm[k], held * kWorth[k] * kWorth[k]);
        }
        still.solve({ 0, 0, 0, 0 }, kWorth, next);
        const double less = cost - costOf(next[0], false);
        if (less > 0.0) {
            arm = next[0];
            held = std::max(1e-3, 0.3 * held);
        } else
            held *= 5.0;
        cost = costOf(arm, true);
        if (less > 0.0 && less < 1e-5)
            break;
    }
    return arm;
}

} // namespace

// --- The gesture --------------------------------------------------------------------------------------------------------

struct HandPlan::Making {
    struct Chord { std::size_t from, to; double start, end; };           // struck together
    struct At { std::int32_t note = -1; float hold = 0, soon = 0, back = 0; }; // hold: on its key; soon: over it before; back: just after
    struct Shaped { float open = 0, much = 0; };

    double origin = 0;
    std::size_t count = 0;
    std::vector<Chord> chords;
    std::array<std::vector<At>, 5> at; // which note each finger is at, or goes to, at each moment
    std::vector<Arm> arm;
    std::vector<float> elbow, level;   // level: how high the hand is held, for the keys it plays
    std::vector<Shaped> shaped;
    std::vector<float> brisk; // how briskly it goes, each moment (1: a leap)
    std::vector<Arm> moved;            // the last pass, and how firmly the next one holds it where it is: more where it comes and goes
    std::vector<float> held;
    std::vector<float> firmly;         // how firmly each note's finger has to be held within its reach
    std::vector<std::array<double, 2>> strained; // how far past its ease it is all the same, for want of better: aside, out
    std::vector<int> slipping;         // for how many passes it has not stayed on its key as long as it should
    Smooth<4> asks { 0 };

    double timeOf(std::size_t i) const noexcept { return origin + kStep * (double) i; }
    std::size_t indexOf(double t) const noexcept { return (std::size_t) std::clamp((t - origin) / kStep, 0.0, (double) (count - 1)); }
    float knuckle(std::size_t i) const noexcept // the middle one, along the keys
    {
        const Vec3 w = posture::wristOf();
        return (float) (arm[i][kWristX] - std::cos(arm[i][kYaw]) * w.x - std::sin(arm[i][kYaw]) * w.z);
    }
    /// How much higher than over a white key the hand is over this one.
    double up(std::size_t i, const Fingered& n, const std::vector<Way>& ways) const noexcept
    {
        return level[i] + (ways.empty() ? 0.0f : upFor(ways[i].over)) - (n.black ? kBlackTop : 0.0f);
    }
    /// A finger leaves its key then, and is over the next one, or back with the hand.
    void letGo(Fingered& n, std::int32_t which, double end)
    {
        for (std::size_t i = indexOf(end) + 1, last = std::min(count - 1, indexOf(n.end) + 25); i <= last; ++i)
            if (At& a = at[n.finger][i]; a.note == which || a.note < 0 || a.hold <= 0.0f) {
                if (a.note == which)
                    a = {};
                a.back = std::max(a.back, (float) std::exp(-(timeOf(i) - end) / 0.08));
            }
        n.end = end;
    }
};

namespace {
constexpr int kPasses = 14;

/// What a finger cannot do on its key, whatever the hand's ease (keys past it).
double beyond(int f, double open, const Asked& q, double up, const std::array<double, 2>& strained)
{
    const Ease e = easeOf(f, open, up).with(strained);
    return std::max({ -e.inward - q.aside, q.aside - (f == 0 ? underOf(open, up) : e.outward), -e.folded - q.out, q.out - e.stretched });
}

/// Whether a finger that holds a key can keep it, the hand being there: it slides along it, stretched or folded, before it
/// lets it go; it does not leave it aside.
bool keeps(const Fingered& n, int side, const Arm& arm, double up)
{
    const int f = n.finger;
    const double open = arm[kOpen], rest = farOf(f, open, up), aside = posture::restOf(f, (float) open).aside, whole = posture::wholeOf(f);
    const double down2 = std::pow(posture::restOf(f, (float) open).length, 2.0) - rest * rest;
    const posture::Turn turn = posture::turnOf(f, (float) open);
    const Asked q = ask(f, arm, n.x, n.z, up);
    const double way = aside + q.aside / rest, far = rest + q.out;
    const double turned = std::clamp<double>(way, turn.least, turn.most);
    const double reached = std::clamp(far, std::sqrt(std::max(1.0, std::pow((f == 0 ? 0.90 : 0.70) * whole, 2.0) - down2)), std::sqrt(std::pow(0.995 * whole, 2.0) - down2));
    const double x = n.x + reached * std::sin(turned - arm[kYaw]) - far * std::sin(way - arm[kYaw]);
    const double z = n.z + far * std::cos(way - arm[kYaw]) - reached * std::cos(turned - arm[kYaw]);
    return std::fabs(x - side * keyX(n.key)) < (n.black ? 0.28 : 0.50) && z > 1.0 && z < (n.black ? 4.02 : 6.15);
}
} // namespace

void HandPlan::begin(Making& m)
{
    double latest = 0.0;
    for (Fingered& n : done) {
        n.end = n.asked;
        latest = std::max(latest, n.end);
    }
    m.origin = done.front().start - 2.5;
    m.count = (std::size_t) std::max(8.0, std::ceil((latest + 4.5 - m.origin) / kStep));
    m.asks = Smooth<4>(m.count);
    m.firmly.assign(done.size(), 1.0f);

    // Its strokes: a note, or some together.
    for (std::size_t i = 0; i < done.size();) {
        Making::Chord c { i, i, done[i].start, done[i].start };
        for (; c.to < done.size() && (c.to == i || together(c.start, done[c.to - 1].start, done[c.to].start)); ++c.to)
            c.end = std::max(c.end, done[c.to].end);
        i = c.to;
        m.chords.push_back(c);
    }

    for (std::size_t f = 0; f < 5; ++f) {
        m.at[f].resize(m.count);
        const auto& own = byFinger[f];
        for (std::size_t k = 0; k < own.size(); ++k) {
            const Fingered& n = done[own[k]];
            const double free = k == 0 ? n.start - 0.6 : done[own[k - 1]].end + 0.02;
            const double lead = std::min(f == 0 ? 0.42 : 0.32, std::max(0.05, n.start - free)); // (the thumb gets ready the soonest)
            const double there = std::clamp(0.5 * lead, 0.04, 0.15); // (and waits for it over its key)
            for (std::size_t i = m.indexOf(n.start - lead), last = m.indexOf(std::max(n.end, n.start + 0.05)); i <= last; ++i) {
                const double t = m.timeOf(i);
                Making::At& a = m.at[f][i];
                if (t >= n.start - 0.04)
                    a = { (std::int32_t) own[k], 1.0f, 0.0f, 0.0f };
                else if (a.hold <= 0.0f)
                    a = { (std::int32_t) own[k], 0.0f, ease((float) ((t - (n.start - lead)) / std::max(0.03, lead - there))), a.back };
            }
            for (std::size_t i = m.indexOf(n.end) + 1, last = std::min(m.count - 1, i + 24); i <= last; ++i)
                if (m.at[f][i].hold <= 0.0f)
                    m.at[f][i].back = (float) std::exp(-(m.timeOf(i) - n.end) / 0.08);
        }
    }

    // How high: over the keys it plays (low over the black ones, its fingers would be folded up), lower on the thumb and the
    // little finger, which strike from the side, than on the long ones.
    {
        Line line(m.count);
        for (std::size_t i = 0; i < m.count; ++i) {
            line.pull(i, 0.05, 0.01); // (a hand that rests stays by the keys)
            for (std::size_t f = 0; f < 5; ++f)
                if (const Making::At& a = m.at[f][i]; a.note >= 0) {
                    constexpr float own[5] = { -0.10f, 0.02f, 0.06f, 0.07f, -0.04f };
                    line.pull(i, (done[(std::size_t) a.note].black ? kOverBlack : 0.0f) + own[f], a.hold > 0.0f ? 0.30 : 0.16 * a.soon);
                }
        }
        follow(line, 0.08, m.level);
    }

    // Each stroke first, alone: the hand the most at ease on it and on what it still holds. What it asks of a finger there,
    // past its ease, is what it takes: nothing else is to yield for it.
    std::vector<Arm> still(m.chords.size());
    m.strained.assign(done.size(), {});
    m.slipping.assign(done.size(), 0);
    std::array<std::int32_t, 5> own;
    own.fill(-1);
    for (std::size_t c = 0; c < m.chords.size(); ++c) {
        const Making::Chord& chord = m.chords[c];
        const std::size_t at = m.indexOf(chord.start + 0.02);
        std::array<Under, 5> keys {};
        for (std::size_t f = 0; f < 5; ++f)
            if (own[f] >= 0)
                if (const Fingered& n = done[(std::size_t) own[f]]; n.end > chord.start + 0.08)
                    keys[f] = { n.x, 0.0, m.up(at, n, ways), 0.6, n.black };
        for (std::size_t k = chord.from; k < chord.to; ++k) {
            const Fingered& n = done[k];
            keys[n.finger] = { n.x, 0.0, m.up(at, n, ways), 1.0, n.black };
            own[n.finger] = (std::int32_t) k;
        }
        const Arm& arm = still[c] = restOver(keys, side);
        for (std::size_t k = chord.from; k < chord.to; ++k) {
            const Under& key = keys[done[k].finger];
            const int f = done[k].finger;
            const Asked q = ask(f, arm, key.x, key.depth(f, arm), key.up);
            const Ease e = easeOf(f, arm[kOpen], key.up);
            m.strained[k] = { std::min(0.0, q.aside + e.inward) + std::max(0.0, q.aside - e.outward), std::min(0.0, q.out + e.folded) + std::max(0.0, q.out - e.stretched) };
        }
    }

    // The arm: near where its fingers are at ease, and firmly within their reach.
    m.arm.resize(m.count);
    if (moments.size() == m.count) // reckoned once already, without the other hand
        for (std::size_t i = 0; i < m.count; ++i) {
            const Moment& was = moments[i];
            const Vec3 w = posture::wristOf();
            const double c = std::cos(was.yaw), s = std::sin(was.yaw);
            m.arm[i] = { was.x + c * w.x + s * w.z, was.z - s * w.x + c * w.z, was.yaw, was.open };
        }
    else { // a first idea: from one to the next
        std::array<Line, 4> lines { Line(m.count), Line(m.count), Line(m.count), Line(m.count) };
        for (std::size_t c = 0; c < m.chords.size(); ++c) {
            const Making::Chord& chord = m.chords[c];
            const std::size_t first = m.indexOf(chord.start - 0.04), last = m.indexOf(std::max(chord.end, chord.start + 0.05));
            const std::size_t from = c == 0 ? 0 : m.indexOf(chord.start), to = c + 1 < m.chords.size() ? m.indexOf(m.chords[c + 1].start) : m.count;
            for (std::size_t k = 0; k < 4; ++k) {
                for (std::size_t i = first; i <= last; ++i)
                    lines[k].pull(i, still[c][k], 1.0);
                for (std::size_t i = from; i < to; ++i)
                    lines[k].pull(i, still[c][k], 0.002); // (between them, somewhere about)
            }
        }
        std::vector<float> way;
        for (std::size_t k = 0; k < 4; ++k) {
            follow(lines[k], 0.12, way);
            for (std::size_t i = 0; i < m.count; ++i)
                m.arm[i][k] = way[i];
        }
    }
    m.moved.assign(m.count, {});
    m.held.assign(m.count, 0.20f);

    // A hand that leaps does not fly wide open: it goes from the shape of what it leaves to that of what it comes to. And it is
    // brisk, as it is each time it has a place to go to and the time for it, while in a run it glides along.
    m.shaped.resize(m.count);
    m.brisk.assign(m.count, 0.0f);
    for (std::size_t c = 1; c < m.chords.size(); ++c) {
        const Arm &from = still[c - 1], &to = still[c];
        const auto far = (float) std::fabs(to[kWristX] - from[kWristX]);
        const float much = ease((far - 4.5f) / 3.0f), brisk = std::max(much, ease((far - 1.0f) / 2.5f) * ease((float) (m.chords[c].start - m.chords[c - 1].start - 0.26) / 0.2f));
        const double leave = std::max(m.chords[c - 1].start + 0.03, std::min(m.chords[c - 1].end, m.chords[c].start) - 0.06), arrive = m.chords[c].start + 0.08;
        for (std::size_t i = m.indexOf(leave), last = m.indexOf(arrive); i <= last; ++i)
            m.brisk[i] = std::max(m.brisk[i], brisk);
        if (much > 0.0f && arrive - leave < 1.5)
            for (std::size_t i = m.indexOf(leave), last = m.indexOf(arrive); i <= last; ++i)
                m.shaped[i] = { mix((float) from[kOpen], (float) to[kOpen], ease((float) ((m.timeOf(i) - leave) / (arrive - leave)))), much };
    }
}

void HandPlan::glide(Making& m, int pass)
{
    Smooth<4>& asks = m.asks;
    std::vector<Arm>& arm = m.arm;
    asks.clear();
    // What a finger cannot do is asked for more and more firmly, note by note: the arm hurries where it must, there alone.
    for (std::size_t k = 0; k < done.size(); ++k) {
        Fingered& n = done[k];
        const std::size_t i = m.indexOf(n.start + 0.02);
        const Arm& then = arm[i];
        const double up = m.up(i, n, ways);
        n.z = (float) depthOf(n.finger, then, n.x, n.black, up);
        if (pass > 2 && beyond(n.finger, then[kOpen], ask(n.finger, then, n.x, n.z, up), up, m.strained[k]) > 0.04)
            m.firmly[k] = std::min(60.0f, 2.0f * m.firmly[k]);
    }
    // One that would stay on its key while the hand must go (whatever was tried: some passes in a row) lets it go, and what was
    // struck with it follows.
    if (pass > 4)
        for (const Making::Chord& c : m.chords) {
            double leaves = 1e18;
            for (std::size_t k = c.from; k < c.to; ++k) {
                std::size_t i = m.indexOf(done[k].start + 0.05);
                const std::size_t last = m.indexOf(done[k].end);
                while (i < last && keeps(done[k], side, arm[i], m.up(i, done[k], ways)))
                    ++i;
                m.slipping[k] = i < last ? m.slipping[k] + 1 : 0;
                if (m.slipping[k] > 3) {
                    m.letGo(done[k], (std::int32_t) k, std::max(done[k].start + 0.05, m.timeOf(i) - kStep));
                    m.slipping[k] = 0;
                    leaves = std::min(leaves, done[k].end);
                }
            }
            for (std::size_t k = c.from; k < c.to; ++k)
                if (done[k].end > leaves && done[k].end < leaves + 0.15)
                    m.letGo(done[k], (std::int32_t) k, std::max(done[k].start + 0.05, leaves));
        }
    // The elbow goes with the arm, but it is heavy; the hand points where the forearm does.
    {
        Line line(m.count);
        for (std::size_t i = 0; i < m.count; ++i)
            line.pull(i, posture::elbowAt(m.knuckle(i), side), 1.0);
        follow(line, 0.15, m.elbow);
    }
    const Vec3 w = posture::wristOf();
    for (std::size_t i = 0; i < m.count; ++i) {
        const Arm& now = arm[i];
        const Way way = ways.empty() ? Way {} : ways[i];
        const double aside = inFor(way.over), home = posture::kKnuckleZ + w.z + aside + 0.22 * wander(m.timeOf(i) / 2.3, (std::uint32_t) (side + 3));
        const double knuckle = m.knuckle(i), yaw = posture::yawFrom(m.elbow[i], (float) knuckle);
        asks.pull(i, { 0, 1, 0, 0 }, home, (now[kWristZ] > home ? 0.40 : 0.08) + 0.5 * std::fabs(aside)); // (no hand plays from the edge of the keys)
        asks.pull(i, { 0, 0, 1, 0 }, yaw, 0.35 * kWorth[kYaw] * kWorth[kYaw]);
        if (way.firm > 0.0f) { // beside the other hand
            const Arm row { 1.0, 0.0, std::sin(now[kYaw]) * w.x - std::cos(now[kYaw]) * w.z, 0.0 };
            asks.pull(i, row, way.to - knuckle + now[kWristX] + row[kYaw] * now[kYaw], way.firm);
        }
        asks.pull(i, { 0, 0, 0, 1 }, 1.0, 0.10);
        if (m.shaped[i].much > 0.0f)
            asks.pull(i, { 0, 0, 0, 1 }, m.shaped[i].open, 4.0 * m.shaped[i].much);
        for (std::size_t k = 0; k < 4; ++k) { // (what the fingers ask is only true nearby: held back a little at each pass)
            Arm one {};
            one[k] = 1.0;
            asks.pull(i, one, now[k], m.held[i] * kWorth[k] * kWorth[k]);
        }
        constexpr double kTurn = 0.33, kWide = 2.15, kNarrow = 0.86; // no wrist turns farther with ease, no hand opens more
        if (const double off = now[kYaw] - yaw; std::fabs(off) > kTurn)
            asks.pull(i, { 0, 0, 1, 0 }, yaw + std::copysign(kTurn, off), (std::fabs(off) > kTurn + 0.05 ? 1000.0 : 20.0) * kWorth[kYaw] * kWorth[kYaw]);
        if (now[kOpen] > kWide || now[kOpen] < kNarrow) // (not in a leap either: it would seem shorter than it is)
            asks.pull(i, { 0, 0, 0, 1 }, now[kOpen] > kWide ? kWide : kNarrow, now[kOpen] > kWide + 0.05 ? 5000.0 : 200.0);
        if (now[kWristZ] < kDeepest)
            asks.pull(i, { 0, 1, 0, 0 }, kDeepest, 200.0);
        for (int f = 0; f < 5; ++f) {
            const Making::At& a = m.at[(std::size_t) f][i];
            if (a.note < 0)
                continue;
            const Fingered& n = done[(std::size_t) a.note];
            const double up = m.up(i, n, ways);
            const Asked q = ask(f, now, n.x, n.z, up);
            const auto pull = [&](double value, const Arm& by, double wished, double much) {
                double asked = wished - value;
                for (std::size_t k = 0; k < 4; ++k)
                    asked += by[k] * now[k];
                asks.pull(i, by, asked, much);
            };
            // (leaping, the arm is on its way before the finger has quite let go)
            const double kept = 1.0 - 0.85 * m.shaped[i].much * ease((float) (m.timeOf(i) - n.end + 0.09) / 0.05f);
            // (and it goes all the way: it does not throw a finger at the key)
            const double there = a.hold > 0.0f && std::fabs(m.timeOf(i) - n.start) < 0.05 ? 4.0 * m.shaped[i].much : 0.0;
            const double much = a.hold > 0.0f ? 0.30 * kept + there : 0.35 * a.soon;
            pull(q.aside, q.byAside, 0.0, f == 0 && q.aside < 0.0 ? 0.5 * much : much); // (the thumb opens willingly)
            pull(q.out, q.byOut, 0.0, much);
            if (a.hold <= 0.0f)
                continue;
            Ease e = easeOf(f, now[kOpen], up).with(m.strained[(std::size_t) a.note]);
            (f == 0 ? e.inward : e.outward) *= 1.0 - (f == 0 ? 0.50 : f == 4 ? 0.40 : 0.0) * m.shaped[i].much; // (nor does it leap from its fingertips)
            const double firm = std::fabs(m.timeOf(i) - n.start) < 0.05 ? 60.0 * m.firmly[(std::size_t) a.note] : 12.0 * kept;
            if (q.aside < -e.inward)
                pull(q.aside, q.byAside, -e.inward, firm);
            else if (q.aside > e.outward) // (past its ease the thumb goes on under the hand, which had better follow)
                pull(q.aside, q.byAside, e.outward, f == 0 ? 1.2 : firm);
            if (const double under = f == 0 ? underOf(now[kOpen], up) : 0.0; f == 0 && q.aside > under)
                pull(q.aside, q.byAside, under, firm);
            if (q.out < -e.folded)
                pull(q.out, q.byOut, -e.folded, firm);
            else if (q.out > e.stretched)
                pull(q.out, q.byOut, e.stretched, firm);
        }
    }
    // Nothing to play: it stays where it is, and leaves in time for what comes.
    for (std::size_t c = 0; c < m.chords.size(); ++c) {
        double from = m.chords[c].end;
        for (std::size_t k = c; k-- > 0 && m.chords[k].start > m.chords[c].start - 20.0;)
            from = std::max(from, m.chords[k].end);
        const bool more = c + 1 < m.chords.size();
        const double until = more ? m.chords[c + 1].start : m.timeOf(m.count - 1);
        if (until - from < 0.3)
            continue;
        const auto stay = [&](std::size_t i, std::size_t as, double back, double much) {
            asks.pull(i, { 1, 0, 0, 0 }, arm[as][kWristX], much);
            asks.pull(i, { 0, 1, 0, 0 }, mix((float) arm[as][kWristZ], posture::kKnuckleZ + w.z, 0.5f) + back, much);
        };
        const double far = more ? std::fabs(arm[m.indexOf(until)][kWristX] - arm[m.indexOf(from)][kWristX]) : 0.0, travel = more ? 0.08 + 0.085 * std::sqrt(std::min(30.0, far)) : 0.0; // (a push of 16 m/s^2)
        for (std::size_t k = m.indexOf(from), i = k, last = m.indexOf(until - travel); i < last; ++i) // (a long rest: the hand withdraws a little)
            stay(i, k, 0.45 * ease((float) ((until - from - 1.4) / 1.2)), 0.05);
        if (more && until - from > travel) // there a little before it plays
            for (std::size_t i = m.indexOf(until - 0.14), k = m.indexOf(until); i < k; ++i)
                stay(i, k, 0.0, 0.10);
    }
    for (std::size_t i = 0, k = m.indexOf(done.front().start); i < k; ++i)
        asks.pull(i, { 1, 0, 0, 0 }, arm[k][kWristX], 0.05);
    std::vector<Arm> next;
    std::vector<float> haste(m.count); // (an arm that leaps does not spare itself)
    for (std::size_t i = 0; i < m.count; ++i)
        haste[i] = 1.0f - (float) std::pow(1.0 - 0.40 * m.brisk[i], 6.0); // (in 0.6 of the time: what a jerk costs goes as its sixth power)
    // (quick enough to be there and stay there, instead of floating from one to the next: a push of 3 m/s^2 now and then, of 15 in a leap)
    asks.solve({ 0.084, 0.094, 0.066, 0.076 }, kWorth, next, haste);
    for (std::size_t i = 0; i < m.count; ++i) {
        double along = 0.0;
        for (std::size_t k = 0; k < 4; ++k) {
            const double by = next[i][k] - arm[i][k];
            along += kWorth[k] * kWorth[k] * by * m.moved[i][k];
            m.moved[i][k] = by;
        }
        m.held[i] = std::clamp(m.held[i] * (along < 0.0 ? 3.0f : 0.7f), 0.05f, 20.0f);
    }
    constexpr Arm kMost { 1.6, 1.0, 0.12, 0.35 };
    const double part = pass < 6 || (!ways.empty() && pass < 8) ? 1.0 : 0.5; // (at last by halves: what a finger allows may come and go from a pass to the next)
    for (std::size_t i = 0; i < m.count; ++i)
        for (std::size_t k = 0; k < 4; ++k)
            next[i][k] = arm[i][k] + part * std::clamp(next[i][k] - arm[i][k], -kMost[k], kMost[k]);
    arm.swap(next);
}

void HandPlan::finish(Making& m)
{
    origin = m.origin;
    const std::size_t count = m.count;
    const auto& at = m.at;
    std::vector<float> level = m.level, roll;
    for (std::size_t i = 0; i < ways.size(); ++i)
        level[i] += upFor(ways[i].over);
    // The forearm rolls toward what it strikes, the more the wider it plays: a tremolo, an Alberti bass, broken octaves; and the
    // wrist rises as the hand goes out to the little finger, sinks as it comes back to the thumb and on what is struck harder than
    // what is about it: the curves that the teachers draw over a passage. (A five-finger pattern rolls a hand by some 9 degrees
    // and bends its wrist by 12: Goebl and Palmer, "Temporal control and hand movement efficiency in skilled music performance",
    // PLoS ONE 2013.)
    Line line(count), bow(count), firm(count);
    std::vector<float> bowed, forces, loud(m.chords.size());
    for (std::size_t i = 0; i < count; ++i) {
        line.pull(i, 0.0, 0.015);
        bow.pull(i, 0.0, 0.015);
        firm.pull(i, 0.35, 0.002);
    }
    for (std::size_t c = 0; c < m.chords.size(); ++c)
        for (std::size_t k = m.chords[c].from; k < m.chords[c].to; ++k)
            loud[c] = std::max(loud[c], done[k].strength);
    for (std::size_t c = 0; c < m.chords.size(); ++c) {
        const auto middle = [&](const Making::Chord& of) {
            float x = 0;
            for (std::size_t k = of.from; k < of.to; ++k)
                x += done[k].x / (float) (of.to - of.from);
            return x;
        };
        const float here = middle(m.chords[c]);
        float before = here, after = here;
        if (c > 0 && m.chords[c].start - m.chords[c - 1].start < 0.6)
            before = middle(m.chords[c - 1]);
        if (c + 1 < m.chords.size() && m.chords[c + 1].start - m.chords[c].start < 0.6)
            after = middle(m.chords[c + 1]);
        // (between two that are on the same side of it: there and back)
        const bool back = (here - before) * (here - after) > 0.0f;
        const float swing = back ? std::copysign(std::min(std::fabs(here - before), std::fabs(here - after)), here - before) : 0.0f;
        const auto many = (float) (m.chords[c].to - m.chords[c].from);
        float finger = -2.0f, about = 0.0f, near = 0.0f;
        for (std::size_t k = m.chords[c].from; k < m.chords[c].to; ++k)
            finger += (float) done[k].finger / many;
        for (std::size_t k = c > 8 ? c - 8 : 0; k < std::min(m.chords.size(), c + 9); ++k)
            if (std::fabs(m.chords[k].start - m.chords[c].start) < 0.9) {
                about += loud[k];
                near += 1.0f;
            }
        const double to = 0.030 * std::clamp(swing, -7.0f, 7.0f) + (back ? 0.5 : 1.0) * leanOf(finger);
        const double high = 0.15 * finger - 0.9 * std::clamp(loud[c] - about / near, -0.3f, 0.3f);
        for (std::size_t i = m.indexOf(m.chords[c].start - 0.02), last = m.indexOf(m.chords[c].start + 0.03); i <= last; ++i) {
            line.pull(i, to, 1.0);
            bow.pull(i, high, 1.0);
            firm.pull(i, loud[c], 1.0);
        }
        // Its fingers go up about a note before they strike, the higher the louder and the faster; in a chord it is the hand that does.
        const double since = c > 0 ? m.chords[c].start - m.chords[c - 1].start : 1.0;
        for (std::size_t k = m.chords[c].from; k < m.chords[c].to; ++k) {
            Fingered& n = done[k];
            n.lead = std::clamp((float) since * (1.20f - 0.45f * n.strength), 0.09f, 0.26f);
            n.raise = (raiseOf(n.strength) + 0.16f * clamp01((float) (0.26 - since) / 0.14f)) * (many > 2.0f ? 0.60f : many > 1.0f ? 0.80f : 1.0f) * (1.0f + 0.14f * chance((std::uint32_t) k, 4));
        }
    }
    follow(line, 0.022, roll);
    follow(bow, 0.055, bowed);
    follow(firm, 0.075, forces);

    // Where each finger lands, and its way from one key to the next as the hand carries it.
    std::vector<posture::Pose> pose(count);
    for (std::size_t i = 0; i < count; ++i) {
        pose[i] = poseOf(m.arm[i], level[i]);
        pose[i].roll = 0.07f + roll[i];
    }
    // The elbow spares the wrist some of its turn.
    std::vector<float> elbow;
    line.clear();
    for (std::size_t i = 0; i < count; ++i)
        line.pull(i, posture::elbowAt(pose[i].x, side), 1.0);
    follow(line, 0.15, m.elbow);
    line.clear();
    for (std::size_t i = 0; i < count; ++i)
        line.pull(i, m.elbow[i] + posture::elbowOf(pose[i].x, pose[i].yaw, side) - posture::elbowOf(pose[i].x, posture::yawFrom(m.elbow[i], pose[i].x), side), 1.0);
    follow(line, 0.08, elbow);
    const auto topOf = [](const Fingered& n) { return (n.black ? kBlackTop : 0.0f) - (n.black ? 0.30f : 0.40f) * n.z / kKeyLength + 0.94f * kTipFlesh[n.finger]; };
    for (Fingered& n : done) {
        const std::size_t i = m.indexOf(n.start + 0.02);
        const auto which = (std::uint32_t) (&n - done.data());
        const Vec3 tip = posture::tipAt(n.finger, pose[i], posture::restOf(n.finger, pose[i].open), topOf(n));
        n.z = std::clamp(n.z + 0.09f * chance(which, 1), 1.3f, n.black ? 3.78f : 5.98f);
        n.x = acrossKey(n.key, side, tip.x + 0.06f * chance(which, 2), n.z);
    }
    std::array<std::vector<float>, 5> aside, reach;
    Line in(count), out(count);
    for (int pass = 0; pass < 8; ++pass)
        for (int f = 0; f < 5; ++f) {
            const auto o = (std::size_t) f;
            const double apart = std::min(120.0, 2.0 * std::pow(2.2, pass)); // (more and more firmly: beside its neighbours)
            in.clear();
            out.clear();
            for (std::size_t i = 0; i < count; ++i) {
                const Making::At& a = at[o][i];
                const float open = pose[i].open;
                const posture::Turn turn = posture::turnOf(f, open);
                // One that plays nothing does not stay as spread as those that do.
                const posture::Reach loose = posture::restOf(f, 1.0f + 0.45f * (open - 1.0f));
                if (a.note >= 0) { // on its key; before, already as it will be there: the hand brings it
                    const Fingered& n = done[(std::size_t) a.note];
                    const posture::Pose& of = pose[a.hold > 0.0f ? i : std::max(i, m.indexOf(n.start))];
                    const posture::Reach there = posture::reachOf(f, of, { n.x, topOf(n), n.z });
                    const double w = a.hold > 0.0f ? 150.0 : 0.6 * a.soon;
                    in.pull(i, std::clamp(there.aside, turn.least, turn.most), w);
                    out.pull(i, there.length, w);
                }
                if (a.hold > 0.0f)
                    continue;
                float wished = loose.aside;
                double w = 0.05 + 1.5 * a.back; // (let go, it comes back under the hand, which leaves)
                out.pull(i, loose.length, w);
                if (f == 0 && !ways.empty()) { // (the thumb keeps out of the other hand)
                    wished += 0.50f * std::fabs(ways[i].over);
                    if (const float least = ways[i].room > -900.0f ? tuckedIn(pose[i], loose.length, ways[i].room) : -9.0f; wished < least) {
                        wished = least;
                        w = std::max(w, 8.0);
                    }
                }
                if (pass > 0 && f > 0) { // its neighbours take it along a little, and it keeps off them
                    float along = 0.0f, sum = 0.0f;
                    for (int k = std::max(1, f - 1); k <= std::min(4, f + 1); ++k)
                        if (k != f && at[(std::size_t) k][i].hold > 0.0f) {
                            along += 0.5f * (aside[(std::size_t) k][i] - posture::restOf(k, open).aside);
                            sum += 1.0f;
                        }
                    wished += sum > 0.0f ? along / sum : 0.0f;
                    // Where a fingertip is across the hand, stretched as it is.
                    const auto farAt = [&](int k) {
                        const float down = posture::kKnuckleHeight + posture::knuckleOf(k, open).y - 0.25f, l = reach[(std::size_t) k][i];
                        return std::sqrt(std::max(1.0f, l * l - down * down));
                    };
                    const auto placed = [&](int k) { return posture::knuckleOf(k, open).x + farAt(k) * std::sin(aside[(std::size_t) k][i]); };
                    const float root = posture::knuckleOf(f, open).x, far = farAt(f);
                    const auto toward = [&](float x) { return std::asin(std::clamp((x - root) / far, -0.9f, 0.9f)); };
                    const float least = f > 1 ? toward(placed(f - 1) + 0.70f) : -9.0f, most = f < 4 ? toward(placed(f + 1) - 0.70f) : 9.0f;
                    if (least > most) { // no room for it: halfway
                        wished = 0.5f * (least + most);
                        w = apart;
                    } else if (wished < least || wished > most) {
                        wished = std::clamp(wished, least, most);
                        w = apart;
                    } else if (a.note >= 0 && a.soon > 0.0f) { // (nor on its way to its key, before the other has gone)
                        const Fingered& n = done[(std::size_t) a.note];
                        const float there = posture::reachOf(f, pose[std::max(i, m.indexOf(n.start))], { n.x, topOf(n), n.z }).aside;
                        if (there < least || there > most) {
                            wished = std::clamp(there, least, most);
                            w = apart;
                        }
                    }
                }
                in.pull(i, std::clamp(wished, turn.least, turn.most), w);
            }
            follow(in, 0.042, aside[o]);
            follow(out, 0.042, reach[o]);
        }

    // The hand in the air: from the last key let go to the next one struck.
    flights.clear();
    double left = -1e9;
    for (std::size_t c = 0; c < m.chords.size(); ++c) {
        const double start = m.chords[c].start, time = start - left;
        if (c > 0 && time > 0.04) {
            float force = 0.0f;
            unsigned fingers = 0, before = 0;
            for (std::size_t k = m.chords[c].from; k < m.chords[c].to; ++k) {
                force = std::max(force, done[k].strength);
                fingers |= 1u << done[k].finger;
            }
            for (std::size_t k = m.chords[c - 1].from; k < m.chords[c - 1].to; ++k)
                before |= 1u << done[k].finger;
            const float far = std::fabs(pose[m.indexOf(start)].x - pose[m.indexOf(left)].x);
            // (a finger that strikes again takes the hand up with it; two that follow each other hardly)
            // (and what is loud comes from the arm, a chord above all)
            const float many = std::min(3.0f, (float) (m.chords[c].to - m.chords[c].from - 1));
            const float wish = 0.06f + (0.92f + 0.16f * many) * std::pow(force, 1.15f) + 0.075f * std::min(22.0f, far) + ((fingers & before) != 0 ? 0.08f + 0.28f * force : 0.0f) + (time > 0.5 ? 0.12f : 0.0f);
            const auto most = (float) (90.0 * time * time); // what an arm can do in that time
            flights.push_back({ left, start, (1.0f + 0.16f * chance((std::uint32_t) c, 3)) * wish * most / (wish + most) });
        }
        for (std::size_t k = m.chords[c].from; k < m.chords[c].to; ++k)
            left = std::max(left, done[k].end);
    }

    moments.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        Moment& to = moments[i];
        to.x = pose[i].x;
        to.z = pose[i].z;
        to.yaw = pose[i].yaw;
        to.open = pose[i].open;
        to.level = level[i];
        to.roll = pose[i].roll;
        to.wrist = bowed[i];
        to.force = clamp01(forces[i]);
        to.elbow = elbow[i];
        to.over = ways.empty() ? 0.0f : ways[i].over;
        to.roof = posture::kNoRoof;
        for (std::size_t f = 0; f < 5; ++f)
            to.fingers[f] = { aside[f][i], reach[f][i] };
    }
    passUnder();
}

float HandPlan::roofAt(const Aim& aim) const
{
    posture::Pose own = aim.pose; // (as the hand sees it)
    std::array<Vec3, 5> tips = aim.tips;
    own.x *= (float) side;
    for (Vec3& t : tips)
        t.x *= (float) side;
    const float roof = posture::roofOver(own, tips, std::min(tips[0].y, lowestAt(tips[0].z)));
    return roof < posture::kNoRoof ? roof - own.y : roof;
}

float HandPlan::roofAlong(const Aim& from, const Aim& to) const
{
    constexpr int kParts = 4;
    float least = posture::kNoRoof;
    for (int i = 1; i <= kParts; ++i) {
        const float s = (float) i / (float) kParts;
        Aim a = to;
        const auto part = [s](float& v, float was) { v = mix(was, v, s); };
        part(a.pose.x, from.pose.x);
        part(a.pose.y, from.pose.y);
        part(a.pose.z, from.pose.z);
        part(a.pose.yaw, from.pose.yaw);
        part(a.pose.pitch, from.pose.pitch);
        part(a.pose.roll, from.pose.roll);
        part(a.pose.open, from.pose.open);
        for (std::size_t f = 0; f < 5; ++f) {
            part(a.tips[f].x, from.tips[f].x);
            part(a.tips[f].y, from.tips[f].y);
            part(a.tips[f].z, from.tips[f].z);
        }
        a.tips[0].y = std::max(from.tips[0].y, to.tips[0].y);
        least = std::min(least, roofAt(a));
    }
    return least;
}

/// The thumb passes under the others, never through one: a hand that goes over it, or that it goes under, keeps it by the keys,
/// and it goes up for its next strike once it is out. So, how high it may go, a little before and a little after it has to be so.
void HandPlan::passUnder()
{
    const std::size_t count = moments.size();
    std::vector<float> roof(count, posture::kNoRoof);
    bool any = false;
    for (std::size_t i = 0; i < count; i += 2) { // (what is about a moment counts for it: every other one is enough)
        // (most of the time it is plainly beside the index, seen from above)
        const Moment& m = moments[i];
        const posture::Reach &thumb = m.fingers[0], &index = m.fingers[1];
        const Vec3 root = posture::knuckleOf(0, m.open), other = posture::knuckleOf(1, m.open);
        const float far = std::sqrt(std::max(1.0f, thumb.length * thumb.length - 1.2f));
        const float x = root.x + far * std::sin(thumb.aside) - other.x, z = root.z - far * std::cos(thumb.aside) - other.z;
        if (x * std::cos(index.aside) + z * std::sin(index.aside) < -posture::kBeside - 0.05f)
            continue;
        roof[i] = roofAt(aimOf(m, origin + kStep * (double) i, 1.0));
        any = any || roof[i] < posture::kNoRoof;
    }
    if (!any)
        return;
    constexpr std::size_t kAbout = 3; // moments
    constexpr float kEven[2 * kAbout + 1] = { 1 / 64.0f, 6 / 64.0f, 15 / 64.0f, 20 / 64.0f, 15 / 64.0f, 6 / 64.0f, 1 / 64.0f };
    constexpr float kHigh = 1.0f; // (higher than a thumb goes over its hand)
    std::vector<float> least(count);
    for (std::size_t i = 0; i < count; ++i) {
        least[i] = kHigh;
        for (std::size_t k = i > kAbout ? i - kAbout : 0; k <= std::min(count - 1, i + kAbout); ++k)
            least[i] = std::min(least[i], roof[k]);
    }
    for (std::size_t i = 0; i < count; ++i) {
        float even = 0.0f;
        for (std::size_t k = 0; k <= 2 * kAbout; ++k)
            even += kEven[k] * least[(std::size_t) std::clamp((std::ptrdiff_t) (i + k) - (std::ptrdiff_t) kAbout, (std::ptrdiff_t) 0, (std::ptrdiff_t) count - 1)];
        moments[i].roof = even;
    }
}

void HandPlan::gesture()
{
    moments.clear();
    flights.clear();
    ways.clear();
    if (done.empty())
        return;
    Making m;
    begin(m);
    for (int pass = 0; pass < kPasses; ++pass)
        glide(m, pass);
    finish(m);
}

/// How high a flight is at an instant: it springs off the keys, stays up while there is time, and falls onto the next ones.
float HandPlan::flying(const Flight& f, double t) noexcept
{
    const auto time = (float) (f.to - f.from), at = (float) (t - f.from);
    if (at <= 0.0f || at >= time)
        return 0.0f;
    const float rise = std::min(0.55f * time, 0.17f), fall = std::min(0.45f * time, 0.14f);
    return f.height * mix(ease(at / rise), sprung(at / rise), 0.5f) * (1.0f - struck((at - time + fall) / fall));
}

HandPlan::Moment HandPlan::momentAt(double now) const
{
    // Between two moments, a curve through those about them.
    const double p = std::clamp((now - origin) / kStep, 0.0, (double) (moments.size() - 1));
    const auto i = std::min((std::size_t) p, moments.size() - 2);
    const auto u = (float) (p - (double) i);
    const Moment& a = moments[i > 0 ? i - 1 : 0];
    const Moment& b = moments[i];
    const Moment& c = moments[i + 1];
    const Moment& d = moments[std::min(i + 2, moments.size() - 1)];
    const float wa = 0.5f * u * (u * (2.0f - u) - 1.0f), wb = 0.5f * (u * u * (3.0f * u - 5.0f) + 2.0f), wc = 0.5f * u * (u * (4.0f - 3.0f * u) + 1.0f), wd = 0.5f * u * u * (u - 1.0f);
    const auto between = [&](auto of) { return wa * of(a) + wb * of(b) + wc * of(c) + wd * of(d); };
    Moment m;
    m.x = between([](const Moment& k) { return k.x; });
    m.z = between([](const Moment& k) { return k.z; });
    m.yaw = between([](const Moment& k) { return k.yaw; });
    m.open = between([](const Moment& k) { return k.open; });
    m.level = between([](const Moment& k) { return k.level; });
    m.roll = between([](const Moment& k) { return k.roll; });
    m.over = between([](const Moment& k) { return k.over; });
    m.elbow = between([](const Moment& k) { return k.elbow; });
    m.wrist = between([](const Moment& k) { return k.wrist; });
    m.force = between([](const Moment& k) { return k.force; });
    m.roof = between([](const Moment& k) { return k.roof; });
    m.calm = between([](const Moment& k) { return k.calm; });
    for (std::size_t f = 0; f < 5; ++f)
        m.fingers[f] = { between([f](const Moment& k) { return k.fingers[f].aside; }), between([f](const Moment& k) { return k.fingers[f].length; }) };
    return m;
}

HandPlan::Moment HandPlan::mixed(const Moment& a, const Moment& b, float t) noexcept
{
    Moment m = a;
    using Part = float Moment::*;
    constexpr Part parts[] = { &Moment::x, &Moment::z, &Moment::yaw, &Moment::open, &Moment::level, &Moment::roll, &Moment::lift, &Moment::over, &Moment::elbow,
                               &Moment::wrist, &Moment::force, &Moment::ready, &Moment::roof, &Moment::calm };
    for (const Part of : parts)
        m.*of = mix(a.*of, b.*of, t);
    for (std::size_t f = 0; f < 5; ++f)
        m.fingers[f] = { mix(a.fingers[f].aside, b.fingers[f].aside, t), mix(a.fingers[f].length, b.fingers[f].length, t) };
    return m;
}

HandPlan::Aim HandPlan::at(double now, double rate, const Idle& idle) const
{
    if (done.empty()) {
        Aim none;
        none.age.fill(100.0f);
        return none;
    }
    Moment m = moments.empty() ? reach(now) : momentAt(now);
    float waits = 0.0f, gone = 0.0f;
    if (const auto after = std::upper_bound(rests.begin(), rests.end(), now, [](double t, const Rest& r) { return t < r.from; }); after != rests.begin() && now < (after - 1)->to) {
        const Rest& r = *(after - 1);
        const double lasts = (std::min(r.to, ends) - r.from) / std::max(0.05, rate);
        waits = awayAt(r, now);
        // No room for it there: the other hand plays all over its side. (Little by little: the keys shown may be on the move.)
        const float edge = idle.edge(side), crowded = ease((r.clear - edge + 1.5f) / 1.5f);
        gone = crowded * waits;
        if (idle.after < Idle::kNever && lasts > std::max((double) idle.after, Idle::kAbsence)) {
            if (!idle.open)
                gone = waits; // (it is known for how long it is not needed: it leaves at once)
            else if (const double from = r.from + kLeaves + idle.after * rate; r.to - from > Idle::kRest)
                gone = std::max(gone, std::min(awayAt({ from - kLeaves, r.to }, now), waits));
        }
        const bool atOnce = !idle.open && gone >= waits;
        waits *= atOnce ? 0.0f : 1.0f - crowded;
        if (waits > 0.0f)
            m = mixed(m, waitingAt(std::clamp(std::max(idle.place(side), r.clear), -1000.0f, edge)), waits);
        m.calm = std::max(waits, gone);
        m.z += kBackward * gone;
        m.lift += 0.5f * gone;
    }
    Aim a = aimOf(m, now, rate);
    if (ends > begins) // (as long as either hand plays, and a little before and after)
        a.presence = ease((float) ((now - begins) / rate + 2.0) / 1.2f) * (1.0f - ease((float) ((now - ends) / rate - 2.5) / 1.2f));
    a.presence *= 1.0f - ease((gone - 0.35f) / 0.55f);
    a.waits = waits;
    a.gone = gone;
    a.tips[0].y = std::min(a.tips[0].y, a.pose.y + roofAt(a)); // (slower or faster than it is written, the fingers' strokes are not where they were foreseen)
    return a;
}

/// A hand that waits: over the front of the white keys, its fingers at ease, a little back from where it plays.
HandPlan::Moment HandPlan::waitingAt(float x) const
{
    Moment m;
    m.x = x;
    m.z = posture::kKnuckleZ + 0.9f;
    m.yaw = posture::yawAt(x, side);
    m.elbow = posture::elbowOf(x, m.yaw, side);
    m.roll = 0.07f;
    m.lift = 0.22f;
    m.force = 0.3f;
    m.calm = 1.0f;
    for (int f = 0; f < 5; ++f)
        m.fingers[(std::size_t) f] = posture::restOf(f, 1.0f);
    return m;
}

/// The rests that are worth going elsewhere for: those the other hand plays through. (A silence of both is the music's own: they stay
/// over their keys, unless it is a long one.)
void HandPlan::findRests(const HandPlan& other)
{
    rests.clear();
    if (done.empty())
        return;
    const auto endOf = [](const HandPlan& p) {
        double latest = -kLater;
        for (const Fingered& n : p.done)
            latest = std::max(latest, n.end);
        return latest;
    };
    const double last = endOf(*this);
    begins = other.done.empty() ? done.front().start : std::min(done.front().start, other.done.front().start);
    ends = other.done.empty() ? last : std::max(last, endOf(other));
    const auto add = [&](double from, double to) {
        const double until = std::min(to, ends), lasts = until - from;
        if (lasts < Idle::kRest)
            return;
        const bool plays = std::any_of(other.done.begin(), other.done.end(), [&](const Fingered& n) { return n.end > from + 0.3 && n.start < until - 0.3; });
        if (plays || lasts > 2.0 * Idle::kRest)
            rests.push_back({ from, to });
    };
    add(begins, done.front().start);
    double from = done.front().end;
    for (const Fingered& n : done) {
        add(from, n.start);
        from = std::max(from, n.end);
    }
    add(from, kLater);
}

/// It sets off a moment after its last note, takes its time, and is back over its keys a little before the next one.
float HandPlan::awayAt(const Rest& r, double now) const
{
    const double lasts = std::min(r.to, ends) - r.from, out = std::clamp(0.28 * lasts, 0.8, 1.5), back = std::clamp(0.25 * lasts, 0.7, 1.2);
    const float goes = r.from <= begins ? 1.0f : smoothly((float) ((now - r.from - kLeaves) / out)); // (it was there before the music began)
    return goes * (r.to >= kLater ? 1.0f : 1.0f - smoothly((float) ((now - (r.to - kBack - back)) / back)));
}

bool HandPlan::restsAt(double now) const
{
    const auto after = std::upper_bound(rests.begin(), rests.end(), now, [](double t, const Rest& r) { return t < r.from; });
    return after != rests.begin() && now < (after - 1)->to && awayAt(*(after - 1), now) >= 0.999f;
}

void HandPlan::makeWay(HandPlan& left, HandPlan& right)
{
    left.findRests(right);
    right.findRests(left);
    sideBySide(left, right);
    // How far each has to be from the middle in its rests, for the other one to be as if it were alone.
    const std::array<HandPlan*, 2> hands { &left, &right };
    for (std::size_t h = 0; h < 2; ++h) {
        const HandPlan& other = *hands[1 - h];
        if (other.moments.empty())
            continue;
        for (Rest& r : hands[h]->rests)
            for (double t = std::max(r.from, other.origin), until = std::min({ r.to, r.to >= kLater ? hands[h]->ends : r.to, other.origin + kStep * (double) other.moments.size() }); t < until; t += 0.05)
                if (!other.restsAt(t))
                    r.clear = std::max(r.clear, kClear - other.momentAt(t).x);
    }
}

float HandPlan::keyAt(const Fingered& n, double now, double rate) const
{
    // (a stroke further away than that has nothing to say of where the key is now)
    if (n.start > now + KeyTravel::kAhead * rate || (n.asked >= n.start && n.asked < now - rate))
        return 0.0f;
    KeyTravel key(now, rate, !moments.empty());
    const auto first = std::lower_bound(done.begin(), done.end(), std::min(n.start, now) - 1.5 * rate, [](const Fingered& a, double t) { return a.start < t; });
    for (auto it = first; it != done.end() && it->start <= now + KeyTravel::kAhead * rate; ++it)
        if (it->key == n.key)
            key.add(it->start, it->asked, it->strength);
    return key.down();
}

HandPlan::Aim HandPlan::aimOf(const Moment& m, double now, double rate) const
{
    Aim a;
    a.age.fill(100.0f);
    a.least.fill(-10.0f);
    rate = std::max(0.05, rate);

    // It is there from a little before its first note until a little after its last.
    double latest = done.back().start;
    for (const auto& own : byFinger)
        if (!own.empty()) {
            const Fingered& n = done[own.back()];
            latest = std::max(latest, n.end < n.start ? now : n.end);
        }
    a.presence = ease((float) ((now - done.front().start) / rate + 2.0) / 1.2f) * (1.0f - ease((float) ((now - latest) / rate - 2.5) / 1.2f));

    // In the air between two strokes: the whole arm when there is time, its wrist first; in a hurry, the hand alone, from the
    // wrist.
    float lift = m.lift, wrist = m.lift, landed = 0.0f;
    const auto next = std::upper_bound(flights.begin(), flights.end(), now, [](double t, const Flight& f) { return t < f.from; });
    for (auto it = next - flights.begin() >= 2 ? next - 2 : flights.begin(); it != flights.end() && it <= next; ++it) {
        const float whole = ease((float) (it->to - it->from - 0.12) / 0.35f);
        lift += (1.0f - 0.7f * m.calm) * flying(*it, now);
        wrist += (1.0f - 0.7f * m.calm) * mix(0.25f, 1.15f, whole) * flying(*it, now + 0.055 * whole);
        landed += std::min(0.30f, 0.26f * it->height) * given((float) ((now - it->to) / rate)); // it lands with its weight
    }
    // And the hand gives with each strike, and springs back; the fingers that do not strike go up a little.
    float give = 0.0f;
    std::array<float, 5> beat {};
    for (std::size_t f = 0; f < 5; ++f) {
        const auto& own = byFinger[f];
        auto n = std::upper_bound(own.begin(), own.end(), now, [&](double t, std::size_t k) { return t < done[k].start; });
        for (int k = 0; k < 3 && n != own.begin(); ++k) {
            const Fingered& was = done[*--n];
            const auto since = (float) ((now - was.start) / rate);
            give += (0.012f + 0.25f * was.strength) * given(since);
            beat[f] = std::max(beat[f], since < 0.8f ? (0.12f + 1.10f * was.strength) * since / 0.06f * std::exp(1.0f - since / 0.06f) : 0.0f);
        }
    }
    give = 0.42f * std::tanh(1.2f * give / 0.42f) + landed;

    posture::Pose& p = a.pose;
    p.x = m.x;
    p.z = m.z + 0.4f * give; // (a finger is firm: the weight that comes on it sends the hand back a little)
    p.yaw = m.yaw;
    p.open = m.open;
    p.roll = m.roll;
    p.y = posture::kKnuckleHeight - 0.40f * std::max(0.0f, m.open - 1.0f) + m.level + lift - give;
    p.pitch = posture::kSlope - (m.over > 0.0f ? 0.20f : 0.04f) * m.over + (lift - wrist - m.wrist + 0.7f * give) / posture::wristOf().z;

    // The fingers' rise and fall.
    std::array<float, 5> rest {}, touches {};
    for (int f = 0; f < 5; ++f) {
        constexpr float kHover[5] = { 0.16f, 0.27f, 0.30f, 0.33f, 0.36f }; // the thumb stays by the keys, the outer fingers float
        const auto o = (std::size_t) f;
        const auto& own = byFinger[o];
        const float hover = kTipFlesh[o] + kHover[o] * nearKeys(m.force) + 0.35f * std::max(0.0f, m.level) + (f == 0 ? 0.90f : 0.55f) * std::max(0.0f, m.over) + lift + 0.7f * std::max(0.0f, lift - wrist);
        const auto after = std::upper_bound(own.begin(), own.end(), now, [&](double t, std::size_t k) { return t < done[k].start; });
        const auto from = after - own.begin() >= 2 ? after - 2 : own.begin(), until = own.end() - after >= 2 ? after + 2 : own.end();
        const auto roomBefore = [&](auto it) { return it == own.begin() ? 1.0f : (float) ((done[*it].start - done[*(it - 1)].end) / rate); };
        const auto roomAfter = [&](auto it) { return it + 1 == own.end() ? 1.0f : (float) ((done[*(it + 1)].start - done[*it].end) / rate); };
        // Free, it hangs from the hand: higher over the black keys, a little higher as the others strike.
        const float depth = posture::tipAt(f, p, m.fingers[o], hover).z;
        rest[o] = hover + 0.36f * ease((4.55f - depth) / 0.7f) * (1.0f - clamp01(m.level / kOverBlack));
        const float ready = m.ready * (f == m.next ? 1.9f : 1.0f);
        float up = ready;
        for (std::size_t k = 0; k < 5; ++k)
            up = std::max(up, k != o ? ready + 0.13f * beat[k] : 0.0f);
        if (after != own.begin()) // it springs off the key it lets go
            if (const Fingered& n = done[*(after - 1)]; n.end >= n.start && now > n.end) {
                const auto over = (float) ((now - n.end) / rate) / 0.055f;
                up = std::max(up, over < 12.0f ? (0.04f + 0.44f * n.strength) * over * std::exp(1.0f - over) : 0.0f);
            }
        // Before it strikes it goes up, waits and sinks a little, then falls: as high as it has the time for.
        const auto fallOf = [&](auto it) { return std::clamp(0.50f * roomBefore(it), 0.024f, dropOf(done[*it].strength)); };
        for (auto it = after; it != until; ++it) {
            const Fingered& n = done[*it];
            const auto age = (float) ((now - n.start) / rate), falls = -pressedFor(n.strength) - fallOf(it), from = std::max((float) (-n.lead / rate) - 0.11f, -roomBefore(it));
            if (age <= from || falls - from < 0.005f)
                continue;
            const float top = from + std::min(0.11f, 0.7f * (falls - from));
            up = std::max(up, n.raise * std::min(1.0f, (falls - from) / 0.06f) * sprung((age - from) / (top - from)) * (1.0f - 0.18f * clamp01((age - top) / std::max(0.01f, falls - top))));
        }
        if (f == 0) // (under another finger the thumb goes no higher than lets it pass)
            up = std::min(up, std::max(p.y + m.roof, lowestAt(depth)) - rest[o]);
        // (It is the knuckle that takes it up, its two last joints staying as they are, a hair straighter: it is seen from above, where
        // a finger that curls as it rises does not seem to. The thumb turns about its root, straight.)
        posture::Reach raised = m.fingers[o];
        raised.length += (f == 0 ? 0.30f : 0.05f) * up;
        Vec3 tip = posture::tipAt(f, p, raised, rest[o] + up);
        for (auto it = from; it != until; ++it) {
            const Fingered& n = done[*it];
            const auto age = (float) ((now - n.start) / rate), over = n.end < n.start ? -1.0f : (float) ((now - n.end) / rate);
            const float fall = keyAt(n, now, rate);
            const float surface = (n.black ? kBlackTop : 0.0f) - (n.black ? 0.30f : 0.40f) * fall * n.z / kKeyLength + 0.94f * kTipFlesh[o];
            const float drop = fallOf(it), contact = pressedFor(n.strength), rise = std::clamp(0.55f * roomAfter(it), 0.030f, 0.10f);
            const float touch = std::min(strikes((age + contact + drop) / drop, n.strength), 1.0f - sprung(over / rise));
            // (as soon as it leaves the key, the hand takes it along)
            const float there = std::min(ease((age + contact + std::min(drop, 0.045f)) / std::min(drop, 0.045f)), 1.0f - ease(over / std::min(rise, 0.045f)));
            tip = { mix(tip.x, n.x, there), mix(tip.y, surface, touch), mix(tip.z, n.z, there) };
            touches[o] = std::max(touches[o], touch);
            a.least[o] = touch > 0.98f ? surface : a.least[o];
            a.pressed[o] = std::max(a.pressed[o], std::min(fall, touch));
            a.holds[o] = std::max(a.holds[o], touch);
            if (age >= 0.0f) {
                const float glow = (0.30f + 0.70f * std::exp(-age / 0.7f)) * (over < 0.0f ? 1.0f : std::exp(-over / 0.14f)) * (0.45f + 0.55f * n.strength);
                a.lit[o] = std::max(a.lit[o], glow);
                a.age[o] = std::min(a.age[o], age);
            }
        }
        a.tips[o] = tip;
    }
    // No finger moves quite alone: its neighbours go a little of the way with it.
    const auto alone = a.tips;
    for (std::size_t f = 1; f < 5; ++f) {
        float along = 0.0f;
        for (std::size_t o = std::max<std::size_t>(1, f - 1); o <= std::min<std::size_t>(4, f + 1); ++o)
            along += o != f ? 0.16f * (alone[o].y - rest[o]) : 0.0f;
        a.tips[f].y += (1.0f - touches[f]) * std::max(along, -0.10f);
    }
    const auto asked = a.tips;
    settle(p, a.tips, touches);
    for (std::size_t f = 0; f < 5; ++f)
        a.missing = std::max(a.missing, touches[f] * std::hypot(a.tips[f].x - asked[f].x, a.tips[f].z - asked[f].z));
    // x as the scene's again.
    p.x *= (float) side;
    a.elbow = (float) side * m.elbow;
    a.over = m.over;
    for (Vec3& t : a.tips)
        t.x *= (float) side;
    return a;
}

// --- Live ---------------------------------------------------------------------------------------------------------------

/// The finger that seems to come next, from the last strokes of a line: there and back, the one before; on its way, the one after,
/// the thumb once they are all used, or the middle finger over it. No harm if it is another: it was only up, ready.
int HandPlan::seemsNext() const
{
    const std::size_t n = done.size();
    if (n < 2 || done[n - 1].start - done[n - 2].start < kChord || done[n - 1].start - done[n - 2].start > 0.7)
        return -1;
    const Fingered &last = done[n - 1], &before = done[n - 2];
    if (last.key == before.key || (n > 2 && done[n - 3].key == last.key))
        return before.finger;
    const int way = last.x > before.x ? 1 : -1, next = last.finger + way;
    return std::fabs(last.x - before.x) > 4.5f ? -1 : next > 4 ? 0 : next < 0 ? 2 : next;
}

HandPlan::Moment HandPlan::reach(double now, const Way& beside) const
{
    // The last chord places the hand; the notes before it, held or let go a moment ago, as long as they are near: under five
    // fingers it stays where it is, and it leaves at once for what is out of their reach.
    double newest = -1e18, left = -1e18;
    for (const auto& own : byFinger)
        if (!own.empty()) {
            const Fingered& n = done[own.back()];
            newest = std::max(newest, n.start);
            left = std::max(left, n.end < n.start ? now : n.end);
        }
    const auto handOf = [&](std::size_t f) {
        const Fingered& n = done[byFinger[f].back()];
        return n.x - posture::knuckleOf((int) f, 1.0f).x - farOf((int) f, 1.0) * std::sin(posture::restOf((int) f, 1.0f).aside);
    };
    std::array<double, 5> weight {};
    double all = 0.0, x = 0.0;
    for (std::size_t f = 0; f < 5; ++f)
        if (!byFinger[f].empty() && newest - done[byFinger[f].back()].start < kChord) {
            weight[f] = 1.0;
            x += handOf(f);
            all += 1.0;
        }
    x /= std::max(1.0, all);
    double blacks = 0.0;
    all = 0.0;
    for (std::size_t f = 0; f < 5; ++f) {
        if (byFinger[f].empty())
            continue;
        const Fingered& n = done[byFinger[f].back()];
        const bool held = n.end < n.start || n.end > now;
        if (weight[f] <= 0.0 && std::fabs(handOf(f) - x) < 3.0)
            weight[f] = held ? 0.6 : 0.35 * std::exp(-(now - n.end) / 0.4);
        blacks += n.black ? weight[f] : 0.0;
        all += weight[f];
    }
    const float level = all > 0.0 ? kOverBlack * (float) (blacks / all) : 0.0f;
    std::array<Under, 5> keys {};
    for (std::size_t f = 0; f < 5; ++f)
        if (weight[f] > 0.0) {
            const Fingered& n = done[byFinger[f].back()];
            keys[f] = { n.x, n.z, level - (n.black ? kBlackTop : 0.0f), weight[f], n.black }; // (once there, it stays)
        }
    const Arm arm = restOver(keys, side, beside);
    Moment m;
    m.level = level;
    const posture::Pose pose = poseOf(arm, level);
    m.x = pose.x;
    m.z = pose.z;
    m.yaw = pose.yaw;
    m.open = pose.open;
    m.elbow = posture::elbowOf(pose.x, pose.yaw, side);
    // It rolls toward what it has just struck, its wrist up or down with it, as in a gesture known whole; and its fingers wait up,
    // ready: whichever comes next has to be seen to fall.
    float finger = 0.0f, loud = 0.0f, about = 0.0f, near = 0.0f, many = 0.0f;
    for (std::size_t i = done.size(); i-- > 0 && newest - done[i].start < 1.2;) {
        if (newest - done[i].start < kChord) {
            finger += (float) done[i].finger - 2.0f;
            loud = std::max(loud, done[i].strength);
            many += 1.0f;
        }
        about += done[i].strength;
        near += 1.0f;
    }
    finger /= std::max(1.0f, many);
    const float lately = 1.0f - ease((float) (now - newest - 0.5) / 1.0f);
    m.roll = 0.07f + leanOf(finger) * lately;
    about /= std::max(1.0f, near);
    m.wrist = (0.15f * finger - 0.9f * std::clamp(loud - about, -0.3f, 0.3f)) * lately;
    m.force = 0.5f * (loud + about); // (the next note will be about as loud as these)
    m.ready = (0.06f + 0.66f * m.force) * lately;
    m.lift = (0.10f + 0.62f * m.force) * ease((float) (now - left) / 0.22f); // nothing held: it rises, and waits
    m.next = seemsNext();
    for (int f = 0; f < 5; ++f) {
        const auto o = (std::size_t) f;
        m.fingers[o] = posture::restOf(f, 1.0f + 0.45f * (pose.open - 1.0f));
        if (byFinger[o].empty() || weight[o] <= 0.0)
            continue;
        const Fingered& n = done[byFinger[o].back()];
        const auto z = (float) keys[o].depth(f, arm);
        const float w = n.end < n.start ? 1.0f : 1.0f - ease((float) (now - n.end) / 0.12f);
        const Vec3 tip = posture::tipAt(f, pose, posture::restOf(f, pose.open), 0.2f);
        const posture::Reach there = posture::reachOf(f, pose, { acrossKey(n.key, side, tip.x, z), (n.black ? kBlackTop : 0.0f) + 0.94f * kTipFlesh[o], z });
        m.fingers[o] = { mix(m.fingers[o].aside, there.aside, w), mix(m.fingers[o].length, there.length, w) };
    }
    return m;
}

/// Where the notes from `first` on are struck on their keys (live: once for all, as they are).
void HandPlan::land(std::size_t first)
{
    if (first >= done.size())
        return;
    const Moment m = reach(done[first].start);
    posture::Pose pose;
    pose.x = m.x;
    pose.z = m.z;
    pose.yaw = m.yaw;
    pose.open = m.open;
    pose.y = posture::kKnuckleHeight - 0.40f * std::max(0.0f, m.open - 1.0f) + m.level;
    for (std::size_t i = first; i < done.size(); ++i) {
        const Vec3 tip = posture::tipAt(done[i].finger, pose, m.fingers[done[i].finger], (done[i].black ? kBlackTop : 0.0f) + 0.94f * kTipFlesh[done[i].finger]);
        const auto which = (std::uint32_t) (done[i].key + 128.0 * std::fmod(std::fabs(done[i].start) * 100.0, 1000.0));
        done[i].z = std::clamp(tip.z + 0.09f * chance(which, 1), 1.3f, done[i].black ? 3.78f : 5.98f);
        done[i].x = acrossKey(done[i].key, side, tip.x + 0.06f * chance(which, 2), done[i].z);
    }
}

void LiveHand::reset()
{
    plan.clear();
    seen = -1e18;
    begun = waiting = leaving = false;
    calm = 0.0f;
}

void LiveHand::follow(const std::vector<Note>& notes)
{
    std::vector<Note> fresh;
    for (const Note& n : notes) {
        if (n.hand != hand || n.key < 21 || n.key > 108)
            continue;
        if (n.start > seen)
            fresh.push_back(n);
        else if (n.end >= n.start)
            plan.release(n.key, n.start, n.end);
    }
    for (std::size_t i = 0; i < fresh.size();) {
        std::size_t j = i;
        while (j < fresh.size() && fresh[j].start - fresh[i].start < kChord)
            ++j;
        plan.add(fresh.data() + i, (int) (j - i), plan.besideAt(notes, fresh[i].start));
        seen = std::max(seen, fresh[j - 1].start);
        i = j;
    }
}

HandPlan::Aim LiveHand::at(double now, double dt, const Meeting& meeting, const Idle& idle)
{
    if (plan.empty()) {
        begun = waiting = leaving = false;
        return shown = plan.at(now);
    }
    // Each thing follows as a weight on a spring that does not swing back: it starts and stops without a jerk, and carries
    // its speed from one note to the next. A finger with a key to press is the quickest.
    const auto step = (float) dt;
    const auto spring = [&](float& at, float goal, float& v, float quick) {
        const float d = at - goal, k = (v + quick * d) * step, e = std::exp(-quick * step);
        v = (v - quick * k) * e;
        at = goal + (d + k) * e;
    };
    const std::size_t me = hand == Hand::right ? 1 : 0;
    const HandPlan::Way& way = meeting.ways[me];
    const float over = way.over;
    HandPlan::Moment to = wished = plan.reach(now);
    if (way.firm > 0.0f)
        to = plan.reach(now, way);
    // Nothing to play for a while, and the other hand does: it goes and waits on its own side, or leaves. Nobody knows when its next
    // note comes, so that it is by how long ago the last one was; and it is back the faster.
    const double quiet = meeting.quiet[me], theirs = meeting.quiet[1 - me];
    const float place = idle.place(plan.side), edge = idle.edge(plan.side), clear = meeting.clear[me];
    if (quiet < 0.05)
        waiting = leaving = false;
    else {
        const bool always = idle.after >= Idle::kNever, pushed = way.firm > 0.0f && way.to > wished.x + 2.0f;
        if (!waiting && !leaving && theirs < 1.5 && quiet > (pushed ? 0.7 : 1.5)) {
            waiting = idle.after >= 1.5f;
            leaving = !waiting;
            waitsAt = std::min(edge, std::max(place, clear + 0.5f));
            middle = place;
        }
        waitsAt += place - middle; // (the keys shown move: it goes with them)
        middle = place;
        if (waiting && clear > waitsAt + 0.3f) // (out of the way at once, not step by step)
            waitsAt = std::min(edge, clear + 3.0f);
        leaving = leaving || (waiting && clear > edge + 0.5f) || (always ? std::min(quiet, theirs) > 10.0 : quiet > std::max((double) idle.after, 2.5));
    }
    if (waiting)
        to = wished = plan.waitingAt(waitsAt);
    if (leaving) {
        to.z += kBackward;
        to.lift += 0.5f;
        to.calm = 1.0f;
    }
    to.over = over;
    if (const auto& thumb = plan.byFinger[0]; thumb.empty() || (plan.done[thumb.back()].end >= plan.done[thumb.back()].start && plan.done[thumb.back()].end < now - 0.1))
    { // (it keeps out of the other hand)
        posture::Pose is;
        is.x = begun ? moment.x : to.x;
        is.yaw = begun ? moment.yaw : to.yaw;
        is.open = begun ? moment.open : to.open;
        is.y = posture::kKnuckleHeight;
        to.fingers[0].aside = std::max(to.fingers[0].aside + 0.50f * std::fabs(over), way.room > -900.0f ? tuckedIn(is, to.fingers[0].length, way.room) : -9.0f);
    }
    to.level += upFor(over);
    to.z += inFor(over);
    const auto there = [&](HandPlan::Aim& a) { // (without anybody to say for how long it has been resting, it leaves a little after its last note)
        a.presence = quiet > 0.0 ? (leaving ? 0.0f : 1.0f) : a.presence;
        a.waits = waiting ? calm : 0.0f;
        a.gone = leaving ? calm : 0.0f;
    };
    if (!begun || shown.presence <= 0.001f || dt > 0.5) {
        moment = to;
        speed.fill(0.0f);
        begun = true;
        calm = to.calm;
        shown = plan.aimOf(moment, now, 1.0);
        there(shown);
        return shown;
    }
    calm += (to.calm - calm) * (1.0f - std::exp(-(to.calm > calm ? 7.0f : 30.0f) * step));
    moment.calm = calm;
    const auto calmly = [&](float quick) { return mix(quick, 4.6f, calm); };
    // Far from where it plays, it hurries there, over the keys; near, its fingers are there before it, and it takes its time.
    const float far = std::fabs(to.x - moment.x);
    to.lift = std::max(to.lift, 0.55f * ease((far - 0.8f) / 4.0f));
    constexpr int kParts = 8;
    // (where a finger cannot be on its key yet for want of the hand, it does not take its time)
    const float wanted = ease((shown.missing - 0.10f) / 0.45f);
    const float quick = calmly(27.0f + std::max(std::clamp(6.0f * (far - 0.8f), 0.0f, 13.0f), 20.0f * wanted)), part = step / (float) kParts;
    for (int i = 0; i < kParts; ++i) { // (no arm starts at more than some 50 m/s^2, whatever the hurry)
        const float d = to.x - moment.x;
        float a = quick * quick * d - 2.0f * quick * speed[0];
        if (a * d > 0.0f)
            a = std::clamp(a, -kHurry, kHurry);
        speed[0] += a * part;
        moment.x += speed[0] * part;
    }
    // (the elbow comes after, and as long as it is behind the hand points where the forearm does)
    const float behind = posture::yawFrom(moment.elbow, moment.x) - posture::yawFrom(posture::elbowOf(moment.x, to.yaw, hand == Hand::right ? 1 : -1), moment.x);
    spring(moment.z, to.z, speed[1], calmly(28.0f + 12.0f * wanted));
    spring(moment.yaw, to.yaw + behind * (1.0f - 0.7f * wanted), speed[2], calmly(28.0f + 8.0f * wanted));
    spring(moment.open, to.open, speed[3], calmly(34.0f + 10.0f * wanted));
    spring(moment.level, to.level, speed[4], calmly(32.0f));
    spring(moment.lift, to.lift, speed[5], calmly(to.lift < moment.lift ? 65.0f : 42.0f)); // (it falls faster than it rises)
    spring(moment.roll, to.roll, speed[27], calmly(34.0f));
    spring(moment.wrist, to.wrist, speed[28], calmly(20.0f));
    moment.over += (to.over - moment.over) * (1.0f - std::exp(-12.0f * step));
    moment.next = to.next;
    moment.force += (to.force - moment.force) * (1.0f - std::exp(-14.0f * step));
    moment.ready += (to.ready - moment.ready) * (1.0f - std::exp(-(to.ready > moment.ready ? 40.0f : 8.0f) * step));
    // (heavy, but no wrist bends for it as far as a hand can go, and in a leap the whole arm goes: then it comes along)
    const float bent = moment.yaw - posture::forearmAt(moment.elbow, moment.x);
    spring(moment.elbow, to.elbow, speed[26], calmly(10.0f + 18.0f * ease((std::fabs(bent) - 0.22f) / 0.30f) + 20.0f * wanted));
    for (std::size_t f = 0; f < 5; ++f) {
        spring(moment.fingers[f].aside, to.fingers[f].aside, speed[6 + 2 * f], calmly(46.0f));
        spring(moment.fingers[f].length, to.fingers[f].length, speed[7 + 2 * f], calmly(46.0f));
    }
    // Its thumb goes under the others all the way from where it is to where it will be, and up again once it is out.
    const float roof = plan.roofAlong(shown, plan.aimOf(to, now, 1.0));
    moment.roof = std::min(roof, moment.roof + 30.0f * step);
    HandPlan::Aim a = plan.aimOf(moment, now, 1.0);
    const float carried[2] = { a.pose.x - shown.pose.x, a.pose.z - shown.pose.z };
    for (std::size_t f = 0; f < 5; ++f) { // (nobody told it what was coming: a finger is on its key in two or three pictures, the sooner the louder)
        const Vec3 goal = a.tips[f];
        Vec3 tip { shown.tips[f].x + carried[0], shown.tips[f].y, shown.tips[f].z + carried[1] };
        const float rate = mix(50.0f, 85.0f, a.holds[f]);
        spring(tip.x, goal.x, speed[16 + 2 * f], rate);
        spring(tip.z, goal.z, speed[17 + 2 * f], rate);
        tip.y = mix(tip.y, goal.y, 1.0f - std::exp(-step / (goal.y < tip.y ? 0.022f - 0.0125f * std::sqrt(moment.force) : 0.019f)));
        tip.y = std::max(tip.y, a.least[f]); // (a key that comes up under it takes it along)
        a.tips[f] = tip;
    }
    const float side = hand == Hand::right ? 1.0f : -1.0f;
    posture::Pose own = a.pose; // (as the hand sees it)
    own.x *= side;
    for (Vec3& t : a.tips)
        t.x *= side;
    settle(own, a.tips, a.holds);
    for (Vec3& t : a.tips)
        t.x *= side;
    a.tips[0].y = std::min(a.tips[0].y, a.pose.y + plan.roofAt(a));
    there(a);
    a.presence = shown.presence + std::clamp(a.presence - shown.presence, -(float) dt / 0.8f, (float) dt / 0.35f);
    return shown = a;
}

// --- Two hands ----------------------------------------------------------------------------------------------------------
//
// Two hands are never one on the other: each stays on its side, and reaches with its thumb or its index what it plays near
// the other. So what is asked of them is some room between their palms. Where they are written crossed, for long enough, one
// goes over to the other's side, and there they are side by side again.

namespace {
constexpr float kApart = 3.2f;  // between the middle knuckles of two hands side by side, their thumbs along them
constexpr float kThumbs = 0.62f; // between the tips of two thumbs that touch

/// The same, when one of them rests for so long (seconds): it does not stay in the other's way.
float roomFor(const std::array<double, 2>& rests)
{
    if ((rests[0] > 0.0) == (rests[1] > 0.0))
        return kApart;
    return kApart + 0.8f + 1.4f * ease((float) (std::max(rests[0], rests[1]) - 0.6) / 0.8f);
}

float thumbSideOf(const posture::Pose& pose, const std::array<posture::Reach, 5>& fingers)
{
    float least = std::min(posture::rootOf(0, pose).x, posture::rootOf(1, pose).x);
    for (int f = 0; f < 5; ++f)
        least = std::min(least, posture::tipAt(f, pose, fingers[(std::size_t) f], kTipFlesh[(std::size_t) f]).x);
    return least;
}
} // namespace

/// For how long it has played nothing (0: it holds a key).
double HandPlan::quietAt(double now) const
{
    double from = -kLater;
    for (const auto& own : byFinger)
        if (!own.empty()) {
            const Fingered& n = done[own.back()];
            from = std::max(from, n.end < n.start ? now : n.end);
        }
    return std::max(0.0, now - from);
}

/// How long is the rest it is in, from the last key let go to the next one struck (0: it plays).
double HandPlan::restAt(double now) const
{
    double from = -1e18, to = 1e18;
    for (const auto& own : byFinger) {
        const auto after = std::upper_bound(own.begin(), own.end(), now, [&](double t, std::size_t k) { return t < done[k].start; });
        if (after != own.end())
            to = std::min(to, done[*after].start);
        if (after != own.begin()) {
            const Fingered& n = done[*(after - 1)];
            from = std::max(from, n.end < n.start ? now : n.end);
        }
    }
    return to < now + 0.35 || from > now - 0.15 ? 0.0 : std::min(1000.0, to - from);
}

void HandPlan::sideBySide(HandPlan& left, HandPlan& right)
{
    if (left.moments.empty() || right.moments.empty())
        return;
    const std::array<HandPlan*, 2> hands { &left, &right };
    const auto endOf = [](const HandPlan& p) { return p.origin + kStep * (double) (p.moments.size() - 1); };
    const double from = std::min(left.origin, right.origin);
    const auto count = (std::size_t) ((std::max(endOf(left), endOf(right)) - from) / kStep) + 1;
    const auto timeOf = [&](std::size_t i) { return from + kStep * (double) i; };
    const auto its = [&](std::size_t h, std::size_t i) { // the hand's own moment
        return (std::size_t) std::clamp((timeOf(i) - hands[h]->origin) / kStep + 0.5, 0.0, (double) (hands[h]->moments.size() - 1));
    };
    // How far apart they are, each as if it were alone (each sees x its own way: the sum is what is between them), and who has
    // something to play about then.
    std::vector<float> between(count, 1000.0f);
    std::vector<std::array<bool, 2>> still(count, { true, true });
    std::vector<float> room(count, kApart); // how far apart they have to be then
    bool any = false;
    for (std::size_t i = 0; i < count; ++i) {
        const double t = timeOf(i);
        bool both = true;
        for (const HandPlan* p : hands)
            both = both && t >= p->done.front().start - 1.5 && t <= endOf(*p) - 1.5 && !p->restsAt(t);
        if (!both)
            continue;
        between[i] = left.moments[its(0, i)].x + right.moments[its(1, i)].x;
        const std::array<double, 2> rests { left.restAt(t), right.restAt(t) };
        still[i] = { rests[0] > 0.0, rests[1] > 0.0 };
        room[i] = roomFor(rests);
        any = any || between[i] < room[i] + 0.5f;
    }
    if (!any)
        return;

    // On which side of each other: the left hand at the left (1), but where what they play is worth going over (-1). The
    // cheapest sequence, by how far each moment is from having the room it needs.
    std::vector<signed char> sides(count, 1);
    {
        constexpr float kGoing = 150.0f; // of a hand's worth of keys for some moments
        std::vector<std::array<bool, 2>> turned(count);
        std::array<float, 2> cost { 0.0f, kGoing };
        for (std::size_t i = 0; i < count; ++i) {
            const float played = between[i] > 900.0f ? 0.0f : still[i][0] || still[i][1] ? 0.05f : 1.0f;
            const std::array<float, 2> lack { std::clamp(kApart - between[i], 0.0f, 9.0f), std::clamp(kApart + between[i], 0.0f, 9.0f) };
            std::array<float, 2> next {};
            for (std::size_t s = 0; s < 2; ++s) {
                turned[i][s] = cost[1 - s] + kGoing < cost[s];
                next[s] = std::min(cost[s], cost[1 - s] + kGoing) + played * lack[s] * lack[s];
            }
            cost = next;
        }
        std::size_t s = cost[1] < cost[0] ? 1 : 0;
        for (std::size_t i = count; i-- > 0;) {
            sides[i] = s == 0 ? 1 : -1;
            if (turned[i][s])
                s = 1 - s;
        }
    }
    // While one goes over, there is no room to ask for.
    constexpr std::size_t kOver = 12;
    std::vector<bool> passing(count);
    for (std::size_t i = 1; i < count; ++i)
        if (sides[i] != sides[i - 1])
            for (std::size_t k = i > kOver ? i - kOver : 0; k < std::min(count, i + kOver); ++k)
                passing[k] = true;

    // Who is over, from the beginning to the end of a passage: the one that comes and goes away again, if they cross; else the
    // one that has the black keys, further in; else the right one.
    const auto rightIsOver = [&](std::size_t first, std::size_t last, bool crossed) {
        std::array<float, 2> low { 1e9f, 1e9f }, high { -1e9f, -1e9f }, blacks {}, all { 1e-3f, 1e-3f };
        for (std::size_t i = first > 48 ? first - 48 : 0; i < std::min(count, last + 48); i += 4)
            for (std::size_t h = 0; h < 2; ++h) {
                const float x = hands[h]->moments[its(h, i)].x;
                low[h] = std::min(low[h], x);
                high[h] = std::max(high[h], x);
            }
        for (std::size_t h = 0; h < 2; ++h) {
            const auto& notes = hands[h]->done;
            for (auto n = std::lower_bound(notes.begin(), notes.end(), timeOf(first), [](const Fingered& f, double t) { return f.start < t; }); n != notes.end() && n->start < timeOf(last); ++n) {
                all[h] += 1.0f;
                blacks[h] += n->black ? 1.0f : 0.0f;
            }
        }
        const float moves = (high[1] - low[1]) - (high[0] - low[0]), darker = blacks[1] / all[1] - blacks[0] / all[0];
        return crossed && std::fabs(moves) > 2.0f ? moves > 0.0f : darker > -0.25f;
    };
    /// `much`: how much one has to be over the other, at each moment; to each hand its part of it.
    const auto over = [&](const std::vector<float>& much, bool crossed) {
        Line line(count);
        for (std::size_t i = 0; i < count;) {
            if (much[i] <= 0.0f) {
                line.pull(i++, 0.0, 1.0);
                continue;
            }
            std::size_t end = i, quiet = 0;
            for (std::size_t k = i; k < count && quiet < 60; ++k) {
                quiet = much[k] > 0.0f ? 0 : quiet + 1;
                if (quiet == 0)
                    end = k + 1;
            }
            const double sign = rightIsOver(i, end, crossed) ? 1.0 : -1.0;
            for (; i < end; ++i)
                line.pull(i, sign * much[i], 1.0);
        }
        std::vector<float> goes;
        follow(line, 0.075, goes);
        for (std::size_t h = 0; h < 2; ++h)
            for (std::size_t i = 0; i < hands[h]->ways.size(); ++i) {
                const double at = (hands[h]->origin + kStep * (double) i - from) / kStep + 0.5;
                float& mine = hands[h]->ways[i].over;
                mine = std::clamp(mine + (float) hands[h]->side * goes[(std::size_t) std::clamp(at, 0.0, (double) (count - 1))], -1.0f, 1.0f);
            }
    };
    std::vector<float> much(count);
    for (std::size_t i = 0; i < count; ++i)
        much[i] = passing[i] || sides[i] < 0 ? 1.0f : 0.0f;
    for (HandPlan* p : hands)
        p->ways.assign(p->moments.size(), {});
    over(much, true);

    // Both arms reckoned again, each knowing at each pass where the other one is.
    std::array<Making, 2> m;
    const auto each = [&](auto&& does) {
        auto other = std::async(kAside, [&] { does(std::size_t { 1 }); });
        does(std::size_t { 0 });
        other.get();
    };
    each([&](std::size_t h) { hands[h]->begin(m[h]); });
    for (int pass = 6; pass < kPasses + 2; ++pass) {
        for (HandPlan* p : hands)
            for (Way& w : p->ways)
                w.firm = 0.0f;
        for (std::size_t i = 0; i < count; ++i) {
            if (between[i] > 900.0f || passing[i])
                continue;
            const std::array<std::size_t, 2> at { its(0, i), its(1, i) };
            const std::array<float, 2> x { m[0].knuckle(at[0]), m[1].knuckle(at[1]) };
            const auto side = (float) sides[i];
            const bool rests = still[i][0] != still[i][1];
            const float lack = room[i] - side * (x[0] + x[1]);
            if (lack <= -0.5f)
                continue;
            std::array<bool, 2> holds {};
            for (std::size_t h = 0; h < 2; ++h)
                for (std::size_t f = 0; f < 5; ++f)
                    holds[h] = holds[h] || m[h].at[f][at[h]].hold > 0.0f;
            // The one that rests goes; both play: the one that holds no key then, most of the way.
            const float part = rests ? (still[i][0] ? 1.0f : 0.0f) : holds[0] == holds[1] ? 0.5f : holds[1] ? 0.8f : 0.2f;
            for (std::size_t h = 0; h < 2; ++h) {
                const float own = h == 0 ? part : 1.0f - part;
                if (own <= 0.0f)
                    continue;
                Way& w = hands[h]->ways[at[h]];
                w.to = x[h] + side * own * std::max(0.0f, lack);
                w.firm = 2.5f * ease((lack + 0.5f) / 0.5f);
            }
        }
        each([&](std::size_t h) { hands[h]->glide(m[h], pass); });
    }
    // A thumb that plays nothing keeps to its own side of the middle, or off the key that the other's plays, its index too.
    for (std::size_t i = 0; i < count; ++i) {
        if (between[i] > 900.0f || passing[i] || sides[i] < 0)
            continue;
        const std::array<std::size_t, 2> k { its(0, i), its(1, i) };
        const std::array<float, 2> x { m[0].knuckle(k[0]), m[1].knuckle(k[1]) };
        for (std::size_t h = 0; h < 2; ++h) {
            const std::size_t o = 1 - h;
            std::array<float, 2> there { -1000.0f, -1000.0f };
            for (std::size_t f = 0; f < 2; ++f)
                if (const Making::At& a = m[o].at[f][k[o]]; a.note >= 0 && (a.hold > 0.0f || a.soon > 0.4f))
                    there[f] = -hands[o]->done[(std::size_t) a.note].x + kThumbs;
            hands[h]->ways[k[h]].room = std::max(there[0] > -900.0f ? there[0] : 0.5f * (x[h] - x[o] + kThumbs), there[1]);
        }
    }
    // Their thumbs still meet: one a little over the other.
    for (std::size_t i = 0; i < count; ++i) {
        much[i] = 0.0f;
        if (between[i] > 900.0f || passing[i] || sides[i] < 0)
            continue;
        float gap = 0.0f;
        for (std::size_t h = 0; h < 2; ++h) {
            const std::size_t k = its(h, i);
            const Moment& was = hands[h]->moments[k];
            posture::Pose pose;
            pose.x = m[h].knuckle(k);
            pose.z = was.z;
            pose.yaw = (float) m[h].arm[k][kYaw];
            pose.open = (float) m[h].arm[k][kOpen];
            pose.y = posture::kKnuckleHeight;
            gap += thumbSideOf(pose, was.fingers);
        }
        much[i] = 0.35f * ease((0.7f - gap) / 1.4f);
    }
    over(much, false);
    each([&](std::size_t h) { hands[h]->finish(m[h]); });
}

LiveHand::Meeting LiveHand::meet(const LiveHand& left, const LiveHand& right, double now, const Meeting& before)
{
    Meeting m;
    for (std::size_t h = 0; h < 2; ++h) {
        const LiveHand &its = h == 0 ? left : right, &other = h == 0 ? right : left;
        m.quiet[h] = its.plan.quietAt(now);
        if (other.begun && other.shown.presence > 0.0f && !other.waiting && !other.leaving)
            m.clear[h] = kClear - other.moment.x;
    }
    if (left.shown.presence <= 0.0f || right.shown.presence <= 0.0f || !left.begun || !right.begun)
        return m;
    // Where each would be for its own notes: one goes over to the other's side only when it has something to do well past it.
    const std::array<const LiveHand*, 2> hands { &left, &right };
    const float asked = left.wished.x + right.wished.x;
    m.crossed = asked < (before.crossed ? 0.0f : -3.0f);
    const float side = m.crossed ? -1.0f : 1.0f;
    const std::array<double, 2> resting { left.plan.restAt(now), right.plan.restAt(now) };
    const std::array<bool, 2> still { resting[0] > 0.0, resting[1] > 0.0 };
    const bool rests = still[0] != still[1];
    const float lack = roomFor(resting) - side * asked;
    if (lack > -0.5f) {
        std::array<bool, 2> holds {};
        for (std::size_t h = 0; h < 2; ++h)
            for (const float f : hands[h]->shown.holds)
                holds[h] = holds[h] || f > 0.5f;
        const float part = rests ? (still[0] ? 1.0f : 0.0f) : holds[0] == holds[1] ? 0.5f : holds[1] ? 0.8f : 0.2f;
        for (std::size_t h = 0; h < 2; ++h) {
            const float own = h == 0 ? part : 1.0f - part;
            m.ways[h].to = hands[h]->wished.x + side * own * std::max(0.0f, lack);
            m.ways[h].firm = own > 0.0f ? 8.0f * ease((lack + 0.5f) / 0.5f) : 0.0f;
        }
    }
    if (!m.crossed)
        for (std::size_t h = 0; h < 2; ++h) { // (and a free thumb to its own side: see makeWay)
            const LiveHand& other = *hands[1 - h];
            std::array<float, 2> there { -1000.0f, -1000.0f };
            for (std::size_t f = 0; f < 2; ++f)
                if (other.shown.holds[f] > 0.3f)
                    there[f] = (h == 0 ? -1.0f : 1.0f) * other.shown.tips[f].x + kThumbs;
            m.ways[h].room = std::max(there[0] > -900.0f ? there[0] : 0.5f * (hands[h]->moment.x - other.moment.x + kThumbs), there[1]);
        }
    // Over the other, on its way there and as long as they are crossed: the one that is farther from its own side.
    const float is = left.moment.x + right.moment.x;
    const float much = m.crossed || is < 0.0f ? 1.0f : 0.0f;
    const bool rightOver = std::fabs(before.ways[1].over) > 0.02f ? before.ways[1].over > 0.0f : right.seen >= left.seen;
    m.ways[1].over = rightOver ? much : -much;
    m.ways[0].over = -m.ways[1].over;
    return m;
}

namespace {

template <typename T>
void put(std::vector<char>& out, const std::vector<T>& list)
{
    static_assert(std::is_trivially_copyable_v<T>);
    const auto count = (std::uint32_t) list.size();
    const auto* from = reinterpret_cast<const char*>(&count);
    out.insert(out.end(), from, from + sizeof count);
    from = reinterpret_cast<const char*>(list.data());
    out.insert(out.end(), from, from + list.size() * sizeof(T));
}

template <typename T>
bool take(const char*& at, const char* end, std::vector<T>& list)
{
    std::uint32_t count = 0;
    if (end - at < (std::ptrdiff_t) sizeof count)
        return false;
    std::memcpy(&count, at, sizeof count);
    at += sizeof count;
    if ((std::size_t) (end - at) / sizeof(T) < count)
        return false;
    list.resize(count);
    if (count > 0)
        std::memcpy(list.data(), at, count * sizeof(T));
    at += count * sizeof(T);
    return true;
}

} // namespace

void HandPlan::write(std::vector<char>& out) const
{
    put(out, done);
    for (const auto& f : byFinger)
        put(out, f);
    put(out, moments);
    put(out, flights);
    put(out, ways);
    put(out, rests);
    put(out, std::vector<double> { origin, begins, ends });
}

bool HandPlan::read(const char*& at, const char* end)
{
    clear();
    std::vector<double> from;
    bool all = take(at, end, done);
    for (auto& f : byFinger)
        all = all && take(at, end, f);
    all = all && take(at, end, moments) && take(at, end, flights) && take(at, end, ways) && take(at, end, rests) && take(at, end, from) && from.size() == 3;
    if (all) {
        origin = from[0];
        begins = from[1];
        ends = from[2];
    } else
        clear();
    return all;
}

} // namespace pf::stage
