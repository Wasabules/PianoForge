// SPDX-License-Identifier: AGPL-3.0-or-later

#include "scene.hpp"

#include "moods.hpp"
#include "painter.hpp"
#include "random.hpp"

#include <pianoforge/midi_sequence.hpp>

#include <algorithm>
#include <cmath>

namespace pf::stage {

namespace {

constexpr float kPi = 3.14159265f;

float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }
float ease(float t) noexcept { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }

Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec3 operator*(Vec3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

std::uint32_t seedOf(const Note& n) noexcept
{
    return (std::uint32_t) (std::int64_t) std::llround(n.start * 1000.0) * 131u + n.key;
}

} // namespace

bool isBlack(int key) noexcept
{
    const int n = key % 12;
    return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}

float keyX(int key) noexcept
{
    static constexpr int white[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    // A black key sits a little to one side of the crack, as on a real keyboard.
    static constexpr float aside[12] = { 0.5f, 0.88f, 0.5f, 1.12f, 0.5f, 0.5f, 0.85f, 0.5f, 1.0f, 0.5f, 1.15f, 0.5f };
    return (float) ((key / 12) * 7 + white[key % 12] - 12) + aside[key % 12]; // A0 (21) is the 13th white from C0
}

Vec3 hsv(float hue, float saturation, float value) noexcept
{
    const float h = std::fmod(hue / 60.0f + 6.0f, 6.0f), s = saturation;
    const auto channel = [&](float n) {
        const float k = std::fmod(n + h, 6.0f);
        const float v = value * (1.0f - s * std::max(0.0f, std::min({ k, 4.0f - k, 1.0f })));
        return std::pow(v, 2.2f);
    };
    return { channel(5.0f), channel(3.0f), channel(1.0f) };
}

std::array<float, 16> Camera::viewProjection(float jitterX, float jitterY, float lensX, float lensY) const
{
    if (placed) { // (held still: its lens is the real camera's)
        std::array<float, 16> m = projection;
        for (std::size_t c = 0; c < 4; ++c) {
            m[c * 4] += jitterX * m[c * 4 + 3];
            m[c * 4 + 1] += jitterY * m[c * 4 + 3];
        }
        return m;
    }
    // The lens moved aside (a wide aperture, drawn as many small ones): the plane in focus stays where it is.
    const Vec3 e = eye + right * lensX + up * lensY;
    const float sx = lensX / (focus * tanX), sy = lensY / (focus * tanY);
    const float n = 1.0f, f = 200.0f, a = (f + n) / (n - f), b = 2.0f * f * n / (n - f);
    const Vec3 r = right, u = up, d = forward;
    // clip = (x / tanX + (shift + jitter) depth, y / tanY + ..., a (-depth) + b, depth)
    const float jx = jitterX + sx, jy = jitterY + sy;
    std::array<float, 16> m {};
    const float* axis[3] = { &r.x, &u.x, &d.x };
    for (int c = 0; c < 3; ++c) {
        const float rc = axis[0][c], uc = axis[1][c], dc = axis[2][c];
        m[(std::size_t) (c * 4 + 0)] = rc / tanX + jx * dc;
        m[(std::size_t) (c * 4 + 1)] = uc / tanY + jy * dc;
        m[(std::size_t) (c * 4 + 2)] = -a * dc;
        m[(std::size_t) (c * 4 + 3)] = dc;
    }
    const float er = dot(e, r), eu = dot(e, u), ed = dot(e, d);
    m[12] = -er / tanX - jx * ed;
    m[13] = -eu / tanY - jy * ed;
    m[14] = a * ed + b;
    m[15] = -ed;
    return m;
}

Camera makeCamera(const View& view, float pitch, int width, int height, float below)
{
    Camera c;
    const float aspect = (float) width / (float) std::max(1, height);
    const float x0 = view.first, x1 = view.first + std::max(4.0f, view.count);
    const float p = std::clamp(pitch, 5.0f, 60.0f) * kPi / 180.0f;
    c.right = { 1, 0, 0 };
    c.forward = { 0, -std::sin(p), -std::cos(p) };
    c.up = { 0, std::cos(p), -std::sin(p) };
    // A long lens: a wide one leans the falling notes over at the sides. A tall picture is taken from as far away.
    c.tanX = aspect >= 1.0f ? 0.36f : 0.36f * std::max(0.45f, aspect);
    c.tanY = c.tanX / aspect;
    // The keys asked for fill the width at the middle of the keys; the front of the keyboard is at the bottom.
    const Vec3 middle { 0.5f * (x0 + x1), 0.0f, 3.4f }, front { 0.5f * (x0 + x1), -1.05f, 7.05f };
    const float depth = 0.5f * (x1 - x0) / c.tanX;
    // eye = middle - forward * depth + up * v, with the front's foot at -1 of the picture's height
    const Vec3 df { 0, front.y - middle.y, front.z - middle.z };
    const float frontDepth = depth + dot(df, c.forward), v = dot(df, c.up) - std::max(0.0f, below) + frontDepth * c.tanY;
    c.eye = middle + c.forward * -depth + c.up * v;
    const Vec3 topRay = c.forward + c.up * c.tanY;
    c.top = topRay.z < -0.02f ? c.eye.y + topRay.y * (kNotePlane - c.eye.z) / topRay.z : 60.0f;
    c.top = std::clamp(c.top, 3.0f, 80.0f);
    // The top's ray goes on up to the panel, and its reflection as much again back to the notes' plane.
    const float climb = topRay.z < -0.02f ? std::max(0.0f, -topRay.y / topRay.z) : 0.0f;
    c.reach = std::min(c.top + 2.0f * (kNotePlane - kPanel) * climb + 2.0f, 1.3f * c.top + 2.0f);
    const Vec3 strike { middle.x, kStrikeLine, kNotePlane };
    c.focus = dot(strike + c.eye * -1.0f, c.forward);
    const float halfWidth = c.tanX * c.focus * 1.25f + 1.0f;
    c.left = c.eye.x - halfWidth;
    c.right_ = c.eye.x + halfWidth;
    return c;
}

bool placedCamera(Camera& out, const pf::PianoPlacement& piano, int width, int height)
{
    std::array<double, 9> m {};
    if (!pf::placementMap(piano, m))
        return false;
    // From the keys in white keys (x along, z to the player) to the picture as a camera measures it: from its middle, up,
    // in half widths.
    const double aspect = (double) width / std::max(1, height);
    int low = std::clamp((int) std::lround(piano.firstKey), 21, 108), high = std::clamp((int) std::lround(piano.lastKey), low, 108);
    low -= isBlack(low) ? 1 : 0;
    high += isBlack(high) ? 1 : 0;
    const double x0 = (double) keyX(low) - 0.5, wide = std::max(4.0, (double) keyX(high) + 0.5 - x0);
    double h[3][3]; // [row][x, z, 1]
    const double w[3] = { m[6] / wide, m[7] / (double) kKeyLength, m[8] - m[6] * x0 / wide };
    for (int k = 0; k < 3; ++k) {
        const double sx = k == 0 ? m[0] / wide : k == 1 ? m[1] / (double) kKeyLength : m[2] - m[0] * x0 / wide;
        const double sy = k == 0 ? m[3] / wide : k == 1 ? m[4] / (double) kKeyLength : m[5] - m[3] * x0 / wide;
        h[0][k] = 2.0 * sx - w[k];
        h[1][k] = (w[k] - 2.0 * sy) / aspect;
        h[2][k] = w[k];
    }
    // How long its lens is (F, in half widths): the keyboard's sides are square to each other, and a white key is as
    // long as white keys are. Each tells a linear equation of 1 / F²; filmed straight on, the first tells nothing.
    const double a1 = h[0][0] * h[0][1] + h[1][0] * h[1][1], b1 = h[2][0] * h[2][1];
    const double a2 = h[0][0] * h[0][0] + h[1][0] * h[1][0] - h[0][1] * h[0][1] - h[1][1] * h[1][1], b2 = h[2][0] * h[2][0] - h[2][1] * h[2][1];
    const double g = -(a1 * b1 + a2 * b2) / std::max(1e-18, a1 * a1 + a2 * a2);
    // (Corners pointed at a little wrong would make it any: between a wide webcam and a long lens.)
    const double focal = std::clamp(g > 0.0 ? 1.0 / std::sqrt(g) : 10.0, 0.8, 5.0);
    double r[3][3], t[3]; // the axes x, y, z as the camera sees them (right, up, away), and where the origin is
    double lx = 0.0, lz = 0.0;
    for (int k = 0; k < 3; ++k) {
        const double f = k < 2 ? focal : 1.0;
        r[0][k] = h[k][0] / f;
        r[2][k] = h[k][1] / f;
        t[k] = h[k][2] / f;
        lx += r[0][k] * r[0][k];
        lz += r[2][k] * r[2][k];
    }
    lx = std::sqrt(lx);
    lz = std::sqrt(lz);
    if (!(lx > 1e-12) || !(lz > 1e-12))
        return false;
    double scale = 2.0 / (lx + lz);
    if (t[2] + r[0][2] * (x0 + 0.5 * wide) + r[2][2] * 3.0 < 0.0) // in front of it, not behind
        scale = -scale;
    for (int k = 0; k < 3; ++k) {
        r[0][k] *= scale;
        r[2][k] *= scale;
        t[k] *= scale;
    }
    const auto cross = [](const double* a, const double* b, double* c) {
        c[0] = a[1] * b[2] - a[2] * b[1];
        c[1] = a[2] * b[0] - a[0] * b[2];
        c[2] = a[0] * b[1] - a[1] * b[0];
    };
    cross(r[0], r[2], r[1]);
    const double ly = std::sqrt(r[1][0] * r[1][0] + r[1][1] * r[1][1] + r[1][2] * r[1][2]);
    if (!(ly > 1e-9))
        return false;
    // Up is the side of the keys the camera sees.
    const double side = r[1][0] * t[0] + r[1][1] * t[1] + r[1][2] * t[2] > 0.0 ? -1.0 : 1.0;
    for (double& v : r[1])
        v *= side / ly;

    Camera c;
    c.placed = true;
    c.mirrored = side < 0.0;
    constexpr double n = 1.0, f = 600.0;
    for (std::size_t a = 0; a < 4; ++a) {
        const double* v = a < 3 ? r[a] : t;
        c.projection[a * 4] = (float) (focal * v[0]);
        c.projection[a * 4 + 1] = (float) (focal * aspect * v[1]);
        c.projection[a * 4 + 2] = (float) (v[2] * (f + n) / (f - n) - (a == 3 ? 2.0 * f * n / (f - n) : 0.0));
        c.projection[a * 4 + 3] = (float) v[2];
    }
    // Where it is: the axes made square (r is nearly so), the origin's place turned back.
    double z[3];
    const double along = (r[0][0] * r[2][0] + r[0][1] * r[2][1] + r[0][2] * r[2][2]) / (lx * lx * scale * scale);
    for (int k = 0; k < 3; ++k)
        z[k] = r[2][k] - along * r[0][k];
    const auto coordinate = [&](const double* axis) { return -(axis[0] * t[0] + axis[1] * t[1] + axis[2] * t[2]) / (axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]); };
    c.eye = { (float) coordinate(r[0]), (float) coordinate(r[1]), (float) coordinate(z) };
    c.right = { (float) r[0][0], (float) r[1][0], (float) r[2][0] };
    c.up = { (float) r[0][1], (float) r[1][1], (float) r[2][1] };
    c.forward = { (float) r[0][2], (float) r[1][2], (float) r[2][2] };
    c.tanX = (float) (1.0 / focal);
    c.tanY = (float) (1.0 / (focal * aspect));
    c.focus = (float) std::max(1.0, t[2] + r[0][2] * (x0 + 0.5 * wide));
    c.left = (float) x0 - 3.0f;
    c.right_ = (float) (x0 + wide) + 3.0f;
    c.tilt = std::clamp(piano.tilt, -30.0f, 90.0f) * kPi / 180.0f;
    // How high the notes come from: where the last of their plane leaves the picture, or as asked.
    const auto vp = leaning(c).projection;
    float top = kStrikeLine + 2.0f;
    for (; top < 60.0f; top += 0.5f) {
        bool inside = false;
        for (float x : { (float) x0, (float) (x0 + 0.5 * wide), (float) (x0 + wide) }) {
            const auto row = [&](std::size_t k) { return vp[k] * x + vp[4 + k] * top + vp[8 + k] * kNotePlane + vp[12 + k]; };
            const float deep = row(3);
            inside = inside || (deep > 2.0f && std::fabs(row(0)) < deep && std::fabs(row(1)) < deep);
        }
        if (!inside)
            break;
    }
    const float asked = piano.height > 0.5f ? kStrikeLine + piano.height : 1e6f;
    c.top = std::clamp(std::min(top, asked), 3.0f, 60.0f);
    c.reach = c.top + 1.0f;
    if (asked < top || top >= 60.0f) { // they appear in the air, not at an edge
        c.fadeFrom = c.top - 0.30f * (c.top - kStrikeLine);
        c.fadeTo = c.top;
    }
    out = c;
    return true;
}

Camera leaning(const Camera& c)
{
    if (c.tilt == 0.0f)
        return c;
    Camera l = c;
    const float co = std::cos(c.tilt), si = std::sin(c.tilt);
    // A point of the upright plane (y, z about the line played on) goes to (co y + si z, co z - si y).
    for (std::size_t r = 0; r < 4; ++r) {
        const float y = c.projection[4 + r], z = c.projection[8 + r];
        l.projection[4 + r] = co * y - si * z;
        l.projection[8 + r] = si * y + co * z;
        l.projection[12 + r] = c.projection[12 + r] + (y - l.projection[4 + r]) * kStrikeLine + (z - l.projection[8 + r]) * kNotePlane;
    }
    const float y = c.eye.y - kStrikeLine, z = c.eye.z - kNotePlane;
    l.eye = { c.eye.x, kStrikeLine + co * y - si * z, kNotePlane + si * y + co * z };
    l.tilt = 0.0f;
    return l;
}

void Scenery::clear()
{
    auto a = std::move(distant), b = std::move(nearby); // (their room is kept)
    a.clear();
    b.clear();
    *this = {};
    distant = std::move(a);
    nearby = std::move(b);
}

void Frame::clear()
{
    hands = {};
    boxes.clear();
    notes.clear();
    lights.clear();
    sprites.clear();
    waves.clear();
    sources.clear();
    struck.clear();
    scenery.clear();
    pulse = {};
    shock = 0.0f;
}

void NoteList::set(std::vector<Note> l)
{
    list = std::move(l);
    most = 0.0;
    for (const Note& n : list)
        most = std::max(most, n.end < n.start ? 1e9 : n.end - n.start);
}

/// A note's colour, by the mode of the look (as the 2D keyboard's: one hue, by key colour, by hand, a rainbow).
Vec3 colourOf(const Note& n, const Look& look)
{
    const int mode = (int) std::lround(look.colourMode);
    const float hue = mode == 0 ? look.hue
                    : mode == 1 ? (isBlack(n.key) ? look.hueBlack : look.hueWhite)
                    : mode == 3 ? 300.0f * (float) (n.key - 21) / 87.0f
                    : n.hand == Hand::left ? look.hueLeft : look.hueRight;
    return hsv(hue, look.saturation / 100.0f, 1.0f);
}

/// How far down each key is, by the strikes of a layer around its instant.
static void press(const Layer& layer, std::array<float, 128>& down)
{
    const auto& list = layer.notes->notes();
    const double rate = std::max(0.05, layer.rate);
    std::array<KeyTravel, 128> keys;
    std::array<bool, 128> moves {};
    const auto from = std::lower_bound(list.begin(), list.end(), layer.now - rate - layer.notes->longest(), [](const Note& n, double t) { return n.start < t; });
    for (auto it = from; it != list.end() && it->start <= layer.now + KeyTravel::kAhead * rate; ++it) {
        if (it->key < 21 || it->key > 108 || it->foretold || (it->end >= it->start && it->end < layer.now - rate))
            continue;
        if (!moves[it->key])
            keys[it->key] = KeyTravel(layer.now, rate, !layer.live);
        moves[it->key] = true;
        keys[it->key].add(it->start, it->end, std::pow(it->velocity / 127.0f, 1.4f));
    }
    for (std::size_t k = 21; k <= 108; ++k)
        if (moves[k])
            down[k] = std::max(down[k], keys[k].down());
}

void buildFrame(Frame& out, const std::vector<Layer>& layers, double clock, const Look& look, const Camera& camera)
{
    out.clear();
    const float power = look.light / 60.0f, amount = look.sparkles / 50.0f;
    const Mood mood = moodOf(look);
    const pf::StageMood& to = look.tuned.to;
    const bool flies = mood != Mood::glass || to.flies > 0.5f; // (the glass's own sparks are below)
    const int place = placeOf(look);
    float crowd = 1.0f;
    const Dye dye = dyeOf(to, false, SpriteKind::spark, crowd);
    const double longer = std::max(1.0, 0.01 * (double) std::max(to.life, to.waveLife)); // what is thrown up, or sent out, may outlast its strike by more
    const float speed = (camera.top - kStrikeLine) / std::max(0.3f, look.secondsAhead); // of the notes, keys a second
    std::array<float, 128> down {}, lit {};
    std::array<Vec3, 128> tint {};
    for (const Layer& layer : layers) {
        if (layer.notes == nullptr)
            continue;
        press(layer, down);
        if (layer.motion == Motion::keysMove)
            continue;
        const auto& list = layer.notes->notes();
        const Motion motion = layer.motion;
        const double now = layer.now, rate = std::max(0.05, layer.rate);
        const double ahead = (motion == Motion::falling ? look.secondsAhead + 0.3 : 0.05) * rate;
        const double since = (5.0 * longer + (motion == Motion::rising ? look.secondsAhead : 0.0)) * rate; // (a firework lasts as long)
        const auto from = std::lower_bound(list.begin(), list.end(), now - since - layer.notes->longest(), [](const Note& n, double t) { return n.start < t; });
        for (auto it = from; it != list.end() && it->start <= now + ahead; ++it) {
            const Note& n = *it;
            if (n.key < 21 || n.key > 108)
                continue;
            const double end = n.end < n.start ? now + 1000.0 : n.end;
            if (end < now - since)
                continue;
            const float age = (float) ((now - n.start) / rate), over = (float) ((now - end) / rate); // real seconds since its strike, its release
            const float length = (float) std::min((end - n.start) / rate, 1000.0);
            const float strength = std::pow(n.velocity / 127.0f, 1.4f);
            const Vec3 colour = colourOf(n, look);
            const float x = keyX(n.key);
            const bool black = isBlack(n.key), held = age >= 0.0f && over < 0.0f;

            const float glow = age < 0.0f ? 0.0f : (0.35f + 0.65f * std::exp(-age / 0.9f)) * (over < 0.0f ? 1.0f : std::exp(-over / 0.16f)) * (0.45f + 0.55f * strength);
            if (glow > lit[n.key]) {
                lit[n.key] = glow;
                tint[n.key] = colour;
            }

            // The note.
            float y0, y1;
            if (motion == Motion::falling) {
                y0 = std::max(kStrikeLine, kStrikeLine - age * speed);
                y1 = kStrikeLine - over * speed - 0.10f;
            } else {
                // (it parts from the key as it leaves, or two strikes of one key would be one bar)
                y0 = held ? kStrikeLine : kStrikeLine + over * speed + std::min(0.10f, 0.35f * length * speed) * ease(over / 0.06f);
                y1 = kStrikeLine + age * speed;
            }
            const float played = 1.0f + 1.5f * std::exp(-age / 0.22f) + 0.35f * std::exp(-age / 1.2f); // (let go, its light leaves it: it is not cut)
            const float body = held ? played : age < 0.0f ? 0.62f : 0.5f + (played - 0.5f) * std::exp(-over / 0.28f);
            const float light = power * body * (0.55f + 0.75f * strength) * waver(mood, clock, seedOf(n));
            if (motion != Motion::keysOnly && y1 > y0 + 0.03f && y0 < camera.reach) {
                const float w = black ? 0.27f : 0.39f, h = 0.5f * (y1 - y0);
                const float whole = motion == Motion::falling ? length * speed - 0.10f : -1.0f;
                out.notes.push_back({ { x, 0.5f * (y0 + y1), kNotePlane }, whole, { w, h, 0.26f }, std::min({ 0.19f, h * 0.98f, w * 0.7f }),
                                      { colour.x, colour.y, colour.z }, light, { age < 0.0f ? -1.0f : age, (float) ((seedOf(n) * 2654435761u) >> 8) / 16777216.0f, strength, y0 <= kStrikeLine ? 1.0f : std::min(0.0f, -over) * (age >= 0.0f ? 1.0f : 0.0f) } });
                if (y0 < camera.top + 1.0f)
                    out.lights.push_back({ x, y0, std::min(y1, camera.top + 1.0f), w, { colour.x * light, colour.y * light, colour.z * light }, 0.0f });
            }
            if (age >= 0.0f && age < 1.5f) {
                const float flash = strength * std::exp(-age / 0.16f);
                out.shock += 0.45f * flash;
                out.pulse = out.pulse + colour * flash;
            }
            if (flies || place != kNoPlace) {
                // Struck with others, it strikes harder: the chord's force, and which of its notes speaks for it.
                float chord = 0.0f;
                bool lowest = true;
                if (age > -0.02f && age < 5.0f)
                    for (int way : { -1, 1 })
                        for (auto o = it; way > 0 ? o != list.end() : true; o += way) {
                            if (std::fabs(o->start - n.start) > 0.035 * rate)
                                break;
                            if (way > 0 || o != it) {
                                chord += std::pow(o->velocity / 127.0f, 1.4f);
                                lowest = lowest && o->key >= n.key;
                            }
                            if (way < 0 && o == list.begin())
                                break;
                        }
                if (age >= 0.0f && age < 5.0f)
                    out.struck.push_back({ x, age, strength * (1.0f + 0.12f * std::min(chord, 5.0f)), colour, seedOf(n), n.start, lowest });
                if (flies)
                    throwUp(out, look, { x, y0, y1, speed, age, over, length, strength, black, motion == Motion::falling, motion != Motion::keysOnly, colour, seedOf(n), chord, lowest },
                            power, amount, camera);
            }
            if (age < 0.0f)
                continue;

            // The strike's flare, on the line the notes play at, and what stays of it while the key is held.
            const float flare = power * ((0.3f + strength) * std::exp(-age / 0.09f) * 1.6f + (held ? 0.32f + 0.2f * strength : 0.32f * std::exp(-over / 0.06f)));
            if (flare > 0.01f)
                out.sprites.push_back({ { x, kStrikeLine - 0.02f, kNotePlane + 0.28f }, 0.9f + 0.8f * strength, { 0, 0, 0 }, 1.0f,
                                        { colour.x * flare, colour.y * flare, colour.z * flare }, (float) (seedOf(n) % 1000u) / 1000.0f });

            // A shaft of light standing on the key while it sounds under the finger.
            const float shaft = power * (0.25f + 0.75f * strength) * (held ? 0.11f + 0.22f * std::exp(-age / 0.5f) : 0.11f * std::exp(-over / 0.25f)) * ease(age / 0.03f);
            if (shaft > 0.004f)
                out.sprites.push_back({ { x, kStrikeLine - 0.1f, kNotePlane - 0.3f }, 1.5f, { 0, 11.0f + 5.0f * strength, 0 }, 3.0f,
                                        { colour.x * shaft, colour.y * shaft, colour.z * shaft }, (float) (seedOf(n) % 997u) / 997.0f });

            // The sparks: a spray at the strike, then embers rising while the key is held. Each follows a law of time.
            if (flies)
                continue;
            const auto spark = [&](Random& r, float t, float life, float vx, float vy, float vz, float light0, float size) {
                const float drag = 2.0f, phase = 6.28f * r.uniform(), sway = 0.10f + 0.16f * r.uniform(), rate = 2.0f + 2.5f * r.uniform();
                const float px = r.normal() * (black ? 0.10f : 0.16f);
                const auto place = [&](float s) {
                    const float e = (1.0f - std::exp(-drag * s)) / drag;
                    return Vec3 { x + px + vx * e + sway * s * std::sin(rate * s + phase), kStrikeLine + vy * e + 0.45f * s,
                                  kNotePlane + 0.30f + vz * e + 0.5f * sway * s * std::cos(rate * 0.8f * s + phase) };
                };
                const Vec3 p = place(t), q = place(std::max(0.0f, t - 0.014f));
                const float k = t / life, twinkle = 0.7f + 0.3f * std::sin(22.0f * t + phase * 5.0f);
                const float l = light0 * std::pow(1.0f - k, 1.4f) * twinkle * power;
                const float white = 0.25f * (1.0f - k);
                float large = size * (1.0f - 0.45f * k);
                Vec3 went { p.x - q.x, p.y - q.y, p.z - q.z }, tone { l * (colour.x + white), l * (colour.y + white), l * (colour.z + white) };
                SpriteKind kind = SpriteKind::spark;
                if (!dye.plain())
                    dye.on(p, large, went, kind, tone, phase);
                out.sprites.push_back({ { p.x, p.y, p.z }, large, { went.x, went.y, went.z }, (float) kind, { tone.x, tone.y, tone.z }, phase });
            };
            const float pace = 100.0f / std::max(to.life, 1.0f), gone = age * pace, reach = to.reach / 100.0f, thrown = amount * crowd * (to.thrown / 100.0f), left = amount * crowd * (to.trail / 100.0f);
            if (gone < 2.6f) {
                Random r(seedOf(n) ^ 0x5bd1e995u);
                const int count = (int) std::lround(thrown * (8.0f + 46.0f * strength));
                for (int i = 0; i < count; ++i) {
                    const float u = r.uniform(), late = 0.10f * r.uniform(), life = 0.45f + 1.7f * u * u, side = r.normal(), depth = r.normal();
                    const float up = (1.5f + 8.5f * r.uniform()) * (0.45f + 0.75f * strength) * reach, bright = 2.0f + 16.0f * u * strength, size = 0.022f + 0.022f * r.uniform();
                    Random own(r.next());
                    if (gone > late && gone - late < life)
                        spark(own, gone - late, life, side * (0.8f + 0.8f * strength) * reach, up, 0.9f * depth, bright, size);
                }
            }
            const float each = 0.05f / std::max(0.05f, left);
            const float heldFor = std::min(age, length);
            for (int i = std::max(0, (int) ((age - 1.6f / pace) / each)); left > 0.0f && (float) i * each < heldFor; ++i) {
                Random r(seedOf(n) * 7919u + (std::uint32_t) i);
                const float t = (age - (float) i * each) * pace, life = 0.6f + 1.0f * r.uniform();
                const float side = r.normal(), up = 1.0f + 2.6f * r.uniform(), depth = r.normal(), size = 0.014f + 0.016f * r.uniform();
                if (t < life)
                    spark(r, t, life, 0.45f * side, up, 0.5f * depth, 1.2f + 4.0f * strength * std::exp(-age / 2.0f), size);
            }
        }
    }

    meetings(out, look, power, amount);
    settle(out.waves, look);
    if (place != kNoPlace && !look.transparent && !camera.placed)
        behind(out, look, placeClock(look, clock), power, amount, camera);

    // The nearest lights to the keys are the ones that count when there are too many.
    if ((int) out.lights.size() > kMaxLights) {
        std::nth_element(out.lights.begin(), out.lights.begin() + kMaxLights, out.lights.end(), [](const Light& a, const Light& b) { return a.y0 < b.y0; });
        out.lights.resize((std::size_t) kMaxLights);
    }

    // The keyboard.
    for (int key = 21; key <= 108; ++key) {
        const std::size_t k = (std::size_t) key;
        const float x = keyX(key);
        const Vec3 c = tint[k];
        lit[k] *= 0.72f + 0.28f * down[k]; // (its light comes and goes with it a little, as it is struck again and again)
        if (isBlack(key))
            out.boxes.push_back({ { x, 0.10f, 0.5f * kBlackLength + 0.02f }, 1.0f, { 0.285f, 0.42f, 0.5f * kBlackLength }, 0.085f, { c.x, c.y, c.z }, lit[k], { 0.30f * down[k], 0, 0, 0 } });
        else
            out.boxes.push_back({ { x, -0.5f, 0.5f * kKeyLength }, 0.0f, { 0.483f, 0.5f, 0.5f * kKeyLength }, 0.06f, { c.x, c.y, c.z }, lit[k], { 0.40f * down[k], 0, 0, 0 } });
    }
    const float mid = 0.5f * kWhiteKeys;
    out.boxes.push_back({ { mid, 0.06f, 0.0f }, 3.0f, { mid + 0.1f, 0.10f, 0.07f }, 0.05f, { 0.30f, 0.008f, 0.016f }, 0, { 0, 0, 0, 0 } });      // the red felt
    out.boxes.push_back({ { mid, -0.35f, -0.60f }, 2.0f, { mid + 6.0f, 0.55f, 0.50f }, 0.05f, { 0.010f, 0.010f, 0.012f }, 0, { 0, 0, 0, 0 } }); // the ledge under the notes
    // The key slip. Over another picture it goes on down, out of sight, and there is a bed under the keys: that picture would be seen
    // in a strip below the piano, and through the cracks between its keys.
    const bool over = look.transparent;
    out.boxes.push_back({ { mid, over ? -4.6f : -1.35f, 7.10f }, 2.0f, { mid + 6.0f, over ? 4.0f : 0.75f, 0.58f }, 0.14f, { 0.008f, 0.008f, 0.010f }, 0, { 0, 0, 0, 0 } });
    if (over)
        out.boxes.push_back({ { mid, -1.9f, 3.3f }, 3.0f, { mid + 0.1f, 0.6f, 3.4f }, 0.05f, { 0.0f, 0.0f, 0.0f }, 0, { 0, 0, 0, 0 } });
    for (float side : { -1.0f, 1.0f }) // the cheeks
        out.boxes.push_back({ { mid + side * (mid + 1.55f), -0.35f, 3.3f }, 2.0f, { 1.5f, 1.15f, 4.4f }, 0.16f, { 0.008f, 0.008f, 0.010f }, 0, { 0, 0, 0, 0 } });

    if (flies || to.airShape > 0.5f)
        drift(out, look, airClock(look, clock), power, camera.placed ? 2.2f * amount * std::clamp(look.room, 0.0f, 2.0f) : amount, camera);

    // Motes in the air, lit by what plays near them (the shader sees to it).
    Random r(77u);
    for (int i = 0, n = (int) std::lround(260.0f * std::clamp(look.tuned.to.air / 100.0f, 0.0f, 1.0f)); i < n; ++i) { // (none in an air that is wanted empty)
        const float x = -2.0f + 56.0f * r.uniform(), y = r.uniform(), z = 0.2f + 4.5f * r.uniform(), rise = 0.012f + 0.03f * r.uniform(), phase = 6.28f * r.uniform();
        const float h = std::fmod(y + (float) std::fmod(clock * rise, 1.0), 1.0f), sway = 0.4f * std::sin((float) std::fmod(clock, 6283.0) * 0.21f + phase);
        out.sprites.push_back({ { x + sway, 0.5f + h * (camera.top + 2.0f), z }, 0.016f + 0.02f * r.uniform(), { 0, 0, 0 }, 2.0f, { 1, 1, 1 }, phase });
    }
}

std::vector<pf::StageNote> notesOf(const MidiSequence& s, const std::function<bool(int)>& partOn, int transpose)
{
    // The mean height of each part that holds notes and is no percussion: two are a piano's staves, the higher one the right
    // hand's; more are voices, the higher half likelier the right hand's.
    std::vector<double> sum(s.parts.size(), 0.0);
    std::vector<int> count(s.parts.size(), 0);
    for (const auto& e : s.events)
        if ((e.status & 0xf0) == 0x90 && e.data2 > 0 && e.part < s.parts.size()) {
            sum[e.part] += e.data1;
            ++count[e.part];
        }
    std::vector<std::size_t> playing;
    for (std::size_t p = 0; p < s.parts.size(); ++p)
        if (count[p] > 0 && !s.parts[p].drums)
            playing.push_back(p);
    std::sort(playing.begin(), playing.end(), [&](std::size_t a, std::size_t b) { return sum[a] / count[a] > sum[b] / count[b]; });
    std::vector<std::uint8_t> hand(s.parts.size(), 0);
    for (std::size_t i = 0; playing.size() >= 2 && i < playing.size(); ++i)
        hand[playing[i]] = playing.size() == 2 ? (i == 0 ? pf::StageNote::rightHand : pf::StageNote::leftHand) : i * 2 < playing.size() ? pf::StageNote::highVoice : pf::StageNote::lowVoice;

    std::vector<pf::StageNote> notes;
    std::vector<std::array<int, 128>> open(s.parts.size());
    for (auto& o : open)
        o.fill(-1);
    for (const auto& e : s.events) {
        const int type = e.status & 0xf0, key = e.data1 + transpose;
        if ((type != 0x90 && type != 0x80) || e.part >= s.parts.size() || s.parts[e.part].drums || e.data1 > 127 || key < 0 || key > 127
            || (partOn && !partOn((int) e.part)))
            continue;
        int& at = open[e.part][e.data1];
        if (at >= 0) {
            notes[(std::size_t) at].end = std::max(e.seconds, notes[(std::size_t) at].start + 0.02);
            at = -1;
        }
        if (type == 0x90 && e.data2 > 0) {
            at = (int) notes.size();
            notes.push_back({ e.seconds, e.seconds + 0.2, (std::uint8_t) key, e.data2, hand[e.part], {} });
        }
    }
    return notes;
}

} // namespace pf::stage
