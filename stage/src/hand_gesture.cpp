// SPDX-License-Identifier: AGPL-3.0-or-later

// How a virtual hand moves (hands.hpp): the whole gesture of a piece known in advance, and a player's hand.
//
// A pianist's hand does not go from note to note: it glides through them, leaves before the next position, and the fingers
// fall from it. So the hand comes first. Its way is the smoothest there is (the least jerk, as measured on arms:
// Flash and Hogan, "The coordination of arm movements", 1985) that keeps each finger at ease over the key it plays; being
// solved over the whole piece at once, each moment of it knows what comes as well as what was. The fingers follow in the
// same manner, from the hand: on their key while they hold it, over the next one before it, else under the hand.
#include "hands.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pf::stage {

namespace {

constexpr double kStep = 1.0 / 60.0; // between two moments of a gesture
constexpr double kChord = 0.035;     // struck within: one gesture (as in hands.cpp)
constexpr float kHover = 0.40f, kBlackTop = 0.52f;
constexpr float kOverBlack = 0.60f; // how much higher the hand is that plays black keys: their height, and the fingers' room between them
constexpr float kTipFlesh[5] = { 0.28f, 0.235f, 0.24f, 0.23f, 0.20f };

float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }
float ease(float t) noexcept { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }
float mix(float a, float b, float t) noexcept { return a + (b - a) * t; }

/// The smoothest curve near its targets: the least of the sum of w (x - aim)^2 and of (seconds / kStep)^6 times the
/// square of its third difference. The equations hold seven terms each: solved in one pass down and one up.
class Smoother {
public:
    explicit Smoother(std::size_t count) : n(count), weight(count), target(count), a(count), b(count) {}
    void clear()
    {
        std::fill(weight.begin(), weight.end(), 0.0);
        std::fill(target.begin(), target.end(), 0.0);
    }
    void pull(std::size_t i, double to, double w)
    {
        weight[i] += w;
        target[i] += w * to;
    }
    void solve(double seconds, std::vector<float>& out)
    {
        const double stiff = std::pow(seconds / kStep, 6.0);
        constexpr double d[4] = { -1.0, 3.0, -3.0, 1.0 };
        for (std::size_t i = 0; i < n; ++i) {
            a[i] = { weight[i] + 1e-7, 0.0, 0.0, 0.0 };
            b[i] = target[i];
        }
        for (std::size_t i = 0; i + 3 < n; ++i)
            for (std::size_t p = 0; p < 4; ++p)
                for (std::size_t q = p; q < 4; ++q)
                    a[i + p][q - p] += stiff * d[p] * d[q];
        for (std::size_t i = 0; i < n; ++i) // Cholesky (L D L'), the band only
            for (std::size_t k = 1; k < 4 && i + k < n; ++k) {
                const double f = a[i][k] / a[i][0];
                for (std::size_t q = k; q < 4; ++q)
                    a[i + k][q - k] -= f * a[i][q];
                b[i + k] -= f * b[i];
            }
        out.resize(n);
        for (std::size_t i = n; i-- > 0;) {
            double v = b[i];
            for (std::size_t k = 1; k < 4 && i + k < n; ++k)
                v -= a[i][k] * b[i + k];
            b[i] = v / a[i][0];
            out[i] = (float) b[i];
        }
    }

private:
    std::size_t n;
    std::vector<double> weight, target;
    std::vector<std::array<double, 4>> a;
    std::vector<double> b;
};

} // namespace

// --- A hand's posture ---------------------------------------------------------------------------------------------------

namespace posture {

namespace {
constexpr Place kTips[5] = { { -2.02f, -1.52f }, { -0.98f, -3.16f }, { 0.0f, -3.50f }, { 0.96f, -3.23f }, { 1.88f, -2.43f } };
constexpr float kSpread[5] = { 1.25f, 0.55f, 0.0f, 0.55f, 0.85f }; // how much of the hand's opening a finger takes
constexpr float kBackward[5] = { 0.75f, 0.0f, 0.0f, 0.12f, 0.50f }; // spread, the outer ones come back toward the wrist
constexpr float kOpenMost = 2.25f, kOpenLeast = 0.90f;
} // namespace

Place tipAt(int finger, float open, float yaw) noexcept
{
    const auto f = (std::size_t) finger;
    const float x = kTips[f].x * (1.0f + kSpread[f] * (open - 1.0f)), z = kTips[f].z + kBackward[f] * std::max(0.0f, open - 1.0f);
    const float c = std::cos(yaw), s = std::sin(yaw);
    return { x * c + z * s, z * c - x * s };
}

float yawAt(float x, float open, int side) noexcept
{
    // The elbow stays by the body, which sits before the middle of the keyboard.
    const float body = (float) side * 0.5f * kWhiteKeys, elbow = mix(x, body + 8.5f, 0.42f) + 0.6f;
    // (spread, it turns toward the little finger: the thumb reaches farther than it does)
    return std::clamp(0.40f * std::atan2(elbow - x, 14.5f) - 0.17f * (open - 1.0f), -0.36f, 0.30f);
}

Ease easeOf(int finger) noexcept
{
    constexpr Ease eases[5] = { { 0.70f, 2.35f, 0.70f }, { 0.55f, 0.60f, 0.65f }, { 0.60f, 0.60f, 0.65f }, { 0.60f, 0.55f, 0.65f }, { 0.70f, 0.75f, 0.65f } };
    return eases[(std::size_t) finger];
}

Fit fit(const float* x, const int* finger, const float* weight, int count, int side) noexcept
{
    // Least squares, the hand rather at rest than spread for nothing.
    double sw = 0, sx = 0, sq = 0, sxq = 0, sqq = 0;
    float middle = 0;
    for (int i = 0; i < count; ++i)
        middle += x[i] / (float) std::max(1, count);
    float yaw = yawAt(middle, 1.0f, side);
    for (int i = 0; i < count; ++i) {
        const auto f = (std::size_t) finger[i];
        const double w = weight[i], at = x[i] - tipAt(finger[i], 1.0f, yaw).x, q = kTips[f].x * kSpread[f];
        sw += w;
        sx += w * at;
        sq += w * q;
        sxq += w * at * q;
        sqq += w * q * q;
    }
    Fit r { 0, 1, 0 };
    if (sw <= 0.0)
        return r;
    const double v = sqq - sq * sq / sw + 0.12;
    r.open = std::clamp((float) (1.0 + (sxq - sx * sq / sw) / v), kOpenLeast, kOpenMost);
    r.x = (float) ((sx - (r.open - 1.0f) * sq) / sw);
    yaw = yawAt(r.x, r.open, side);
    for (int i = 0; i < count; ++i) {
        const float off = x[i] - r.x - tipAt(finger[i], r.open, yaw).x;
        const Ease e = easeOf(finger[i]);
        r.worst = std::max({ r.worst, off - e.outward, -off - e.inward });
    }
    return r;
}

Place onKey(int key, int side, Place wished) noexcept
{
    const float x = keyX(key);
    if (isBlack(key)) {
        const float centre = (float) side * x;
        return { std::clamp(wished.x, centre - 0.09f, centre + 0.09f), std::clamp(wished.z, 1.6f, 3.75f) };
    }
    // A white key is whole before the black ones, and what they leave of it between them.
    const float z = std::clamp(wished.z, 3.3f, 6.05f);
    float low = x - 0.5f, high = x + 0.5f;
    const float in = ease((4.75f - z) / 0.5f);
    if (key > 21 && isBlack(key - 1))
        low = mix(low, std::max(low, keyX(key - 1) + 0.29f), in);
    if (key < 108 && isBlack(key + 1))
        high = mix(high, std::min(high, keyX(key + 1) - 0.29f), in);
    const float centre = (float) side * 0.5f * (low + high), room = std::max(0.0f, 0.5f * (high - low) - 0.29f);
    return { std::clamp(wished.x, centre - room, centre + room), z };
}

} // namespace posture

// --- The gesture --------------------------------------------------------------------------------------------------------

void HandPlan::leave()
{
    // A chord at a time: the fingers still down that cannot be there while it is played go before it, the sooner the
    // farther the hand has to go.
    for (std::size_t i = 0; i < done.size();) {
        std::size_t next = i;
        float x[13] {}, weight[13];
        int finger[13] {}, n = 0;
        std::fill_n(weight, 13, 1.0f);
        const double start = done[i].start;
        for (; next < done.size() && done[next].start - start < kChord; ++next)
            if (n < 12) {
                x[n] = done[next].x;
                finger[n++] = done[next].finger;
            }
        const posture::Fit alone = posture::fit(x, finger, weight, n, side);
        for (std::size_t f = 0; f < 5; ++f) {
            const auto& own = byFinger[f];
            const auto it = std::lower_bound(own.begin(), own.end(), i);
            if (it == own.begin())
                continue;
            Fingered& held = done[*(it - 1)];
            if (held.end < start - 0.12)
                continue;
            x[n] = held.x;
            finger[n] = (int) f;
            const float past = posture::fit(x, finger, weight, n + 1, side).worst;
            // Not there with the new ones, or only a stretched hand's: the hand would rather go.
            const float far = std::fabs(held.x - alone.x - posture::tipAt((int) f, alone.open, posture::yawAt(alone.x, alone.open, side)).x);
            if (past > 0.05f || (n == 1 && far > (f == 0 ? 3.4f : 2.2f)))
                held.end = std::max(held.start + 0.05, std::min(held.end, start - std::min({ 0.45, 0.05 + 0.022 * (double) far, 0.6 * (start - held.start) })));
        }
        i = next;
    }
}

void HandPlan::gesture()
{
    moments.clear();
    if (done.empty())
        return;
    double latest = 0.0;
    for (const Fingered& n : done)
        latest = std::max(latest, n.end);
    origin = done.front().start - 2.5;
    const auto count = (std::size_t) std::max(8.0, std::ceil((latest + 4.5 - origin) / kStep));
    const auto indexOf = [&](double t) { return (std::size_t) std::clamp((t - origin) / kStep, 0.0, (double) (count - 1)); };
    const auto timeOf = [&](std::size_t i) { return origin + kStep * (double) i; };

    // How spread the hand is: as its chords ask, and in a broken one as the notes about do.
    Smoother line(count);
    std::vector<float> open, xs, zs;
    for (std::size_t i = 0; i < count; ++i)
        line.pull(i, 1.0, 0.03);
    struct Chord { double start, end; float x, open; };
    std::vector<Chord> chords;
    for (std::size_t i = 0, from = 0; i < done.size();) {
        const double start = done[i].start;
        double end = start + 0.1;
        std::size_t next = i;
        for (; next < done.size() && done[next].start - start < kChord; ++next)
            end = std::max(end, done[next].end);
        while (done[from].start < start - 0.5)
            ++from;
        float x[32] {}, weight[32] {};
        int finger[32] {}, n = 0;
        for (std::size_t k = from; k < done.size() && done[k].start < start + 0.5 && n < 32; ++k) {
            const double apart = std::fabs(done[k].start - start);
            const bool here = k >= i && k < next, held = k < i && done[k].end > start + 0.03;
            x[n] = done[k].x;
            finger[n] = done[k].finger;
            weight[n++] = here ? 1.0f : held ? 0.8f : 0.30f * (float) std::exp(-apart * apart / 0.045);
        }
        const posture::Fit shape = posture::fit(x, finger, weight, n, side);
        for (std::size_t k = indexOf(start - 0.10); k <= indexOf(end); ++k)
            line.pull(k, shape.open, next - i > 1 ? 1.0 : 0.35);
        chords.push_back({ start, end, shape.x, shape.open });
        i = next;
    }
    line.solve(0.11, open);

    // Which note each finger is at, or goes to, at each moment.
    struct At { std::int32_t note = -1; float hold = 0, soon = 0; }; // hold: on its key; soon: over it before
    std::array<std::vector<At>, 5> at;
    for (std::size_t f = 0; f < 5; ++f) {
        at[f].resize(count);
        const auto& own = byFinger[f];
        for (std::size_t k = 0; k < own.size(); ++k) {
            const Fingered& n = done[own[k]];
            const double before = k == 0 ? n.start - 0.5 : done[own[k - 1]].end + 0.02;
            const double lead = std::min(0.30, std::max(0.05, n.start - before));
            for (std::size_t i = indexOf(n.start - lead), last = indexOf(std::max(n.end, n.start + 0.06)); i <= last; ++i) {
                const double t = timeOf(i);
                At& a = at[f][i];
                if (t >= n.start - 0.05)
                    a = { (std::int32_t) own[k], 1.0f, 0.0f };
                else if (a.hold <= 0.0f)
                    a = { (std::int32_t) own[k], 0.0f, ease((float) ((t - (n.start - lead)) / std::max(0.05, lead - 0.05))) };
            }
        }
    }

    // The hand's way: near where its fingers are at ease, and firmly within their reach.
    for (const Chord& c : chords) { // a first idea of it
        if (&c == &chords.front())
            line.clear();
        for (std::size_t k = indexOf(c.start - 0.04); k <= indexOf(c.end); ++k)
            line.pull(k, c.x, 1.0);
    }
    line.solve(0.12, xs);
    zs.assign(count, posture::kKnuckleZ);
    Smoother deep(count);
    std::vector<std::array<float, 2>> stay(count); // between two passages: where the last one left it, until it leaves
    for (int pass = 0; pass < 9; ++pass) {
        line.clear();
        deep.clear();
        for (std::size_t i = 0; i < count; ++i) {
            const float yaw = posture::yawAt(xs[i], open[i], side);
            for (std::size_t f = 0; f < 5; ++f) {
                const At& a = at[f][i];
                if (a.note < 0)
                    continue;
                const Fingered& n = done[(std::size_t) a.note];
                const posture::Place tip = posture::tipAt((int) f, open[i], yaw);
                const posture::Ease e = posture::easeOf((int) f);
                const double ideal = n.x - tip.x;
                line.pull(i, ideal, a.hold > 0.0f ? 0.30 : 0.16 * a.soon);
                const float back = n.black ? 3.55f : 5.95f, front = n.black ? 1.9f : 4.1f; // the key's part that is played
                const double nearest = back - tip.z, farthest = front - tip.z;
                deep.pull(i, std::clamp<double>(posture::kKnuckleZ, farthest, nearest), a.hold > 0.0f ? 0.30 : 0.16 * a.soon);
                if (a.hold > 0.0f) {
                    const double now = std::fabs(timeOf(i) - n.start) < 0.08 ? 60.0 : 12.0;
                    const double off = (double) xs[i] - ideal; // the key is that much toward the thumb
                    if (off > e.inward)
                        line.pull(i, ideal + e.inward, now);
                    else if (-off > e.outward)
                        line.pull(i, ideal - e.outward, now);
                    if (zs[i] > nearest + e.along)
                        deep.pull(i, nearest + e.along, now);
                    else if (zs[i] < farthest - e.along)
                        deep.pull(i, farthest - e.along, now);
                }
            }
        }
        // Nothing to play: it stays where it is, and leaves in time for what comes.
        for (std::size_t c = 0; c < chords.size(); ++c) {
            const double from = chords[c].end, until = c + 1 < chords.size() ? chords[c + 1].start : timeOf(count - 1);
            const double travel = c + 1 < chords.size() ? 0.35 + 0.03 * std::min(20.0f, std::fabs(chords[c + 1].x - chords[c].x)) : 0.0;
            for (std::size_t i = indexOf(from), last = indexOf(until - travel), k = i; i < last; ++i) {
                line.pull(i, xs[k], 0.05);
                deep.pull(i, mix(zs[k], posture::kKnuckleZ, 0.5f), 0.05);
            }
            if (c + 1 < chords.size() && until - from > travel) // there a little before it plays
                for (std::size_t i = indexOf(until - 0.14), k = indexOf(until); i < k; ++i) {
                    line.pull(i, xs[k], 0.10);
                    deep.pull(i, zs[k], 0.10);
                }
        }
        for (std::size_t i = 0, k = indexOf(done.front().start); i < k; ++i)
            line.pull(i, xs[k], 0.05);
        line.solve(0.085, xs);
        deep.solve(0.095, zs);
    }

    // Where each finger lands, and its way from one key to the next as the hand carries it.
    for (Fingered& n : done) {
        const std::size_t i = indexOf(n.start + 0.02);
        const posture::Place tip = posture::tipAt(n.finger, open[i], posture::yawAt(xs[i], open[i], side)), key = posture::onKey(n.key, side, { xs[i] + tip.x, zs[i] + tip.z });
        n.x = key.x;
        n.z = key.z;
    }
    std::array<std::vector<float>, 5> tx, tz;
    std::array<std::vector<float>, 5> aside; // how far from its place under the hand a key takes a finger
    for (int pass = 0; pass < 4; ++pass)
        for (std::size_t f = 0; f < 5; ++f) {
            line.clear();
            deep.clear();
            for (std::size_t i = 0; i < count; ++i) {
                const float yaw = posture::yawAt(xs[i], open[i], side);
                const posture::Place rest = posture::tipAt((int) f, open[i], yaw);
                const At& a = at[f][i];
                // One that plays nothing does not stay as spread as those that do.
                const posture::Place loose = posture::tipAt((int) f, std::min(open[i], 1.0f + 0.40f * (open[i] - 1.0f)), yaw);
                float x = loose.x;
                double w = 0.05;
                if (pass > 0) { // its neighbours take it along a little, and it keeps off them
                    float along = 0, sum = 0;
                    for (std::size_t o = f == 0 ? 5 : std::max<std::size_t>(1, f - 1); o < 5 && o <= f + 1; ++o)
                        if (o != f && at[o][i].hold > 0.0f) {
                            along += 0.55f * aside[o][i];
                            sum += 1.0f;
                        }
                    x += sum > 0.0f ? along / sum : 0.0f;
                    const float least = f > 1 ? tx[f - 1][i] + 0.74f : -99.0f, most = f > 0 && f < 4 ? tx[f + 1][i] - 0.74f : 99.0f;
                    if (least > most) { // no room for it: halfway
                        x = 0.5f * (least + most);
                        w = 2.0;
                    } else if (x < least || x > most) {
                        x = std::clamp(x, least, most);
                        w = 2.0;
                    }
                }
                if (a.note >= 0) {
                    const Fingered& n = done[(std::size_t) a.note];
                    const double k = a.hold > 0.0f ? 150.0 : 0.6 * a.soon;
                    double kx = n.x - xs[i], kz = n.z - zs[i];
                    if (a.hold <= 0.0f) { // before it plays, no farther than it goes at ease: the hand brings it there
                        const posture::Ease e = posture::easeOf((int) f);
                        kx = std::clamp<double>(kx, rest.x - 0.8 * e.inward, rest.x + (f == 0 ? 0.6 : 0.8) * e.outward);
                        kz = std::clamp<double>(kz, rest.z - e.along, rest.z + e.along);
                    }
                    line.pull(i, kx, k);
                    deep.pull(i, kz, k);
                }
                if (a.hold <= 0.0f) {
                    line.pull(i, x, w);
                    deep.pull(i, loose.z, 0.05);
                }
            }
            line.solve(0.055, tx[f]);
            deep.solve(0.055, tz[f]);
            aside[f].resize(count);
            for (std::size_t i = 0; i < count; ++i)
                aside[f][i] = tx[f][i] - posture::tipAt((int) f, std::min(open[i], 1.0f + 0.40f * (open[i] - 1.0f)), posture::yawAt(xs[i], open[i], side)).x;
        }

    // Carried far, the hand flies: the faster, the higher.
    std::vector<float> lift;
    line.clear();
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t p = i > 0 ? i - 1 : 0, q = std::min(i + 1, count - 1);
        const float speed = (xs[q] - xs[p]) / (float) ((double) (q - p) * kStep);
        line.pull(i, 1.15f * (1.0f - std::exp(-speed * speed / (38.0f * 38.0f))), 1.0);
    }
    line.solve(0.035, lift);
    // And it is as high as the keys it plays: low over the black ones, its fingers would be folded up.
    std::vector<float> above;
    line.clear();
    for (std::size_t i = 0; i < count; ++i)
        for (std::size_t f = 0; f < 5; ++f)
            if (const At& a = at[f][i]; a.note >= 0)
                line.pull(i, done[(std::size_t) a.note].black ? kOverBlack : 0.0f, a.hold > 0.0f ? 0.30 : 0.16 * a.soon);
    line.solve(0.11, above);

    moments.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        Moment& m = moments[i];
        m.x = xs[i];
        m.z = zs[i];
        m.open = open[i];
        m.lift = std::max(0.0f, lift[i]);
        m.above = std::clamp(above[i], 0.0f, kOverBlack);
        for (std::size_t f = 0; f < 5; ++f)
            m.tips[f] = { tx[f][i], tz[f][i] };
    }
}

HandPlan::Moment HandPlan::reach(double now) const
{
    // The fingers' last notes place the hand: those held firmly, those let go less and less.
    Moment m;
    float x[5] {}, weight[5] {};
    int finger[5] {}, n = 0;
    double newest = -1e18;
    for (const auto& own : byFinger)
        if (!own.empty())
            newest = std::max(newest, done[own.back()].start);
    for (std::size_t f = 0; f < 5; ++f) {
        if (byFinger[f].empty())
            continue;
        const Fingered& k = done[byFinger[f].back()];
        const bool held = k.end < k.start || k.end > now;
        x[n] = k.x;
        finger[n] = (int) f;
        weight[n++] = newest - k.start < kChord ? 1.0f : (held ? 0.6f : 0.12f * (float) std::exp(-(now - k.end) / 0.5)) * (newest - k.start > 1.0 ? 0.3f : 1.0f);
    }
    const posture::Fit shape = posture::fit(x, finger, weight, n, side);
    m.x = shape.x;
    m.open = shape.open;
    const float yaw = posture::yawAt(m.x, m.open, side);
    float near = 99.0f, far = -99.0f, blacks = 0.0f, all = 0.0f;
    for (int i = 0; i < n; ++i) {
        all += weight[i];
        blacks += done[byFinger[(std::size_t) finger[i]].back()].black ? weight[i] : 0.0f;
    }
    m.above = all > 0.0f ? kOverBlack * blacks / all : 0.0f;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) { // within the reach of the keys struck last
            if (weight[i] < 0.55f || (pass == 0) == (weight[i] >= 1.0f))
                continue;
            const posture::Place tip = posture::tipAt(finger[i], m.open, yaw);
            const posture::Ease e = posture::easeOf(finger[i]);
            m.x = std::clamp(m.x, x[i] - tip.x - e.outward, x[i] - tip.x + e.inward);
            const bool black = done[byFinger[(std::size_t) finger[i]].back()].black;
            near = std::min(near, (black ? 3.55f : 5.95f) - tip.z);
            far = std::max(far, (black ? 1.9f : 4.1f) - tip.z);
        }
    m.z = std::min(std::max(posture::kKnuckleZ, far), near);
    for (std::size_t f = 0; f < 5; ++f) {
        const posture::Place tip = posture::tipAt((int) f, m.open, yaw);
        m.tips[f] = { tip.x, tip.z };
        if (byFinger[f].empty())
            continue;
        const Fingered& k = done[byFinger[f].back()];
        const float w = k.end < k.start ? 1.0f : 1.0f - ease((float) (now - k.end) / 0.12f);
        const posture::Place key = posture::onKey(k.key, side, { m.x + tip.x, m.z + tip.z });
        m.tips[f] = { mix(tip.x, key.x - m.x, w), mix(tip.z, key.z - m.z, w) };
    }
    return m;
}

HandPlan::Aim HandPlan::at(double now, double rate) const
{
    if (done.empty()) {
        Aim none;
        none.age.fill(100.0f);
        return none;
    }
    if (moments.empty())
        return aimOf(reach(now), now, rate);
    // Between two moments, a curve through those about them.
    const double p = std::clamp((now - origin) / kStep, 0.0, (double) (moments.size() - 1));
    const auto i = std::min((std::size_t) p, moments.size() - 2);
    const auto u = (float) (p - (double) i);
    const Moment& a = moments[i > 0 ? i - 1 : 0];
    const Moment& b = moments[i];
    const Moment& c = moments[i + 1];
    const Moment& d = moments[std::min(i + 2, moments.size() - 1)];
    const float wa = 0.5f * u * (u * (2.0f - u) - 1.0f), wb = 0.5f * (u * u * (3.0f * u - 5.0f) + 2.0f), wc = 0.5f * u * (u * (4.0f - 3.0f * u) + 1.0f), wd = 0.5f * u * u * (u - 1.0f);
    const auto between = [&](float va, float vb, float vc, float vd) { return wa * va + wb * vb + wc * vc + wd * vd; };
    Moment m;
    m.x = between(a.x, b.x, c.x, d.x);
    m.z = between(a.z, b.z, c.z, d.z);
    m.open = between(a.open, b.open, c.open, d.open);
    m.lift = std::max(0.0f, between(a.lift, b.lift, c.lift, d.lift));
    m.above = between(a.above, b.above, c.above, d.above);
    for (std::size_t f = 0; f < 5; ++f)
        for (std::size_t k = 0; k < 2; ++k)
            m.tips[f][k] = between(a.tips[f][k], b.tips[f][k], c.tips[f][k], d.tips[f][k]);
    return aimOf(m, now, rate);
}

HandPlan::Aim HandPlan::aimOf(const Moment& m, double now, double rate) const
{
    Aim a;
    a.age.fill(100.0f);
    rate = std::max(0.05, rate);
    a.x = m.x;
    a.z = m.z;
    a.open = m.open;
    a.y = posture::kKnuckleHeight - 0.40f * std::max(0.0f, a.open - 1.0f) + m.above + m.lift;

    // It is there from a little before its first note until a little after its last.
    double latest = done.back().start;
    for (const auto& own : byFinger)
        if (!own.empty()) {
            const Fingered& n = done[own.back()];
            latest = std::max(latest, n.end < n.start ? now : n.end);
        }
    a.presence = ease((float) ((now - done.front().start) / rate + 2.0) / 1.2f) * (1.0f - ease((float) ((now - latest) / rate - 2.5) / 1.2f));

    // The fingers' rise and fall.
    for (std::size_t f = 0; f < 5; ++f) {
        const auto& own = byFinger[f];
        const float x = m.x + m.tips[f][0], z = m.z + m.tips[f][1];
        const float hover = kHover + kTipFlesh[f] + 0.40f * ease((4.6f - z) / 0.7f) + 0.65f * m.lift; // (over the black keys, higher)
        float y = hover;
        const auto next = std::upper_bound(own.begin(), own.end(), now, [&](double t, std::size_t k) { return t < done[k].start; });
        const auto from = next - own.begin() >= 2 ? next - 2 : own.begin(), until = own.end() - next >= 2 ? next + 2 : own.end();
        for (auto it = from; it != until; ++it) {
            const Fingered& n = done[*it];
            const float age = (float) ((now - n.start) / rate), over = n.end < n.start ? -1.0f : (float) ((now - n.end) / rate);
            const float room = it == own.begin() ? 1.0f : (float) ((n.start - done[*(it - 1)].end) / rate);
            const float fall = std::min(ease((age + 0.022f) / 0.034f), 1.0f - ease(over / 0.09f)); // as the key's (scene.cpp)
            const float surface = (n.black ? kBlackTop : 0.0f) - (n.black ? 0.30f : 0.40f) * fall * z / kKeyLength + 0.94f * kTipFlesh[f];
            const float touch = std::min(ease((age + 0.10f) / 0.078f), 1.0f - ease((over - 0.01f) / 0.15f));
            // Lifted a little before it falls, the higher the louder.
            const float swing = ease((age + 0.24f) / 0.13f) * ease((-age - 0.015f) / 0.095f);
            y = std::max(y, hover + (0.10f + 0.42f * n.strength) * swing * std::min(1.0f, room / 0.20f));
            y = mix(y, surface, clamp01(touch));
            a.pressed[f] = std::max(a.pressed[f], fall);
            a.holds[f] = std::max(a.holds[f], clamp01(touch));
            if (age >= 0.0f) {
                const float glow = (0.30f + 0.70f * std::exp(-age / 0.7f)) * (over < 0.0f ? 1.0f : std::exp(-over / 0.14f)) * (0.45f + 0.55f * n.strength);
                a.lit[f] = std::max(a.lit[f], glow);
                a.age[f] = std::min(a.age[f], age);
            }
        }
        a.tips[f] = { x, y, z };
    }
    // The wrist gives a little with each strike.
    float give = 0.0f;
    for (std::size_t f = 0; f < 5; ++f)
        give += a.age[f] < 1.0f ? 0.09f * a.lit[f] * std::exp(-a.age[f] / 0.16f) * ease(a.age[f] / 0.06f) : 0.0f;
    a.y -= std::min(give, 0.24f);
    // x as the scene's again.
    a.x *= (float) side;
    for (Vec3& t : a.tips)
        t.x *= (float) side;
    return a;
}

// --- Live ---------------------------------------------------------------------------------------------------------------

void LiveHand::reset()
{
    plan.clear();
    seen = -1e18;
    begun = false;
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
            plan.release(n.key, n.end);
    }
    for (std::size_t i = 0; i < fresh.size();) {
        std::size_t j = i;
        while (j < fresh.size() && fresh[j].start - fresh[i].start < kChord)
            ++j;
        plan.add(fresh.data() + i, (int) (j - i));
        seen = std::max(seen, fresh[j - 1].start);
        i = j;
    }
}

HandPlan::Aim LiveHand::at(double now, double dt)
{
    const HandPlan::Aim to = plan.at(now);
    if (!begun || shown.presence <= 0.001f || dt > 0.5) {
        shown = to;
        speed.fill(0.0f);
        begun = !plan.empty();
        return shown;
    }
    // Each follows as a weight on a spring that does not swing back: it starts and stops without a jerk, and carries its
    // speed from one note to the next. A finger with a key to press is the quickest.
    const auto step = (float) dt;
    const auto spring = [&](float& at, float goal, float& v, float quick) {
        const float d = at - goal, k = (v + quick * d) * step, e = std::exp(-quick * step);
        v = (v - quick * k) * e;
        at = goal + (d + k) * e;
    };
    HandPlan::Aim a = to;
    a.x = shown.x;
    a.y = shown.y;
    a.z = shown.z;
    a.open = shown.open;
    spring(a.x, to.x, speed[0], 30.0f);
    spring(a.y, to.y, speed[1], 30.0f);
    spring(a.z, to.z, speed[2], 26.0f);
    spring(a.open, to.open, speed[3], 26.0f);
    for (std::size_t f = 0; f < 5; ++f) { // (from the hand: carried along with it)
        const float quick = mix(24.0f, 75.0f, to.holds[f]);
        float x = shown.tips[f].x - shown.x, z = shown.tips[f].z - shown.z;
        // On its key while the hand still comes.
        const float gx = mix(to.tips[f].x - to.x, to.tips[f].x - a.x, to.holds[f]), gz = mix(to.tips[f].z - to.z, to.tips[f].z - a.z, to.holds[f]);
        spring(x, gx, speed[4 + 2 * f], quick);
        spring(z, gz, speed[5 + 2 * f], quick);
        a.tips[f] = { a.x + x, mix(shown.tips[f].y, to.tips[f].y, 1.0f - std::exp(-step / 0.014f)), a.z + z };
    }
    a.presence = shown.presence + std::clamp(to.presence - shown.presence, -(float) dt / 0.8f, (float) dt / 0.35f);
    return shown = a;
}

// --- Which hand ---------------------------------------------------------------------------------------------------------

void shareOut(std::vector<Note>& notes, const std::vector<bool>& given)
{
    constexpr std::size_t kBeam = 48;
    struct Side { float at; double when; std::array<std::pair<int, double>, 5> held; }; // held: a key and its end
    struct State { Side hands[2]; double cost = 0; int parent = -1, lower = 0; }; // lower: how many of the chord's keys go left
    struct Chord { std::vector<std::size_t> notes; bool free = false; };          // by height
    std::vector<Chord> chords;
    for (std::size_t i = 0; i < notes.size();) {
        Chord c;
        for (const double start = notes[i].start; i < notes.size() && notes[i].start - start < kChord; ++i) {
            c.notes.push_back(i);
            c.free = c.free || !given[i];
        }
        std::stable_sort(c.notes.begin(), c.notes.end(), [&](std::size_t a, std::size_t b) { return notes[a].key < notes[b].key; });
        chords.push_back(std::move(c));
    }
    // What it costs a hand to play these keys, and how it is after.
    const auto play = [&](Side& s, int h, const Chord& c, std::size_t from, std::size_t to) {
        if (from >= to)
            return 0.0;
        const double start = notes[c.notes[from]].start;
        const int low = notes[c.notes[from]].key, high = notes[c.notes[to - 1]].key, most = (int) (to - from);
        const float middle = 0.5f * (float) (low + high), far = std::fabs(middle - s.at);
        double cost = 0.05 * far + 0.10 * far / (0.25 + (start - s.when));
        cost += 0.02 * std::max(0, high - low - 7) + 2.5 * std::max(0, high - low - 12) + 6.0 * std::max(0, high - low - 15) + 8.0 * std::max(0, most - 5);
        cost += 0.045 * (h == 0 ? std::max(0.0f, middle - 60.0f) : std::max(0.0f, 60.0f - middle)); // each on its own side
        int lowest = low, highest = high;
        for (const auto& [key, end] : s.held)
            if (end > start + 0.05) {
                lowest = std::min(lowest, key);
                highest = std::max(highest, key);
            }
        cost += 0.35 * std::max(0, highest - lowest - 12);
        for (std::size_t i = from; i < to; ++i) {
            auto oldest = std::min_element(s.held.begin(), s.held.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
            *oldest = { notes[c.notes[i]].key, notes[c.notes[i]].end };
        }
        s.at = mix(s.at, middle, 0.75f);
        s.when = start;
        return cost;
    };
    struct Choice { int parent, lower; };
    std::vector<std::vector<Choice>> steps;
    std::vector<State> now(1), next;
    now[0].hands[0] = { 48.0f, -10.0, {} };
    now[0].hands[1] = { 72.0f, -10.0, {} };
    for (const Chord& c : chords) {
        next.clear();
        const std::size_t n = c.notes.size();
        for (std::size_t p = 0; p < now.size(); ++p) {
            if (!c.free) { // (known: only what it leaves behind)
                State s = now[p];
                s.parent = (int) p;
                s.lower = -1;
                for (std::size_t k : c.notes) {
                    const int h = notes[k].hand == Hand::left ? 0 : 1;
                    Chord one;
                    one.notes = { k };
                    play(s.hands[h], h, one, 0, 1);
                }
                next.push_back(s);
                continue;
            }
            for (std::size_t lower = 0; lower <= n; ++lower) {
                State s = now[p];
                s.parent = (int) p;
                s.lower = (int) lower;
                s.cost += play(s.hands[0], 0, c, 0, lower) + play(s.hands[1], 1, c, lower, n);
                s.cost += 0.5 * std::max(0.0f, s.hands[0].at - s.hands[1].at + 5.0f); // not one over the other
                next.push_back(s);
            }
        }
        const std::size_t keep = std::min(kBeam, next.size());
        std::partial_sort(next.begin(), next.begin() + (std::ptrdiff_t) keep, next.end(), [](const State& a, const State& b) { return a.cost < b.cost; });
        next.resize(keep);
        now = next;
        steps.emplace_back();
        for (const State& s : next)
            steps.back().push_back({ s.parent, s.lower });
    }
    int best = 0;
    for (std::size_t i = steps.size(); i-- > 0;) {
        const Choice s = steps[i][(std::size_t) best];
        const Chord& c = chords[i];
        for (std::size_t k = 0; s.lower >= 0 && k < c.notes.size(); ++k)
            if (!given[c.notes[k]])
                notes[c.notes[k]].hand = (int) k < s.lower ? Hand::left : Hand::right;
        best = s.parent;
        // Out of one hand's reach (more than a tenth), and in the other's: the outermost key changes hands.
        for (int h = 0; h < 2; ++h)
            for (int turn = 0; turn < 3; ++turn) {
                std::vector<std::size_t> mine, theirs;
                for (std::size_t k : c.notes)
                    ((notes[k].hand == Hand::left) == (h == 0) ? mine : theirs).push_back(k);
                if (mine.size() < 2 || notes[mine.back()].key - notes[mine.front()].key <= 16)
                    break;
                const std::size_t k = h == 0 ? mine.back() : mine.front();
                const int key = notes[k].key, low = theirs.empty() ? key : std::min<int>(key, notes[theirs.front()].key), high = theirs.empty() ? key : std::max<int>(key, notes[theirs.back()].key);
                if (high - low > 14 || theirs.size() >= 5)
                    break;
                notes[k].hand = h == 0 ? Hand::right : Hand::left;
            }
    }
}

} // namespace pf::stage
