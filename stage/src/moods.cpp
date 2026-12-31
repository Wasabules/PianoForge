// SPDX-License-Identifier: AGPL-3.0-or-later

#include "moods.hpp"

#include "painter.hpp"

#include <algorithm>
#include <cmath>

namespace pf::stage {

namespace {

/// One thing that comes off a note at a time: `t` seconds ago, from `from`.
void shed(const Painter& paint, Mood mood, Random& r, Vec3 from, float t, const Strike& s, float light)
{
    if (drawn(mood)) {
        shedDrawn(paint, mood, r, from, t, s, light);
        return;
    }
    const float phase = kTurn * r.uniform();
    if (mood == Mood::water) {
        const float life = r.between(1.0f, 2.4f), size = r.between(0.05f, 0.15f);
        paint.moving({ from, { 0.4f * r.normal(), 0, 0.3f * r.normal() }, 2.0f, r.between(0.7f, 1.8f), 0.10f, phase, r.between(3.0f, 6.0f) }, t, size, SpriteKind::bubble,
                     pale(s.colour, 0.25f), t < life ? 0.9f * light * fade(t, life, 0.2f) : 0.0f);
    } else if (mood == Mood::fire) {
        const float life = r.between(0.6f, 2.2f), blink = 0.65f + 0.35f * std::sin(r.between(9.0f, 25.0f) * t + phase);
        paint.moving({ from, { 0.7f * r.normal(), r.between(0.5f, 2.0f), 0.5f * r.normal() }, 1.5f, r.between(1.2f, 2.6f), 0.40f, phase, r.between(2.0f, 5.0f) }, t,
                     r.between(0.011f, 0.030f), SpriteKind::spark, pale(s.colour, 0.12f), t < life ? 5.0f * light * blink * fade(t, life, 0.02f) : 0.0f);
    } else if (mood == Mood::nature) {
        if (r.uniform() < 0.72f) { // pollen
            const float life = r.between(1.2f, 3.0f), blink = 0.6f + 0.4f * std::sin(r.between(2.0f, 6.0f) * t + phase);
            paint.moving({ from, { 0.5f * r.normal(), 0.2f, 0.4f * r.normal() }, 2.0f, r.between(-0.1f, 0.5f), 0.35f, phase, r.between(1.0f, 2.5f) }, t, r.between(0.012f, 0.028f),
                         SpriteKind::spark, { 0.9f, 0.75f, 0.25f }, t < life ? 2.6f * light * blink * fade(t, life) : 0.0f);
        } else {
            const float life = r.between(1.8f, 3.0f);
            const Air a { from, { 0.6f * r.normal(), 0.3f, 0.4f * r.uniform() }, 1.6f, r.between(-0.9f, -0.4f), 0.42f, phase, r.between(1.2f, 2.4f) };
            const bool leaf = r.uniform() < 0.4f;
            paint.turning(a.at(t), r.between(0.12f, 0.20f), t, phase, r.between(2.0f, 4.5f), leaf ? SpriteKind::leaf : SpriteKind::petal, leaf ? leafGreen(r.uniform()) : pale(s.colour, 0.08f),
                          t < life ? 0.75f * light * fade(t, life, 0.05f) : 0.0f);
        }
    } else if (mood == Mood::storm) { // shreds of cloud, and what the lightning tears off
        if (r.uniform() < 0.35f) {
            const float life = r.between(0.8f, 1.6f);
            paint.moving({ from, { 0.7f * r.normal(), 0.3f, 0.3f * r.normal() }, 1.5f, 0.3f, 0.2f, phase, 1.5f }, t, r.between(0.35f, 0.75f), SpriteKind::puff, pale({ 0.12f * s.colour.x, 0.12f * s.colour.y, 0.12f * s.colour.z }, 0.05f),
                         t < life ? 0.8f * light * fade(t, life, 0.2f) : 0.0f);
        } else {
            const float life = r.between(0.15f, 0.6f), blink = std::sin(r.between(50.0f, 90.0f) * t + phase) > 0.0f ? 1.0f : 0.25f;
            paint.moving({ from, { 3.5f * r.normal(), 2.5f * r.normal(), r.normal() }, 3.0f, -0.6f, 0.5f, phase, 14.0f }, t, r.between(0.010f, 0.020f), SpriteKind::spark, pale(s.colour, 0.35f),
                         t < life ? 6.0f * light * blink * fade(t, life, 0.02f) : 0.0f);
        }
    } else if (mood == Mood::ice) {
        const float life = r.between(1.2f, 2.8f), blink = std::pow(0.5f + 0.5f * std::sin(r.between(4.0f, 11.0f) * t + phase), 4.0f);
        const Air a { from, { 0.5f * r.normal(), 0.0f, 0.4f * r.normal() }, 2.0f, r.between(-0.8f, -0.25f), 0.22f, phase, r.between(0.8f, 1.8f) };
        if (r.uniform() < 0.25f)
            paint.turning(a.at(t), r.between(0.06f, 0.13f), t, phase, r.between(0.8f, 2.0f), SpriteKind::flake, pale(s.colour, 0.45f), t < life ? 0.9f * light * fade(t, life) : 0.0f);
        else
            paint.moving(a, t, r.between(0.008f, 0.018f), SpriteKind::spark, pale(s.colour, 0.5f), t < life ? 3.0f * light * (0.2f + blink) * fade(t, life) : 0.0f);
    } else if (mood == Mood::gold) { // drops that fall off it, and dust
        const Vec3 gold { 1.0f, 0.55f, 0.13f };
        if (r.uniform() < 0.30f) {
            const float life = r.between(0.7f, 1.2f);
            const auto at = [&](float u) { return Vec3 { from.x, from.y - 4.5f * u * u, from.z + 0.2f }; };
            const Vec3 p = at(t), q = at(std::max(0.0f, t - 0.016f));
            paint.put(p, r.between(0.035f, 0.075f), { p.x - q.x, p.y - q.y, p.z - q.z }, SpriteKind::drop, gold, t < life ? 1.5f * light * fade(t, life, 0.05f) : 0.0f, phase);
        } else {
            const float life = r.between(1.0f, 2.6f), blink = std::pow(0.5f + 0.5f * std::sin(r.between(5.0f, 13.0f) * t + phase), 5.0f);
            paint.moving({ from, { 0.4f * r.normal(), 0.1f, 0.4f * r.normal() }, 2.0f, r.between(-0.5f, 0.2f), 0.25f, phase, r.between(0.8f, 2.0f) }, t, r.between(0.009f, 0.020f), SpriteKind::spark, gold,
                         t < life ? 5.0f * light * (0.12f + blink) * fade(t, life) : 0.0f);
        }
    } else if (mood == Mood::neon) {
        const float life = r.between(0.7f, 1.8f);
        const Vec3 c = r.uniform() < 0.5f ? s.colour : Vec3 { s.colour.y * 0.7f + 0.10f, s.colour.z * 0.7f, s.colour.x * 0.7f + 0.15f };
        paint.moving({ from, { 0.3f * r.normal(), 0.0f, 0.3f * r.normal() }, 2.0f, r.between(0.4f, 1.6f), 0.06f, phase, r.between(1.0f, 3.0f) }, t, r.between(0.022f, 0.055f), SpriteKind::glow, pale(c, 0.05f),
                     t < life ? 1.5f * light * fade(t, life) : 0.0f);
    } else if (mood == Mood::blossom) {
        const float life = r.between(2.0f, 3.2f);
        const Air a { from, { 0.6f * r.normal(), 0.2f, 0.5f * r.uniform() }, 1.6f, r.between(-1.1f, -0.5f), 0.55f, phase, r.between(1.0f, 2.2f) };
        const float white = r.uniform();
        paint.turning(a.at(t), r.between(0.10f, 0.17f), t, phase, r.between(1.8f, 4.5f), SpriteKind::petal, { 0.85f, 0.36f + 0.25f * white, 0.48f + 0.22f * white }, t < life ? 0.62f * light * fade(t, life, 0.05f) : 0.0f);
    } else {
        const float life = r.between(0.8f, 2.6f), blink = std::pow(0.5f + 0.5f * std::sin(r.between(4.0f, 14.0f) * t + phase), 3.0f);
        const bool star = r.uniform() < 0.22f;
        paint.moving({ from, { 0.5f * r.normal(), 0.2f * r.normal(), 0.4f * r.normal() }, 2.0f, r.between(-0.1f, 0.3f), 0.25f, phase, r.between(0.8f, 2.0f) }, t,
                     star ? r.between(0.10f, 0.26f) : r.between(0.010f, 0.022f), star ? SpriteKind::star : SpriteKind::spark, pale(s.colour, 0.35f),
                     t < life ? (star ? 2.2f : 3.5f) * light * (0.25f + blink) * fade(t, life) : 0.0f);
    }
}

} // namespace

static void driftIn(Frame& out, const Look& look, double clock, float power, float amount, const Camera& camera);

namespace {

/// What each shape is made as (pf::kStageMoodShapes): how large it usually is, how bright, how many of them one strike throws up. One
/// thing in the place of another is as large, as bright and as many as it would be of itself: a hundred petals for a hundred
/// sparks would hide the piano.
struct Shape { SpriteKind kind; float size, light, crowd; };
constexpr Shape kShapes[] = {
    { SpriteKind::spark, 0.022f, 5.0f, 90 },  // (its own: never read)
    { SpriteKind::spark, 0.022f, 5.0f, 90 }, { SpriteKind::drop, 0.050f, 1.5f, 46 }, { SpriteKind::bubble, 0.110f, 0.65f, 30 }, { SpriteKind::petal, 0.160f, 0.75f, 26 },
    { SpriteKind::leaf, 0.170f, 0.85f, 24 }, { SpriteKind::star, 0.340f, 2.4f, 30 }, { SpriteKind::glow, 0.110f, 1.6f, 42 }, { SpriteKind::flake, 0.170f, 1.0f, 32 },
    { SpriteKind::shard, 0.210f, 1.0f, 24 }, { SpriteKind::heart, 0.200f, 1.0f, 18 }, { SpriteKind::seed, 0.180f, 0.75f, 20 }, { SpriteKind::paper, 0.140f, 0.95f, 34 },
    { SpriteKind::lantern, 0.330f, 1.0f, 6 }, { SpriteKind::bird, 0.420f, 0.9f, 7 }, { SpriteKind::fish, 0.360f, 0.9f, 7 }, { SpriteKind::jelly, 0.380f, 0.8f, 5 }
};
static_assert(std::size(kShapes) == std::size(pf::kStageMoodShapes));

const Shape* shapeOf(SpriteKind kind) noexcept
{
    for (std::size_t i = 1; i < std::size(kShapes); ++i)
        if (kShapes[i].kind == kind)
            return &kShapes[i];
    return nullptr;
}

/// What a mood throws up most of all, and what drifts in its air.
struct Usual { SpriteKind thrown, air; };
Usual usualOf(Mood mood) noexcept
{
    switch (mood) {
        case Mood::water: return { SpriteKind::drop, SpriteKind::bubble };
        case Mood::nature: return { SpriteKind::petal, SpriteKind::glow };
        case Mood::ice: return { SpriteKind::spark, SpriteKind::flake };
        case Mood::neon: return { SpriteKind::drop, SpriteKind::glow };
        case Mood::blossom: return { SpriteKind::petal, SpriteKind::petal };
        case Mood::summer: return { SpriteKind::seed, SpriteKind::seed };
        case Mood::cosmos: case Mood::comet: return { SpriteKind::spark, SpriteKind::star };
        case Mood::tide: return { SpriteKind::seed, SpriteKind::glow };
        case Mood::magic: return { SpriteKind::spark, SpriteKind::star };
        case Mood::concert: return { SpriteKind::paper, SpriteKind::paper };
        default: return { SpriteKind::spark, SpriteKind::spark };
    }
}

/// How many of one thing there are for one of another.
float crowd(int shape, SpriteKind instead) noexcept
{
    const Shape* was = shapeOf(instead);
    return shape <= 0 || was == nullptr ? 1.0f : std::clamp(kShapes[shape].crowd / was->crowd, 0.05f, 2.0f);
}

} // namespace

Dye dyeOf(const pf::StageMood& to, bool air, SpriteKind usual, float& many) noexcept
{
    int which = (int) std::lround(air ? to.airShape : to.shape);
    which = which < 0 || which >= (int) std::size(kShapes) ? 0 : which;
    many = crowd(which, usual);
    return { which, (air ? to.airSize : to.size) / 100.0f, std::clamp(to.tint / 100.0f, 0.0f, 1.0f), hsv(to.tintHue, 1.0f - 0.01f * std::clamp(to.tintPale, 0.0f, 100.0f), 1.0f) };
}

void Dye::on(Vec3 p, float& size_, Vec3& way, SpriteKind& kind, Vec3& c, float seed) const
{
    const Shape* was = shapeOf(kind);
    if (was == nullptr || size_ > 0.6f) // (a flash, a whole key wide)
        return;
    if (tint > 0.0f) {
        const float most = std::max({ c.x, c.y, c.z });
        c = { c.x + (colour.x * most - c.x) * tint, c.y + (colour.y * most - c.y) * tint, c.z + (colour.z * most - c.z) * tint };
    }
    if (shape > 0 && kShapes[shape].kind != kind) {
        const Shape& is = kShapes[shape];
        const bool went = kind == SpriteKind::spark || kind == SpriteKind::drop; // (then `way` says which way it goes, else how it is turned)
        size_ *= is.size / was->size;
        const float light = is.light / was->light;
        c = { c.x * light, c.y * light, c.z * light };
        // How it is turned, by where it is: what goes turns over on its way, what hangs in the air hardly does.
        const float a = 1.9f * p.x + 1.5f * p.y + 3.1f * seed, b = 2.3f * p.y - 1.1f * p.x + 5.7f * seed;
        switch (is.kind) {
            case SpriteKind::spark: case SpriteKind::drop: way = went ? way : Vec3 {}; break;
            case SpriteKind::heart: way = { 0.45f * std::sin(a), 1.0f, 0.0f }; break;
            case SpriteKind::seed: way = { 0.35f * std::sin(0.5f * a), 1.0f, 0.0f }; break;
            case SpriteKind::bird: way = { std::sin(2.5f * b), 0.25f * std::sin(a), 0.0f }; break;
            case SpriteKind::fish: way = { 2.0f * b, 0.4f * std::sin(a), std::sin(3.1f * seed) < 0.0f ? -1.0f : 1.0f }; break;
            case SpriteKind::lantern: way = { 0.12f * std::sin(a), 0.0f, 0.0f }; break;
            case SpriteKind::jelly: way = { 0.5f + 0.5f * std::sin(b), 0.0f, 0.0f }; break;
            case SpriteKind::star: case SpriteKind::bubble: case SpriteKind::glow: way = {}; break;
            default: way = { a, std::cos(b), 0.0f }; break;
        }
        kind = is.kind;
    }
    size_ *= size;
}

Mood fliesAs(const Look& look) noexcept
{
    const int as = (int) std::lround(look.tuned.to.flies);
    return as > 0 && as < kMoods && !sober((Mood) as) ? (Mood) as : moodOf(look);
}

float waver(Mood mood, double clock, std::uint32_t seed) noexcept
{
    const float t = (float) std::fmod(clock, 3600.0), p = (float) (seed % 1000u) * 0.0063f;
    if (mood == Mood::fire)
        return 1.0f + 0.13f * std::sin(11.3f * t + p) + 0.10f * std::sin(17.9f * t + 2.7f * p) + 0.08f * std::sin(29.0f * t + 5.1f * p);
    if (mood == Mood::water)
        return 1.0f + 0.10f * std::sin(3.1f * t + p) + 0.07f * std::sin(5.3f * t + 2.0f * p);
    if (mood == Mood::storm) { // the lightning in it: a start, then nothing
        const float beat = 3.1f * t + 5.0f * p, u = beat - std::floor(beat);
        return 0.78f + 0.55f * std::exp(-5.0f * u) * (0.6f + 0.4f * std::sin(55.0f * u));
    }
    if (mood == Mood::aura) { // drawn: another light at each drawing
        const float u = std::sin(std::floor(12.0f * t) * 12.9898f + p) * 43758.5f;
        return 0.86f + 0.28f * (u - std::floor(u));
    }
    if (mood == Mood::festival) // flames in paper
        return 1.0f + 0.05f * std::sin(9.1f * t + p) + 0.04f * std::sin(14.3f * t + 2.7f * p);
    if (mood == Mood::neon) // a tube that crackles now and then
        return std::sin(1.7f * t + 9.0f * p) > 0.985f && std::sin(90.0f * t) > 0.0f ? 0.55f : 1.0f + 0.04f * std::sin(6.0f * t + p);
    return mood == Mood::cosmos ? 1.0f + 0.10f * std::sin(2.2f * t + p) : 1.0f;
}

void throwUp(Frame& out, const Look& look, const Strike& struck, float power, float amount, const Camera& camera)
{
    const pf::StageMood& to = look.tuned.to;
    const Mood mood = fliesAs(look);
    float many = 1.0f;
    const Painter paint { out, camera.reach, dyeOf(to, false, usualOf(mood).thrown, many) };
    Strike s = struck; // (its age: of what flies, which may take its time)
    const float half = s.black ? 0.24f : 0.36f, light = power * (0.45f + 0.75f * s.strength);
    const float pace = 100.0f / std::max(to.life, 1.0f);
    const float thrown = amount * many * (to.thrown / 100.0f), left = amount * many * (to.trail / 100.0f);

    // What comes off it on its way: each leaves the note where it was then, and stays in the air as it goes on.
    if (s.bar && left > 0.0f && s.y0 < camera.reach) {
        const float each = (drawn(mood) ? shedEvery(mood) : mood == Mood::nature || mood == Mood::blossom ? 0.17f : mood == Mood::water || mood == Mood::storm || mood == Mood::neon ? 0.13f : mood == Mood::ice || mood == Mood::gold ? 0.10f : 0.075f) / std::max(0.05f, left);
        const float height = std::max(0.1f, s.length * s.speed);
        const float since = s.falling ? s.age + (camera.top + 1.0f) / std::max(0.5f, s.speed) : s.age - s.length; // since it came in (or, rising, left its key)
        const int last = (int) std::floor(since / each);
        for (int i = last; i >= 0 && ((float) (last - i)) * each * pace < 2.6f; --i) {
            Random r(s.seed * 31u + 7u + (std::uint32_t) i);
            const float t = since - (float) i * each, then = s.age - t;
            float foot = s.falling ? 0.35f - then * s.speed : 0.35f + (then - s.length) * s.speed;
            const float up = mood == Mood::fire || mood == Mood::water ? 1.0f - 0.35f * r.uniform() * r.uniform() : r.uniform();
            const float y = foot + up * height;
            if (foot + height < 0.45f || y < 0.40f || y > camera.reach)
                continue;
            shed(paint, mood, r, { s.x + half * (2.0f * r.uniform() - 1.0f), y, kNotePlane + 0.35f * r.normal() }, t * pace, s, 0.75f * light);
        }
    }
    if (s.age < 0.0f)
        return;

    // The strike.
    Random r(s.seed ^ 0x5bd1e995u);
    // A chord strikes as one: each of its notes the harder for the others, and a wave along the keys from the lowest.
    const float more = std::clamp(s.chord - s.strength, 0.0f, 3.0f), force_ = (0.4f + 0.8f * s.strength) * (1.0f + 0.16f * more), hard = force_ * (to.reach / 100.0f);
    amount = thrown * (1.0f + 0.22f * more);
    if (s.lowest && s.chord > 0.85f && s.age < 1.1f) {
        const float force = std::min(1.6f, s.chord - 0.55f);
        paint.put({ s.x + 2.0f, kStrikeLine + 0.6f, kNotePlane - 0.2f }, 7.0f * std::sqrt(force), {}, SpriteKind::glow, s.colour, 0.16f * power * force * std::exp(-s.age / 0.12f), 0.0f);
    }
    sendWave(out, look, s, force_);
    const float since = s.age, age = s.age * pace; // the strike's, and that of what it threw up
    s.age = age;
    const Vec3 foot { s.x, kStrikeLine, kNotePlane + 0.35f };
    if (age < 3.2f) {
        if (drawn(mood))
            strikeDrawn(paint, mood, r, foot, s, hard, light, amount);
        else if (mood == Mood::water) {
            const int drops = (int) std::lround(amount * (12.0f + 46.0f * s.strength));
            for (int i = 0; i < drops; ++i) { // a crown, falling back
                const float side = r.normal(), up = r.between(3.0f, 10.5f) * hard, depth = r.normal(), late = 0.05f * r.uniform(), size = r.between(0.022f, 0.075f), phase = r.uniform();
                const float t = age - late;
                if (t <= 0.0f)
                    continue;
                const auto place = [&](float at) { return Vec3 { s.x + 0.3f * side + side * 1.9f * hard * at, kStrikeLine + up * at - 0.5f * 15.0f * at * at, foot.z + 0.9f * depth * at }; };
                const Vec3 p = place(t), q = place(std::max(0.0f, t - 0.016f));
                if (p.y > 0.2f)
                    paint.put(p, size, { p.x - q.x, p.y - q.y, p.z - q.z }, SpriteKind::drop, pale(s.colour, 0.30f), 1.5f * light * std::min(1.0f, 6.0f * t), phase);
            }
        } else if (mood == Mood::fire) {
            const int embers = (int) std::lround(amount * (22.0f + 90.0f * s.strength));
            for (int i = 0; i < embers; ++i) {
                const float u = r.uniform(), life = 0.4f + 2.6f * u * u, phase = kTurn * r.uniform(), late = 0.12f * r.uniform();
                const Air a { foot, { r.normal() * 2.1f * hard, r.between(1.5f, 11.5f) * hard, 1.1f * r.normal() }, 2.2f, r.between(0.6f, 1.8f), 0.45f, phase, r.between(2.0f, 5.5f) };
                const float size = r.between(0.012f, 0.040f), pace = r.between(10.0f, 28.0f), t = age - late;
                if (t > 0.0f && t < life)
                    paint.moving(a, t, size, SpriteKind::spark, pale(s.colour, 0.30f * (1.0f - t / life)), (3.0f + 13.0f * u) * light * (0.7f + 0.3f * std::sin(pace * t + phase)) * std::pow(1.0f - t / life, 1.3f));
            }
            for (int i = 0; i < 5; ++i) { // smoke, lit from under
                const float t = age - 0.07f * (float) i, life = 1.6f, phase = kTurn * r.uniform();
                const Air a { foot, { 0.5f * r.normal(), 3.0f, 0 }, 1.6f, 0.9f, 0.25f, phase, 1.4f };
                if (t > 0.0f && t < life)
                    paint.put(a.at(t), 0.5f + 1.3f * t, {}, SpriteKind::puff, s.colour, 0.22f * light * fade(t, life, 0.1f), phase);
            }
        } else if (mood == Mood::nature) {
            const int petals = (int) std::lround(amount * (7.0f + 18.0f * s.strength));
            for (int i = 0; i < petals; ++i) {
                const float life = r.between(1.6f, 3.2f), phase = kTurn * r.uniform(), pace = r.between(2.5f, 6.0f), size = r.between(0.12f, 0.24f);
                const Air a { foot, { r.normal() * 2.3f * hard, r.between(2.0f, 8.0f) * hard, 0.8f + r.normal() }, 2.3f, r.between(-0.75f, -0.2f), 0.55f, phase, r.between(1.2f, 2.6f) };
                const bool leaf = r.uniform() < 0.25f;
                const Vec3 c = leaf ? leafGreen(r.uniform()) : pale(s.colour, 0.10f + 0.12f * r.uniform());
                if (age < life)
                    paint.turning(a.at(age), size, age, phase, pace, leaf ? SpriteKind::leaf : SpriteKind::petal, c, (0.55f + 1.2f * std::exp(-age / 0.5f)) * light * fade(age, life, 0.02f));
            }
            const int pollen = (int) std::lround(amount * (14.0f + 34.0f * s.strength));
            for (int i = 0; i < pollen; ++i) {
                const float life = r.between(0.8f, 3.0f), phase = kTurn * r.uniform(), size = r.between(0.010f, 0.026f), pace = r.between(3.0f, 9.0f);
                const Air a { foot, { r.normal() * 1.9f * hard, r.between(0.8f, 7.0f) * hard, r.normal() }, 2.6f, 0.25f, 0.5f, phase, r.between(1.0f, 2.6f) };
                if (age < life)
                    paint.moving(a, age, size, SpriteKind::spark, { 1.0f, 0.78f, 0.26f }, 5.0f * light * (0.6f + 0.4f * std::sin(pace * age + phase)) * fade(age, life, 0.02f));
            }
        } else if (mood == Mood::storm) {
            // The lightning strikes the key, twice or three times in the same path, and the rain leaps up.
            const int strokes = s.strength > 0.45f || (s.lowest && s.chord > 0.8f) ? 3 : 2;
            for (int i = 0; i < strokes; ++i) {
                const float t = age - 0.075f * (float) i, path = r.uniform();
                if (t > 0.0f && t < 0.35f)
                    paint.put({ s.x, kStrikeLine - 0.05f, kNotePlane + 0.1f }, 3.4f, { 0, std::min(camera.top + 2.0f, 9.0f + 16.0f * s.strength), 0 }, SpriteKind::bolt, pale(s.colour, 0.30f),
                              (i == 0 ? 1.0f : 0.55f) * light * hard * std::exp(-t / 0.055f), path);
            }
            const int sparks = (int) std::lround(amount * (14.0f + 46.0f * s.strength)), drops = (int) std::lround(amount * (8.0f + 18.0f * s.strength));
            for (int i = 0; i < sparks; ++i) { // arcs: they jump, and go out
                const float life = r.between(0.12f, 0.75f), phase = kTurn * r.uniform(), size = r.between(0.012f, 0.026f), pace = r.between(40.0f, 90.0f);
                const Air a { foot, { r.normal() * 5.5f * hard, r.between(0.5f, 9.0f) * hard, 1.5f * r.normal() }, 3.6f, -1.6f, 0.65f, phase, r.between(12.0f, 24.0f) };
                if (age < life)
                    paint.moving(a, age, size, SpriteKind::spark, pale(s.colour, 0.45f), 9.0f * light * (std::sin(pace * age + phase) > -0.3f ? 1.0f : 0.2f) * std::pow(1.0f - age / life, 1.3f));
            }
            for (int i = 0; i < drops; ++i) {
                const float side = r.normal(), up = r.between(2.0f, 6.0f) * hard, size = r.between(0.018f, 0.045f);
                const auto place = [&](float at) { return Vec3 { s.x + side * (0.3f + 2.2f * hard * at), kStrikeLine + up * at - 8.0f * at * at, foot.z }; };
                const Vec3 p = place(age), q = place(std::max(0.0f, age - 0.016f));
                if (p.y > 0.2f)
                    paint.put(p, size, { p.x - q.x, p.y - q.y, 0 }, SpriteKind::drop, pale(s.colour, 0.35f), 1.0f * light, 0.0f);
            }
        } else if (mood == Mood::ice) {
            const int shards = (int) std::lround(amount * (6.0f + 20.0f * s.strength)), snow = (int) std::lround(amount * (16.0f + 44.0f * s.strength));
            for (int i = 0; i < shards; ++i) { // it breaks
                const float side = r.normal(), up = r.between(2.0f, 9.0f) * hard, depth = r.normal(), phase = kTurn * r.uniform(), pace = r.between(4.0f, 13.0f), size = r.between(0.08f, 0.21f);
                const Vec3 p { s.x + 0.2f * side + side * 2.6f * hard * age, kStrikeLine + up * age - 6.5f * age * age, foot.z + 0.8f * depth * age };
                if (p.y > 0.15f)
                    paint.turning(p, size, age * 2.2f, phase, pace, SpriteKind::shard, pale(s.colour, 0.35f), 0.85f * light * std::min(1.0f, 12.0f * age));
            }
            for (int i = 0; i < snow; ++i) {
                const float life = r.between(0.6f, 2.6f), phase = kTurn * r.uniform(), size = r.between(0.010f, 0.024f), pace = r.between(5.0f, 15.0f);
                const Air a { foot, { r.normal() * 2.6f * hard, r.between(0.4f, 6.5f) * hard, r.normal() }, 2.8f, -0.35f, 0.35f, phase, r.between(1.0f, 2.4f) };
                if (age < life)
                    paint.moving(a, age, size, SpriteKind::spark, pale(s.colour, 0.55f), 3.6f * light * (0.4f + 0.6f * std::pow(0.5f + 0.5f * std::sin(pace * age + phase), 3.0f)) * fade(age, life, 0.02f));
            }
            for (int i = 0; i < 3; ++i) { // powder
                const float life = 1.5f, phase = kTurn * r.uniform();
                const Air a { foot, { 0.9f * r.normal(), 1.6f, 0 }, 1.8f, 0.25f, 0.2f, phase, 1.1f };
                if (age < life)
                    paint.put(a.at(age), 0.5f + 1.2f * age, {}, SpriteKind::puff, pale({ 0.5f * s.colour.x, 0.5f * s.colour.y, 0.5f * s.colour.z }, 0.20f), 0.26f * light * fade(age, life, 0.08f), phase);
            }
        } else if (mood == Mood::gold) {
            const Vec3 gold { 1.0f, 0.52f, 0.12f };
            const int drops = (int) std::lround(amount * (10.0f + 34.0f * s.strength)), dust = (int) std::lround(amount * (14.0f + 48.0f * s.strength));
            for (int i = 0; i < drops; ++i) { // heavy: they fall back soon
                const float side = r.normal(), up = r.between(2.0f, 9.5f) * hard, depth = r.normal(), size = r.between(0.022f, 0.085f);
                const auto place = [&](float at) { return Vec3 { s.x + 0.25f * side + side * 1.7f * hard * at, kStrikeLine + up * at - 9.5f * at * at, foot.z + 0.8f * depth * at }; };
                const Vec3 p = place(age), q = place(std::max(0.0f, age - 0.016f));
                if (p.y > 0.2f)
                    paint.put(p, size, { p.x - q.x, p.y - q.y, p.z - q.z }, SpriteKind::drop, { 0.75f * gold.x + 0.25f * s.colour.x, 0.75f * gold.y + 0.25f * s.colour.y, 0.75f * gold.z + 0.25f * s.colour.z }, 1.9f * light * std::min(1.0f, 8.0f * age), 0.0f);
            }
            for (int i = 0; i < dust; ++i) {
                const float life = r.between(0.7f, 3.0f), phase = kTurn * r.uniform(), size = r.between(0.009f, 0.022f), pace = r.between(6.0f, 16.0f);
                const Air a { foot, { r.normal() * 2.2f * hard, r.between(0.6f, 8.0f) * hard, r.normal() }, 2.5f, -0.15f, 0.40f, phase, r.between(0.8f, 2.2f) };
                const bool star = r.uniform() < 0.10f;
                if (age < life)
                    paint.moving(a, age, star ? 0.26f : size, star ? SpriteKind::star : SpriteKind::spark, gold, (star ? 1.8f : 7.0f) * light * (0.12f + std::pow(0.5f + 0.5f * std::sin(pace * age + phase), 4.0f)) * fade(age, life, 0.02f));
            }
        } else if (mood == Mood::neon) {
            const Vec3 other { s.colour.y * 0.7f + 0.10f, s.colour.z * 0.7f, s.colour.x * 0.7f + 0.15f };
            const int drops = (int) std::lround(amount * (10.0f + 34.0f * s.strength));
            for (int i = 0; i < drops; ++i) { // the liquid leaps out of the tube, in lines and beads of light
                const float side = r.normal(), up = r.between(2.0f, 10.0f) * hard, depth = r.normal(), size = r.between(0.020f, 0.055f), life = r.between(0.5f, 1.3f);
                const bool bead = r.uniform() < 0.4f;
                const auto place = [&](float at) { return Vec3 { s.x + 0.2f * side + side * 2.0f * hard * at, kStrikeLine + up * at - 6.5f * at * at, foot.z + 0.8f * depth * at }; };
                const Vec3 p = place(age), q = place(std::max(0.0f, age - 0.030f));
                if (p.y > 0.2f && age < life)
                    paint.put(p, bead ? 1.4f * size : 0.8f * size, { p.x - q.x, p.y - q.y, p.z - q.z }, bead ? SpriteKind::glow : SpriteKind::spark, pale(i % 3 == 0 ? other : s.colour, 0.10f), (bead ? 2.4f : 6.0f) * light * std::pow(1.0f - age / life, 0.8f), 0.0f);
            }
        } else if (mood == Mood::blossom) {
            const int petals = (int) std::lround(amount * (12.0f + 32.0f * s.strength)), pollen = (int) std::lround(amount * (10.0f + 24.0f * s.strength));
            for (int i = 0; i < petals; ++i) { // a gust takes them, turning
                const float life = r.between(1.6f, 3.2f), phase = kTurn * r.uniform(), pace = r.between(2.0f, 6.0f), size = r.between(0.10f, 0.19f), white = r.uniform();
                const Air a { foot, { r.normal() * 2.6f * hard, r.between(2.0f, 9.5f) * hard, 0.6f + r.normal() }, 2.2f, r.between(-0.9f, -0.3f), 0.60f, phase, r.between(1.0f, 2.4f) };
                Vec3 p = a.at(age);
                p.x += 0.8f * age * std::sin(1.3f * age + 0.4f * phase);
                if (age < life)
                    paint.turning(p, size, age, phase, pace, SpriteKind::petal, { 0.75f * 0.88f + 0.25f * s.colour.x, 0.75f * (0.34f + 0.30f * white) + 0.25f * s.colour.y, 0.75f * (0.46f + 0.26f * white) + 0.25f * s.colour.z },
                                  (0.55f + 1.1f * std::exp(-age / 0.45f)) * light * fade(age, life, 0.02f));
            }
            for (int i = 0; i < pollen; ++i) {
                const float life = r.between(0.6f, 2.0f), phase = kTurn * r.uniform(), size = r.between(0.009f, 0.020f), pace = r.between(4.0f, 10.0f);
                const Air a { foot, { r.normal() * 1.8f * hard, r.between(0.8f, 6.0f) * hard, r.normal() }, 2.6f, 0.2f, 0.4f, phase, r.between(1.0f, 2.4f) };
                if (age < life)
                    paint.moving(a, age, size, SpriteKind::spark, pale(s.colour, 0.45f), 4.0f * light * (0.6f + 0.4f * std::sin(pace * age + phase)) * fade(age, life, 0.02f));
            }
        } else {
            const int dust = (int) std::lround(amount * (22.0f + 80.0f * s.strength));
            for (int i = 0; i < dust; ++i) { // stardust, wound in a spiral as it opens
                const float u = r.uniform(), life = 0.7f + 2.3f * u, arm = i % 2 == 0 ? 0.0f : 3.1416f, far = r.between(0.4f, 3.4f) * hard, pace = r.between(5.0f, 15.0f), phase = kTurn * r.uniform();
                const float size = r.between(0.009f, 0.026f), rise = r.between(0.5f, 3.2f) * hard;
                const bool star = r.uniform() < 0.08f;
                const auto place = [&](float t) {
                    const float open = 1.0f - std::exp(-2.6f * t), a = arm + far * 1.3f + 0.35f * phase * 0.3f + 3.2f * open + 0.5f * t;
                    return Vec3 { s.x + far * open * std::cos(a), kStrikeLine + 0.4f + rise * open + 0.42f * far * open * std::sin(a) + 0.25f * t, foot.z + 0.5f * far * open * std::sin(a) };
                };
                if (age < life) {
                    const Vec3 p = place(age), q = place(std::max(0.0f, age - 0.016f));
                    paint.put(p, star ? 0.30f : size, { p.x - q.x, p.y - q.y, p.z - q.z }, star ? SpriteKind::star : SpriteKind::spark, pale(s.colour, 0.35f),
                              (star ? 2.0f : 5.5f) * light * (0.45f + 0.55f * std::sin(pace * age + phase)) * std::pow(1.0f - age / life, 1.2f), phase);
                }
            }
        }
    }

    // While it sounds: a stream from the key.
    const float each = (drawn(mood) ? 0.6f * shedEvery(mood) : mood == Mood::nature || mood == Mood::blossom ? 0.13f : mood == Mood::water || mood == Mood::neon ? 0.085f : mood == Mood::storm || mood == Mood::ice || mood == Mood::gold ? 0.06f : 0.035f) / std::max(0.05f, left * (1.0f + 0.22f * more)), sounding = std::min(since, s.length);
    for (int i = std::max(0, (int) ((since - 3.0f / pace) / each)); left > 0.0f && (float) i * each < sounding; ++i) {
        Random own(s.seed * 7919u + (std::uint32_t) i);
        shed(paint, mood, own, { s.x + half * 1.3f * (2.0f * own.uniform() - 1.0f), kStrikeLine + 0.1f, kNotePlane + 0.3f + 0.3f * own.normal() }, (since - (float) i * each) * pace, s, light);
    }
}

/// Over a real piano, the mood's air is the room's: what drifts before the panel of the 3D one is spread through all
/// that the camera sees, from half as far as the keys to beyond them, going down (or up) the picture whatever its angle.
static void fillRoom(Frame& out, std::size_t first, const Camera& camera)
{
    const float tall = camera.top + 2.0f;
    for (std::size_t i = first; i < out.sprites.size(); ++i) {
        Sprite& s = out.sprites[i];
        const auto kind = (SpriteKind) (int) s.kind;
        if (kind == SpriteKind::ring) // it lies on the keys: there it stays
            continue;
        const float away = camera.focus * (1.45f - 0.95f * std::clamp((s.position[2] + 0.6f) / 4.6f, 0.0f, 1.0f));
        const float wide = 1.12f * away * camera.tanX, high = 1.12f * away * camera.tanY, x = (2.0f * (s.position[0] + 3.0f) / 58.0f - 1.0f) * wide, y = (2.0f * s.position[1] / tall - 1.0f) * high;
        const auto spread = [&](float right, float up, float ahead, float* to) {
            to[0] = camera.right.x * right + camera.up.x * up + camera.forward.x * ahead;
            to[1] = camera.right.y * right + camera.up.y * up + camera.forward.y * ahead;
            to[2] = camera.right.z * right + camera.up.z * up + camera.forward.z * ahead;
        };
        spread(x, y, away, s.position);
        s.position[0] += camera.eye.x;
        s.position[1] += camera.eye.y;
        s.position[2] += camera.eye.z;
        if (kind == SpriteKind::spark || kind == SpriteKind::drop)
            spread(s.way[0] * 2.0f * wide / 58.0f, s.way[1] * 2.0f * high / tall, 0.0f, s.way);
        for (float& c : s.colour) // (a camera's picture is busier than a panel of lacquer: larger and brighter than there)
            c *= 1.7f;
        s.size *= -1.7f; // (in the room: it does not appear with the notes, and no key hides it)
    }
}

void drift(Frame& out, const Look& look, double clock, float power, float amount, const Camera& camera)
{
    if (!camera.placed) {
        driftIn(out, look, clock, power, amount, camera);
        return;
    }
    const std::size_t first = out.sprites.size();
    driftIn(out, look, clock, power, amount, camera);
    fillRoom(out, first, camera);
}

static void driftIn(Frame& out, const Look& look, double clock, float power, float amount, const Camera& camera)
{
    const pf::StageMood& to = look.tuned.to;
    const Mood mood = fliesAs(look);
    float many = 1.0f;
    const Painter paint { out, camera.reach, dyeOf(to, true, usualOf(mood).air, many) };
    amount *= many * (to.air / 100.0f);
    if (drawn(mood)) {
        driftDrawn(paint, mood, clock, power, amount, camera);
        return;
    }
    const float t = (float) std::fmod(clock, 3600.0), tall = camera.top + 2.0f;
    Random r(4242u);
    const int count = (int) (amount * (mood == Mood::water ? 70.0f : mood == Mood::fire ? 130.0f : mood == Mood::storm ? 420.0f : mood == Mood::ice ? 330.0f : mood == Mood::gold ? 120.0f : mood == Mood::neon ? 50.0f : mood == Mood::blossom ? 90.0f : 60.0f));
    for (int i = 0; i < count; ++i) {
        const float x = r.between(-3.0f, 55.0f), z = r.between(-0.6f, 4.0f), phase = kTurn * r.uniform(), pace = r.between(0.4f, 1.3f), y = r.uniform(), u = r.uniform();
        const float sway = 0.7f * std::sin(pace * t + phase) + 0.3f * std::sin(2.3f * pace * t + 2.0f * phase);
        const auto climb = [&](float speed) { const float h = y + speed * t / tall; return (h - std::floor(h)) * tall; };
        if (mood == Mood::water) {
            const float h = climb(0.5f + 1.8f * u);
            paint.put({ x + 0.4f * sway, h, z }, 0.03f + 0.10f * u * u, {}, SpriteKind::bubble, { 0.35f, 0.75f, 0.9f }, 0.30f * power * std::min(1.0f, 0.4f * (tall - h)), phase);
        } else if (mood == Mood::fire) {
            const float h = climb(0.9f + 2.2f * u), blink = 0.5f + 0.5f * std::sin((4.0f + 9.0f * u) * t + phase * 3.0f);
            const float dx = 0.016f * (0.7f * pace * std::cos(pace * t + phase)), dy = 0.016f * (0.9f + 2.2f * u);
            paint.put({ x + sway, h, z }, 0.010f + 0.016f * u, { dx, dy, 0 }, SpriteKind::spark, { 1.0f, 0.22f, 0.03f }, 2.4f * power * (0.25f + blink) * std::pow(1.0f - h / tall, 0.8f), phase);
        } else if (mood == Mood::nature) {
            if (i % 5 == 0) { // a leaf that comes down
                const float h = tall - climb(0.5f + 0.7f * u);
                paint.turning({ x + 1.6f * sway, h, z }, 0.17f + 0.12f * u, t, phase, 1.0f + 1.6f * u, SpriteKind::leaf, leafGreen(u), 0.16f * power);
            } else { // a firefly
                const float blink = std::pow(0.5f + 0.5f * std::sin((0.7f + 1.1f * u) * t + phase * 5.0f), 4.0f);
                paint.put({ x + 1.5f * sway, 0.6f + (tall - 2.0f) * y * y + 0.8f * std::sin(0.7f * pace * t + 3.0f * phase), z }, 0.035f + 0.02f * u, {}, SpriteKind::glow, { 0.62f, 0.95f, 0.18f }, 2.2f * power * blink, phase);
            }
        } else if (mood == Mood::storm) { // the rain, leaning
            const float speed = 24.0f + 14.0f * u, h = tall - climb(speed), lean = 0.16f;
            if (i % 6 == 0) { // where a drop lands on the keys: a small ring
                const float period = 0.9f + 0.8f * u, at = t / period + y, k = at - std::floor(at);
                Random own((std::uint32_t) i * 977u + (std::uint32_t) (std::int64_t) std::floor(at));
                paint.put({ own.between(0.0f, 52.0f), 0.03f, own.between(0.5f, 6.2f) }, 0.05f + 0.35f * k, { 0.45f, 0.08f, 0 }, SpriteKind::ring, { 0.45f, 0.55f, 0.75f }, 0.50f * power * (1.0f - k) * (1.0f - k), 0.0f);
            } else
                paint.put({ x + lean * (h - 5.0f), h, z }, 0.0065f + 0.005f * u, { -0.016f * speed * lean, -0.016f * speed, 0 }, SpriteKind::spark, { 0.40f, 0.52f, 0.75f }, 0.60f * power, phase);
        } else if (mood == Mood::ice) { // the snow: near flakes with their arms, far ones soft
            const float h = tall - climb(0.7f + 1.1f * u), near = std::clamp((z - 1.5f) / 2.5f, 0.0f, 1.0f);
            paint.turning({ x + 0.9f * sway + 0.25f * (tall - h) * 0.3f, h, z }, 0.030f + 0.035f * u + (i % 9 == 0 ? 0.13f * near : 0.0f), t, phase, 0.4f + 0.9f * u, SpriteKind::flake, { 0.62f, 0.78f, 1.0f }, (0.30f + 0.35f * u) * power);
        } else if (mood == Mood::gold) {
            const float h = tall - climb(0.12f + 0.35f * u), blink = std::pow(0.5f + 0.5f * std::sin((1.0f + 3.0f * u) * t + phase * 4.0f), 8.0f);
            paint.put({ x + 0.7f * sway, h, z }, i % 7 == 0 ? 0.16f : 0.012f + 0.010f * u, {}, i % 7 == 0 ? SpriteKind::star : SpriteKind::spark, { 1.0f, 0.58f, 0.16f }, (i % 7 == 0 ? 0.6f : 2.2f) * power * (0.06f + blink), phase);
        } else if (mood == Mood::neon) {
            const float h = climb(0.25f + 0.6f * u);
            paint.put({ x + 0.4f * sway, h, z }, 0.030f + 0.025f * u, {}, SpriteKind::glow, i % 2 == 0 ? Vec3 { 0.08f, 0.70f, 1.0f } : Vec3 { 1.0f, 0.10f, 0.70f }, 0.55f * power * std::min(1.0f, 0.5f * (tall - h)), phase);
        } else if (mood == Mood::blossom) { // petals carried by the evening's wind
            const float h = tall - climb(0.7f + 0.9f * u), white = y;
            paint.turning({ x + 1.4f * sway + 0.35f * (tall - h) * (0.5f + 0.5f * u), h, z }, 0.10f + 0.09f * u, t, phase, 0.9f + 1.9f * u, SpriteKind::petal, { 0.80f, 0.34f + 0.26f * white, 0.45f + 0.24f * white }, (0.28f + 0.25f * u) * power);
        } else {
            const float blink = std::pow(0.5f + 0.5f * std::sin((0.8f + 2.0f * u) * t + phase * 4.0f), 3.0f);
            paint.put({ x + 0.3f * sway, 0.5f + tall * y, z }, 0.06f + 0.13f * u, {}, SpriteKind::star, { 0.65f, 0.75f, 1.0f }, 0.55f * power * (0.1f + blink), phase);
        }
    }
}

} // namespace pf::stage
