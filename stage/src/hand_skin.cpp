// SPDX-License-Identifier: AGPL-3.0-or-later

#include "hand_skin.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pf::stage {

namespace {

Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
Vec3 operator*(Vec3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
float length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 unit(Vec3 a) { return a * (1.0f / std::max(length(a), 1e-6f)); }

/// A bone somewhere: from where, along what, its side.
struct Place { Vec3 from, along, side, up; float length; };
Place placeOf(Vec3 from, Vec3 to, Vec3 up)
{
    Place p;
    p.from = from;
    p.length = std::max(length(to - from), 1e-4f);
    p.along = unit(to - from);
    p.up = unit(up - p.along * dot(up, p.along));
    p.side = cross(p.along, p.up);
    return p;
}

/// What a skeleton's places are made of: the same way for the scan's and for the hand's that plays (as a right hand).
struct Skeleton {
    std::array<std::array<Vec3, 4>, 5> fingers;
    std::array<Vec3, 4> palm;
    Vec3 wrist, elbow, armSide, thumbUp;
};

std::array<Place, kHandBones> placesOf(const Skeleton& s)
{
    std::array<Place, kHandBones> out;
    Vec3 knuckles {}, carpus {};
    for (std::size_t i = 0; i < 4; ++i) {
        knuckles = knuckles + s.fingers[i + 1][0] * 0.25f;
        carpus = carpus + s.palm[i] * 0.25f;
    }
    const Vec3 back = unit(cross(carpus - knuckles, s.fingers[4][0] - s.fingers[1][0]));
    out[0] = placeOf(carpus, knuckles, back);
    out[1] = placeOf(s.wrist, s.elbow, cross(s.elbow - s.wrist, s.armSide));
    for (std::size_t i = 0; i < 4; ++i)
        out[2 + i] = placeOf(s.palm[i], s.fingers[i + 1][0], back);
    for (std::size_t f = 0; f < 5; ++f) {
        // A finger bends in one plane, about one axis: the backs of its bones are what that axis makes of them.
        const auto& p = s.fingers[f];
        const Vec3 axis = unit(cross(p[3] - p[0], f == 0 ? s.thumbUp : back));
        for (std::size_t k = 0; k < 3; ++k)
            out[6 + 3 * f + k] = placeOf(p[k], p[k + 1], cross(axis, p[k + 1] - p[k]));
    }
    return out;
}

} // namespace

bool HandScan::read(const void* bytes, std::size_t size)
{
    static_assert(sizeof(Point) == 28 && sizeof(Vec3) == 12);
    constexpr std::size_t kHead = 16 + 29 * 12;
    const auto* b = static_cast<const char*>(bytes);
    if (size < kHead || std::memcmp(b, "PFHAND1", 8) != 0)
        return false;
    std::memcpy(&pointCount, b + 8, 4);
    std::memcpy(&indexCount, b + 12, 4);
    if (pointCount > 65535 || indexCount % 3 != 0 || size < kHead + pointCount * sizeof(Point) + (std::size_t) indexCount * 2)
        return false;
    std::memcpy(skeleton.data(), b + 16, 29 * 12);
    points = reinterpret_cast<const Point*>(b + kHead);
    indices = reinterpret_cast<const std::uint16_t*>(b + kHead + pointCount * sizeof(Point));
    return true;
}

std::vector<std::uint16_t> HandScan::lighter() const
{
    // Eight triangles a face, two for each of its quarters, which go round it. The face's corner is what a quarter has to
    // itself: its middle is in all four, the middle of an edge in two.
    std::vector<std::uint16_t> out;
    if (indexCount % 24 != 0)
        return out;
    out.reserve(indexCount / 4);
    const auto at = [this](std::uint16_t i) { const auto& p = points[i].place; return Vec3 { (float) p[0], (float) p[1], (float) p[2] }; };
    for (std::uint32_t face = 0; face < indexCount; face += 24) {
        const std::uint16_t* t = indices + face;
        const auto has = [t](int quarter, std::uint16_t point) { return std::find(t + 6 * quarter, t + 6 * quarter + 6, point) != t + 6 * quarter + 6; };
        std::array<std::uint16_t, 4> corner {};
        for (int q = 0; q < 4; ++q) {
            int found = 0;
            for (int k = 0; k < 6; ++k) {
                const std::uint16_t point = t[6 * q + k];
                if (std::find(t + 6 * q, t + 6 * q + k, point) == t + 6 * q + k && !has((q + 1) % 4, point) && !has((q + 2) % 4, point) && !has((q + 3) % 4, point)) {
                    corner[(std::size_t) q] = point;
                    ++found;
                }
            }
            if (found != 1)
                return {};
        }
        // (the shorter diagonal, and the side the first quarter shows)
        const Vec3 a = at(corner[0]), b = at(corner[1]), c = at(corner[2]), d = at(corner[3]);
        const Vec3 shown = cross(at(t[1]) - at(t[0]), at(t[2]) - at(t[0]));
        if (dot(cross(c - a, d - b), shown) < 0.0f)
            std::swap(corner[1], corner[3]);
        if (length(c - a) <= length(d - b))
            out.insert(out.end(), { corner[0], corner[1], corner[2], corner[0], corner[2], corner[3] });
        else
            out.insert(out.end(), { corner[0], corner[1], corner[3], corner[1], corner[2], corner[3] });
    }
    return out;
}

Vec3 moved(const std::array<float, 12>& m, Vec3 p) noexcept
{
    return { m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11] };
}

HandBones bonesOf(const HandShape& hand, const HandScan& scan)
{
    const float side = hand.back[3] < 0.0f ? -1.0f : 1.0f;
    const auto right = [side](const HandShape::Point& p) { return Vec3 { side * p[0], p[1], p[2] }; };
    Skeleton rest, now;
    for (std::size_t f = 0; f < 5; ++f)
        for (std::size_t k = 0; k < 4; ++k) {
            rest.fingers[f][k] = scan.skeleton[4 * f + k];
            now.fingers[f][k] = right(hand.fingers[f][k]);
        }
    for (std::size_t i = 0; i < 4; ++i) {
        rest.palm[i] = scan.skeleton[20 + i];
        now.palm[i] = right(hand.palm[i]);
    }
    rest.wrist = scan.skeleton[24];
    rest.elbow = scan.skeleton[25];
    rest.armSide = { 1, 0, 0 };
    rest.thumbUp = unit(scan.skeleton[26]);
    now.wrist = (right(hand.arm[0]) + right(hand.arm[1])) * 0.5f;
    now.elbow = (right(hand.arm[2]) + right(hand.arm[3])) * 0.5f;
    now.armSide = right(hand.arm[1]) - right(hand.arm[0]);
    { // the thumb lies on its side, its nail up and away from the fingers (shapeOf bends it in that plane)
        const Vec3 up = right(hand.back), across = unit(now.fingers[4][0] - now.fingers[1][0]);
        now.thumbUp = unit(up * 0.55f - across);
    }
    const auto from = placesOf(rest), to = placesOf(now);
    HandBones out;
    for (std::size_t i = 0; i < kHandBones; ++i) {
        const Place &a = from[i], &b = to[i];
        const float longer = i < 2 ? 1.0f : b.length / a.length;
        const auto row = [&](float along, float s, float up, float at, float sign) {
            const Vec3 r = a.along * (along * longer) + a.side * s + a.up * up;
            return std::array<float, 4> { sign * r.x, sign * r.y, sign * r.z, sign * (at - dot(r, a.from)) };
        };
        const auto x = row(b.along.x, b.side.x, b.up.x, b.from.x, side), y = row(b.along.y, b.side.y, b.up.y, b.from.y, 1), z = row(b.along.z, b.side.z, b.up.z, b.from.z, 1);
        for (std::size_t c = 0; c < 4; ++c) {
            out[i][c] = x[c];
            out[i][4 + c] = y[c];
            out[i][8 + c] = z[c];
        }
    }
    // The web of the thumb: turned about the thumb's root, a third and two thirds of the way from the index's bone to the thumb's.
    constexpr std::size_t kIndexs = 2, kThumbs = 6, kWebs = 21;
    const auto turned = [&](std::size_t bone, Vec3 v) { // by a bone's turn alone (as a right hand)
        const Place &a = from[bone], &b = to[bone];
        return b.along * dot(v, a.along) + b.side * dot(v, a.side) + b.up * dot(v, a.up);
    };
    const auto back = [&](std::size_t bone, Vec3 v) {
        const Place &a = from[bone], &b = to[bone];
        return a.along * dot(v, b.along) + a.side * dot(v, b.side) + a.up * dot(v, b.up);
    };
    const Vec3 ex = back(kIndexs, turned(kThumbs, { 1, 0, 0 })), ey = back(kIndexs, turned(kThumbs, { 0, 1, 0 })), ez = back(kIndexs, turned(kThumbs, { 0, 0, 1 }));
    const Vec3 about { ey.z - ez.y, ez.x - ex.z, ex.y - ey.x }; // the axis of the one's turn against the other's, by twice its sine
    const float angle = std::atan2(length(about), ex.x + ey.y + ez.z - 1.0f);
    const Vec3 axis = unit(about), root = from[kThumbs].from;
    const Vec3 ofIndex = to[kIndexs].from + turned(kIndexs, root - from[kIndexs].from), ofThumb = to[kThumbs].from;
    for (std::size_t w = 0; w < 2; ++w) {
        const float part = (float) (w + 1) / 3.0f, c = std::cos(part * angle), s = std::sin(part * angle);
        const auto web = [&](Vec3 v) { return turned(kIndexs, v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0f - c))); };
        const Vec3 x = web({ 1, 0, 0 }), y = web({ 0, 1, 0 }), z = web({ 0, 0, 1 }), at = ofIndex * (1.0f - part) + ofThumb * part - web(root);
        out[kWebs + w] = { side * x.x, side * y.x, side * z.x, side * at.x, x.y, y.y, z.y, at.y, x.z, y.z, z.z, at.z };
    }
    return out;
}

} // namespace pf::stage
