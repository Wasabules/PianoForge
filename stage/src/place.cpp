// SPDX-License-Identifier: AGPL-3.0-or-later

// What goes on in the place behind the piano: where one stands in it and how one moves, what flies there, what the music
// sets off. The place itself (its ground, its houses, its sky) is drawn by its shader, place_*.frag.glsl, which is told the
// rest here. Everything is a law of time again, or of the strikes since; what comes back never comes back the same: each
// time has a number, and everything about it is drawn by lot from that number.
#include "moods.hpp"
#include "random.hpp"

#include <algorithm>
#include <cmath>

namespace pf::stage {

namespace {

constexpr float kTurn = 6.2831853f;

Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
Vec3 operator*(Vec3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
float ease(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
float sq(float v) { return v * v; }
float part(double v) { return (float) (v - std::floor(v)); }
Vec3 feast(float u) { return hsv(360.0f * u, 0.80f, 1.0f); }

/// Puts what flies there where it is seen.
struct Beyond {
    Scenery& place;
    float cosine, sine, power;
    explicit Beyond(Scenery& p, float light) : place(p), cosine(std::cos(p.turn)), sine(std::sin(p.turn)), power(light) {}
    /// Where a point is seen in the window (z: how far it is).
    Vec3 seen(Vec3 p) const
    {
        const Vec3 d = p - place.eye;
        const float x = cosine * d.x - sine * d.z, z = sine * d.x + cosine * d.z;
        return { x / (std::max(z, 0.05f) * place.tall), d.y / (std::max(z, 0.05f) * place.tall) + place.level, z };
    }
    /// `size`: metres. `way`: as the kind takes it.
    void put(bool behindAll, Vec3 p, float size, Vec3 way, SpriteKind kind, Vec3 colour, float light, float seed) const
    {
        const Vec3 at = seen(p);
        const float s = size / (std::max(at.z, 0.05f) * place.tall);
        if (at.z < 0.6f || !(light > 0.002f) || std::fabs(at.x) > 1.6f + s || at.y < -0.4f - s || at.y > 1.2f + s)
            return;
        (behindAll ? place.distant : place.nearby).push_back({ { at.x, at.y, 0.0f }, -s, { way.x, way.y, way.z }, (float) kind,
                                                               { colour.x * light * power, colour.y * light * power, colour.z * light * power }, seed });
    }
    /// A spark drawn out from where it was to where it is.
    void streak(bool behindAll, Vec3 was, Vec3 p, float size, Vec3 colour, float light) const
    {
        const Vec3 at = seen(p), then = seen(was);
        if (at.z < 0.6f || then.z < 0.6f || !(light > 0.002f) || std::fabs(at.x) > 1.6f || at.y < -0.3f || at.y > 1.25f)
            return;
        const float s = size / (at.z * place.tall);
        (behindAll ? place.distant : place.nearby).push_back({ { 0.5f * (at.x + then.x), 0.5f * (at.y + then.y), 0.0f }, -s, { at.x - then.x, at.y - then.y, 0.0f }, 0.0f,
                                                               { colour.x * light * power, colour.y * light * power, colour.z * light * power }, 0.0f });
    }
};

/// Strikes that set something off in the place, no more than one every `apart` seconds: the first of its slot of time to be
/// hard enough has it, so that a later one never takes it back.
template <typename F>
void setOff(const Frame& f, double apart, float atLeast, F&& each)
{
    for (std::size_t i = 0; i < f.struck.size(); ++i) {
        const Struck& s = f.struck[i];
        if (s.hard < atLeast)
            continue;
        const double slot = std::floor(s.at / apart);
        bool first = true;
        for (std::size_t j = 0; j < f.struck.size() && first; ++j) {
            const Struck& o = f.struck[j];
            first = !(o.hard >= atLeast && std::floor(o.at / apart) == slot && (o.at < s.at || (o.at == s.at && j < i)));
        }
        if (first)
            each(s);
    }
}

// --- Fireworks: shells of stars, each star slowed by the air and pulled down, its trail behind it.

enum class Shell { peony, chrysanthemum, willow, palm, ring, crossette, strobe, twoColours };
constexpr int kShells = 8;

/// How long its stars live, at most.
float livesFor(Shell kind) { return kind == Shell::willow ? 4.6f : kind == Shell::palm ? 3.4f : kind == Shell::chrysanthemum ? 3.0f : kind == Shell::strobe ? 3.6f : 2.4f; }

void burst(const Beyond& to, Vec3 at, float t, Shell kind, float wide, Vec3 a, Vec3 b, std::uint32_t seed, float light, float amount)
{
    if (t < 0.0f || t > livesFor(kind) + 0.6f)
        return;
    Random r(seed);
    const Vec3 gold { 1.0f, 0.62f, 0.22f };
    // The flash, then the smoke it leaves, which the wind takes.
    to.put(true, at, wide * (0.5f + 0.4f * ease(t / 0.2f)), {}, SpriteKind::glow, mix(a, { 1, 0.95f, 0.85f }, 0.6f), 5.0f * light * std::exp(-t / 0.09f), 0.0f);
    to.put(true, at, wide * 2.6f, {}, SpriteKind::glow, a, 0.16f * light * std::exp(-t / 0.5f), 0.0f);
    for (int i = 0; i < 3; ++i) {
        const float x = r.normal(), y = r.normal(), h = r.uniform();
        to.put(true, at + Vec3 { 0.35f * wide * x + 3.5f * t, 0.3f * wide * y - 2.0f * t, 0.0f }, wide * (0.7f + 0.35f * t), {}, SpriteKind::puff, mix(a, { 0.5f, 0.5f, 0.6f }, 0.7f),
               0.10f * light * ease(t / 0.8f) * std::max(0.0f, 1.0f - t / 4.5f), h);
    }

    const bool heavy = kind == Shell::willow || kind == Shell::palm;
    const float drag = kind == Shell::willow ? 1.35f : kind == Shell::palm ? 1.7f : 2.5f, pull = kind == Shell::willow ? 7.5f : heavy ? 9.0f : 6.5f;
    const float lasting = kind == Shell::willow ? 1.5f : kind == Shell::palm ? 0.7f : kind == Shell::chrysanthemum ? 0.55f : 0.16f; // of its trail, seconds
    const int links = kind == Shell::willow ? 6 : kind == Shell::palm ? 5 : kind == Shell::chrysanthemum ? 4 : 1;
    const int stars = (int) (std::min(amount, 1.6f) * (kind == Shell::palm ? 15.0f : kind == Shell::willow ? 62.0f : kind == Shell::ring ? 46.0f : kind == Shell::crossette ? 20.0f : kind == Shell::chrysanthemum ? 84.0f : 110.0f));
    const float tiltA = kTurn * r.uniform(), tiltB = r.between(0.25f, 1.2f), whirl = kTurn * r.uniform();
    const auto ringWay = [&](float u) { // a circle, leaning
        const float x = std::cos(u), y = std::sin(u) * std::cos(tiltB), z = std::sin(u) * std::sin(tiltB);
        return Vec3 { x * std::cos(tiltA) - y * std::sin(tiltA), x * std::sin(tiltA) + y * std::cos(tiltA), z };
    };
    const auto goes = [&](Vec3 way, float s) { // where a star is, s seconds after the burst
        const float e = (1.0f - std::exp(-drag * s)) / drag;
        return at + way * (wide * drag * e) + Vec3 { 1.6f * s, -(pull / drag) * (s - e), 0.0f };
    };
    for (int i = 0; i < stars; ++i) {
        const float u = ((float) i + 0.5f) / (float) stars, h1 = r.uniform(), h2 = r.uniform(), h3 = r.uniform();
        Vec3 way;
        bool core = false;
        if (kind == Shell::ring && i % 5 != 0)
            way = ringWay(kTurn * u) * (1.0f + 0.03f * h1);
        else { // spread over a ball
            const float y = 1.0f - 2.0f * u, flat = std::sqrt(std::max(0.0f, 1.0f - y * y)), turn = whirl + 2.399963f * (float) i;
            core = kind == Shell::ring || (kind == Shell::twoColours && i % 3 == 0);
            way = Vec3 { flat * std::cos(turn), y + (heavy ? 0.35f : 0.0f), flat * std::sin(turn) } * ((core ? 0.42f : 1.0f) * (0.90f + 0.14f * h1));
        }
        const float life = livesFor(kind) * (0.72f + 0.28f * h2), k = t / life;
        if (k >= 1.0f)
            continue;
        Vec3 c = core ? b : a;
        if (kind == Shell::twoColours && !core)
            c = mix(a, b, ease((t - 0.7f - 0.15f * h3) / 0.25f)); // it changes as it opens
        if (heavy)
            c = mix(gold, a, 0.22f);
        c = mix(c, { 1.0f, 0.95f, 0.85f }, std::exp(-t / 0.10f) * 0.8f);
        c = mix(c, { 0.9f, 0.35f, 0.10f }, 0.55f * ease((k - 0.72f) / 0.28f));
        float l = light * std::pow(1.0f - k, heavy ? 0.9f : 1.25f) * (kind == Shell::palm ? 8.0f : 4.6f);
        if (kind == Shell::strobe)
            l *= t < 0.7f ? 0.8f : (part((double) t * (5.0 + 5.0 * h3) + h1) < 0.22f ? 3.2f : 0.05f);
        else if (k > 0.55f)
            l *= 0.45f + 1.0f * (part((double) t * (7.0 + 9.0 * h3) + h1) < 0.45f ? 1.0f : 0.0f);
        const float size = kind == Shell::palm ? 1.1f : heavy ? 0.42f : 0.55f;
        if (kind == Shell::crossette && t > 0.75f) { // each breaks in four, across its way
            const Vec3 p0 = goes(way, 0.75f);
            const float s = t - 0.75f, e = (1.0f - std::exp(-3.0f * s)) / 3.0f, before = (1.0f - std::exp(-3.0f * std::max(0.0f, s - 0.10f))) / 3.0f;
            for (int j = 0; j < 4; ++j) {
                const float turn = 0.25f * kTurn * ((float) j + h1);
                const Vec3 aside { std::cos(turn), std::sin(turn), 0.0f };
                to.streak(true, p0 + aside * (wide * 0.9f * before) + Vec3 { 0, -3.0f * std::max(0.0f, s - 0.1f) * std::max(0.0f, s - 0.1f), 0 }, p0 + aside * (wide * 0.9f * e) + Vec3 { 0, -3.0f * s * s, 0 }, size, b, l * 0.9f);
            }
            continue;
        }
        for (int j = 0; j < links; ++j) { // its trail, link by link, fainter the older
            const float s1 = t - lasting * (float) j / (float) links, s0 = t - lasting * (float) (j + 1) / (float) links;
            if (s1 <= 0.0f)
                break;
            const float old = (float) j / (float) links;
            to.streak(true, goes(way, std::max(0.0f, s0)), goes(way, s1), size * (1.0f - 0.45f * old), old > 0.0f ? mix(c, gold, 0.5f) : c, l * (old > 0.0f ? 0.42f * (1.0f - old) : 1.0f));
        }
    }
}

/// The shell on its way up, `left` seconds before it bursts: straight, slower and slower, embers falling off it.
void climbs(const Beyond& to, Vec3 foot, Vec3 at, float left, float rise, std::uint32_t seed, float light)
{
    if (left <= 0.0f || left >= rise)
        return;
    const auto place = [&](float before) {
        const float u = std::clamp(1.0f - before / rise, 0.0f, 1.0f), up = 1.0f - (1.0f - u) * (1.0f - u);
        return Vec3 { foot.x + (at.x - foot.x) * u, foot.y + (at.y - foot.y) * up, foot.z + (at.z - foot.z) * u };
    };
    const Vec3 fire { 1.0f, 0.66f, 0.32f };
    const float dying = ease(left / 0.25f);
    to.streak(true, place(left + 0.05f), place(left), 0.8f, { 1.0f, 0.85f, 0.6f }, 5.0f * light * dying);
    Random r(seed ^ 0x9e37u);
    for (int i = 0; i < 16; ++i) {
        const float age = 0.045f * ((float) i + r.uniform()), aside = r.normal(), flick = r.uniform();
        const Vec3 p = place(left + age) + Vec3 { 0.9f * aside * age, -5.0f * age * age, 0.0f };
        if (left + age < rise)
            to.streak(true, p + Vec3 { 0, 0.8f, 0 }, p, 0.32f, fire, 2.6f * light * dying * (0.4f + 0.6f * flick) * std::exp(-age / 0.3f));
    }
}

void festival(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    Vec3 lit;
    const auto shines = [&](Vec3 c, float t, float hard) { if (t > 0.0f) lit = lit + c * (hard * std::min(1.0f, t / 0.03f) * std::exp(-t / 0.45f)); };

    // The fair's own show: three places it is fired from, none like the time before; now and then several at once.
    for (int lane = 0; lane < 3; ++lane) {
        const double every = 2.9 + 0.83 * lane;
        for (int back = 0; back < 3; ++back) {
            const double id = std::floor(clock / every + 0.31 * lane) - back;
            const float t = (float) (clock - (id - 0.31 * lane) * every);
            Random r((std::uint32_t) (std::int64_t) id * 911u + (std::uint32_t) lane * 77u + 5u);
            if (r.uniform() < 0.22f)
                continue;
            const int salvo = r.uniform() < 0.20f ? 3 + (int) (3.0f * r.uniform()) : 1;
            const float x = r.between(-150.0f, 150.0f), z = r.between(260.0f, 430.0f), first = r.between(0.0f, 0.9f), hue = r.uniform();
            const Shell kind = (Shell) (int) (r.uniform() * (float) kShells * 0.999f);
            for (int i = 0; i < salvo; ++i) {
                const float lean = salvo > 1 ? ((float) i - 0.5f * (float) (salvo - 1)) : r.normal() * 0.5f, up = r.between(105.0f, 190.0f) * (salvo > 1 ? 0.85f : 1.0f), rise = 1.1f + 0.004f * up;
                const Vec3 foot { x + 6.0f * lean, 4.0f, z }, at { foot.x + (salvo > 1 ? 34.0f : 16.0f) * lean, up, z };
                const float since = t - first - rise - 0.14f * (float) i, wide = r.between(26.0f, 52.0f) * (salvo > 1 ? 0.62f : 1.0f);
                const Vec3 a = feast(part(hue + 0.13f * (float) i)), b = feast(part(hue + 0.45f + 0.1f * r.uniform()));
                const std::uint32_t seed = r.next();
                climbs(to, foot, at, -since, rise, seed, 1.0f);
                burst(to, at, since, kind, wide, a, b, seed, 0.85f, amount * (salvo > 1 ? 0.6f : 0.9f));
                shines(a, since, 0.5f);
            }
        }
    }
    // And the music's: what is struck hard opens in the sky, over its own side of it, that very instant.
    setOff(out, 0.38, 0.30f, [&](const Struck& s) {
        Random r(s.seed ^ 0x51f15u);
        const float hard = std::min(s.hard, 1.6f), z = r.between(230.0f, 340.0f);
        const Vec3 at { (s.x - 26.0f) / 26.0f * 0.95f * p.tall * z * 0.95f + p.eye.x, r.between(0.36f, 0.62f) * z * p.tall + 25.0f * hard, z };
        const Shell kind = (Shell) (int) (r.uniform() * (float) kShells * 0.999f);
        const Vec3 a = mix(s.colour, feast(r.uniform()), 0.35f), b = feast(r.uniform());
        burst(to, at, s.age, kind, 18.0f + 30.0f * hard, a, b, r.next(), 0.55f + 0.5f * hard, amount * (0.5f + 0.4f * hard));
        shines(a, s.age, 0.35f + 0.6f * hard);
    });
    p.flash = p.flash + lit;

    // Lanterns people let go: up in the air, each with its own wind; and others set on the water, which come down the river.
    Random r(4711u);
    for (int i = 0; i < 34; ++i) {
        const float period = r.between(38.0f, 70.0f), at = r.uniform(), x0 = r.between(-60.0f, 60.0f), z = r.between(45.0f, 210.0f), pace = r.between(0.25f, 0.6f), phase = kTurn * r.uniform();
        const float t = part(clock / period + at) * period, up = 1.6f * t + 0.5f * std::sin(0.4f * t + phase);
        const float x = x0 + 0.35f * t + 2.2f * std::sin(pace * t * 0.5f + phase);
        to.put(false, { x, 7.0f + up, z }, 0.85f, { 0.10f * std::sin(pace * 2.0f * t + phase), 0.0f, 0 }, SpriteKind::lantern, { 1.0f, 0.50f, 0.18f },
               1.15f * ease(t / 3.0f) * ease((period - t) / 6.0f) * (0.9f + 0.1f * std::sin(9.0f * (float) std::fmod(clock, 600.0) + phase)), phase);
    }
    for (int i = 0; i < 26; ++i) {
        const float period = r.between(70.0f, 110.0f), at = r.uniform(), x = r.between(-11.5f, 11.5f), phase = kTurn * r.uniform(), u = part(clock / period + at), hue = r.uniform();
        const float z = 105.0f - 88.0f * u, sway = 0.5f * std::sin(0.3f * u * period + phase), size = 0.62f;
        const Vec3 c = hue < 0.6f ? Vec3 { 1.0f, 0.55f, 0.20f } : hue < 0.8f ? Vec3 { 1.0f, 0.30f, 0.25f } : Vec3 { 0.75f, 0.80f, 0.45f };
        const float on = ease(u / 0.06f) * ease((1.0f - u) / 0.05f), bob = 0.05f * std::sin(1.3f * (float) std::fmod(clock, 600.0) + phase);
        to.put(false, { x + sway, -size * 0.95f + bob, z }, size, { 0.0f, 2.0f, 0 }, SpriteKind::lantern, c, 0.34f * on, phase); // (in the water)
        to.put(false, { x + sway, size * 0.80f + bob, z }, size, { 0.06f * std::sin(1.1f * u * period + phase), 1.0f, 0 }, SpriteKind::lantern, c, 1.25f * on, phase);
    }
}

// --- The comet's night: another one each time, and what falls when it is played hard.

void comet(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    // One crosses the sky in a minute and a half; the next is on its way before it has gone.
    for (int i = 0; i < 2; ++i) {
        constexpr double every = 83.0, whole = 88.0;
        const double id = std::floor(clock / every) - i;
        const float t = (float) (clock - id * every), u = (float) (t / whole);
        Random r((std::uint32_t) (std::int64_t) id * 373u + 11u);
        const float side = r.uniform() < 0.5f ? -1.0f : 1.0f, high = r.between(0.80f, 0.92f), falls = r.between(0.04f, 0.13f), size = r.between(0.75f, 1.30f), hue = r.uniform(), wild = r.uniform(), lean = r.between(-0.25f, 0.35f);
        const float there = u < 1.0f ? ease(u / 0.10f) * ease((1.0f - u) / 0.14f) : 0.0f;
        const std::size_t k = (std::size_t) i * 3;
        p.happening[k] = { side * (-0.62f + 1.10f * u), high - falls * u, size, there };
        const float a = std::atan2(0.20f + 0.8f * lean, -side * 0.90f); // where its tail goes: away from the sun, under the horizon
        p.happening[k + 1] = { std::cos(a), std::sin(a), hue, wild };
        p.happening[k + 2] = { r.uniform(), side, t, 0.0f };
    }
    // Shooting stars: each its own way, its length, its light; and more of them the more is played.
    const auto falls = [&](Random& r, float t, float strong, Vec3 tint) {
        const float life = r.between(0.45f, 1.3f), x = r.between(-1.0f, 1.0f), y = r.between(0.55f, 1.02f), a = r.between(-2.75f, -0.40f), fast = r.between(0.35f, 0.95f), size = r.between(0.0009f, 0.0021f), z = 1000.0f;
        if (t < 0.0f || t > life + 0.5f)
            return;
        const auto at = [&](float s) { return p.eye + Vec3 { (x + std::cos(a) * fast * s) * z * p.tall, (y - p.level + std::sin(a) * fast * s) * z * p.tall, z }; };
        const float k = t / life, head = std::min(t, life);
        for (int j = 0; j < 6; ++j) { // its trail stays a moment, and dies from its far end
            const float s1 = head - 0.055f * (float) j, s0 = head - 0.055f * (float) (j + 1);
            if (s1 > 0.0f)
                to.streak(true, at(std::max(0.0f, s0)), at(s1), size * z * p.tall * (1.0f - 0.12f * (float) j), mix(tint, { 0.75f, 0.92f, 1.0f }, 0.15f * (float) j),
                          strong * 7.0f * std::sin(3.1416f * std::min(k, 1.0f) * 0.85f + 0.25f) * std::exp(-0.45f * (float) j) * (k > 1.0f ? std::exp(-(t - life) / 0.12f) : 1.0f));
        }
        if (k > 0.8f) // it goes out in a flash
            to.put(true, at(head), 9.0f * strong, {}, SpriteKind::glow, tint, 1.3f * strong * std::exp(-sq(t - life) / 0.004f), 0.0f);
    };
    for (int lane = 0; lane < 5; ++lane) {
        const double every = 3.1 + 1.7 * lane, id = std::floor(clock / every);
        Random r((std::uint32_t) (std::int64_t) id * 613u + (std::uint32_t) lane * 37u);
        const float late = r.between(0.0f, (float) every - 1.8f), strong = r.between(0.25f, 0.85f);
        falls(r, (float) (clock - id * every) - late, strong, { 0.85f, 0.95f, 1.0f });
    }
    setOff(out, 0.22, 0.42f, [&](const Struck& s) {
        Random r(s.seed ^ 0xc0337u);
        for (int i = 0, n = 1 + (int) (1.6f * amount * std::min(s.hard, 1.6f)); i < n; ++i)
            falls(r, s.age - 0.10f * (float) i, 0.55f + 0.5f * std::min(s.hard, 1.5f), mix(s.colour, { 1, 1, 1 }, 0.35f));
    });
}

// --- The tide: a train that comes by, never the same, and gulls.

/// The last strikes, for a place that answers each of them: `where` says at what of it (four numbers), its colour follows.
template <typename F>
void last(Scenery& p, const Frame& f, float atLeast, float until, F&& where)
{
    std::vector<const Struck*> list;
    for (const Struck& s : f.struck)
        if (s.hard >= atLeast && s.age < until)
            list.push_back(&s);
    const std::size_t n = std::min<std::size_t>(list.size(), 8);
    std::partial_sort(list.begin(), list.begin() + (std::ptrdiff_t) n, list.end(), [](const Struck* a, const Struck* b) { return a->age < b->age || (a->age == b->age && a->x < b->x); });
    for (std::size_t i = 0; i < n; ++i) {
        const Struck& s = *list[i];
        Random r(s.seed ^ 0x51ab1eu);
        const float fades = i < 6 ? 1.0f : 0.6f; // (the oldest give their place, already faint)
        where(p.happening[2 * i], p.happening[2 * i + 1], s, r, fades);
    }
}

void tide(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    constexpr double every = 47.0;
    for (int i = 0; i < 2; ++i) { // (one may still be leaving as the next comes in)
        const double id = std::floor(clock / every) - i;
        const float t = (float) (clock - id * every);
        Random r((std::uint32_t) (std::int64_t) id * 557u + 3u);
        const float to_ = r.uniform() < 0.5f ? -1.0f : 1.0f, cars = std::floor(r.between(2.0f, 5.99f)), fast = r.between(9.0f, 15.0f), hue = r.uniform(), late = r.between(0.0f, 8.0f);
        // Along its line, from its middle: the front of the train; it slows a little before the crossing.
        p.happening[(std::size_t) i] = { to_ * (-330.0f + fast * (t - late)), to_, cars, hue };
        if (t < late)
            p.happening[(std::size_t) i][2] = 0.0f;
    }
    // Gulls, in small flocks that cross at their own height; each beats its wings, then glides.
    for (int flock = 0; flock < 3; ++flock) {
        const double span = 34.0 + 9.0 * flock, id = std::floor(clock / span + 0.4 * flock);
        const float t = (float) (clock - (id - 0.4 * flock) * span);
        Random r((std::uint32_t) (std::int64_t) id * 797u + (std::uint32_t) flock * 13u);
        const float side = r.uniform() < 0.5f ? -1.0f : 1.0f, z = r.between(38.0f, 120.0f), y = r.between(8.0f, 26.0f) + 0.10f * z, fast = r.between(5.0f, 8.0f);
        for (int i = 0, n = 2 + (int) (6.0f * r.uniform()); i < n; ++i) {
            const float dx = 3.2f * r.normal(), dy = 1.6f * r.normal(), dz = 5.0f * r.normal(), phase = kTurn * r.uniform(), pace = r.between(5.0f, 7.0f), rest = 0.5f + 0.5f * std::sin(0.5f * t + phase);
            const float beat = std::sin(pace * t + phase) * ease(1.6f * rest) + 0.25f * (1.0f - rest);
            to.put(false, { side * (-1.15f * z + fast * t) + dx, y + dy + 1.2f * std::sin(0.35f * t + phase) + 0.12f * beat, z + dz }, 0.75f, { beat, 0.22f * side * std::cos(0.35f * t + phase), 0 }, SpriteKind::bird, { 0.075f, 0.055f, 0.090f }, 1.0f / power, phase);
        }
    }
    // What lives in the water shines where a strike disturbs it; a hard chord makes fish leap there, and sends the gulls that
    // were floating up from it.
    Scenery held; // (the first two places are the trains')
    last(held, out, 0.24f, 3.8f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float z = r.between(9.0f, 27.0f);
        a = { (s.x - 26.0f) / 26.0f * 0.74f * z, z, (0.15f + 0.65f * std::min(s.hard, 1.6f)) * fades, s.age };
        b = { s.colour.x, s.colour.y, s.colour.z, 0.0f };
    });
    for (std::size_t i = 0; i < 14; ++i)
        p.happening[2 + i] = held.happening[i];
    setOff(out, 0.60, 2.0f, [&](const Struck& s) {
        Random r(s.seed ^ 0x71deu);
        const float side = r.uniform() < 0.5f ? -1.0f : 1.0f, z0 = r.between(17.0f, 34.0f), x0 = (s.x - 26.0f) / 26.0f * 0.7f * z0;
        for (int i = 0, n = 2 + (int) (5.0f * std::min(amount, 1.3f) * r.uniform()); i < n; ++i) {
            const float tt = s.age - r.between(0.05f, 0.55f), up = r.between(4.2f, 6.6f), fast = r.between(3.0f, 5.0f), x = x0 + 1.8f * r.normal(), z = z0 + 1.5f * r.normal(), size = r.between(0.42f, 0.75f);
            const auto at = [&](float v) { return Vec3 { x + side * fast * v, up * v - 4.9f * v * v, z }; };
            if (tt <= 0.0f || at(tt).y < -0.1f)
                continue;
            const Vec3 a = at(tt), b = at(tt + 0.04f);
            to.put(false, a, size, { 18.0f * tt, std::atan2(b.y - a.y, (b.x - a.x) * side) * side, side }, SpriteKind::fish, { 0.62f, 0.50f, 0.58f }, 0.8f / power, 0.6f);
            for (int j = 1; j < 6; ++j)
                if (const float v = tt - 0.035f * (float) j; v > 0.0f)
                    to.put(false, at(v) + Vec3 { 0.06f * r.normal(), -4.9f * sq(0.035f * (float) j), 0 }, 0.05f, {}, SpriteKind::drop, mix({ 0.95f, 0.75f, 0.65f }, s.colour, 0.4f), 0.9f, 0.0f);
        }
        const float leaves = s.age - 0.12f, z = r.between(40.0f, 80.0f), x = r.between(-0.6f, 0.6f) * z;
        for (int i = 0, n = 5 + (int) (6.0f * r.uniform()); i < n && leaves > 0.0f; ++i) {
            const float dx = 3.0f * r.normal(), dz = 3.0f * r.normal(), phase = kTurn * r.uniform(), climb = r.between(5.0f, 9.0f), goes = side * r.between(3.0f, 8.0f), slow = r.between(0.0f, 0.25f), v = std::max(0.0f, leaves - slow);
            to.put(false, { x + dx + goes * v, 0.4f + climb * v * (0.4f + 0.3f * v), z + dz }, 0.75f, { std::sin(15.0f * v + phase), 0.25f * side, 0 }, SpriteKind::bird, { 0.075f, 0.055f, 0.090f }, std::min(1.0f, (s.age < 1.6f ? 1.0f : (2.0f - s.age) / 0.4f)) / power, phase);
        }
    });
}

// --- Summer: balloons that drift, swallows, a flock that a hard chord sends up from the fields.

void summer(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    for (int i = 0; i < 6; ++i) {
        const double span = 210.0 + 37.0 * i, id = std::floor(clock / span + 0.31 * i);
        const float u = part(clock / span + 0.31 * i);
        Random r((std::uint32_t) (std::int64_t) id * 911u + (std::uint32_t) i * 71u);
        const float z = r.between(150.0f, 1100.0f), side = r.uniform() < 0.5f ? -1.0f : 1.0f, high = r.between(0.10f, 0.42f), hue = r.uniform(), size = r.between(11.0f, 16.0f), phase = kTurn * r.uniform();
        const float t = (float) std::fmod(clock, 3600.0);
        to.put(false, { side * (-1.35f + 2.7f * u) * 0.80f * z, 45.0f + high * z + 0.02f * z * std::sin(0.11f * t + phase), z }, size, { 0.05f * t, 0, 0 }, SpriteKind::balloon,
               mix(hsv(360.0f * hue, 0.82f, 0.95f), { 0.42f, 0.66f, 0.80f }, std::min(0.6f, z / 2400.0f)), 0.62f / power, hue);
    }
    const auto swallow = [&](Vec3 at, float beat, float lean, float size) { to.put(false, at, size, { beat, lean, 0 }, SpriteKind::bird, { 0.020f, 0.035f, 0.075f }, 1.0f / power, 0.0f); };
    for (int flock = 0; flock < 4; ++flock) {
        const double span = 17.0 + 5.0 * flock, id = std::floor(clock / span + 0.27 * flock);
        const float t = (float) (clock - (id - 0.27 * flock) * span);
        Random r((std::uint32_t) (std::int64_t) id * 797u + (std::uint32_t) flock * 13u);
        const float side = r.uniform() < 0.5f ? -1.0f : 1.0f, z = r.between(30.0f, 140.0f), y = 54.0f + r.between(-0.06f, 0.26f) * z, fast = r.between(11.0f, 17.0f);
        for (int i = 0, n = 2 + (int) (5.0f * r.uniform()); i < n; ++i) {
            const float dx = 4.0f * r.normal(), dy = 2.0f * r.normal(), dz = 6.0f * r.normal(), phase = kTurn * r.uniform(), rest = 0.5f + 0.5f * std::sin(1.1f * t + phase);
            swallow({ side * (-1.1f * z + fast * t) + dx, y + dy + 5.0f * std::sin(0.8f * t + phase), z + dz }, std::sin(15.0f * t + phase) * ease(2.0f * rest - 0.4f) + 0.2f, side * 0.6f * std::cos(0.8f * t + phase), 0.42f);
        }
    }
    setOff(out, 1.7, 1.0f, [&](const Struck& s) {
        Random r(s.seed ^ 0xb17du);
        const float z = r.between(60.0f, 150.0f), x = (s.x - 26.0f) / 26.0f * 0.75f * z, side = r.uniform() < 0.5f ? -1.0f : 1.0f;
        for (int i = 0, n = 10 + (int) (14.0f * amount * r.uniform()); i < n; ++i) {
            const float late = 0.5f * r.uniform(), t = s.age - late, vx = side * r.between(4.0f, 9.0f) + 2.0f * r.normal(), vy = r.between(5.0f, 10.0f), dx = 5.0f * r.normal(), phase = kTurn * r.uniform();
            if (t > 0.0f)
                swallow({ x + dx + vx * t, 1.0f + vy * t + 0.8f * std::sin(2.0f * t + phase), z + 3.0f * r.normal() + 6.0f * t }, std::sin(18.0f * t + phase), side * 0.35f, 0.55f * ease(t / 0.2f) * ease((5.0f - s.age) / 0.8f));
        }
    });
}

// --- Magic: the circles that the strikes open in the sky; lights that rise from the clouds, a star that falls now and then.

void magic(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.30f, 4.2f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float z = r.between(60.0f, 200.0f), hard = std::min(s.hard, 1.6f);
        a = { (s.x - 26.0f) / 26.0f * 0.80f * z + 6.0f * r.normal(), p.eye.y + r.between(0.10f, 0.58f) * z * p.tall, z, z * (0.045f + 0.085f * hard) * (0.8f + 0.4f * r.uniform()) };
        const Vec3 c = mix(s.colour, { 1.0f, 0.75f, 0.9f }, 0.30f) * ((0.45f + 0.65f * hard) * fades);
        b = { c.x, c.y, c.z, s.age };
    });
    for (int i = 0, n = (int) (70.0f * amount); i < n; ++i) { // lights that rise
        Random r(0x3a61u + (std::uint32_t) i * 131u);
        const float z = 12.0f + 170.0f * sq(r.uniform()), life = r.between(9.0f, 20.0f), u = part(clock / life + r.uniform()), x = r.between(-1.1f, 1.1f) * z * 0.85f, y = r.between(-0.35f, 0.25f) * z, phase = kTurn * r.uniform();
        to.put(false, { x + 1.5f * std::sin(5.0f * u + phase), p.eye.y + y + 0.38f * z * u, z }, (0.10f + 0.22f * r.uniform()) * (1.0f + z * 0.012f), {}, i % 4 == 0 ? SpriteKind::star : SpriteKind::glow, mix(feast(r.uniform()), { 1, 0.8f, 0.9f }, 0.6f),
               1.3f * std::sin(3.1416f * u) * (0.6f + 0.4f * std::sin(9.0f * u * life * 0.3f + phase)), 0.0f);
    }
    const auto falls = [&](Random& r, float t, float strong, Vec3 tint) {
        const float z = 900.0f, x = r.between(-0.8f, 1.1f) * z * 0.8f, y = r.between(0.30f, 0.62f) * z, a = r.between(-2.6f, -2.1f), fast = r.between(260.0f, 520.0f), life = r.between(0.6f, 1.1f);
        if (t < 0.0f || t > life + 0.4f)
            return;
        for (int j = 0; j < 6; ++j) {
            const float s1 = std::min(t, life) - 0.06f * (float) j, s0 = s1 - 0.06f;
            const auto at = [&](float s) { return p.eye + Vec3 { x + std::cos(a) * fast * s, y + std::sin(a) * fast * s, z }; };
            if (s1 > 0.0f)
                to.streak(true, at(std::max(s0, 0.0f)), at(s1), 1.5f, tint, 5.0f * strong * std::exp(-0.5f * (float) j) * (t > life ? std::exp(-(t - life) / 0.1f) : 1.0f));
        }
    };
    for (int lane = 0; lane < 3; ++lane) {
        const double every = 4.3 + 2.1 * lane, id = std::floor(clock / every);
        Random r((std::uint32_t) (std::int64_t) id * 613u + (std::uint32_t) lane * 37u);
        const float late = r.between(0.0f, 2.6f);
        falls(r, (float) (clock - id * every) - late, 0.6f, { 1.0f, 0.88f, 0.95f });
    }
}

// --- Aura: pillars of force where the strikes fall, embers drawn up all over the plain.

void aura(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.34f, 4.0f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float z = r.between(55.0f, 230.0f), hard = std::min(s.hard, 1.7f);
        a = { (s.x - 26.0f) / 26.0f * 0.78f * z, z, 0.35f + 0.75f * hard * fades, s.age };
        b = { s.colour.x, s.colour.y, s.colour.z, 0.0f };
    });
    for (int i = 0, n = (int) (90.0f * amount); i < n; ++i) {
        Random r(0x77u + (std::uint32_t) i * 197u);
        const float z = 8.0f + 120.0f * sq(r.uniform()), life = r.between(2.5f, 6.0f), u = part(clock / life + r.uniform()), x = r.between(-1.0f, 1.0f) * z * 0.9f, sway = 0.6f * std::sin(7.0f * u + 9.0f * r.uniform());
        const Vec3 at { x + sway, 0.62f * z * u * p.tall, z }, was { x + sway, 0.62f * z * (u - 0.012f) * p.tall, z };
        to.streak(false, was, at, 0.05f + 0.0014f * z, mix({ 1.0f, 0.45f, 0.62f }, { 1.0f, 0.85f, 0.7f }, r.uniform()), (0.5f + 1.3f * p.energy) * std::sin(3.1416f * u));
    }
}

// --- Concert: what lights the hall at each strike, jets on the stage's edge and paper in the air at the hardest.

void concert(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.20f, 3.0f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        a = { (s.x - 26.0f) / 26.0f, r.uniform(), std::min(s.hard, 1.6f) * fades, s.age };
        b = { s.colour.x, s.colour.y, s.colour.z, 0.0f };
    });
    Vec3 light;
    float all = 0.0f;
    for (const Struck& s : out.struck) {
        const float k = std::min(s.hard, 1.5f) * std::exp(-s.age / 0.55f);
        light = light + s.colour * k;
        all += k;
    }
    p.flash = light;
    p.shown = std::min(all, 1.0f);
    setOff(out, 1.1, 1.05f, [&](const Struck& s) { // jets, that fall back in sparks
        Random r(s.seed ^ 0x1e75u);
        for (int side = -1; side <= 1; side += 2)
            for (int i = 0, n = (int) (46.0f * std::min(amount, 1.5f)); i < n; ++i) {
                const float t0 = 0.65f * r.uniform(), t = s.age - t0, x = (float) side * r.between(8.5f, 9.0f), vy = r.between(9.0f, 15.0f), vx = 0.9f * r.normal(), life = r.between(0.7f, 1.5f);
                if (t <= 0.0f || t > life)
                    continue;
                const auto at = [&](float u) { return Vec3 { x + vx * u, 0.5f + vy * u - 4.9f * u * u, 13.0f + 0.3f * vx }; };
                to.streak(false, at(std::max(0.0f, t - 0.03f)), at(t), 0.045f, mix({ 1.0f, 0.82f, 0.50f }, s.colour, 0.35f), 3.4f * (1.0f - t / life));
            }
    });
    setOff(out, 6.0, 1.5f, [&](const Struck& s) { // paper, all over the hall
        Random r(s.seed ^ 0x9a9eu);
        for (int i = 0, n = (int) (120.0f * std::min(amount, 1.5f)); i < n; ++i) {
            const float z = r.between(7.0f, 34.0f), x = r.between(-1.0f, 1.0f) * z * 0.85f, top = r.between(9.0f, 22.0f), t = std::max(0.0f, s.age - 0.5f * r.uniform()), phase = kTurn * r.uniform();
            const float up = top * (1.0f - std::exp(-2.6f * t)) - 0.9f * t;
            to.put(false, { x + 0.8f * std::sin(1.7f * t + phase), up, z }, 0.17f, { phase + 2.0f * t, std::sin(6.0f * t + phase), 0 }, SpriteKind::paper, feast(r.uniform()), 1.1f * ease((5.0f - s.age) / 1.2f), phase);
        }
    });
    (void) clock;
}

// --- Water: shoals that turn together, jellyfish, bubbles from the sand; a whale or a ray, seldom.

void water(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    const Vec3 sea { 0.05f, 0.24f, 0.32f };
    for (int i = 0; i < 2; ++i) {
        const double span = 41.0 + 22.0 * i, id = std::floor(clock / span + 0.45 * i);
        const float t = (float) (clock - (id - 0.45 * i) * span);
        Random r((std::uint32_t) (std::int64_t) id * 431u + (std::uint32_t) i * 7u);
        const bool whale = i == 1;
        const float side = r.uniform() < 0.5f ? -1.0f : 1.0f, z = whale ? r.between(48.0f, 62.0f) : r.between(20.0f, 36.0f), size = whale ? r.between(13.0f, 17.0f) : r.between(3.2f, 5.0f), fast = whale ? 3.6f : 2.6f, y = whale ? r.between(17.0f, 25.0f) : r.between(9.0f, 15.0f);
        p.happening[(std::size_t) (2 * i)] = { side * (-1.05f * z - size + fast * t), y + 1.5f * std::sin(0.21f * t), z, size };
        p.happening[(std::size_t) (2 * i + 1)] = { side, (whale ? 0.9f : 1.6f) * t, whale ? 0.0f : 1.0f, 1.0f };
    }
    std::array<std::array<float, 4>, 16> strikes {};
    Scenery held; // (the first two places are taken)
    last(held, out, 0.32f, 3.2f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float z = r.between(12.0f, 34.0f);
        a = { (s.x - 26.0f) / 26.0f * 0.85f * z, r.between(4.0f, 6.0f + 0.35f * z), z, std::min(s.hard, 1.6f) * fades };
        b = { s.colour.x, s.colour.y, s.colour.z, s.age };
    });
    strikes = held.happening;
    for (std::size_t i = 0; i < 12; ++i)
        p.happening[4 + i] = strikes[i];

    for (int shoal = 0; shoal < 5; ++shoal) {
        const double span = 29.0 + 6.0 * shoal, id = std::floor(clock / span + 0.21 * shoal);
        const float t = (float) (clock - (id - 0.21 * shoal) * span);
        Random r((std::uint32_t) (std::int64_t) id * 1201u + (std::uint32_t) shoal * 17u);
        const float side = r.uniform() < 0.5f ? -1.0f : 1.0f, z = r.between(9.0f, 34.0f), fast = r.between(1.6f, 2.9f), y = r.between(4.0f, 5.0f + 0.32f * z), size = r.between(0.22f, 0.50f), hue = r.uniform(), wave = r.between(0.4f, 1.0f);
        const Vec3 tint = mix(hsv(hue < 0.4f ? 30.0f + 40.0f * hue : 170.0f + 60.0f * hue, 0.75f, 0.9f), sea, 1.0f - std::exp(-z * 0.030f));
        const auto path = [&](float s) { return Vec3 { side * (-1.05f * z - 3.0f + fast * s), y + 1.4f * std::sin(wave * s * 0.55f) + 0.5f * std::sin(s * 0.9f), z + 3.0f * std::sin(0.3f * s) }; };
        for (int i = 0, n = 14 + (int) (26.0f * r.uniform() * std::min(amount, 1.5f)); i < n; ++i) {
            const float dx = 1.7f * r.normal(), dy = 0.8f * r.normal(), dz = 1.6f * r.normal(), phase = kTurn * r.uniform(), own = size * r.between(0.75f, 1.2f);
            const Vec3 a = path(t - 0.12f * dx * side), b = path(t - 0.12f * dx * side + 0.1f);
            to.put(false, a + Vec3 { dx, dy + 0.12f * std::sin(1.3f * t + phase), dz }, own, { 9.0f * t + phase, std::atan2(b.y - a.y, b.x - a.x) - (side < 0.0f ? 3.14159f : 0.0f), side }, SpriteKind::fish, tint, 0.42f / power, phase);
        }
    }
    for (int i = 0; i < 9; ++i) {
        const double span = 46.0 + 7.0 * i, id = std::floor(clock / span + 0.37 * i);
        const float u = part(clock / span + 0.37 * i), t = u * (float) span;
        Random r((std::uint32_t) (std::int64_t) id * 667u + (std::uint32_t) i * 23u);
        const float z = r.between(9.0f, 30.0f), x = r.between(-0.9f, 0.9f) * z * 0.85f, size = r.between(0.45f, 1.1f), phase = kTurn * r.uniform(), pace = r.between(1.2f, 2.0f), beat = pace * t + phase;
        to.put(false, { x + 1.2f * std::sin(0.13f * t + phase), 2.0f + (0.65f * z + 6.0f) * u + 0.10f * size * std::sin(beat - 0.8f), z }, size, { beat, 0, 0 }, SpriteKind::jelly,
               mix(hsv(190.0f + 150.0f * r.uniform(), 0.62f, 1.0f), sea, 0.35f), (0.34f + 0.7f * p.energy) * std::sin(3.1416f * u), phase);
    }
    for (int i = 0; i < 5; ++i) { // bubbles, in strings
        Random r(0x99u + (std::uint32_t) i * 53u);
        const float z = r.between(9.0f, 26.0f), x = r.between(-0.85f, 0.85f) * z * 0.85f, every = r.between(0.22f, 0.5f);
        for (int j = 0; j < 22; ++j) {
            const double id = std::floor(clock / every) - j;
            const float t = (float) (clock - id * every), sway = kTurn * part(0.618 * id + i);
            to.put(false, { x + 0.16f * std::sin(3.1f * t + sway), 0.6f + 2.3f * t, z }, 0.05f + 0.05f * part(0.37 * id) + 0.006f * t, {}, SpriteKind::bubble, { 0.55f, 0.85f, 0.95f }, 0.5f * std::exp(-z * 0.02f), 0.0f);
        }
    }
}

// --- Fire: the lake spouts where the strikes fall; the volcano never quite stops, and throws higher with what is played.

void fire(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.38f, 1.85f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float z = r.between(45.0f, 150.0f);
        a = { (s.x - 26.0f) / 26.0f * std::min(0.62f * z, 62.0f), z, 0.20f + 0.65f * std::min(s.hard, 1.6f) * fades, s.age };
        b = { s.colour.x, s.colour.y, s.colour.z, 0.0f };
    });
    const Vec3 mouth { 150.0f, 262.0f, 1000.0f };
    const auto thrown = [&](Random& r, float t, float hard) {
        const float vx = 13.0f * r.normal() * (0.6f + hard), vy = r.between(38.0f, 62.0f) * (0.75f + 0.65f * hard), life = r.between(3.0f, 7.0f), size = r.between(1.3f, 3.6f), late = r.between(0.0f, 0.5f);
        t -= late;
        if (t < 0.0f || t > life)
            return;
        const auto at = [&](float s) { return mouth + Vec3 { vx * s, vy * s - 7.5f * s * s, 0.0f }; };
        const float cools = t / life;
        to.streak(true, at(std::max(0.0f, t - 0.22f)), at(t), size, mix({ 1.0f, 0.70f, 0.28f }, { 1.0f, 0.18f, 0.03f }, cools), 4.2f * (1.0f - cools));
    };
    for (int i = 0; i < 9; ++i) {
        const double id = std::floor(clock / 0.8) - i;
        for (int j = 0, n = (int) (9.0f * std::min(amount, 1.5f)); j < n; ++j) {
            Random r((std::uint32_t) (std::int64_t) id * 977u + (std::uint32_t) j * 31u);
            thrown(r, (float) (clock - id * 0.8), 0.25f * r.uniform());
        }
    }
    setOff(out, 0.45, 0.8f, [&](const Struck& s) {
        Random r(s.seed ^ 0xf12eu);
        for (int j = 0, n = (int) (75.0f * std::min(amount, 1.5f) * std::min(s.hard, 1.5f)); j < n; ++j)
            thrown(r, s.age, 0.55f + 0.4f * std::min(s.hard, 1.6f));
        to.put(true, mouth + Vec3 { 0, 14, 0 }, 190.0f, {}, SpriteKind::glow, { 1.0f, 0.36f, 0.10f }, 0.9f * std::min(s.hard, 1.6f) * std::exp(-s.age / 0.7f), 0.0f);
    });
    for (int i = 0, n = (int) (80.0f * amount); i < n; ++i) { // embers over the lake
        Random r(0x131u + (std::uint32_t) i * 173u);
        const float z = 9.0f + 90.0f * sq(r.uniform()), life = r.between(4.0f, 9.0f), u = part(clock / life + r.uniform()), x = r.between(-1.0f, 1.0f) * z * 0.85f, phase = kTurn * r.uniform();
        const auto at = [&](float v) { return Vec3 { x + 1.4f * std::sin(6.0f * v + phase) + 3.0f * v, 0.5f + 0.62f * z * v, z }; };
        to.streak(false, at(u - 0.006f), at(u), 0.04f + 0.0012f * z, { 1.0f, 0.42f, 0.10f }, 2.2f * std::sin(3.1416f * u) * (0.55f + 0.45f * std::sin(17.0f * u + phase)));
    }
}

// --- Nature: fireflies between the trunks, butterflies, a stag that crosses far away.

void nature(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    constexpr double every = 63.0;
    const double id = std::floor(clock / every);
    const float t = (float) (clock - id * every);
    Random w((std::uint32_t) (std::int64_t) id * 389u + 5u);
    const float side = w.uniform() < 0.5f ? -1.0f : 1.0f, late = w.between(2.0f, 14.0f), z = w.between(24.0f, 36.0f), stops = w.between(9.0f, 15.0f), waits = w.between(3.0f, 7.0f);
    const float s = std::max(0.0f, t - late), walked = 1.35f * (s < stops ? s : s < stops + waits ? stops : s - waits); // it stops a moment, listens, goes on
    p.happening[0] = { side * (-0.75f * z + walked), 0.0f, z, ease(s / 1.5f) * ease((1.5f * z - walked) / 4.0f) };
    p.happening[1] = { side, 4.1f * walked, 0.0f, 0.0f };
    for (int i = 0, n = (int) (85.0f * amount); i < n; ++i) {
        Random r(0x511u + (std::uint32_t) i * 211u);
        const float far = 6.0f + 38.0f * r.uniform(), x = r.between(-1.0f, 1.0f) * far * 0.9f, y = r.between(0.4f, 6.0f), a = kTurn * r.uniform(), b = kTurn * r.uniform(), pace = r.between(0.10f, 0.26f), beat = r.between(0.7f, 1.6f);
        const float tt = (float) std::fmod(clock, 3600.0), glow = std::pow(0.5f + 0.5f * std::sin(beat * tt + a * 3.0f), 3.0f);
        to.put(false, { x + 1.8f * std::sin(pace * kTurn * 0.5f * tt + a) + 0.7f * std::sin(pace * 5.3f * tt + b), y + 0.8f * std::sin(pace * 4.1f * tt + b), far + 1.5f * std::sin(pace * 2.0f * tt + a) }, 0.13f, {}, SpriteKind::glow,
               r.uniform() < 0.7f ? Vec3 { 0.85f, 1.0f, 0.30f } : Vec3 { 0.35f, 0.95f, 0.80f }, (0.9f + 2.2f * p.energy) * glow * std::exp(-far * 0.022f), 0.0f);
    }
    for (int i = 0; i < 7; ++i) { // butterflies
        Random r(0x8811u + (std::uint32_t) i * 97u);
        const float tt = (float) std::fmod(clock, 3600.0) * r.between(0.10f, 0.17f) + 40.0f * r.uniform(), far = r.between(7.0f, 15.0f), phase = kTurn * r.uniform();
        const Vec3 at { far * 0.75f * std::sin(tt * 1.7f + phase) , 2.4f + 1.3f * std::sin(tt * 4.3f + phase) + 0.25f * std::sin(tt * 31.0f), far + 2.0f * std::cos(tt * 1.3f) };
        to.put(false, at, 0.20f, { std::sin(75.0f * tt), 0.5f * std::sin(tt * 3.0f), 0 }, SpriteKind::bird, mix(hsv(20.0f + 200.0f * r.uniform(), 0.7f, 1.0f), { 0.4f, 0.5f, 0.3f }, 0.2f), 0.55f / power, phase);
    }
}

// --- Cosmos: the hardest strikes are stars that burst; others fall across.

void cosmos(Frame& out, double clock, float power, float)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.42f, 4.8f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float hard = std::min(s.hard, 1.7f);
        a = { (s.x - 26.0f) / 26.0f * 0.80f + 0.06f * r.normal(), r.between(0.24f, 0.88f), 0.10f + 0.17f * hard * hard * r.between(0.7f, 1.3f), (0.30f + 0.50f * hard) * fades };
        b = { s.colour.x, s.colour.y, s.colour.z, s.age };
    });
    for (int lane = 0; lane < 3; ++lane) {
        const double every = 5.3 + 2.3 * lane, id = std::floor(clock / every);
        Random r((std::uint32_t) (std::int64_t) id * 613u + (std::uint32_t) lane * 37u);
        const float t = (float) (clock - id * every) - r.between(0.0f, 3.0f), z = 700.0f, x = r.between(-0.9f, 0.9f) * z * 0.8f, y = r.between(-0.05f, 0.65f) * z, a = kTurn * r.uniform(), fast = r.between(160.0f, 420.0f), life = r.between(0.7f, 1.6f);
        if (t < 0.0f || t > life + 0.3f)
            continue;
        const auto at = [&](float s) { return p.eye + Vec3 { x + std::cos(a) * fast * s, y + 0.5f * std::sin(a) * fast * s, z }; };
        for (int j = 0; j < 6; ++j) {
            const float s1 = std::min(t, life) - 0.07f * (float) j;
            if (s1 > 0.0f)
                to.streak(true, at(std::max(0.0f, s1 - 0.07f)), at(s1), 1.1f, { 0.7f, 0.85f, 1.0f }, 3.0f * std::exp(-0.5f * (float) j) * (t > life ? std::exp(-(t - life) / 0.08f) : 1.0f));
        }
    }
}

// --- Storm: lightning where the hard strikes fall, a ship that tries to get home.

void storm(Frame& out, double clock, float, float)
{
    Scenery& p = out.scenery;
    last(p, out, 0.40f, 2.2f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        a = { (s.x - 26.0f) / 26.0f * 0.82f + 0.05f * r.normal(), r.between(0.62f, 0.92f), r.uniform(), (0.25f + 0.60f * std::min(s.hard, 1.6f)) * fades };
        b = { s.colour.x, s.colour.y, s.colour.z, s.age };
    });
    for (const Struck& s : out.struck)
        if (s.hard > 0.40f)
            p.flash = p.flash + mix({ 0.65f, 0.72f, 1.0f }, s.colour, 0.35f) * (0.7f * std::min(s.hard, 1.6f) * (std::exp(-s.age * 5.0f) + 0.6f * std::exp(-sq((s.age - 0.17f) / 0.05f))));
    p.flash = { std::min(p.flash.x, 1.1f), std::min(p.flash.y, 1.1f), std::min(p.flash.z, 1.1f) };
    constexpr double every = 230.0;
    const float u = part(clock / every);
    const float side = std::fmod(std::floor(clock / every), 2.0) < 0.5 ? 1.0f : -1.0f;
    p.happening[14] = { side * (-125.0f + 250.0f * part(u + 0.55)), 0.0f, 150.0f, side };
    p.happening[15] = {};
}

// --- Ice: the strikes light the sky over them and crack the lake; stars fall.

void ice(Frame& out, double clock, float power, float)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.26f, 3.6f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float x = (s.x - 26.0f) / 26.0f, z = r.between(17.0f, 46.0f);
        a = { 0.82f * x, z, 0.15f + 0.65f * std::min(s.hard, 1.6f) * fades, s.age };
        b = { s.colour.x, s.colour.y, s.colour.z, 0.62f * x * z };
    });
    for (int lane = 0; lane < 2; ++lane) {
        const double every = 7.1 + 3.7 * lane, id = std::floor(clock / every);
        Random r((std::uint32_t) (std::int64_t) id * 727u + (std::uint32_t) lane * 41u);
        const float t = (float) (clock - id * every) - r.between(0.0f, 5.0f), z = 700.0f, x = r.between(-0.8f, 0.8f) * z * 0.8f, y = r.between(0.36f, 0.55f) * z, a = r.between(0.25f, 0.7f), side = r.uniform() < 0.5f ? -1.0f : 1.0f, life = r.between(0.5f, 1.1f);
        if (t < 0.0f || t > life + 0.3f)
            continue;
        const auto at = [&](float s) { return p.eye + Vec3 { x + side * std::cos(a) * 330.0f * s, y - std::sin(a) * 330.0f * s, z }; };
        for (int j = 0; j < 6; ++j) {
            const float s1 = std::min(t, life) - 0.06f * (float) j;
            if (s1 > 0.0f)
                to.streak(true, at(std::max(0.0f, s1 - 0.06f)), at(s1), 1.0f, { 0.75f, 0.95f, 1.0f }, 3.2f * std::exp(-0.5f * (float) j) * (t > life ? std::exp(-(t - life) / 0.08f) : 1.0f));
        }
    }
}

// --- Gold: each strike throws up a drop of it, that the metal holds as long as it can, then takes back.

void gold(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.28f, 3.0f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float hard = std::min(s.hard, 1.6f), z = r.between(17.0f, 46.0f), up = 5.5f + 6.0f * hard, falls = 8.5f;
        a = { (s.x - 26.0f) / 26.0f * std::min(0.62f * z, 16.0f), -1.8f + up * s.age - 0.5f * falls * s.age * s.age, z, (0.55f + 0.85f * hard) * std::min(1.0f, s.age / 0.12f) * fades };
        if (a[1] < -2.6f)
            a[1] = -2.6f; // (back in it: what is left are its rings)
        b = { s.colour.x, s.colour.y, s.colour.z, s.age };
    });
    for (const Struck& s : out.struck)
        p.flash = p.flash + s.colour * (0.35f * std::min(s.hard, 1.5f) * std::exp(-s.age * 3.0f));
    p.flash = { std::min(p.flash.x, 1.0f), std::min(p.flash.y, 1.0f), std::min(p.flash.z, 1.0f) };
    for (int i = 0, n = (int) (70.0f * amount); i < n; ++i) { // leaf of it, turning in the light
        Random r(0x601du + (std::uint32_t) i * 157u);
        const float far = 7.0f + 46.0f * r.uniform(), life = r.between(9.0f, 17.0f), u = part(clock / life + r.uniform()), x = r.between(-1.0f, 1.0f) * std::min(far * 0.8f, 18.0f), phase = kTurn * r.uniform(), tt = u * life;
        const float turns = std::pow(0.5f + 0.5f * std::sin(r.between(2.0f, 5.0f) * tt + phase), 6.0f);
        to.put(false, { x + 1.1f * std::sin(0.8f * tt + phase), (0.62f * far + 6.0f) * (1.0f - u), far }, 0.05f + 0.0016f * far, {}, SpriteKind::glow, { 1.0f, 0.74f, 0.34f }, (0.25f + 2.6f * turns) * std::sin(3.1416f * u) * (0.7f + p.energy), 0.0f);
    }
}

// --- Neon: the strikes run down the road; others drive there, over it and on it.

void neon(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.24f, 3.2f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random&, float fades) {
        a = { (s.x - 26.0f) / 26.0f * 11.0f, 0.0f, 0.12f + 0.62f * std::min(s.hard, 1.6f) * fades, s.age };
        b = { s.colour.x, s.colour.y, s.colour.z, 0.0f };
    });
    for (int i = 0, n = (int) (15.0f * std::min(amount, 1.6f)); i < n; ++i) {
        Random fixed(0x4e0u + (std::uint32_t) i * 71u);
        const double span = fixed.between(5.0f, 11.0f), id = std::floor(clock / span + 0.17 * i);
        const float u = part(clock / span + 0.17 * i);
        Random r((std::uint32_t) (std::int64_t) id * 541u + (std::uint32_t) i * 19u);
        const bool comes = r.uniform() < 0.5f, flies = r.uniform() < 0.68f;
        const float far = 420.0f, z = comes ? far * (1.0f - u) + 4.0f : 6.0f + far * u, side = comes ? -1.0f : 1.0f;
        const float x = side * (flies ? r.between(3.0f, 15.0f) : r.between(3.2f, 10.0f)), y = flies ? r.between(11.0f, 34.0f) : 0.7f, wide = 0.75f, shows = std::min(1.0f, u / 0.08f) * std::min(1.0f, (1.0f - u) / 0.08f);
        const Vec3 at { x + (flies ? 1.2f * std::sin(5.0f * u + (float) i) : 0.0f), y, z };
        const Vec3 light = comes ? Vec3 { 0.75f, 0.90f, 1.0f } : Vec3 { 1.0f, 0.08f, 0.16f }, under = hsv(170.0f + 170.0f * r.uniform(), 0.85f, 1.0f);
        for (const float e : { -wide, wide }) {
            to.put(false, at + Vec3 { e, 0, 0 }, 0.32f, {}, SpriteKind::glow, light, 2.4f * shows, 0.0f);
            to.streak(false, at + Vec3 { e, 0, comes ? 5.0f : -5.0f }, at + Vec3 { e, 0, 0 }, 0.10f, light, 0.9f * shows);
        }
        if (flies)
            to.streak(false, at + Vec3 { -1.1f, -0.45f, 0 }, at + Vec3 { 1.1f, -0.45f, 0 }, 0.16f, under, 1.2f * shows);
    }
}

// --- Blossom: rings on the lake, lanterns that drift on it, petals through the whole depth; a carp that leaps when it is
// played hard, cranes that go home.

void blossom(Frame& out, double clock, float power, float amount)
{
    Scenery& p = out.scenery;
    const Beyond to(p, power);
    last(p, out, 0.22f, 3.4f, [&](std::array<float, 4>& a, std::array<float, 4>& b, const Struck& s, Random& r, float fades) {
        const float z = r.between(13.0f, 40.0f);
        a = { (s.x - 26.0f) / 26.0f * (6.0f + 0.36f * z), z, 0.14f + 0.62f * std::min(s.hard, 1.6f) * fades, s.age };
        b = { s.colour.x, s.colour.y, s.colour.z, 0.0f };
    });
    const float t = (float) std::fmod(clock, 3600.0);
    for (int i = 0; i < 13; ++i) { // paper lanterns on the water, their light under them
        const double span = 95.0 + 9.0 * i, id = std::floor(clock / span + 0.077 * i);
        const float u = part(clock / span + 0.077 * i);
        Random r((std::uint32_t) (std::int64_t) id * 311u + (std::uint32_t) i * 29u);
        const float z = r.between(13.0f, 44.0f), wide = 9.0f + 0.37f * z, phase = kTurn * r.uniform(), x = -wide + 2.0f * wide * u, shows = std::min(1.0f, 8.0f * std::min(u, 1.0f - u)), beat = 0.9f + 0.12f * std::sin(7.0f * t + phase) * std::sin(3.1f * t);
        const Vec3 tint = mix({ 1.0f, 0.55f, 0.18f }, { 1.0f, 0.42f, 0.40f }, r.uniform()), at { x, 0.42f + 0.05f * std::sin(1.1f * t + phase), z + 1.5f * std::sin(0.11f * t + phase) };
        to.put(false, at, 0.46f, { 0.05f * std::sin(0.9f * t + phase), 0, 0 }, SpriteKind::lantern, tint, 0.75f * beat * shows, phase);
        to.put(false, at + Vec3 { 0, -0.95f, 0 }, 1.1f, {}, SpriteKind::glow, tint, 0.20f * beat * shows, 0.0f);
    }
    for (int i = 0, n = (int) (95.0f * amount); i < n; ++i) {
        Random fixed(0xb105u + (std::uint32_t) i * 199u);
        const float life = fixed.between(7.0f, 13.0f), at0 = fixed.uniform();
        const double id = std::floor(clock / life + at0);
        const float u = part(clock / life + at0), tt = u * life;
        Random r((std::uint32_t) (std::int64_t) id * 433u + (std::uint32_t) i * 83u);
        const float far = 5.0f + 34.0f * sq(r.uniform()), x = r.between(-1.2f, 0.9f) * far * 0.85f, phase = kTurn * r.uniform(), gust = 1.0f + 0.9f * std::sin(0.21f * t) + 1.5f * p.energy;
        const Vec3 at { x + 0.75f * tt * 0.6f + 0.6f * gust * std::sin(1.5f * tt + phase) * 0.5f, (0.60f * far + 3.0f) * (1.0f - u), far + 0.5f * std::sin(tt + phase) };
        to.put(false, at, 0.085f, { 1.9f * tt + phase, std::sin(2.6f * tt + 2.0f * phase), 0 }, SpriteKind::petal, mix({ 1.0f, 0.70f, 0.76f }, { 0.55f, 0.24f, 0.34f }, 1.0f - std::exp(-0.03f * far)), 0.75f / power * std::min(1.0f, 6.0f * std::min(u, 1.0f - u)), phase);
    }
    setOff(out, 0.62, 1.7f, [&](const Struck& s) { // a carp leaps
        Random r(s.seed ^ 0xca79u);
        const float z = r.between(16.0f, 30.0f), side = r.uniform() < 0.5f ? -1.0f : 1.0f, x = (s.x - 26.0f) / 26.0f * (5.0f + 0.30f * z), high = r.between(4.6f, 6.4f), tt = s.age - 0.15f;
        const auto at = [&](float v) { return Vec3 { x + side * 2.6f * v, high * v - 4.9f * v * v, z }; };
        if (tt > 0.0f && at(tt).y > -0.1f) {
            const Vec3 a = at(tt), b = at(tt + 0.05f);
            to.put(false, a, 0.85f, { 16.0f * tt, std::atan2(b.y - a.y, (b.x - a.x) * side) * side, side }, SpriteKind::fish, { 1.0f, 0.34f, 0.12f }, 0.9f / power, 0.3f);
            for (int j = 0; j < 7; ++j) {
                const float v = tt - 0.03f * (float) (j + 1);
                if (v > 0.0f)
                    to.put(false, at(v) + Vec3 { 0.12f * r.normal(), -4.9f * sq(0.03f * (float) j) + 0.1f * r.normal(), 0 }, 0.07f, {}, SpriteKind::drop, { 0.85f, 0.65f, 0.75f }, 0.8f, 0.0f);
            }
        }
    });
    constexpr double every = 47.0; // cranes, in a line
    const double id = std::floor(clock / every);
    const float s = (float) (clock - id * every);
    Random r((std::uint32_t) (std::int64_t) id * 89u + 3u);
    const float side = r.uniform() < 0.5f ? -1.0f : 1.0f, y = r.between(62.0f, 105.0f);
    for (int i = 0, n = 5 + (int) (5.0f * r.uniform()); i < n; ++i) {
        const float place = (float) ((i + 1) / 2) * (i % 2 == 0 ? 1.0f : -1.0f), phase = 0.7f * (float) i;
        to.put(true, { side * (-300.0f + 15.0f * s - 11.0f * std::abs(place)), y + 6.0f * place + 1.5f * std::sin(0.5f * s + phase), 270.0f }, 6.5f, { std::sin(4.4f * s + phase), 0.1f * side, 0 }, SpriteKind::bird, { 0.62f, 0.42f, 0.50f }, 0.55f / power, phase);
    }
}

/// A place that somebody programmed is told of the last strikes, the newest first: where across the picture (-1 to 1), seconds
/// since, how hard, 1 (there is one); then its colour and a number drawn by lot (place_own.glsl).
void strikesThere(Frame& out, const Camera& c)
{
    const auto across = [&c](float x) {
        const Vec3 d = Vec3 { x, 0.5f, kNotePlane } - c.eye;
        return (d.x * c.right.x + d.y * c.right.y + d.z * c.right.z) / std::max(0.1f, (d.x * c.forward.x + d.y * c.forward.y + d.z * c.forward.z) * c.tanX);
    };
    std::vector<const Struck*> last;
    for (const Struck& s : out.struck)
        last.push_back(&s);
    std::sort(last.begin(), last.end(), [](const Struck* a, const Struck* b) { return a->age != b->age ? a->age < b->age : a->x < b->x; });
    for (std::size_t i = 0; i < std::min<std::size_t>(last.size(), out.scenery.happening.size() / 2); ++i) {
        const Struck& s = *last[i];
        out.scenery.happening[2 * i] = { across(s.x), s.age, s.hard, 1.0f };
        out.scenery.happening[2 * i + 1] = { s.colour.x, s.colour.y, s.colour.z, (float) (s.seed % 1009u) / 1009.0f };
    }
}

} // namespace

void behind(Frame& out, const Look& look, double clock, float power, float amount, const Camera& camera)
{
    Scenery& p = out.scenery;
    const int which = placeOf(look);
    const Mood mood = which < kMoods ? (Mood) which : Mood::glass; // (glass: one that somebody made)
    const float t = (float) std::fmod(clock, 3600.0);
    power = std::max(power, 1e-4f); // (what is seen there by daylight is divided by it, and stays as it is when the notes are dark)
    float played = 0.0f;
    for (const Struck& s : out.struck)
        played += std::min(s.hard, 1.5f) * (1.0f - std::exp(-s.age / 0.25f)) * std::exp(-s.age / 1.5f);
    p.energy = 1.0f - std::exp(-0.28f * played);

    // Where one stands, and how one moves: slowly, all the time, so that what is near passes before what is far.
    const auto stand = [&](Vec3 eye, float tall, float level, Vec3 sway) {
        p.eye = { eye.x + sway.x * (0.7f * std::sin(0.083f * t) + 0.3f * std::sin(0.19f * t + 1.0f)), eye.y + sway.y * (0.6f * std::sin(0.061f * t + 2.0f) + 0.4f * std::sin(0.137f * t)), eye.z + sway.z * std::sin(0.047f * t + 0.5f) };
        p.tall = tall;
        p.level = level;
    };
    switch (mood) {
    case Mood::festival: stand({ 0.0f, 6.5f, 0.0f }, 0.86f, 0.285f, { 5.0f, 1.2f, 3.0f }); p.turn = 0.035f * std::sin(0.071f * t); break;
    case Mood::comet: stand({ 0.0f, 250.0f, 0.0f }, 0.80f, 0.385f, { 40.0f, 12.0f, 0.0f }); p.turn = 0.030f * std::sin(0.053f * t); break;
    case Mood::tide: stand({ 0.0f, 3.2f, 0.0f }, 0.72f, 0.300f, { 5.0f, 0.7f, 2.0f }); p.turn = 0.040f * std::sin(0.049f * t); break;
    case Mood::summer: stand({ 0.0f, 58.0f, 0.0f }, 0.80f, 0.390f, { 14.0f, 4.0f, 0.0f }); p.turn = 0.035f * std::sin(0.045f * t); break;
    case Mood::magic: p.abyss = true; stand({ 0.0f, 0.0f, 0.0f }, 0.80f, 0.270f, { 14.0f, 4.0f, 6.0f }); p.turn = 0.045f * std::sin(0.052f * t); break;
    case Mood::aura: stand({ 0.0f, 13.0f, 0.0f }, 0.80f, 0.300f, { 9.0f, 1.6f, 0.0f }); p.turn = 0.045f * std::sin(0.057f * t); break;
    case Mood::concert: stand({ 0.0f, 3.9f, 0.0f }, 0.86f, 0.330f, { 3.2f, 0.7f, 1.2f }); p.turn = 0.055f * std::sin(0.049f * t); break;
    case Mood::water: stand({ 0.0f, 7.5f, 0.0f }, 0.80f, 0.330f, { 2.6f, 0.8f, 1.6f }); p.turn = 0.055f * std::sin(0.047f * t); break;
    case Mood::fire: stand({ 0.0f, 13.0f, 0.0f }, 0.80f, 0.290f, { 7.0f, 1.2f, 3.0f }); p.turn = 0.040f * std::sin(0.051f * t); break;
    case Mood::nature: stand({ 0.0f, 2.7f, 0.0f }, 0.80f, 0.300f, { 1.3f, 0.25f, 1.2f }); p.turn = 0.050f * std::sin(0.043f * t); break;
    case Mood::cosmos: p.abyss = true; stand({ 0.0f, 0.0f, 0.0f }, 0.85f, 0.330f, { 16.0f, 4.0f, 6.0f }); p.turn = 0.060f * std::sin(0.041f * t); break;
    case Mood::storm: stand({ 0.0f, 15.0f, 0.0f }, 0.80f, 0.330f, { 5.0f, 2.6f, 0.0f }); p.turn = 0.045f * std::sin(0.063f * t); break;
    case Mood::ice: stand({ 0.0f, 3.4f, 0.0f }, 0.80f, 0.270f, { 3.2f, 0.5f, 1.5f }); p.turn = 0.045f * std::sin(0.045f * t); break;
    case Mood::gold: stand({ 0.0f, 6.6f, 0.0f }, 0.84f, 0.340f, { 5.5f, 0.9f, 2.0f }); p.turn = 0.050f * std::sin(0.043f * t); break;
    case Mood::neon: stand({ 0.0f, 6.4f, 0.0f }, 0.80f, 0.290f, { 3.6f, 1.1f, 0.0f }); p.turn = 0.045f * std::sin(0.071f * t); break;
    case Mood::blossom: stand({ 0.0f, 3.1f, 0.0f }, 0.80f, 0.280f, { 2.4f, 0.4f, 1.2f }); p.turn = 0.040f * std::sin(0.047f * t); break;
    default: {
        const pf::StageMood& to = look.tuned.to;
        const float way = to.wander / 100.0f;
        stand({ 0.0f, to.eyeHigh, 0.0f }, to.seen / 100.0f, to.horizon / 100.0f, { 3.0f * way, 0.5f * way * std::min(1.0f, to.eyeHigh / 3.0f), 1.0f * way });
        p.turn = 0.045f * way * std::sin(0.049f * t);
        strikesThere(out, camera);
    }
    }
    const float shape = camera.tanX / camera.tanY;
    if (shape < 1.0f) // upright, a little more of it is seen
        p.tall *= 1.0f + 0.45f * (1.0f - shape);

    if (mood == Mood::festival) festival(out, clock, power, amount);
    else if (mood == Mood::comet) comet(out, clock, power, amount);
    else if (mood == Mood::tide) tide(out, clock, power, amount);
    else if (mood == Mood::summer) summer(out, clock, power, amount);
    else if (mood == Mood::magic) magic(out, clock, power, amount);
    else if (mood == Mood::aura) aura(out, clock, power, amount);
    else if (mood == Mood::concert) concert(out, clock, power, amount);
    else if (mood == Mood::water) water(out, clock, power, amount);
    else if (mood == Mood::fire) fire(out, clock, power, amount);
    else if (mood == Mood::nature) nature(out, clock, power, amount);
    else if (mood == Mood::cosmos) cosmos(out, clock, power, amount);
    else if (mood == Mood::storm) storm(out, clock, power, amount);
    else if (mood == Mood::ice) ice(out, clock, power, amount);
    else if (mood == Mood::gold) gold(out, clock, power, amount);
    else if (mood == Mood::neon) neon(out, clock, power, amount);
    else if (mood == Mood::blossom) blossom(out, clock, power, amount);
}

} // namespace pf::stage
