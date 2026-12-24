// SPDX-License-Identifier: AGPL-3.0-or-later

// What a strike sends through the air: how far it goes, how fast, how thick, in each mood; and what leaps up where two
// waves run into each other. How they bend, carry and strengthen each other on the way is the shaders' (air.frag.glsl), and
// so is what they look like (waves.frag.glsl).
#include "moods.hpp"
#include "painter.hpp"

#include <algorithm>
#include <cmath>

namespace pf::stage {

namespace {

/// A blast first jumps (`burst` keys, most of it in `rush` seconds), then goes on as a sound does (`pace` keys a second),
/// thicker and weaker the farther it is, for `life` seconds.
struct WaveLaw {
    float life, burst, rush, pace, thick, spread, force = 1.0f;
    float radius(float t, float hard) const { return 0.15f + burst * hard * (1.0f - std::exp(-t / rush)) + pace * std::sqrt(hard) * t; }
    float strength(float t, float hard) const
    {
        const float left = 1.0f - t / life;
        return t < 0.0f || left <= 0.0f ? 0.0f : force * hard * std::min(1.0f, t / 0.02f) * left * left / (1.0f + 0.05f * radius(t, hard));
    }
};

WaveLaw lawOf(Mood mood) noexcept
{
    switch (mood) {
        case Mood::water: return { 2.2f, 1.2f, 0.16f, 3.4f, 0.32f, 0.16f };
        case Mood::fire: return { 1.6f, 2.2f, 0.12f, 3.6f, 0.36f, 0.42f };
        case Mood::nature: return { 1.9f, 1.7f, 0.18f, 3.2f, 0.50f, 0.45f };
        case Mood::storm: return { 1.6f, 2.8f, 0.10f, 4.6f, 0.40f, 0.50f };
        case Mood::ice: return { 2.0f, 2.2f, 0.14f, 2.6f, 0.36f, 0.42f };
        case Mood::gold: return { 2.0f, 1.8f, 0.18f, 2.8f, 0.46f, 0.45f };
        case Mood::neon: return { 1.5f, 2.2f, 0.12f, 3.8f, 0.42f, 0.30f };
        case Mood::blossom: return { 2.1f, 1.6f, 0.20f, 3.2f, 0.55f, 0.50f };
        case Mood::summer: return { 1.9f, 1.8f, 0.16f, 4.2f, 0.50f, 0.40f };
        case Mood::festival: return { 1.7f, 1.8f, 0.14f, 2.6f, 0.45f, 0.45f };
        case Mood::comet: return { 1.8f, 2.2f, 0.14f, 3.6f, 0.48f, 0.36f };
        case Mood::tide: return { 2.8f, 1.0f, 0.20f, 3.4f, 0.46f, 0.16f };
        case Mood::magic: return { 1.7f, 2.0f, 0.10f, 1.9f, 0.42f, 0.22f };
        case Mood::aura: return { 1.3f, 3.0f, 0.09f, 5.5f, 0.36f, 0.42f };
        case Mood::concert: return { 1.6f, 1.6f, 0.10f, 5.0f, 0.30f, 0.14f };
        default: return { 1.9f, 2.3f, 0.13f, 3.6f, 0.34f, 0.42f };
    }
}

/// The same, as the mood is tuned.
WaveLaw lawOf(const Look& look) noexcept
{
    const pf::StageMood& to = look.tuned.to;
    WaveLaw law = lawOf(moodOf(look));
    law.life *= to.waveLife / 100.0f;
    law.burst *= to.waveSpeed / 100.0f;
    law.pace *= to.waveSpeed / 100.0f;
    law.thick *= to.waveWide / 100.0f;
    law.spread *= to.waveWide / 100.0f;
    law.force = to.waveForce / 100.0f;
    return law;
}

/// What leaps up where two waves meet: how it falls (keys a second a second), how wide, what it is made of.
struct Leap { float weight, wide, size, light; SpriteKind most, some; float share; };

Leap leapOf(Mood mood) noexcept
{
    switch (mood) {
        case Mood::water: return { 13.0f, 0.9f, 0.045f, 1.7f, SpriteKind::drop, SpriteKind::bubble, 0.25f };
        case Mood::fire: return { 1.0f, 1.0f, 0.024f, 8.0f, SpriteKind::spark, SpriteKind::spark, 0.0f };
        case Mood::nature: return { 3.5f, 1.4f, 0.018f, 5.0f, SpriteKind::spark, SpriteKind::leaf, 0.30f };
        case Mood::storm: return { 5.0f, 2.6f, 0.018f, 9.0f, SpriteKind::spark, SpriteKind::spark, 0.0f };
        case Mood::ice: return { 9.0f, 1.3f, 0.018f, 5.0f, SpriteKind::spark, SpriteKind::shard, 0.40f };
        case Mood::gold: return { 11.0f, 0.9f, 0.040f, 2.0f, SpriteKind::drop, SpriteKind::spark, 0.45f };
        case Mood::neon: return { 9.0f, 0.9f, 0.042f, 2.6f, SpriteKind::glow, SpriteKind::spark, 0.40f };
        case Mood::blossom: return { 2.5f, 1.5f, 0.150f, 0.8f, SpriteKind::petal, SpriteKind::spark, 0.45f };
        case Mood::summer: return { 2.5f, 1.6f, 0.120f, 1.0f, SpriteKind::leaf, SpriteKind::seed, 0.45f };
        case Mood::festival: return { 6.0f, 1.5f, 0.022f, 7.0f, SpriteKind::spark, SpriteKind::star, 0.12f };
        case Mood::comet: return { 2.0f, 1.0f, 0.016f, 6.0f, SpriteKind::spark, SpriteKind::star, 0.30f };
        case Mood::tide: return { 6.0f, 0.7f, 0.060f, 1.5f, SpriteKind::glow, SpriteKind::drop, 0.30f };
        case Mood::magic: return { 4.0f, 1.2f, 0.200f, 1.1f, SpriteKind::heart, SpriteKind::star, 0.45f };
        case Mood::aura: return { 7.0f, 2.0f, 0.026f, 8.0f, SpriteKind::spark, SpriteKind::shard, 0.25f };
        case Mood::concert: return { 5.0f, 1.8f, 0.085f, 0.9f, SpriteKind::paper, SpriteKind::spark, 0.40f };
        default: return { 1.5f, 0.9f, 0.020f, 7.0f, SpriteKind::spark, SpriteKind::star, 0.10f };
    }
}

} // namespace

void sendWave(Frame& out, const Look& look, const Strike& s, float hard)
{
    const Mood mood = moodOf(look);
    const WaveLaw law = lawOf(look);
    const bool burst = mood == Mood::festival && fliesAs(look) == mood; // (it leaves the firework, not the key)
    const float t = s.age - (burst ? kBurstLate : 0.0f), strength = law.strength(t, hard);
    if (mood == Mood::glass || strength <= 0.0f)
        return;
    const float y = kStrikeLine + (burst ? burstHeight(s, hard * (look.tuned.to.reach / 100.0f)) : 0.0f);
    out.waves.push_back({ s.x, y, law.radius(t, hard), strength, { s.colour.x, s.colour.y, s.colour.z }, (law.thick + law.spread * t) * (0.7f + 0.3f * std::sqrt(hard)), { -1.0f, -1.0f }, t, hard });
    out.sources.push_back({ s.x, y, t, hard, s.colour, s.seed });
}

void meetings(Frame& out, const Look& look, float power, float amount)
{
    const Mood mood = moodOf(look);
    amount *= look.tuned.to.waveMeet / 100.0f;
    constexpr float kLife = 1.0f, kWall = 0.45f; // how long, at most: a spark; the wall it leaves from
    const WaveLaw law = lawOf(look);
    const Leap leap = leapOf(mood);
    auto& all = out.sources;
    std::sort(all.begin(), all.end(), [](const WaveSource& a, const WaveSource& b) { return a.x < b.x; });
    const Painter paint { out, 1e6f };
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::size_t j = i + 1; j < all.size(); ++j) {
            const WaveSource &a = all[i], &b = all[j];
            const float apart = std::hypot(b.x - a.x, b.y - a.y);
            if (b.x - a.x > 18.0f)
                break;
            // How long ago their fronts touched: they went toward each other since the later of the two strikes.
            const auto left = [&](float ago) { return apart - law.radius(a.age - ago, a.hard) - law.radius(b.age - ago, b.hard); };
            float now = 0.0f, then = std::min(a.age, b.age);
            if (apart < 1.6f || left(now) > 0.0f || left(then) < 0.0f)
                continue;
            for (int k = 0; k < 14; ++k)
                (left(0.5f * (now + then)) > 0.0f ? then : now) = 0.5f * (now + then);
            const float t = now, force = std::sqrt(law.strength(a.age - t, a.hard) * law.strength(b.age - t, b.hard));
            if (t >= kLife + kWall || force < 0.10f)
                continue;
            // (not through a third one's, which they met before)
            const auto between = [&](const WaveSource& c) { return c.x > a.x + 0.4f && c.x < b.x - 0.4f && law.strength(c.age - t, c.hard) > 0.25f * force; };
            if (std::any_of(all.begin() + (std::ptrdiff_t) i + 1, all.begin() + (std::ptrdiff_t) j, between))
                continue;
            // The flash, then what the two of them, having nowhere else to go, throw up between them, all along the wall that
            // stands there while they press against each other: a spark leaves from the place where their edges cross at its own instant.
            const auto crossing = [&](float later) {
                const float ra = law.radius(a.age - t + later, a.hard), rb = law.radius(b.age - t + later, b.hard), along = (apart * apart + ra * ra - rb * rb) / (2.0f * apart), up = std::sqrt(std::max(0.0f, ra * ra - along * along));
                return Vec3 { a.x + (b.x - a.x) * along / apart, a.y + (b.y - a.y) * along / apart + 0.15f + up, kNotePlane + 0.35f };
            };
            const Vec3 both { 0.5f * (a.colour.x + b.colour.x), 0.5f * (a.colour.y + b.colour.y), 0.5f * (a.colour.z + b.colour.z) };
            const float light = power * std::min(1.2f, 0.35f + force);
            paint.put(crossing(0.0f), 0.9f + 2.2f * force, {}, mood == Mood::storm || mood == Mood::water ? SpriteKind::glow : SpriteKind::star, pale(both, 0.45f), 2.0f * light * force * std::exp(-t / 0.07f), 0.0f);
            Random r(a.seed ^ (b.seed * 2246822519u));
            if (mood == Mood::storm && t < 0.22f)
                paint.put({ crossing(0.0f).x, kStrikeLine, kNotePlane + 0.1f }, 1.8f, { 0, 3.0f + 5.0f * force, 0 }, SpriteKind::bolt, pale(both, 0.35f), 0.8f * light * std::exp(-t / 0.05f), r.uniform());
            const int count = (int) std::lround(amount * (8.0f + 46.0f * force) * (leap.size > 0.07f ? 0.45f : 1.0f));
            for (int k = 0; k < count; ++k) {
                const float at = r.uniform(), born = kWall * at * at, side = r.normal(), up = r.between(0.8f, 6.5f) * (0.45f + 0.75f * force), depth = r.normal(), life = r.between(0.40f, kLife), size = leap.size * r.between(0.6f, 1.4f), phase = kTurn * r.uniform();
                const bool some = r.uniform() < leap.share;
                const float own = t - born;
                if (own < 0.0f || own >= life)
                    continue;
                const Vec3 from = crossing(born);
                const auto place = [&](float u) {
                    const float slowed = (1.0f - std::exp(-1.6f * u)) / 1.6f;
                    return Vec3 { from.x + side * leap.wide * (0.25f + force) * slowed, from.y + up * slowed - 0.5f * leap.weight * u * u, from.z + 0.6f * depth * slowed };
                };
                const Vec3 p = place(own), q = place(std::max(0.0f, own - 0.016f));
                const SpriteKind kind = some ? leap.some : leap.most;
                if (p.y < 0.2f)
                    continue;
                const float shown = light * std::pow(1.0f - own / life, 1.2f);
                const Vec3 c = kind == SpriteKind::leaf ? leafGreen(0.5f + 0.5f * side) : mood == Mood::gold ? Vec3 { 1.0f, 0.60f, 0.20f } : pale(r.uniform() < 0.5f ? both : k % 2 == 0 ? a.colour : b.colour, 0.30f);
                switch (kind) {
                    case SpriteKind::petal: case SpriteKind::leaf: case SpriteKind::seed: case SpriteKind::shard: case SpriteKind::paper:
                        paint.turning(p, some ? 0.13f : size, own, phase, 5.0f, kind, c, std::min(1.2f, leap.light) * shown);
                        break;
                    case SpriteKind::star: case SpriteKind::heart:
                        paint.put(p, some ? 0.24f : size, { 0.4f * std::sin(3.0f * own + phase), 1.0f, 0 }, kind, c, (kind == SpriteKind::star ? 2.4f : 1.2f) * shown, phase);
                        break;
                    default:
                        paint.put(p, some && leap.size > 0.03f && kind == SpriteKind::spark ? 0.018f : size, { p.x - q.x, p.y - q.y, p.z - q.z }, kind, c, (some && kind == SpriteKind::spark ? 6.0f : leap.light) * shown, phase);
                }
            }
        }
}

void settle(std::vector<Wave>& waves, const Look& look)
{
    if (waves.size() > (std::size_t) kMaxWaves) {
        std::nth_element(waves.begin(), waves.begin() + kMaxWaves, waves.end(), [](const Wave& a, const Wave& b) { return a.strength > b.strength; });
        const float least = waves[(std::size_t) kMaxWaves].strength;
        waves.resize((std::size_t) kMaxWaves);
        for (Wave& w : waves)
            w.strength -= least;
    }
    std::sort(waves.begin(), waves.end(), [](const Wave& a, const Wave& b) { return a.x < b.x; });
    // On each side the first that is hard enough to stop it, else the hardest. Whether two met does not change with time: they did
    // unless the later of them was struck where the other's front had already been, which then carries it on.
    const WaveLaw law = lawOf(look);
    const int count = (int) waves.size();
    for (int i = 0; i < count; ++i)
        for (int side = 0; side < 2; ++side) {
            Wave& w = waves[(std::size_t) i];
            float hardest = 0.0f;
            for (int step = side == 0 ? -1 : 1, j = i + step; j >= 0 && j < count && hardest < 0.7f * w.hard; j += step) {
                const Wave& o = waves[(std::size_t) j];
                const Wave &old = w.age > o.age ? w : o, &young = w.age > o.age ? o : w;
                if (o.hard > hardest && law.radius(old.age - young.age, old.hard) < std::hypot(o.x - w.x, o.y - w.y)) {
                    hardest = o.hard;
                    w.beside[side] = (float) j;
                }
            }
        }
}

} // namespace pf::stage
