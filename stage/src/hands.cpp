// SPDX-License-Identifier: AGPL-3.0-or-later

// A virtual hand's bones (hands.hpp): how it is made, what its fingers reach, and its joints put in place.
#include "hands.hpp"

#include <algorithm>
#include <cmath>

namespace pf::stage {

namespace {

float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }
float mix(float a, float b, float t) noexcept { return a + (b - a) * t; }

Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
Vec3 operator*(Vec3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 unit(Vec3 a) { const float l = length(a); return l > 1e-6f ? a * (1.0f / l) : Vec3 { 0, 1, 0 }; }

// The hand's own places, about the middle finger's knuckle. The bones are close to the scan's (tools/hand): its skin is not
// drawn out by more than a sixth.
constexpr Vec3 kKnuckles[5] = { { -1.02f, -0.55f, 2.72f }, { -0.92f, -0.04f, 0.04f }, { 0, 0.04f, 0 }, { 0.86f, -0.05f, 0.18f }, { 1.62f, -0.22f, 0.52f } }; // the thumb's: its root
constexpr Vec3 kPalm[4] = { { -0.52f, -0.20f, 3.55f }, { -0.14f, -0.12f, 3.65f }, { 0.26f, -0.13f, 3.65f }, { 0.62f, -0.24f, 3.50f } };
constexpr Vec3 kWrist { 0.08f, -0.24f, 4.35f };
constexpr float kBones[5][3] = { { 1.99f, 1.24f, 0.97f }, { 1.76f, 1.10f, 0.76f }, { 1.93f, 1.26f, 0.83f }, { 1.82f, 1.10f, 0.81f }, { 1.50f, 0.82f, 0.70f } };
constexpr float kFlesh[5][4] = { { 0.50f, 0.42f, 0.35f, 0.28f }, { 0.40f, 0.325f, 0.275f, 0.235f }, { 0.41f, 0.335f, 0.285f, 0.24f }, { 0.39f, 0.32f, 0.27f, 0.23f }, { 0.35f, 0.28f, 0.235f, 0.20f } };

/// The hand's own axes at a pose: toward the little finger, out of its back, toward the wrist.
struct Axes { Vec3 right, up, back; };
Axes axesOf(const posture::Pose& p)
{
    Axes a;
    a.back = unit({ std::sin(p.yaw), -std::tan(p.pitch), std::cos(p.yaw) });
    const Vec3 right { std::cos(p.yaw), -std::tan(p.roll), -std::sin(p.yaw) };
    a.right = unit(right - a.back * dot(right, a.back));
    a.up = { a.back.y * a.right.z - a.back.z * a.right.y, a.back.z * a.right.x - a.back.x * a.right.z, a.back.x * a.right.y - a.back.y * a.right.x };
    return a;
}
Vec3 placeOf(const posture::Pose& pose, const Axes& axes, Vec3 p)
{
    return Vec3 { pose.x, pose.y, pose.z } + axes.right * p.x + axes.up * p.y + axes.back * p.z;
}

/// A finger's joints between its root and its tip: the tip there (or as near as it reaches), bent toward `out`.
void bend(const Vec3& root, Vec3& tip, const float* bones, float together, const Vec3& out, std::array<Vec3, 4>& joints)
{
    const float whole = bones[0] + bones[1] + bones[2];
    Vec3 way = tip - root;
    float far = length(way);
    way = unit(way);
    const float most = whole * 0.996f;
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

/// Between two round bones, from flesh to flesh (negative: one in the other).
float gap(const Vec3& a0, const Vec3& a1, float ra0, float ra1, const Vec3& b0, const Vec3& b1, float rb0, float rb1)
{
    const Vec3 u = a1 - a0, v = b1 - b0, w = a0 - b0;
    const float a = std::max(1e-9f, dot(u, u)), b = dot(u, v), c = std::max(1e-9f, dot(v, v)), d = dot(u, w), e = dot(v, w);
    float i = clamp01((b * e - c * d) / std::max(1e-9f, a * c - b * b)), j = (b * i + e) / c;
    if (j < 0.0f || j > 1.0f) {
        j = clamp01(j);
        i = clamp01((b * j - d) / a);
    }
    return length(w + u * i - v * j) - mix(ra0, ra1, i) - mix(rb0, rb1, j);
}

} // namespace

// --- What a hand reaches --------------------------------------------------------------------------------------------------

namespace posture {

Vec3 knuckleOf(int finger, float open) noexcept // (spread, the palm opens a little too)
{
    const Vec3 k = kKnuckles[(std::size_t) finger];
    return { k.x * (finger == 0 ? 1.0f : 1.0f + 0.10f * (open - 1.0f)), k.y, k.z };
}
Vec3 wristOf() noexcept { return kWrist; }

Reach restOf(int finger, float open) noexcept
{
    // Curved, the thumb on its side, a little bent; spread, they open like a fan and stretch.
    constexpr float aside[5] = { -0.24f, -0.035f, 0.0f, 0.035f, 0.12f }, fan[5] = { -0.55f, -0.20f, 0.0f, 0.19f, 0.50f };
    constexpr float bent[5] = { 0.955f, 0.900f, 0.885f, 0.900f, 0.945f }, most[5] = { 0.975f, 0.955f, 0.950f, 0.955f, 0.975f };
    const auto f = (std::size_t) finger;
    const float more = open - 1.0f;
    return { aside[f] + fan[f] * more, wholeOf(finger) * mix(bent[f], most[f], clamp01(more / 0.8f)) };
}

float wholeOf(int finger) noexcept
{
    const float* b = kBones[(std::size_t) finger];
    return b[0] + b[1] + b[2];
}

// What a hand does without a hand's help: an index some twenty degrees toward the thumb and ten the other way, a middle
// finger ten on either side, a little finger thirty outward; no more than some twenty-five between two of them, thirty-two
// between the last two; the thumb sixty degrees out on its own side, and thirty under the palm. Only a hand that takes more
// than an octave opens its two ends further.
Turn turnOf(int finger, float open) noexcept
{
    constexpr Turn turns[5] = { { -1.00f, 0.52f }, { -0.34f, 0.16f }, { -0.19f, 0.19f }, { -0.14f, 0.34f }, { -0.09f, 0.58f } };
    constexpr Turn wide[5] = { { -1.17f, 0.52f }, { -0.38f, 0.16f }, { -0.19f, 0.19f }, { -0.14f, 0.36f }, { -0.09f, 0.75f } };
    const Turn &a = turns[(std::size_t) finger], &b = wide[(std::size_t) finger];
    const float more = clamp01((open - 1.70f) / 0.40f);
    return { mix(a.least, b.least, more), mix(a.most, b.most, more) };
}
float partOf(int finger) noexcept { return finger == 1 ? 0.41f : finger == 2 ? 0.36f : 0.56f; }

void settle(std::array<Reach, 5>& fingers, const Pose& pose, const std::array<float, 5>& firm) noexcept
{
    const auto within = [&] {
        for (int f = 0; f < 5; ++f) {
            const Turn t = turnOf(f, pose.open);
            float& aside = fingers[(std::size_t) f].aside;
            aside = std::clamp(aside, t.least, t.most);
        }
    };
    constexpr float kSideBySide = 0.62f; // between the middles of two fingers that touch
    within();
    for (int pass = 0; pass < 3; ++pass) {
        for (int f = 1; f < 4; ++f) {
            Reach &one = fingers[(std::size_t) f], &two = fingers[(std::size_t) f + 1];
            // Side by side as far as the shorter one goes over the keys.
            const float shared = 0.86f * std::min(one.length, two.length), between = knuckleOf(f + 1, pose.open).x - knuckleOf(f, pose.open).x;
            const float least = std::asin(std::clamp((kSideBySide - between) / shared, -0.9f, 0.9f)), apart = two.aside - one.aside;
            const float lack = apart < least ? least - apart : std::min(0.0f, partOf(f) - apart);
            if (lack == 0.0f)
                continue;
            const float a = 1.02f - firm[(std::size_t) f], b = 1.02f - firm[(std::size_t) f + 1];
            one.aside -= lack * a / (a + b);
            two.aside += lack * b / (a + b);
        }
        within();
    }
}

Vec3 rootOf(int finger, const Pose& pose) noexcept { return placeOf(pose, axesOf(pose), knuckleOf(finger, pose.open)); }

Vec3 tipAt(int finger, const Pose& pose, Reach reach, float y) noexcept
{
    const Vec3 root = rootOf(finger, pose);
    const float down = root.y - y, far = std::sqrt(std::max(0.16f, reach.length * reach.length - down * down)), way = reach.aside - pose.yaw;
    return { root.x + far * std::sin(way), y, root.z - far * std::cos(way) };
}

Reach reachOf(int finger, const Pose& pose, Vec3 tip) noexcept
{
    const Vec3 way = tip - rootOf(finger, pose);
    return { std::atan2(way.x, -way.z) + pose.yaw, length(way) };
}

std::array<Vec3, 4> jointsOf(int finger, const Pose& pose, Vec3 tip) noexcept
{
    const Axes axes = axesOf(pose);
    const Vec3 out = finger == 0 ? unit(axes.right * -1.0f + axes.up * 0.55f) : unit(axes.up + axes.right * (0.10f * ((float) finger - 2.0f)));
    std::array<Vec3, 4> joints;
    bend(placeOf(pose, axes, knuckleOf(finger, pose.open)), tip, kBones[finger], finger == 0 ? 0.5f : 0.35f, out, joints);
    return joints;
}

float roofOver(const Pose& pose, const std::array<Vec3, 5>& tips, float lowest) noexcept
{
    constexpr float kClear = 0.07f; // between two skins that pass by each other
    // The fingers near it, seen from above.
    std::array<std::array<Vec3, 4>, 4> over;
    std::array<int, 4> which {};
    int many = 0;
    const Vec3 tip = tips[0];
    for (int f = 1; f < 5; ++f) {
        const Vec3 root = rootOf(f, pose), way = tips[(std::size_t) f] - root;
        const float far = std::max(1e-3f, std::hypot(way.x, way.z)), aside = ((tip.x - root.x) * way.z - (tip.z - root.z) * way.x) / far;
        if (aside > kBeside && f == 1) // (beside the index: no finger is over it)
            return kNoRoof;
        if (aside < kBeside) {
            over[(std::size_t) many] = jointsOf(f, pose, tips[(std::size_t) f]);
            which[(std::size_t) many++] = f;
        }
    }
    const auto free = [&](float y) {
        const std::array<Vec3, 4> thumb = jointsOf(0, pose, { tip.x, y, tip.z });
        // (from the middle of its second bone: before it is the web that ties it to the hand)
        const std::array<Vec3, 3> own { (thumb[1] + thumb[2]) * 0.5f, thumb[2], thumb[3] };
        const std::array<float, 3> flesh { 0.5f * (kFlesh[0][1] + kFlesh[0][2]), kFlesh[0][2], kFlesh[0][3] };
        for (std::size_t k = 0; k < (std::size_t) many; ++k)
            for (std::size_t i = 0; i < 2; ++i)
                for (std::size_t j = 0; j < 3; ++j) {
                    const float* round = kFlesh[which[k]];
                    if (gap(own[i], own[i + 1], flesh[i], flesh[i + 1], over[k][j], over[k][j + 1], round[j], round[j + 1]) < kClear)
                        return false;
                }
        return true;
    };
    // Up from the keys, until it touches one.
    float low = lowest, high = lowest;
    constexpr float kStep = 0.16f;
    if (!free(lowest))
        return lowest;
    do {
        low = high;
        if (low >= tip.y)
            return kNoRoof;
        high = std::min(tip.y, low + kStep);
    } while (free(high));
    for (int i = 0; i < 4; ++i) {
        const float middle = 0.5f * (low + high);
        (free(middle) ? low : high) = middle;
    }
    return low;
}

namespace {
constexpr float kForearm = 14.5f; // from the knuckles to the elbow, toward the player
} // namespace

float elbowAt(float x, int side) noexcept { return mix(x, (float) side * 0.5f * kWhiteKeys + 8.5f, 0.42f) + 0.6f; }

float forearmAt(float elbow, float x) noexcept { return std::atan2(elbow - x, kForearm); }

float yawFrom(float elbow, float x) noexcept // (the hand goes on where the forearm points, but for a little that the wrist takes)
{
    return std::clamp(0.78f * forearmAt(elbow, x), -0.50f, 0.60f);
}

float yawAt(float x, int side) noexcept { return yawFrom(elbowAt(x, side), x); }

float elbowOf(float x, float yaw, int side) noexcept { return elbowAt(x, side) + 0.62f * kForearm * (yaw - yawAt(x, side)); }

} // namespace posture

// --- Its bones ----------------------------------------------------------------------------------------------------------

HandShape shapeOf(const HandPlan::Aim& aim, Hand which, double clock)
{
    HandShape s;
    const float side = which == Hand::right ? 1.0f : -1.0f;
    s.colour[3] = aim.presence;
    if (aim.presence <= 0.0f)
        return s;

    // As a right hand.
    const auto t = (float) std::fmod(clock, 6283.0);
    posture::Pose pose = aim.pose;
    pose.x = side * pose.x + 0.025f * std::sin(0.9f * t + side); // it is never quite still
    pose.y += 0.03f * std::sin(1.7f * t + 2.0f * side) + 0.02f * std::sin(0.61f * t - side);
    pose.z += 0.05f * std::sin(0.71f * t + 3.0f * side);
    pose.yaw += 0.010f * std::sin(0.53f * t + 1.5f * side);
    pose.pitch += 0.012f * std::sin(0.83f * t - 2.5f * side);
    pose.roll += 0.016f * std::sin(1.13f * t + 0.5f * side);
    const Axes axes = axesOf(pose);
    const Vec3 r = axes.right, u = axes.up;
    const auto put = [&](Vec3 p) { return placeOf(pose, axes, p); };
    std::array<std::array<Vec3, 4>, 5> joints;
    for (std::size_t f = 0; f < 5; ++f)
        joints[f] = posture::jointsOf((int) f, pose, { side * aim.tips[f].x, aim.tips[f].y, aim.tips[f].z });
    // (over the other arm, or under it, all along)
    const Vec3 elbow { side * aim.elbow, 1.4f + 0.6f * std::max(0.0f, pose.y - posture::kKnuckleHeight - 0.6f) + (aim.over > 0.0f ? 1.6f : 0.5f) * aim.over, pose.z + posture::kForearm };

    // The scene's sides again, and the flesh.
    const auto point = [side](Vec3 p, float radius) { return HandShape::Point { side * p.x, p.y, p.z, radius }; };
    for (std::size_t f = 0; f < 5; ++f) {
        for (std::size_t j = 0; j < 4; ++j)
            s.fingers[f][j] = point(joints[f][j], kFlesh[f][j]);
        s.light[f] = { aim.lit[f], aim.age[f], aim.pressed[f], 0.0f };
    }
    for (std::size_t i = 0; i < 4; ++i)
        s.palm[i] = point(put(kPalm[i]), i == 0 || i == 3 ? 0.44f : 0.47f);
    const Vec3 wrist = put(kWrist), along = unit(elbow - wrist), beside = unit(r - along * dot(r, along));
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
    out.hands[0] = shapeOf(left, Hand::left, clock);
    out.hands[1] = shapeOf(right, Hand::right, clock);
    for (std::size_t h = 0; h < 2; ++h) {
        const HandPlan::Aim& a = h == 0 ? left : right;
        Note n;
        n.hand = h == 0 ? Hand::left : Hand::right;
        n.key = 60;
        for (int key = 21; key <= 108; ++key) // the key under its middle (a rainbow's colour)
            if (!isBlack(key) && std::fabs(keyX(key) - a.pose.x) <= 0.5f)
                n.key = (std::uint8_t) key;
        const Vec3 c = colourOf(n, look);
        out.hands[h].colour = { c.x, c.y, c.z, a.presence };
    }
}

} // namespace pf::stage
