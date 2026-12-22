// SPDX-License-Identifier: AGPL-3.0-or-later

// What the drawn moods throw into the air (the others: moods.cpp): seeds and leaves in the summer wind, fireworks, stardust,
// beads of light over the tide, hearts and stars, the shards of a blow, paper over a concert.
#include "moods.hpp"
#include "painter.hpp"

namespace pf::stage {

namespace {

/// A colour of a feast: by a number, bright.
Vec3 feast(float u) { return hsv(360.0f * u, 0.82f, 1.0f); }
float beat(float t, float pace, float phase, float sharp) { return std::pow(0.5f + 0.5f * std::sin(pace * t + phase), sharp); }

} // namespace

float shedEvery(Mood mood) noexcept
{
    return mood == Mood::summer ? 0.22f : mood == Mood::festival ? 0.10f : mood == Mood::comet ? 0.055f : mood == Mood::tide ? 0.16f : mood == Mood::magic ? 0.11f : mood == Mood::aura ? 0.07f : 0.12f;
}

void shedDrawn(const Painter& paint, Mood mood, Random& r, Vec3 from, float t, const Strike& s, float light)
{
    const float phase = kTurn * r.uniform();
    if (mood == Mood::summer) { // seeds the wind takes along
        const float life = r.between(1.6f, 3.0f);
        const Air a { from, { r.between(0.6f, 1.8f), 0.3f, 0.4f * r.normal() }, 0.8f, r.between(0.1f, 0.6f), 0.35f, phase, r.between(0.8f, 1.6f) };
        paint.turning(a.at(t), r.between(0.12f, 0.20f), 0.3f * t, 0.12f * phase, 1.0f, SpriteKind::seed, { 0.95f, 0.95f, 0.90f }, t < life ? 0.55f * light * fade(t, life, 0.1f) : 0.0f);
    } else if (mood == Mood::festival) { // sparks of the flame
        const float life = r.between(0.7f, 1.8f);
        paint.moving({ from, { 0.4f * r.normal(), 0.4f, 0.3f * r.normal() }, 1.6f, r.between(0.3f, 1.0f), 0.30f, phase, r.between(1.5f, 3.5f) }, t, r.between(0.010f, 0.022f), SpriteKind::spark,
                     { 1.0f, 0.48f, 0.14f }, t < life ? 4.0f * light * (0.4f + beat(t, 13.0f, phase, 2.0f)) * fade(t, life) : 0.0f);
    } else if (mood == Mood::comet) { // the dust of the tails
        const float life = r.between(0.8f, 2.4f);
        const bool star = r.uniform() < 0.14f;
        const Vec3 c = r.uniform() < 0.5f ? Vec3 { 0.35f, 0.80f, 1.0f } : Vec3 { 1.0f, 0.45f, 0.65f };
        paint.moving({ from, { 0.5f * r.normal(), 0.9f, 0.3f * r.normal() }, 1.8f, 0.1f, 0.12f, phase, 1.4f }, t, star ? r.between(0.12f, 0.26f) : r.between(0.009f, 0.020f), star ? SpriteKind::star : SpriteKind::spark,
                     pale({ 0.5f * (c.x + s.colour.x), 0.5f * (c.y + s.colour.y), 0.5f * (c.z + s.colour.z) }, 0.10f), t < life ? (star ? 1.8f : 4.0f) * light * (0.25f + beat(t, r.between(6.0f, 13.0f), phase, 3.0f)) * fade(t, life) : 0.0f);
    } else if (mood == Mood::tide) { // beads that rise slowly
        const float life = r.between(1.6f, 3.0f);
        paint.moving({ from, { 0.2f * r.normal(), 0.0f, 0.3f * r.normal() }, 2.0f, r.between(0.3f, 0.9f), 0.22f, phase, r.between(0.7f, 1.5f) }, t, r.between(0.035f, 0.085f), SpriteKind::glow,
                     pale(s.colour, 0.22f), t < life ? 0.95f * light * fade(t, life, 0.25f) : 0.0f);
    } else if (mood == Mood::magic) {
        const float life = r.between(1.0f, 2.4f), what = r.uniform();
        const Air a { from, { 0.6f * r.normal(), 0.2f, 0.4f * r.normal() }, 2.0f, r.between(-0.5f, 0.3f), 0.25f, phase, r.between(0.8f, 1.8f) };
        if (what < 0.22f)
            paint.put(a.at(t), r.between(0.12f, 0.20f), { 0.35f * std::sin(1.5f * t + phase), 1.0f, 0 }, SpriteKind::heart, pale(s.colour, 0.18f), t < life ? 0.85f * light * fade(t, life, 0.08f) : 0.0f, phase);
        else
            paint.moving(a, t, what < 0.5f ? r.between(0.12f, 0.28f) : r.between(0.010f, 0.020f), what < 0.5f ? SpriteKind::star : SpriteKind::spark, what < 0.35f ? Vec3 { 1.0f, 0.75f, 0.30f } : pale(s.colour, 0.35f),
                         t < life ? (what < 0.5f ? 2.0f : 3.6f) * light * (0.2f + beat(t, r.between(5.0f, 11.0f), phase, 3.0f)) * fade(t, life) : 0.0f);
    } else if (mood == Mood::aura) { // embers it tears off, fast
        const float life = r.between(0.35f, 1.0f);
        paint.moving({ from, { 1.6f * r.normal(), r.between(3.0f, 8.0f), 0.4f * r.normal() }, 1.6f, 1.2f, 0.10f, phase, 6.0f }, t, r.between(0.014f, 0.032f), SpriteKind::spark, pale(s.colour, 0.25f),
                     t < life ? 5.0f * light * fade(t, life, 0.03f) : 0.0f);
    } else {
        const float life = r.between(0.6f, 1.4f);
        paint.moving({ from, { 0.4f * r.normal(), 0.0f, 0.3f * r.normal() }, 2.0f, r.between(-0.8f, 0.8f), 0.05f, phase, 2.0f }, t, r.between(0.020f, 0.045f), SpriteKind::glow, pale(s.colour, 0.10f),
                     t < life ? 1.3f * light * (t * 9.0f - std::floor(t * 9.0f) < 0.6f ? 1.0f : 0.3f) * fade(t, life) : 0.0f);
    }
}

void strikeDrawn(const Painter& paint, Mood mood, Random& r, Vec3 foot, const Strike& s, float hard, float light, float amount)
{
    const float age = s.age;
    const auto many = [&](float few, float more) { return (int) std::lround(amount * (few + more * s.strength)); };
    const auto ring = [&](float late, float life, float wide, float flat, float thick, Vec3 colour, float bright, float height) {
        const float t = age - late;
        if (t > 0.0f && t < life)
            paint.put({ s.x, height, foot.z }, 0.3f + wide * hard * (1.0f - std::exp(-3.6f * t)), { flat, thick, 0 }, SpriteKind::ring, colour, bright * light * std::pow(1.0f - t / life, 1.8f), 0.0f);
    };
    /// Something thrown that falls back: where it is at an instant.
    const auto thrown = [&](float side, float up, float depth, float weight, float at) {
        return Vec3 { s.x + 0.2f * side + side * 1.8f * hard * at, kStrikeLine + up * at - weight * at * at, foot.z + 0.8f * depth * at };
    };

    if (mood == Mood::summer) { // a gust: seeds, blades of grass, two strokes of wind
        for (int i = 0, n = many(5.0f, 14.0f); i < n; ++i) {
            const float life = r.between(1.6f, 3.1f), phase = kTurn * r.uniform(), size = r.between(0.13f, 0.24f);
            const Air a { foot, { 0.8f + 2.0f * hard * r.normal(), r.between(2.0f, 7.0f) * hard, r.normal() }, 1.9f, r.between(0.1f, 0.5f), 0.45f, phase, r.between(0.8f, 1.8f) };
            if (age < life)
                paint.turning(a.at(age), size, 0.3f * age, 0.12f * phase, 1.0f, SpriteKind::seed, { 0.95f, 0.95f, 0.88f }, 0.85f * light * fade(age, life, 0.03f));
        }
        for (int i = 0, n = many(4.0f, 14.0f); i < n; ++i) {
            const float life = r.between(0.9f, 1.8f), phase = kTurn * r.uniform(), pace = r.between(3.0f, 8.0f), size = r.between(0.08f, 0.15f), u = r.uniform();
            const Air a { foot, { 0.5f + 2.4f * hard * r.normal(), r.between(2.0f, 8.0f) * hard, r.normal() }, 2.4f, -1.2f, 0.35f, phase, 2.0f };
            if (age < life)
                paint.turning(a.at(age), size, age, phase, pace, SpriteKind::leaf, leafGreen(u), 1.1f * light * fade(age, life, 0.03f));
        }
        ring(0.0f, 0.7f, 2.6f, 0.30f, 0.030f, { 0.75f, 0.85f, 0.90f }, 0.55f, kStrikeLine + 0.2f);
    } else if (mood == Mood::festival) { // a small firework of its own: it leaves the key, opens over it, and rains
        const float up = 2.2f + 3.4f * s.strength * hard, late = 0.16f, t = age - late, open = 1.0f - std::exp(-4.2f * t), wide = (1.0f + 2.1f * s.strength) * hard;
        const Vec3 at { s.x, kStrikeLine + up, foot.z };
        if (t < 0.0f)
            paint.put({ s.x, kStrikeLine + up * age / late, foot.z }, 0.030f, { 0, 0.5f, 0 }, SpriteKind::spark, { 1.0f, 0.7f, 0.35f }, 6.0f * light, 0.0f);
        const Vec3 second = feast(r.uniform());
        const int n = many(22.0f, 46.0f);
        for (int i = 0; i < n; ++i) {
            const float a = kTurn * ((float) i + 0.35f * r.uniform()) / (float) std::max(1, n / 2), tier = i < n / 2 ? 1.0f : 0.55f, life = r.between(0.9f, 1.5f), phase = kTurn * r.uniform();
            const auto place = [&](float u) {
                const float o = 1.0f - std::exp(-4.2f * u);
                return Vec3 { at.x + wide * tier * o * std::cos(a), at.y + wide * tier * o * std::sin(a) - 0.9f * u * u, at.z + 0.2f * std::sin(3.0f * a) * o };
            };
            if (t > 0.0f && t < life) {
                const Vec3 p = place(t), q = place(std::max(0.0f, t - 0.05f));
                const float glitter = t > 0.55f ? 0.25f + 1.1f * beat(t, 60.0f, phase, 2.0f) : 1.0f;
                paint.put(p, r.between(0.018f, 0.032f), { p.x - q.x, p.y - q.y, 0 }, SpriteKind::spark, i < n / 2 ? pale(s.colour, 0.12f) : second, 6.5f * light * glitter * std::pow(1.0f - t / life, 1.1f), phase);
            }
        }
        if (t > 0.0f)
            paint.put(at, 0.8f + 1.6f * wide * open, {}, SpriteKind::glow, pale(s.colour, 0.10f), 0.55f * light * std::exp(-t / 0.13f), 0.0f);
    } else if (mood == Mood::comet) { // it bursts into stars, which slow down and hang there
        for (int i = 0, n = many(18.0f, 52.0f); i < n; ++i) {
            const float life = r.between(0.9f, 3.1f), phase = kTurn * r.uniform(), pace = r.between(4.0f, 12.0f), u = r.uniform();
            const bool star = u < 0.20f;
            const Air a { foot, { r.normal() * 3.2f * hard, r.between(0.5f, 9.0f) * hard, r.normal() }, 3.2f, r.between(-0.12f, 0.12f), 0.12f, phase, 1.0f };
            const Vec3 c = u < 0.55f ? Vec3 { 0.45f, 0.85f, 1.0f } : Vec3 { 1.0f, 0.55f, 0.70f };
            if (age < life)
                paint.moving(a, age, star ? r.between(0.16f, 0.36f) : r.between(0.010f, 0.024f), star ? SpriteKind::star : SpriteKind::spark, { 0.5f * (c.x + s.colour.x), 0.5f * (c.y + s.colour.y), 0.5f * (c.z + s.colour.z) },
                             (star ? 2.4f : 5.5f) * light * (0.25f + beat(age, pace, phase, 2.0f)) * fade(age, life, 0.015f));
        }
        ring(0.0f, 0.8f, 3.4f, 0.90f, 0.016f, pale(s.colour, 0.20f), 0.8f, kStrikeLine + 0.4f);
    } else if (mood == Mood::tide) { // rings that go out on still water, beads that rise from them
        for (int i = 0; i < 3; ++i)
            ring(0.22f * (float) i, 1.8f, 3.4f, 0.16f, 0.030f, pale(s.colour, 0.22f), 1.0f, kStrikeLine + 0.02f);
        for (int i = 0, n = many(5.0f, 14.0f); i < n; ++i) {
            const float life = r.between(1.4f, 3.1f), phase = kTurn * r.uniform(), late = 0.4f * r.uniform(), size = r.between(0.04f, 0.13f);
            const Air a { { s.x + 1.1f * r.normal(), kStrikeLine, foot.z }, { 0.3f * r.normal(), r.between(0.5f, 2.2f) * hard, 0 }, 1.0f, r.between(0.3f, 0.8f), 0.25f, phase, r.between(0.7f, 1.5f) };
            if (age > late && age - late < life)
                paint.moving(a, age - late, size, SpriteKind::glow, pale(s.colour, 0.25f), 1.4f * light * fade(age - late, life, 0.1f));
        }
    } else if (mood == Mood::magic) { // a circle opens on the keys; hearts and stars come out of it
        const float life = 1.3f;
        if (age < life) {
            const float open = 1.0f - std::exp(-9.0f * age);
            paint.put({ s.x, kStrikeLine + 0.03f, foot.z + 0.3f }, (0.9f + 0.9f * hard) * open, { 0.30f, 1.4f * age + s.x, 0 }, SpriteKind::seal, pale(s.colour, 0.22f), 1.25f * light * std::pow(1.0f - age / life, 1.2f), 0.0f);
        }
        for (int i = 0, n = many(7.0f, 18.0f); i < n; ++i) {
            const float live = r.between(0.9f, 2.0f), phase = r.between(-0.5f, 0.5f), side = r.normal(), up = r.between(3.0f, 8.5f) * hard, depth = r.normal(), size = r.between(0.15f, 0.30f);
            const Vec3 c = i % 3 == 0 ? Vec3 { 1.0f, 0.72f, 0.28f } : pale(s.colour, 0.20f);
            if (age < live)
                paint.put(thrown(side, up, depth, 3.4f, age), size * std::min(1.0f, 9.0f * age), { phase + 0.4f * std::sin(3.0f * age + phase * 9.0f), 1.0f, 0 }, i % 3 == 0 ? SpriteKind::star : SpriteKind::heart, c,
                          (i % 3 == 0 ? 2.6f : 1.15f) * light * fade(age, live, 0.02f), phase);
        }
        for (int i = 0, n = many(14.0f, 40.0f); i < n; ++i) {
            const float live = r.between(0.6f, 2.2f), phase = kTurn * r.uniform(), pace = r.between(6.0f, 14.0f), hue = r.uniform();
            const Air a { foot, { r.normal() * 2.4f * hard, r.between(0.6f, 7.5f) * hard, r.normal() }, 2.7f, 0.0f, 0.3f, phase, 1.6f };
            if (age < live)
                paint.moving(a, age, r.between(0.011f, 0.022f), SpriteKind::spark, hue < 0.4f ? Vec3 { 1.0f, 0.80f, 0.45f } : pale(s.colour, 0.45f), 4.6f * light * (0.2f + beat(age, pace, phase, 3.0f)) * fade(age, live, 0.02f));
        }
    } else if (mood == Mood::aura) { // the blow, drawn: a star for a tenth of a second, its wave, lines, pieces of the ground
        const float drawing = std::floor(age * 12.0f);
        if (age < 0.26f)
            paint.put({ s.x, kStrikeLine + 0.45f, foot.z + 0.1f }, (1.3f + 1.5f * hard) * (age < 0.09f ? 0.75f : 1.0f), { 1.7f * drawing + s.x, 1.0f, 0 }, SpriteKind::impact, pale(s.colour, 0.10f), (1.6f - 4.0f * age) * light, drawing + (float) (s.seed % 97u));
        ring(0.03f, 0.55f, 5.2f, 0.55f, 0.022f, pale(s.colour, 0.30f), 1.5f, kStrikeLine + 0.25f);
        for (int i = 0, n = many(12.0f, 36.0f); i < n; ++i) { // straight lines, gone at once
            const float a = r.between(0.12f, 3.02f), fast = r.between(9.0f, 24.0f) * hard, life = r.between(0.14f, 0.42f);
            const float far = fast * (1.0f - std::exp(-6.0f * age)) / 6.0f, before = fast * (1.0f - std::exp(-6.0f * std::max(0.0f, age - 0.045f))) / 6.0f;
            if (age < life)
                paint.put({ s.x + far * std::cos(a), kStrikeLine + 0.3f + far * std::sin(a), foot.z }, r.between(0.018f, 0.034f), { (far - before) * std::cos(a), (far - before) * std::sin(a), 0 }, SpriteKind::spark,
                          pale(s.colour, 0.35f), 7.0f * light * (1.0f - age / life), 0.0f);
        }
        for (int i = 0, n = many(4.0f, 12.0f); i < n; ++i) {
            const float side = r.normal(), up = r.between(3.0f, 9.0f) * hard, depth = r.normal(), phase = kTurn * r.uniform(), pace = r.between(4.0f, 11.0f), size = r.between(0.10f, 0.22f);
            const Vec3 p = thrown(side, up, depth, 6.5f, age);
            if (p.y > 0.2f)
                paint.turning(p, size, age, phase, pace, SpriteKind::shard, pale(s.colour, 0.10f), 1.0f * light * std::max(0.0f, 1.0f - age / 1.6f));
        }
    } else { // concert: paper shot into the air, a flash
        for (int i = 0, n = many(8.0f, 30.0f); i < n; ++i) {
            const float life = r.between(1.6f, 3.1f), phase = kTurn * r.uniform(), pace = r.between(5.0f, 12.0f), size = r.between(0.06f, 0.12f), u = r.uniform();
            const Air a { foot, { r.normal() * 2.6f * hard, r.between(4.0f, 15.0f) * hard, r.normal() }, 2.2f, r.between(-1.6f, -0.8f), 0.45f, phase, r.between(1.2f, 2.8f) };
            if (age < life)
                paint.turning(a.at(age), size, age, phase, pace, SpriteKind::paper, u < 0.5f ? pale(s.colour, 0.05f) : feast(u * 2.0f), 0.85f * light * fade(age, life, 0.02f));
        }
        for (int i = 0; i < 2; ++i)
            ring(0.10f * (float) i, 0.5f, 3.4f, 0.85f, 0.016f, i == 0 ? pale(s.colour, 0.15f) : feast(0.13f + 0.01f * s.x), 1.3f, kStrikeLine + 0.35f);
        paint.put({ s.x, kStrikeLine + 0.6f, foot.z }, 2.6f * hard, {}, SpriteKind::star, pale(s.colour, 0.40f), 1.8f * light * std::exp(-age / 0.10f), 0.0f);
    }
}

void driftDrawn(const Painter& paint, Mood mood, double clock, float power, float amount, const Camera& camera)
{
    const float t = (float) std::fmod(clock, 3600.0), tall = camera.top + 2.0f;
    Random r(9091u);
    const int count = (int) (amount * (mood == Mood::summer ? 46.0f : mood == Mood::festival ? 70.0f : mood == Mood::comet ? 60.0f : mood == Mood::tide ? 46.0f : mood == Mood::magic ? 80.0f : mood == Mood::aura ? 70.0f : 110.0f));
    for (int i = 0; i < count; ++i) {
        const float x = r.between(-3.0f, 55.0f), z = r.between(-0.6f, 4.0f), phase = kTurn * r.uniform(), pace = r.between(0.4f, 1.3f), y = r.uniform(), u = r.uniform();
        const float sway = 0.7f * std::sin(pace * t + phase) + 0.3f * std::sin(2.3f * pace * t + 2.0f * phase);
        const auto climb = [&](float speed) { const float h = y + speed * t / tall; return (h - std::floor(h)) * tall; };
        const auto across = [&](float speed) { const float h = (x + 3.0f + speed * t) / 58.0f; return (h - std::floor(h)) * 58.0f - 3.0f; };
        if (mood == Mood::summer) // seeds that cross the sky
            paint.turning({ across(0.9f + 1.3f * u), 0.8f + (tall - 1.0f) * y + 0.8f * sway, z }, 0.10f + 0.14f * u, 0.3f * t, 0.1f * phase, 0.7f, SpriteKind::seed, { 0.9f, 0.9f, 0.85f }, 0.45f * power);
        else if (mood == Mood::festival) { // sparks over the fair
            const float h = climb(0.5f + 1.2f * u);
            paint.put({ x + sway, h, z }, 0.010f + 0.012f * u, { 0.01f * sway, 0.02f, 0 }, SpriteKind::spark, { 1.0f, 0.45f, 0.12f }, 1.7f * power * (0.2f + beat(t, 3.0f + 5.0f * u, phase, 2.0f)) * (1.0f - h / tall), phase);
        } else if (mood == Mood::comet) {
            if (i < 5) { // now and then a shooting star
                const float period = 5.0f + 4.0f * u, at = t / period + y, k = (at - std::floor(at)) * period;
                Random own((std::uint32_t) i * 613u + (std::uint32_t) (std::int64_t) std::floor(at));
                const float x0 = own.between(4.0f, 52.0f), y0 = own.between(0.55f, 1.0f) * tall;
                if (k < 0.7f)
                    paint.put({ x0 - 15.0f * k, y0 - 7.5f * k, -0.9f }, 0.022f, { -1.4f, -0.7f, 0 }, SpriteKind::spark, { 0.75f, 0.90f, 1.0f }, 5.0f * power * std::sin(3.1416f * k / 0.7f), 0.0f);
            } else
                paint.put({ x + 0.4f * sway, 0.6f + tall * y, z }, 0.06f + 0.10f * u, {}, SpriteKind::star, u < 0.5f ? Vec3 { 0.55f, 0.85f, 1.0f } : Vec3 { 1.0f, 0.65f, 0.80f }, 0.55f * power * beat(t, 0.8f + 1.8f * u, phase * 4.0f, 4.0f), phase);
        } else if (mood == Mood::tide) {
            const float h = climb(0.18f + 0.35f * u);
            paint.put({ x + sway, h, z }, 0.045f + 0.08f * u * u, {}, SpriteKind::glow, u < 0.5f ? Vec3 { 0.55f, 0.85f, 1.0f } : Vec3 { 1.0f, 0.75f, 0.60f }, 0.42f * power * (0.4f + 0.6f * beat(t, 0.9f, phase, 1.0f)) * std::min(1.0f, 0.5f * (tall - h)), phase);
        } else if (mood == Mood::magic) {
            const float h = climb(0.25f + 0.5f * u);
            const bool love = i % 6 == 0;
            paint.put({ x + 0.8f * sway, h, z }, love ? 0.10f + 0.08f * u : 0.07f + 0.14f * u, { 0.4f * std::sin(0.9f * t + phase), 1.0f, 0 }, love ? SpriteKind::heart : SpriteKind::star, u < 0.5f ? Vec3 { 1.0f, 0.62f, 0.85f } : Vec3 { 1.0f, 0.85f, 0.55f },
                      (love ? 0.35f : 0.75f * (0.08f + beat(t, 1.0f + 2.2f * u, phase * 4.0f, 4.0f))) * power * std::min(1.0f, 0.5f * (tall - h)), phase);
        } else if (mood == Mood::aura) { // dust and pebbles that rise
            const float h = climb(0.8f + 2.4f * u);
            if (i % 4 == 0)
                paint.turning({ x + 0.3f * sway, h, z }, 0.05f + 0.08f * u, t, phase, 0.8f + u, SpriteKind::shard, { 0.55f, 0.38f, 0.60f }, 0.30f * power * std::min(1.0f, 0.4f * (tall - h)));
            else
                paint.put({ x + 0.5f * sway, h, z }, 0.010f + 0.012f * u, { 0, 0.05f, 0 }, SpriteKind::spark, { 0.95f, 0.65f, 1.0f }, 1.1f * power * (1.0f - h / tall), phase);
        } else { // paper that comes down, and the haze's dust in the beams
            const float h = tall - climb(0.8f + 0.9f * u);
            if (i % 3 == 0)
                paint.turning({ x + 1.1f * sway, h, z }, 0.05f + 0.05f * u, t, phase, 2.0f + 4.0f * u, SpriteKind::paper, feast(y), 0.30f * power);
            else
                paint.put({ x + 0.5f * sway, 0.5f + tall * y, z }, 0.010f + 0.010f * u, {}, SpriteKind::spark, { 0.7f, 0.8f, 1.0f }, 1.1f * power * beat(t, 1.0f + 2.0f * u, phase, 5.0f), phase);
        }
    }
}

} // namespace pf::stage
