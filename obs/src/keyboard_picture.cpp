// SPDX-License-Identifier: AGPL-3.0-or-later

// The flat keyboard's picture (keyboard_picture.hpp): the 88 keys as played, the pedals, and the notes above them. Keys with rounded
// fronts, gradients and rims, a front edge that sinks as the key goes down, black keys casting their shadow; notes as rounded bars with
// a bright rim and a halo, fading as they rise. Light is added over them: beams rising from the keys held, a burst and a flare at the
// strike, the keys lit from within; and sparkles thrown up by each strike in a short stream, as many and as high as it is strong (their
// height, spread and direction chosen), a few more rising while a key is held. Colours are chosen by hue: each hand's (estimated from
// the notes: overlay.hpp), the white and the black keys', one for all, or the rainbow along the keyboard; the black keys take a deeper
// shade of theirs.
//
// The velocity shows (against the keyboard's strongest): soft notes thinner, deeper and more transparent, strong ones wider with a
// white-hot core, a ripple of light from the key at the strike. Powerful chords (enough notes struck together, hard enough: overlay.hpp)
// are events: a wave of light along the keyboard, the room above the keys lit, fireworks, the chord's notes tied by a bar of light, the
// keyboard shaking if asked.
//
// The notes last as the sound does: a pedal holding a note after its key is up draws its tail, fainter, until the pedal lets it go; along
// its bar a note fades as a string dies away (slower in the bass). The melody (the right hand's top notes) is a line of light through the
// notes. The rail can be a lacquered band reflecting the notes and lights above it; curtains of light over the room follow how loud the
// playing is. The keys shown: all 88, a smaller keyboard's, a range of one's own, or following the playing.
//
// When the music is known (a file, the autopilot: the 3D piano's channel says it, stage_channel.hpp), its notes may come down to their
// keys instead, as in the videos people learn a piece from; what is played over it still rises. They may be plain blocks, over a dark
// sheet with a lane for each key.
#include "keyboard_picture.hpp"

#include <array>
#include <cmath>
#include <cstring>
#include <queue>
#include <utility>

namespace pfobs {

namespace {

constexpr double kFlashSeconds = 0.12;    // the strike's light, its decay
constexpr double kReleaseSeconds = 0.08;  // a key coming back up
constexpr double kRecentStrike = 0.25;    // a strike seen later than this (a catch-up): no sparkles
constexpr double kRippleSeconds = 0.45;   // a strike's ripple
constexpr double kWashSeconds = 0.55;     // a powerful chord's light over the room
constexpr double kWaveSeconds = 0.7;      // its wave along the keyboard
constexpr double kShakeSeconds = 0.25;    // its shake
constexpr double kChordSeconds = 0.03;    // a music's notes this close are one gesture
constexpr double kSameNote = 0.08;        // between a file's note and its event at the engine

// The keyboard's own colours, as OBS keeps colours (0xAABBGGRR).
constexpr std::uint32_t kBedTop = 0xFF161618, kBedBottom = 0xFF060607;
constexpr std::uint32_t kRailTop = 0xFF3C3C42, kRailBottom = 0xFF141417, kRailEdge = 0xFF74747C, kFelt = 0xFF22164C;
constexpr std::uint32_t kIvoryTop = 0xFFD2D2D6, kIvory = 0xFFFBFBFC, kLipTop = 0xFFCACACF, kLipBottom = 0xFF95959D;
constexpr std::uint32_t kEbonyTop = 0xFF2E2E34, kEbonyBottom = 0xFF09090B, kFaceBack = 0xFF1B1B1F, kFaceFront = 0xFF44444C;
constexpr std::uint32_t kBlack = 0xFF000000, kWhite = 0xFFFFFFFF, kPillTop = 0xFF1C1C21, kPillBottom = 0xFF0E0E11;
constexpr std::uint32_t kPillRim = 0xFF4A4A54;

/// A velocity's strength, 0 to 1, against the keyboard's strongest.
float strengthOf(int velocity, const KeyboardSettings& s)
{
    return std::clamp((float) velocity / (float) std::max(1, s.velocityTop), 0.0f, 1.0f);
}

/// The keys the settings show: a smaller keyboard's (76: E1 to G7, 61: C2 to C7, 49: C2 to C6, 37: C3 to C6), a range
/// of one's own, or all 88 (following the playing starts there).
KeyView rangeView(const KeyboardSettings& s)
{
    switch (s.range) {
    case 76:
        return viewOf(28, 103);
    case 61:
        return viewOf(36, 96);
    case 49:
        return viewOf(36, 84);
    case 37:
        return viewOf(48, 84);
    case 0:
        return viewOf(s.rangeFirst, s.rangeLast);
    default:
        return KeyView {};
    }
}

/// The white keys the keys' length is made for: the range's (keys of a piano's proportions); following the playing,
/// between its narrowest view and the whole keyboard.
float referenceWhites(const KeyboardSettings& s)
{
    if (s.range < 0)
        return 0.5f * ((float) kWhiteKeys + 7.0f * (float) s.followOctaves);
    return std::max(1.0f, rangeView(s).count);
}

/// The band of the keys (the rail and the keys, as long as a piano's for the width of the keys shown; shorter where there is no room).
int keyboardHeight(const KeyboardSettings& s)
{
    const int band = std::max(24, (int) std::lround(6.5 * s.width / referenceWhites(s)));
    return s.mostKeys > 0 ? std::min(band, std::max(24, s.mostKeys)) : band;
}

int pedalHeight(const KeyboardSettings& s)
{
    return s.pedals ? std::max(6, keyboardHeight(s) / 8) : 0;
}

/// Above the keys: the notes, or room for the lights, sparkles and fireworks (0.6 of a key's length).
int topHeight(const KeyboardSettings& s)
{
    const bool room = s.glow > 0 || s.sparkles > 0 || (s.chords && s.chordFireworks) || s.ambiance > 0;
    return std::max(s.trailHeight, room ? (int) std::lround(0.6 * keyboardHeight(s)) : 0);
}

/// The rail over the keys: thin, or a lacquered band reflecting what is above it.
float thinRail(const KeyboardSettings& s)
{
    return std::max(2.0f, std::round((float) keyboardHeight(s) * 0.05f));
}

float railHeight(const KeyboardSettings& s)
{
    return s.reflection > 0 ? std::round(0.17f * (float) keyboardHeight(s)) : thinRail(s);
}

/// Where things are, in the source's pixels: the area above the keys (0 to `top`), the rail, the keys (from
/// `keysTop` to `bottom`), the pedals under them; the keys shown (`view`) and their shapes.
struct Layout {
    float width = 0, top = 0, rail = 0, keysTop = 0, keysHeight = 0, blackHeight = 0, white = 0, bottom = 0;
    float pedalTop = 0, pedalHeight = 0, height = 0;
    KeyView view;
    bool lacquer = false; // the rail a lacquered band
    KeyShape shape(int key) const noexcept { return keyShape(key, width, view); }
    bool shows(const KeyShape& k) const noexcept { return k.x + k.width > 0.0f && k.x < width; }
};

Layout layoutOf(const KeyboardSettings& s, const KeyView& view)
{
    Layout l;
    const float band = (float) keyboardHeight(s), thin = thinRail(s);
    l.view = view;
    l.width = (float) s.width;
    l.top = (float) topHeight(s);
    l.lacquer = s.reflection > 0;
    l.rail = railHeight(s);
    l.keysTop = l.top + l.rail;
    l.keysHeight = band - thin;
    l.blackHeight = 0.64f * l.keysHeight;
    l.white = l.width / std::max(1.0f, view.count);
    l.bottom = l.keysTop + l.keysHeight;
    l.pedalTop = l.bottom;
    l.pedalHeight = (float) pedalHeight(s);
    l.height = l.bottom + l.pedalHeight;
    return l;
}

/// A hue's colours: `main` a key pressed and its note (deeper for a black key), `deep` its shade, `light` the light it
/// gives, `pale` rims and sparkles.
struct Tint {
    std::uint32_t main = kWhite, deep = kWhite, light = kWhite, pale = kWhite;
};

/// A note as drawn: its bar (x, from y0 to y1, w wide), its tail (the sound a pedal held after its key was up, from
/// y1 to tailEnd), how strong it was struck, how bright its sound still is at y0, y1 and tailEnd, its hue.
struct Bar {
    float x = 0.0f, y0 = 0.0f, y1 = 0.0f, w = 0.0f, strength = 0.0f, tailEnd = 0.0f;
    float bright0 = 1.0f, bright1 = 1.0f, brightTail = 1.0f;
    bool open = false, black = false, ringing = false; // ringing: a pedal still holds it (its tail reaches the keys)
    bool falls = false;                                // it comes down to its key (its strike at y1)
    int key = 0;
    Tint tint;
};

/// A note of the music that is known, in its seconds, and the hand it was given.
struct MusicNote {
    double start = 0.0, end = 0.0;
    int key = 0, velocity = 0, hand = kRightHand;
};

} // namespace

struct KeyboardPicture::Inside {
    KeyboardState state;
    Sparkles sparkles;
    std::vector<PlayedNote> strikes;
    std::array<float, 128> owed {}; // the sparks owed to each key held
    ChordDetector chordFinder;
    ChordHit chordFound;
    struct ShownChord {
        ChordHit hit;
        float power = 0.0f; // how strongly it shows, 0 to 1
    };
    std::deque<ShownChord> chords; // the powerful chords still shown
    ViewFollower follower; // the keys shown, following the playing
    KeyView view;
    float level = 0.0f; // how loud the playing is, 0 to 1 (the ambiance)
    std::vector<Bar> bars;
    double frame = 0.0, rate = 0.0;
    int sparksWidth = 0; // the width the sparks were thrown over

    // The music that is known.
    std::vector<pf::StageNote> score;
    std::vector<MusicNote> music; // the same, a hand to each
    double longest = 0.0;         // its longest note: how far back one still sounding may have begun
    pf::StageTransport transport;
    bool shared = true, adaptive = true; // its hands given, and by which rule
    int split = 60;

    double songAt(double at) const
    {
        return transport.playing != 0 && rate > 0.0 ? std::max(0.0, transport.song + (at - transport.feedFrame) / rate * transport.speed) : transport.song;
    }
    /// It plays, or was put on hold in the middle.
    bool underWay() const { return !score.empty() && (transport.playing != 0 || (transport.song > 0.0 && transport.song < score.back().start + longest)); }
    bool falls(const KeyboardSettings& s) const { return s.fall && underWay(); }
    /// The first note that may still be heard at `song`.
    std::vector<MusicNote>::const_iterator from(double song) const
    {
        return std::lower_bound(music.begin(), music.end(), song, [](const MusicNote& n, double t) { return n.start < t; });
    }
    const MusicNote* ofTheMusic(int key, double at) const;
    void share(const KeyboardSettings& s);
};

namespace {

using Inside = KeyboardPicture::Inside;

/// The keys shown now: the range asked, or the view following the playing.
KeyView viewNow(const Inside& k, const KeyboardSettings& s)
{
    return s.range < 0 ? k.view : rangeView(s);
}

/// A key's hue, by the mode (the rainbow: red in the bass to violet in the treble).
double hueOf(const KeyboardSettings& s, int key, int hand)
{
    switch (s.mode) {
    case ColorMode::single:
        return s.hue;
    case ColorMode::keys:
        return isBlack(key) ? s.hueBlack : s.hueWhite;
    case ColorMode::rainbow:
        return 280.0 * (key - kFirstKey) / (double) (kLastKey - kFirstKey);
    case ColorMode::hands:
    default:
        return hand == kLeftHand ? s.hueLeft : s.hueRight;
    }
}

Tint tintOf(double hue, const KeyboardSettings& s, bool black)
{
    const double sat = s.saturation / 100.0;
    return { hslColor(hue, sat, black ? 0.42 : 0.55), hslColor(hue, sat, black ? 0.26 : 0.36), hslColor(hue, sat, 0.62),
             hslColor(hue, sat * 0.85, 0.84) };
}

Tint tintOf(const KeyboardSettings& s, int key, int hand)
{
    return tintOf(hueOf(s, key, hand), s, isBlack(key));
}

/// The ambiance's colours, left and right: the hands', the white and the black keys', one, or the rainbow's ends.
std::pair<std::uint32_t, std::uint32_t> ambianceColors(const KeyboardSettings& s)
{
    switch (s.mode) {
    case ColorMode::single:
        return { tintOf(s.hue, s, false).light, tintOf(s.hue, s, false).light };
    case ColorMode::keys:
        return { tintOf(s.hueWhite, s, false).light, tintOf(s.hueBlack, s, false).light };
    case ColorMode::rainbow:
        return { tintOf(0.0, s, false).light, tintOf(280.0, s, false).light };
    case ColorMode::hands:
    default:
        return { tintOf(s.hueLeft, s, false).light, tintOf(s.hueRight, s, false).light };
    }
}

/// The pedals' colours: soft, sostenuto, sustain (left to right).
Tint pedalTint(const KeyboardSettings& s, int i)
{
    switch (s.mode) {
    case ColorMode::single:
        return tintOf(s.hue, s, false);
    case ColorMode::keys:
        return tintOf(s.hueWhite, s, false);
    case ColorMode::rainbow:
        return tintOf(40.0 + 100.0 * i, s, false);
    case ColorMode::hands:
    default:
        return tintOf(i == 0 ? s.hueLeft : s.hueRight, s, false);
    }
}

/// How lit a key is at `frame`: `level` (held: by its velocity; up: going out over the afterglow), `flash` (the
/// strike, by its velocity, decaying over kFlashSeconds) and `depth` (how far down it is: 1 held, back up over
/// kReleaseSeconds).
struct Lit {
    double level = 0.0, flash = 0.0, depth = 0.0;
};

Lit lightOf(const KeyLight& l, double frame, double rate, const KeyboardSettings& s)
{
    Lit lit;
    if (!l.struck || rate <= 0.0)
        return lit;
    const double st = strengthOf(l.lastVelocity, s), accent = s.accent / 100.0;
    const double strength = (0.55 + 0.45 * st) * (1.0 - accent) + (0.35 + 0.65 * st) * accent;
    if (l.velocity > 0) {
        lit.level = strength;
        lit.depth = 1.0;
    } else {
        const double up = (frame - (double) l.released) / rate;
        if (up >= 0.0) {
            lit.depth = std::max(0.0, 1.0 - up / kReleaseSeconds);
            const double t = s.afterglowMs > 0 ? up / (s.afterglowMs * 1e-3) : 1.0;
            if (t < 1.0)
                lit.level = strength * (1.0 - t) * (1.0 - t);
        }
    }
    const double since = (frame - (double) l.pressed) / rate;
    if (s.flash && since >= 0.0 && since < 1.0)
        lit.flash = st * std::exp(-since / kFlashSeconds);
    return lit;
}

/// How strongly a powerful chord shows (0 to 1): the intensity chosen, more for a chord well over the threshold and
/// for one of more notes than asked.
float chordPower(const ChordHit& hit, const KeyboardSettings& s)
{
    const float threshold = s.chordThreshold / 100.0f;
    const float over = std::clamp((hit.strength - threshold) / std::max(0.05f, 1.0f - threshold), 0.0f, 1.0f);
    const float more = std::clamp((float) ((int) hit.notes.size() - s.chordNotes) / 3.0f, 0.0f, 1.0f);
    return s.chordIntensity / 100.0f * (0.55f + 0.3f * over + 0.15f * more);
}

/// A chord's notes by hand: for each hand playing in it, the span of its keys (pixels) and the key at its middle.
struct HandPart {
    float x0 = 0.0f, x1 = 0.0f;
    int count = 0, key = 0, hand = kRightHand;
};

std::vector<HandPart> partsOf(const ChordHit& hit, const Layout& l)
{
    std::vector<HandPart> parts;
    for (int hand : { kLeftHand, kRightHand }) {
        HandPart part;
        part.hand = hand;
        int low = 128, high = -1;
        for (const auto& n : hit.notes) {
            if ((n.hand == kLeftHand) != (hand == kLeftHand) || n.key < kFirstKey || n.key > kLastKey)
                continue;
            const auto shape = l.shape(n.key);
            part.x0 = part.count == 0 ? shape.x : std::min(part.x0, shape.x);
            part.x1 = part.count == 0 ? shape.x + shape.width : std::max(part.x1, shape.x + shape.width);
            low = std::min(low, n.key);
            high = std::max(high, n.key);
            ++part.count;
        }
        if (part.count > 0) {
            part.key = (low + high) / 2;
            parts.push_back(part);
        }
    }
    return parts;
}

/// A powerful chord's fireworks: a rocket from each hand playing in it (one more from a chord of six notes or more),
/// rising to about half the room and bursting, in that hand's hue.
void launchFireworks(Inside& k, const KeyboardSettings& s, const Layout& l, const ChordHit& hit, float power)
{
    if (l.top < 30.0f || power <= 0.0f)
        return;
    auto parts = partsOf(hit, l);
    if (hit.notes.size() >= 6 && !parts.empty()) {
        HandPart middle = parts.front();
        middle.x0 = middle.x1 = 0.5f * (parts.front().x0 + parts.back().x1);
        middle.key = (parts.front().key + parts.back().key) / 2;
        parts.push_back(middle);
    }
    int i = 0;
    for (const auto& part : parts) {
        const Tint tint = tintOf(s, part.key, part.hand);
        k.sparkles.rocket(0.5f * (part.x0 + part.x1), l.top, l.top * (0.42f + 0.12f * power), 0.45f, 0.09f * (float) i,
                          l.white * 0.45f, tint.light, (int) std::lround(18.0f + 24.0f * power), l.top * (0.25f + 0.12f * power),
                          0.9f + 0.3f * power, 0.35f * l.top);
        ++i;
    }
}

/// A rounded box's look: its gradient (top to bottom, `curve` its shape), its rim, a light within it (from its top,
/// `lightFrom` 0, or its bottom, 1), its corners and edge (soft: a shadow).
struct BoxStyle {
    std::uint32_t top = kWhite, bottom = kWhite;
    float alpha = 1.0f, curve = 1.0f, fadeTo = 1.0f; // the bottom's alpha: fadeTo of the top's
    float taper = 1.0f;                              // the bottom's width: taper of the top's
    std::uint32_t rim = kBlack;
    float rimAlpha = 0.0f, rimWidth = 0.0f;
    std::uint32_t light = kWhite;
    float lightStrength = 0.0f, lightFrom = 1.0f;
    float radius = 0.0f, soft = 1.0f;
};

/// Draws the picture's shapes on a Canvas: each on a rectangle cut at the picture's edges, told all that its shader reads (OBS clears an
/// effect's values when a technique ends, and Direct3D refuses a draw whose shader has a parameter never set).
class Painter {
public:
    Painter(Canvas& c, float w, float h) : canvas(c), width(w), height(h), clipX1(w), clipY1(h) {}
    ~Painter() { canvas.finish(); }
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    void over() const { canvas.over(); }
    void add() const { canvas.add(); }
    /// The shapes drawn next fade upward from y = `whole` to nothing at y = `none`.
    void fade(float none, float whole)
    {
        fadeNone = none;
        fadeWhole = whole;
    }
    void noFade() { fade(-2.0f, -1.0f); }
    void time(float seconds) { now = seconds; }
    /// What is drawn next is cut to this rectangle (the picture's own pixels), until unclip().
    void clip(float x0, float y0, float x1, float y1)
    {
        clipX0 = x0;
        clipY0 = y0;
        clipX1 = x1;
        clipY1 = y1;
    }
    void unclip() { clip(0.0f, 0.0f, width, height); }
    /// Everything drawn moves by (x, y) pixels (the shake), still cut at the picture's edges.
    void offset(float x, float y)
    {
        dx = x;
        dy = y;
    }

    /// A rounded box from (x, y), `w` by `h`; `squareTop`: its top corners square (it goes on under what is above).
    void box(float x, float y, float w, float h, const BoxStyle& st, bool squareTop = false)
    {
        if (w <= 0.0f || h <= 0.0f || !canvas.use(Shape::box))
            return;
        const float r = std::min(st.radius, 0.5f * std::min(w, squareTop ? 2.0f * h : h)), extra = squareTop ? r : 0.0f;
        canvas.set(Param::boxCenter, x + 0.5f * w, y + 0.5f * (h - extra));
        canvas.set(Param::boxHalf, 0.5f * w, 0.5f * (h + extra));
        canvas.set(Param::boxRadius, r);
        canvas.set(Param::boxBorder, st.rimWidth);
        canvas.set(Param::boxSoft, st.soft);
        canvas.set(Param::boxTaper, st.taper);
        canvas.color(Param::fillTop, st.top, st.alpha);
        canvas.color(Param::fillBottom, st.bottom, st.alpha * st.fadeTo);
        canvas.set(Param::fillCurve, st.curve);
        canvas.color(Param::borderColor, st.rim, st.rimAlpha);
        canvas.color(Param::lightColor, st.light, 1.0f);
        canvas.set(Param::lightStrength, st.lightStrength);
        canvas.set(Param::lightFrom, st.lightFrom);
        const float m = std::max(1.0f, st.soft);
        draw(x - m, squareTop ? y : y - m, x + w + m, y + h + m);
    }

    /// A halo around a rounded box centred on (cx, cy): `strength` within it, falling off over `reach` pixels.
    void glow(float cx, float cy, float halfW, float halfH, float radius, float reach, std::uint32_t c, float strength)
    {
        if (strength <= 0.003f || !canvas.use(Shape::glow))
            return;
        canvas.set(Param::boxCenter, cx, cy);
        canvas.set(Param::boxHalf, halfW, halfH);
        canvas.set(Param::boxRadius, std::min(radius, std::min(halfW, halfH)));
        canvas.set(Param::lightReach, reach);
        canvas.color(Param::lightColor, c, 1.0f);
        canvas.set(Param::lightStrength, strength);
        const float m = 3.0f * reach;
        draw(cx - halfW - m, cy - halfH - m, cx + halfW + m, cy + halfH + m);
    }

    /// A beam rising `h` pixels from (cx, foot), `halfW` across each side.
    void beam(float cx, float foot, float halfW, float h, std::uint32_t c, float strength, float seed)
    {
        if (strength <= 0.003f || h <= 1.0f || !canvas.use(Shape::beam))
            return;
        canvas.set(Param::boxCenter, cx, foot - 0.5f * h);
        canvas.set(Param::boxHalf, halfW, 0.5f * h);
        canvas.color(Param::lightColor, c, 1.0f);
        canvas.set(Param::lightStrength, strength);
        canvas.set(Param::seed, seed);
        draw(cx - halfW, foot - h, cx + halfW, foot);
    }

    /// A ripple: a ring of light around the ellipse of radii (rx, ry) centred on (cx, cy), `thickness` pixels thick.
    void ring(float cx, float cy, float rx, float ry, float thickness, std::uint32_t c, float strength)
    {
        if (strength <= 0.003f || rx <= 0.5f || ry <= 0.5f || !canvas.use(Shape::ring))
            return;
        canvas.set(Param::boxCenter, cx, cy);
        canvas.set(Param::boxHalf, rx, ry);
        canvas.set(Param::lightReach, thickness);
        canvas.color(Param::lightColor, c, 1.0f);
        canvas.set(Param::lightStrength, strength);
        const float m = 3.0f * thickness;
        draw(cx - rx - m, cy - ry - m, cx + rx + m, cy + ry + m);
    }

    /// A line of light through `points` (x, y, brightness; kLinePoints at most): a thin core in a halo `reach` wide.
    void line(const std::vector<std::array<float, 3>>& points, std::uint32_t c, float strength, float reach)
    {
        const std::size_t n = std::min<std::size_t>(points.size(), kLinePoints);
        if (n < 2 || strength <= 0.003f || !canvas.use(Shape::line))
            return;
        float data[kLinePoints * 4] = {};
        float x0 = points[0][0], y0 = points[0][1], x1 = x0, y1 = y0;
        for (std::size_t i = 0; i < n; ++i) {
            data[4 * i] = points[i][0];
            data[4 * i + 1] = points[i][1];
            data[4 * i + 2] = points[i][2];
            x0 = std::min(x0, points[i][0]);
            x1 = std::max(x1, points[i][0]);
            y0 = std::min(y0, points[i][1]);
            y1 = std::max(y1, points[i][1]);
        }
        canvas.points(data);
        canvas.set(Param::lineCount, (float) n);
        canvas.color(Param::lightColor, c, 1.0f);
        canvas.set(Param::lightStrength, strength);
        canvas.set(Param::lightReach, reach);
        const float m = 4.0f * reach + 2.0f;
        draw(x0 - m, y0 - m, x1 + m, y1 + m);
    }

    /// Curtains of light over the rectangle (x0, y0)-(x1, y1), rising from its bottom, `left` to `right` across,
    /// `height` of it high (1: up to 0.9), swaying at `speed` (1: as made).
    void aurora(float x0, float y0, float x1, float y1, std::uint32_t left, std::uint32_t right, float strength, float high,
                float speed)
    {
        if (strength <= 0.003f || x1 <= x0 || y1 <= y0 || !canvas.use(Shape::aurora))
            return;
        canvas.set(Param::boxCenter, 0.5f * (x0 + x1), 0.5f * (y0 + y1));
        canvas.set(Param::boxHalf, 0.5f * (x1 - x0), 0.5f * (y1 - y0));
        canvas.color(Param::auroraLeft, left, 1.0f);
        canvas.color(Param::auroraRight, right, 1.0f);
        canvas.set(Param::lightStrength, strength);
        canvas.set(Param::auroraHeight, high);
        canvas.set(Param::auroraSpeed, speed);
        draw(x0, y0, x1, y1);
    }

    /// The sparkles, kSparksPerDraw to a draw: each a star reaching its size, cut at the picture's edges.
    void sparkles(const std::vector<Spark>& list)
    {
        std::array<SparkCorner, (std::size_t) kSparksPerDraw * 6> corners;
        std::size_t at = 0;
        const auto flush = [&] {
            if (at > 0 && canvas.use(Shape::sparkles)) {
                canvas.set(Param::time, now);
                canvas.sparks(corners.data(), (int) at);
            }
            at = 0;
        };
        for (const auto& sp : list) {
            const float b = sp.brightness(), r = sp.size, cx = sp.x + dx, cy = sp.y + dy;
            const float x0 = std::max(cx - r, 0.0f), x1 = std::min(cx + r, width);
            const float y0 = std::max(cy - r, 0.0f), y1 = std::min(cy + r, height);
            if (b <= 0.003f || r <= 0.5f || x1 <= x0 || y1 <= y0)
                continue;
            const float u0 = (x0 - cx) / r, u1 = (x1 - cx) / r, v0 = (y0 - cy) / r, v1 = (y1 - cy) / r;
            const float four[6][4] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x0, y1, u0, v1 },
                                       { x1, y0, u1, v0 }, { x1, y1, u1, v1 }, { x0, y1, u0, v1 } };
            for (const auto& c : four)
                corners[at++] = { c[0], c[1], c[2], c[3], sp.color, b, sp.phase };
            if (at == corners.size())
                flush();
        }
        flush();
    }

private:
    /// The rectangle (x0, y0)-(x1, y1), in the drawing's own pixels: moved by the offset, cut at the picture's edges.
    void draw(float x0, float y0, float x1, float y1)
    {
        x0 = std::max({ x0 + dx, clipX0 + dx, 0.0f });
        y0 = std::max({ y0 + dy, clipY0 + dy, 0.0f });
        x1 = std::min({ x1 + dx, clipX1 + dx, width });
        y1 = std::min({ y1 + dy, clipY1 + dy, height });
        if (x1 - x0 < 0.01f || y1 - y0 < 0.01f)
            return;
        canvas.set(Param::quadOrigin, x0 - dx, y0 - dy);
        canvas.set(Param::quadSize, x1 - x0, y1 - y0);
        canvas.set(Param::fadeBand, fadeNone, fadeWhole);
        canvas.set(Param::time, now);
        canvas.quad(x0, y0, x1, y1);
    }

    Canvas& canvas;
    float width, height;
    float fadeNone = -2.0f, fadeWhole = -1.0f, now = 0.0f, dx = 0.0f, dy = 0.0f;
    float clipX0 = 0.0f, clipY0 = 0.0f, clipX1 = 0.0f, clipY1 = 0.0f;
};

/// How bright a note's sound still is `t` seconds after its strike: as a string dies away, slower in the bass.
float decayOf(int key, double t, const KeyboardSettings& s)
{
    if (!s.decay)
        return 1.0f;
    const double tau = 7.0 - 5.8 * (key - kFirstKey) / (double) (kLastKey - kFirstKey);
    return (float) (0.3 + 0.7 * std::exp(-std::max(0.0, t) / tau));
}

/// The notes' opacity, by the strength they were struck with and the accent.
float alphaOf(float strength, float accent)
{
    return (0.62f + 0.38f * strength) * (1.0f - accent) + (0.3f + 0.7f * strength) * accent;
}

/// The notes as they are drawn at the frame shown: rising from their keys at trailHeight per trailSeconds.
void barsOf(const Inside& k, const KeyboardSettings& s, const Layout& l, std::vector<Bar>& bars)
{
    bars.clear();
    if (s.trailHeight <= 0)
        return;
    const double frame = k.frame, rate = k.rate > 0.0 ? k.rate : 48000.0;
    const double speed = s.trailHeight / std::max(0.5, s.trailSeconds); // pixels per second
    const float trailTop = l.top - (float) s.trailHeight, accent = s.accent / 100.0f;
    auto yAt = [&](std::uint64_t f) { return (float) (l.top - (frame - (double) f) / rate * speed); };
    const bool falls = k.falls(s);
    for (const auto& n : k.state.notes()) {
        if (n.key < kFirstKey || n.key > kLastKey || (falls && n.foretold)) // (seen coming already)
            continue;
        const auto shape = l.shape(n.key);
        if (!l.shows(shape))
            continue;
        const float st = strengthOf(n.velocity, s), base = shape.black ? shape.width * 0.92f : l.white * 0.78f;
        const float w = std::min(shape.black ? shape.width : l.white * 0.92f, base * (1.0f + accent * (0.6f * st - 0.45f)));
        const float y1 = n.open() ? l.top : yAt(n.end);
        const float y0 = std::min(yAt(n.start), y1 - 0.6f * w); // a short note: a pill
        float tail = y1;
        if (s.pedalTails && !n.open())
            tail = n.ringing() ? l.top : std::min(l.top, yAt(n.sound));
        if (std::max(y1, tail) <= trailTop || y0 >= l.top)
            continue;
        Bar b;
        b.x = shape.x + 0.5f * (shape.width - w);
        b.y0 = std::max(y0, trailTop - w);
        b.y1 = std::min(y1, l.top);
        b.tailEnd = std::max(b.y1, tail);
        b.w = w;
        b.strength = st;
        const double age = (frame - (double) n.start) / rate; // seconds since the strike, at the keys
        auto ageAt = [&](float y) { return age - (l.top - y) / speed; };
        b.bright0 = decayOf(n.key, ageAt(b.y0), s);
        b.bright1 = decayOf(n.key, ageAt(b.y1), s);
        b.brightTail = decayOf(n.key, ageAt(b.tailEnd), s);
        b.open = n.open();
        b.ringing = n.ringing();
        b.black = shape.black;
        b.key = n.key;
        b.tint = tintOf(s, n.key, n.hand);
        bars.push_back(b);
    }
}

/// The music's notes as they come down to their keys, each reaching its own as it is heard: as far above it as it is far ahead. A key
/// struck again at once keeps a gap between its two notes, else they would be seen as one.
void barsToCome(const Inside& k, const KeyboardSettings& s, const Layout& l, std::vector<Bar>& bars)
{
    if (s.trailHeight <= 0)
        return;
    const double song = k.songAt(k.frame), pace = std::max(0.01, k.transport.speed);
    const double speed = s.trailHeight / std::max(0.5, s.trailSeconds) / pace; // pixels per second of the music
    const float trailTop = l.top - (float) s.trailHeight, accent = s.accent / 100.0f;
    const auto yAt = [&](double t) { return (float) (l.top - (t - song) * speed); };
    const double last = song + s.trailSeconds * pace + 0.5;
    for (auto n = k.from(song - k.longest); n != k.music.end() && n->start < last; ++n) {
        if (n->end <= song || n->key < kFirstKey || n->key > kLastKey)
            continue;
        const auto shape = l.shape(n->key);
        if (!l.shows(shape))
            continue;
        const float st = strengthOf(n->velocity, s), base = shape.black ? shape.width * 0.92f : l.white * 0.78f;
        Bar b;
        b.w = std::min(shape.black ? shape.width : l.white * 0.92f, base * (1.0f + accent * (0.6f * st - 0.45f)));
        const float foot = yAt(n->start), head = std::min(yAt(n->end), foot - 0.6f * b.w);
        b.x = shape.x + 0.5f * (shape.width - b.w);
        b.y0 = std::max(head + std::min(0.12f * l.white, 0.25f * (foot - head)), trailTop - b.w);
        b.y1 = std::min(foot, l.top + b.w); // (what is past the line of the keys is behind them)
        if (b.y1 <= trailTop || b.y0 >= l.top || b.y1 <= b.y0)
            continue;
        b.tailEnd = b.y1;
        b.strength = st;
        b.bright0 = decayOf(n->key, (n->end - n->start) / pace, s);
        b.bright1 = decayOf(n->key, (song - n->start) / pace, s);
        b.brightTail = b.bright1;
        b.open = n->start <= song;
        b.black = shape.black;
        b.falls = true;
        b.key = n->key;
        b.tint = tintOf(s, n->key, n->hand);
        bars.push_back(b);
    }
}

/// A line through `points` smoothed (Catmull-Rom), kLinePoints points at most (the newest kept).
std::vector<std::array<float, 3>> smoothLine(const std::vector<std::array<float, 3>>& points)
{
    const std::size_t n = points.size();
    if (n < 3)
        return points;
    if (n >= (std::size_t) kLinePoints)
        return { points.end() - kLinePoints, points.end() };
    const int sub = std::clamp((int) ((kLinePoints - 1) / (n - 1)), 1, 6);
    std::vector<std::array<float, 3>> out;
    out.reserve((n - 1) * (std::size_t) sub + 1);
    for (std::size_t i = 0; i + 1 < n; ++i) {
        const auto& p0 = points[i == 0 ? 0 : i - 1];
        const auto& p1 = points[i];
        const auto& p2 = points[i + 1];
        const auto& p3 = points[std::min(i + 2, n - 1)];
        for (int j = 0; j < sub; ++j) {
            const float t = (float) j / (float) sub, t2 = t * t, t3 = t2 * t;
            std::array<float, 3> q {};
            for (int c = 0; c < 3; ++c)
                q[(std::size_t) c] = 0.5f * (2.0f * p1[(std::size_t) c] + (p2[(std::size_t) c] - p0[(std::size_t) c]) * t
                                             + (2.0f * p0[(std::size_t) c] - 5.0f * p1[(std::size_t) c] + 4.0f * p2[(std::size_t) c] - p3[(std::size_t) c]) * t2
                                             + (3.0f * p1[(std::size_t) c] - p0[(std::size_t) c] - 3.0f * p2[(std::size_t) c] + p3[(std::size_t) c]) * t3);
            out.push_back(q);
        }
    }
    out.push_back(points.back());
    return out;
}

/// The notes as plain blocks, all of one kind: as wide as their keys, of one colour, whatever they were struck with; lifted a little off
/// the sheet, which they shade, lit from above and from the left. Those of the black keys over the others', and of a much darker shade of
/// the same colour, light blue and dark blue: they are told apart by that before their width is seen, three to one, where the shades
/// of the bars of light gave 1.4 to 1.
void drawTiles(Painter& p, const Layout& l, const std::vector<Bar>& bars)
{
    const float wk = l.white, corner = 0.15f * wk;
    struct Tile { float x, y, w, h, edge; };
    const auto placed = [&](const Bar& b) {
        const auto shape = l.shape(b.key);
        Tile t;
        t.w = b.black ? shape.width : 0.92f * wk;
        t.x = shape.x + 0.5f * (shape.width - t.w);
        t.y = b.y0;
        t.h = b.y1 - b.y0;
        t.edge = std::min(std::clamp(0.10f * wk, 1.0f, 6.0f), 0.25f * std::min(t.w, t.h));
        return t;
    };
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& b : bars) {
            if (b.black != (pass == 1) || b.y1 - b.y0 < 0.5f)
                continue;
            const Tile t = placed(b);
            BoxStyle shade;
            shade.top = shade.bottom = kBlack;
            shade.alpha = 0.45f;
            shade.radius = corner;
            shade.soft = std::max(2.0f, 0.32f * wk);
            p.box(t.x + 0.10f * wk, t.y + 0.12f * wk, t.w, t.h, shade);
        }
        for (const auto& b : bars) {
            if (b.black != (pass == 1) || b.y1 - b.y0 < 0.5f)
                continue;
            const Tile t = placed(b);
            BoxStyle body;
            body.top = b.black ? mixColor(b.tint.deep, b.tint.main, 0.45) : mixColor(b.tint.light, b.tint.pale, 0.2);
            body.bottom = b.black ? b.tint.deep : mixColor(b.tint.main, b.tint.light, 0.6);
            body.alpha = b.bright0;
            body.fadeTo = b.bright1 / std::max(0.01f, b.bright0);
            body.rim = b.black ? b.tint.main : b.tint.deep; // (a dark tile on a dark sheet: its edge is the lighter part)
            body.rimAlpha = b.black ? 0.75f : 0.85f;
            body.rimWidth = std::max(1.0f, 0.45f * t.edge);
            body.light = b.black ? b.tint.light : b.tint.pale;
            body.lightStrength = b.open ? 0.35f : 0.0f;
            body.lightFrom = 1.0f;
            body.radius = corner;
            p.box(t.x, t.y, t.w, t.h, body);
            if (t.edge < 1.0f)
                continue;
            // Its relief: a gleam along its top and its left side, the shade of the two others.
            const auto strip = [&](float x, float y, float w, float h, std::uint32_t c, float alpha) {
                BoxStyle st;
                st.top = st.bottom = c;
                st.alpha = alpha * b.bright1;
                st.radius = 0.5f * t.edge;
                p.box(x, y, w, h, st);
            };
            const float in = 0.5f * t.edge, round = std::min(corner, 0.5f * std::min(t.w, t.h));
            strip(t.x + round, t.y + in, t.w - 2.0f * round, t.edge, kWhite, b.black ? 0.20f : 0.42f);
            strip(t.x + in, t.y + round, t.edge, t.h - 2.0f * round, kWhite, b.black ? 0.10f : 0.22f);
            strip(t.x + t.w - in - t.edge, t.y + round, t.edge, t.h - 2.0f * round, kBlack, 0.20f);
            strip(t.x + round, t.y + t.h - in - t.edge, t.w - 2.0f * round, t.edge, kBlack, 0.26f);
        }
    }
}

/// The notes: rounded bars rising from their keys, as long as they were held; a halo around each (added), then the
/// bar (a gradient toward its hue, a pale rim, lit from the key while it is held), fading toward the top. Under each,
/// its tail while a pedal held its sound; along each, its sound dying away. The white keys' notes first, the black
/// keys' (narrower) over them. By the accent, a soft note thinner, deeper and more transparent, a strong one wider,
/// with a white-hot core and a wider halo. A powerful chord's notes tied, at their tops, by a bar of light; the
/// melody, a line of light through the right hand's top notes.
void drawNotes(const Inside& k, const KeyboardSettings& s, const Layout& l, Painter& p, float lights, const std::vector<Bar>& bars)
{
    if (s.trailHeight <= 0)
        return;
    const double frame = k.frame, rate = k.rate > 0.0 ? k.rate : 48000.0;
    const double speed = s.trailHeight / std::max(0.5, s.trailSeconds); // pixels per second
    const float trailTop = l.top - (float) s.trailHeight;
    const float accent = s.accent / 100.0f;
    auto yAt = [&](std::uint64_t f) { return (float) (l.top - (frame - (double) f) / rate * speed); };
    // (what comes down is read from as far as it is seen: it takes its colour at once)
    const bool falls = k.falls(s);
    p.fade(trailTop, trailTop + (falls || s.tiles ? 0.06f : 0.3f) * (float) s.trailHeight);
    // The tails, under the bars: narrower, fainter, dying away; once the pedal has let them go, their end drawing in
    // and fading out (the finer, the more).
    p.over();
    const float fine = s.tailFine / 100.0f;
    for (const auto& b : bars) {
        if (b.tailEnd <= b.y1 + 0.5f)
            continue;
        const float tw = std::max(1.5f, s.tailWidth / 100.0f * b.w);
        BoxStyle tail;
        tail.top = b.tint.main;
        tail.bottom = mixColor(b.tint.main, b.tint.deep, 0.4);
        tail.alpha = s.tailOpacity / 100.0f * alphaOf(b.strength, accent) * b.bright1;
        const float decay = b.brightTail / std::max(0.01f, b.bright1);
        if (b.ringing) { // still sounding: down to the keys
            tail.taper = 1.0f - 0.3f * fine;
            tail.fadeTo = decay;
        } else {
            tail.taper = 1.0f - 0.85f * fine;
            tail.fadeTo = (1.0f - fine) * decay;
            tail.curve = 1.0f + 0.6f * fine;
        }
        tail.radius = 0.5f * tw;
        p.box(b.x + 0.5f * (b.w - tw), b.y1 - 0.5f * tw, tw, b.tailEnd - b.y1 + 0.5f * tw, tail);
    }
    if (lights > 0.0f) {
        p.add();
        for (const auto& b : bars) {
            const float strong = 1.0f + accent * (0.4f + 1.2f * b.strength * b.strength - 1.0f);
            p.glow(b.x + 0.5f * b.w, 0.5f * (b.y0 + b.y1), 0.5f * b.w, 0.5f * (b.y1 - b.y0), 0.42f * b.w,
                   0.5f * l.white * (1.0f + accent * 0.6f * (b.strength - 0.5f)), b.tint.light,
                   lights * (0.22f + 0.3f * b.strength) * (b.open ? 1.0f : 0.6f) * strong * 0.5f * (b.bright0 + b.bright1));
        }
    }
    p.over();
    if (s.tiles)
        drawTiles(p, l, bars);
    for (int pass = 0; pass < 2 && !s.tiles; ++pass)
        for (const auto& b : bars) {
            if (b.black != (pass == 1) || b.y1 - b.y0 < 0.5f)
                continue;
            const double soft = accent * (1.0f - b.strength);
            BoxStyle st;
            st.top = mixColor(mixColor(b.tint.light, b.tint.pale, 0.35), b.tint.deep, 0.5 * soft);
            st.bottom = mixColor(mixColor(b.tint.main, b.tint.deep, 0.6 * soft), b.tint.deep, 0.5 * (1.0f - b.bright1));
            st.alpha = alphaOf(b.strength, accent) * b.bright0;
            st.fadeTo = b.bright1 / std::max(0.01f, b.bright0);
            st.curve = 0.8f;
            st.rim = b.tint.pale;
            st.rimAlpha = 0.95f;
            st.rimWidth = std::max(1.0f, 0.07f * l.white);
            st.light = b.tint.pale;
            st.lightStrength = b.open ? 0.3f : 0.0f;
            st.lightFrom = 1.0f;
            st.radius = 0.42f * b.w;
            p.box(b.x, b.y0, b.w, b.y1 - b.y0, st);
            const float hot = accent * std::pow(std::clamp((b.strength - 0.5f) / 0.5f, 0.0f, 1.0f), 1.5f) * 0.85f;
            const float inset = 0.15f * b.w;
            if (hot > 0.01f && b.y1 - b.y0 > 2.0f * inset + 2.0f) { // the white-hot core
                BoxStyle core;
                core.top = kWhite;
                core.bottom = b.tint.pale;
                core.alpha = hot * b.bright0;
                core.fadeTo = b.bright1 / std::max(0.01f, b.bright0);
                core.radius = 0.19f * b.w;
                p.box(b.x + 0.31f * b.w, b.y0 + inset, 0.38f * b.w, b.y1 - b.y0 - 2.0f * inset, core);
            }
        }
    // The powerful chords' notes tied at their tops: a bar of light across each hand's notes.
    if (s.chords && s.chordBracket)
        for (const auto& c : k.chords) {
            const float y = yAt(c.hit.frame), thick = std::max(2.0f, 0.14f * l.white);
            if (y >= l.top - thick || y < trailTop - thick || (falls && !c.hit.notes.empty() && c.hit.notes.front().foretold))
                continue; // (the notes of one that came down are behind the keys)
            for (const auto& part : partsOf(c.hit, l)) {
                if (part.count < 2)
                    continue;
                const Tint tint = tintOf(s, part.key, part.hand);
                const float x0 = part.x0 + 0.1f * l.white, x1 = part.x1 - 0.1f * l.white;
                p.add();
                p.glow(0.5f * (x0 + x1), y, 0.5f * (x1 - x0), 0.5f * thick, 0.5f * thick, 0.4f * l.white, tint.light, 0.7f * c.power);
                p.over();
                BoxStyle bar;
                bar.top = kWhite;
                bar.bottom = tint.pale;
                bar.alpha = std::min(1.0f, 0.4f + c.power);
                bar.radius = 0.5f * thick;
                p.box(x0, y - 0.5f * thick, x1 - x0, thick, bar);
            }
        }
    // The melody: a line of light through the right hand's top notes, at their strikes, brighter where struck harder.
    if (s.melody && falls) {
        std::vector<std::array<float, 3>> points; // the one just struck, those to come, the first out of sight
        int top = 0;
        const double song = k.songAt(frame), pace = std::max(0.01, k.transport.speed);
        double group = -1e9;
        for (auto n = k.from(song - 4.0 * pace); n != k.music.end(); ++n) {
            if (n->hand != kRightHand)
                continue;
            const float y = (float) (l.top - (n->start - song) / pace * speed);
            const auto shape = l.shape(n->key);
            const std::array<float, 3> point { shape.x + 0.5f * shape.width, y, 0.55f + 0.45f * strengthOf(n->velocity, s) };
            if (n->start <= group + 0.035) {
                if (n->key > top) {
                    points.back() = point;
                    top = n->key;
                }
                continue;
            }
            if (!points.empty() && (points.back()[1] < trailTop || (int) points.size() >= kLinePoints))
                break;
            if (y > l.top) // struck already: the last of them alone
                points.clear();
            points.push_back(point);
            top = n->key;
            group = n->start;
        }
        if (points.size() >= 2) {
            const Tint tint = tintOf(s, top, kRightHand);
            p.add();
            p.line(smoothLine(points), mixColor(tint.light, tint.pale, 0.4), 0.85f, 0.3f * l.white + 2.0f);
        }
    } else if (s.melody) {
        std::vector<PlayedNote> tune;
        melodyOf(k.state.notes(), (std::uint64_t) (0.035 * rate), tune);
        std::vector<std::array<float, 3>> points;
        for (const auto& n : tune) {
            const float y = yAt(n.start);
            const auto shape = l.shape(n.key);
            if (y <= l.top)
                points.push_back({ shape.x + 0.5f * shape.width, y, 0.55f + 0.45f * strengthOf(n.velocity, s) });
        }
        std::size_t from = 0; // from the last point above the notes' top on
        for (std::size_t i = 0; i < points.size(); ++i)
            if (points[i][1] < trailTop)
                from = i;
        points.erase(points.begin(), points.begin() + (std::ptrdiff_t) from);
        if (points.size() >= 2) {
            const Tint tint = tintOf(s, tune.back().key, kRightHand);
            p.add();
            p.line(smoothLine(points), mixColor(tint.light, tint.pale, 0.4), 0.85f, 0.3f * l.white + 2.0f);
        }
    }
    p.noFade();
}

void drawKeyboard(Inside& k, const KeyboardSettings& s, const Layout& l, Painter& p, double seconds)
{
    const double frame = k.frame, rate = k.rate > 0.0 ? k.rate : 48000.0;
    const float wk = l.white, lights = s.glow / 100.0f;
    std::array<Lit, 128> lits {};
    std::array<Tint, 128> tints {};
    for (int key = kFirstKey; key <= kLastKey; ++key) {
        lits[(std::size_t) key] = lightOf(k.state.light(key), frame, rate, s);
        tints[(std::size_t) key] = tintOf(s, key, k.state.light(key).hand);
    }
    p.time((float) std::fmod(seconds, 3600.0));
    p.noFade();
    const float accent = s.accent / 100.0f;
    barsOf(k, s, l, k.bars);
    if (k.falls(s))
        barsToCome(k, s, l, k.bars);

    // The lanes, under all the rest: a dark sheet over the room, darker where the black keys' notes go, a line between two octaves and a
    // fainter one in the middle of each (E and F), and the lane of a key that is down lit from it: the eye goes from a note to its key.
    if (const float a = s.lanes / 100.0f; a > 0.0f && l.top > 1.0f) {
        p.over();
        BoxStyle sheet;
        sheet.top = 0xFF1C1816;
        sheet.bottom = 0xFF120F0E;
        sheet.alpha = a;
        p.box(0.0f, 0.0f, l.width, l.top, sheet, true);
        for (int key = kFirstKey; key <= kLastKey; ++key) {
            const auto shape = l.shape(key);
            if (!l.shows(shape))
                continue;
            BoxStyle st;
            if (shape.black) {
                st.top = st.bottom = kBlack;
                st.alpha = 0.32f * a;
                p.box(shape.x, 0.0f, shape.width, l.top, st, true);
            } else if (key % 12 == 0 || key % 12 == 5) {
                const float thick = std::max(1.0f, 0.05f * wk);
                st.top = st.bottom = kWhite;
                st.alpha = (key % 12 == 0 ? 0.20f : 0.08f) * a;
                p.box(shape.x - 0.5f * thick, 0.0f, thick, l.top, st, true);
            }
            if (const float lit = (float) lits[(std::size_t) key].level; lit > 0.0f) {
                st.top = st.bottom = tints[(std::size_t) key].light;
                st.alpha = 0.02f * a * lit;
                st.fadeTo = 14.0f;
                st.curve = 1.6f;
                p.box(shape.x, 0.0f, shape.width, l.top, st, true);
            }
        }
    }

    // The ambiance, behind everything: curtains of light over the room, as strong as the playing is loud.
    // (at rest: the share of its strength it keeps when nothing sounds)
    if (const float rest = s.auroraRest / 100.0f, level = rest + (1.0f - rest) * k.level; s.ambiance > 0 && level > 0.01f && l.top > 1.0f) {
        const auto [left, right] = ambianceColors(s);
        p.add();
        p.aurora(0.0f, 0.0f, l.width, l.top, left, right, s.ambiance / 100.0f * level * 0.8f, s.auroraHeight / 100.0f,
                 s.auroraSpeed / 50.0f);
    }

    // The powerful chords' light over the room, behind everything: rising from each hand's keys, in its hue.
    if (s.chords && s.chordWash && l.top > 1.0f) {
        p.add();
        for (const auto& c : k.chords) {
            const double u = (frame - (double) c.hit.frame) / rate / kWashSeconds;
            if (u < 0.0 || u >= 1.0)
                continue;
            for (const auto& part : partsOf(c.hit, l))
                p.glow(0.5f * (part.x0 + part.x1), l.top, 0.5f * (part.x1 - part.x0) + wk, 1.0f, 1.0f, 0.55f * l.top,
                       tintOf(s, part.key, part.hand).light, c.power * 0.7f * (float) ((1.0 - u) * (1.0 - u)));
        }
    }

    // The beams, behind the notes: rising from each key lit, as high and as bright as it is.
    if (lights > 0.0f && l.top > 1.0f) {
        p.add();
        for (int key = kFirstKey; key <= kLastKey; ++key) {
            const auto& lit = lits[(std::size_t) key];
            if (lit.level <= 0.0 && lit.flash <= 0.0)
                continue;
            const auto shape = l.shape(key);
            const float h = std::min(l.top, 1.4f * (l.bottom - l.top) * (float) (0.45 + 0.55 * lit.level + 0.3 * lit.flash));
            p.beam(shape.x + 0.5f * shape.width, l.top, wk * (shape.black ? 1.0f : 1.25f), h, tints[(std::size_t) key].light,
                   lights * (float) (0.32 * lit.level + 0.55 * lit.flash), (float) (key - kFirstKey) / 88.0f);
        }
    }
    drawNotes(k, s, l, p, lights, k.bars);

    // The keyboard: its bed (between the keys), the rail and its felt.
    p.over();
    BoxStyle bed;
    bed.top = kBedTop;
    bed.bottom = kBedBottom;
    bed.radius = 0.3f * wk;
    p.box(0.0f, l.top, l.width, l.bottom - l.top, bed, true);
    const float feltHeight = std::max(1.0f, std::round(0.3f * thinRail(s)));
    if (l.lacquer) { // a lacquered band: the notes and lights above it reflected, squashed, dimming with depth
        BoxStyle band;
        band.top = 0xFF18181C;
        band.bottom = 0xFF040405;
        p.box(0.0f, l.top, l.width, l.rail, band);
        const float refl = s.reflection / 100.0f, squash = 0.55f, depth = l.rail - feltHeight;
        p.clip(0.0f, l.top, l.width, l.keysTop - feltHeight);
        // A part of a note (from y `from` to `to`, x to x + w) seen in the lacquer, `alpha` at the band's top.
        auto mirrored = [&](const Bar& b, float from, float to, float x, float w, float alpha) {
            const float m0 = l.top + (l.top - to) * squash, m1 = l.top + (l.top - from) * squash;
            if (m0 >= l.top + depth || m1 <= m0)
                return;
            const float d0 = (m0 - l.top) / depth, d1 = std::min(1.0f, (m1 - l.top) / depth);
            BoxStyle mirror;
            mirror.top = b.tint.main;
            mirror.bottom = b.tint.deep;
            mirror.alpha = refl * 0.55f * (1.0f - d0) * alpha;
            mirror.fadeTo = (1.0f - d1) / std::max(0.01f, 1.0f - d0);
            mirror.radius = 0.42f * w;
            p.box(x, m0, w, std::max(1.0f, m1 - m0), mirror);
        };
        for (const auto& b : k.bars) {
            mirrored(b, b.y0, std::min(b.y1, l.top), b.x, b.w, b.bright1);
            if (b.tailEnd > b.y1 + 0.5f) { // its tail, as narrow and faint as it is
                const float tw = std::max(1.5f, s.tailWidth / 100.0f * b.w);
                mirrored(b, b.y1, b.tailEnd, b.x + 0.5f * (b.w - tw), tw, s.tailOpacity / 100.0f * b.brightTail);
            }
        }
        p.add();
        for (int key = kFirstKey; key <= kLastKey; ++key) {
            const auto& lit = lits[(std::size_t) key];
            if (lit.level <= 0.0 && lit.flash <= 0.0)
                continue;
            const auto shape = l.shape(key);
            p.glow(shape.x + 0.5f * shape.width, l.top, 0.4f * shape.width, 1.0f, 1.0f, 0.45f * depth, tints[(std::size_t) key].light,
                   refl * (float) (0.5 * std::max(0.3f, lights) * lit.level + 0.8 * lit.flash));
        }
        p.unclip();
        p.over();
        BoxStyle edge;
        edge.top = edge.bottom = kRailEdge;
        edge.alpha = 0.6f;
        p.box(0.0f, l.top, l.width, 1.0f, edge);
        BoxStyle sheen;
        sheen.top = sheen.bottom = kWhite;
        sheen.alpha = 0.07f;
        sheen.fadeTo = 0.0f;
        p.box(0.0f, l.top + 1.0f, l.width, 0.4f * l.rail, sheen);
    } else {
        BoxStyle rail;
        rail.top = kRailTop;
        rail.bottom = kRailBottom;
        p.box(0.0f, l.top, l.width, l.rail, rail);
        BoxStyle edge;
        edge.top = edge.bottom = kRailEdge;
        edge.alpha = 0.8f;
        p.box(0.0f, l.top, l.width, 1.0f, edge);
    }
    BoxStyle felt;
    felt.top = felt.bottom = kFelt;
    p.box(0.0f, l.keysTop - feltHeight, l.width, feltHeight, felt);
    // The sustain pedal down: a line of light along the keyboard's top, and a soft light rising from it over the
    // notes' feet (its halo), each its own strength.
    if (const float down = k.state.pedal(0); down > 0.0f && (s.pedalLine > 0 || s.pedalGlow > 0)) {
        const Tint tint = pedalTint(s, 2);
        p.add();
        p.glow(0.5f * l.width, l.top, 0.5f * l.width, 0.5f, 0.5f, 0.12f * l.top + 4.0f, tint.light, 0.4f * down * s.pedalGlow / 100.0f);
        p.glow(0.5f * l.width, l.top, 0.5f * l.width, 0.5f, 0.5f, 2.0f + 0.1f * l.rail, tint.light, 0.9f * down * s.pedalLine / 100.0f);
        p.over();
    }

    // The white keys: a front edge (the lip), less of it as the key goes down, and the top over it; lit toward the
    // key's hue, from within at the strike.
    const float gap = wk >= 10.0f ? 1.0f : 0.5f, radius = 0.16f * wk;
    const float lipUp = std::max(2.0f, 0.075f * l.keysHeight), lipDown = std::max(1.0f, 0.025f * l.keysHeight);
    for (int key = kFirstKey; key <= kLastKey; ++key) {
        if (isBlack(key))
            continue;
        const auto shape = l.shape(key);
        const auto& lit = lits[(std::size_t) key];
        const auto& tint = tints[(std::size_t) key];
        const double lv = lit.level;
        const float x = shape.x + 0.5f * gap, w = shape.width - gap, h = l.bottom - l.keysTop - 0.5f * gap;
        const float lip = lipUp + (lipDown - lipUp) * (float) lit.depth;
        BoxStyle front;
        front.top = mixColor(kLipTop, tint.deep, 0.9 * lv);
        front.bottom = mixColor(kLipBottom, tint.deep, 0.9 * lv);
        front.radius = radius;
        p.box(x, l.keysTop, w, h, front, true);
        BoxStyle body;
        body.top = mixColor(kIvoryTop, mixColor(tint.light, tint.pale, 0.45), 0.9 * lv);
        body.bottom = mixColor(kIvory, tint.main, 0.9 * lv);
        body.curve = lv > 0.0 ? 0.8f : 0.3f;
        body.light = tint.pale;
        body.lightStrength = (float) (0.3 * lv + 0.9 * lit.flash);
        body.lightFrom = 0.0f;
        body.radius = 0.8f * radius;
        p.box(x, l.keysTop, w, h - lip, body, true);
    }

    // The black keys: their shadow on the white ones, the body, its top face (longer as the key goes down), a gleam
    // at its front; lit toward the key's hue.
    const float blackRadius = 0.14f * wk;
    for (int key = kFirstKey; key <= kLastKey; ++key) {
        if (!isBlack(key))
            continue;
        const auto shape = l.shape(key);
        BoxStyle shadow;
        shadow.top = shadow.bottom = kBlack;
        shadow.alpha = 0.5f;
        shadow.radius = blackRadius;
        shadow.soft = std::max(2.0f, 0.3f * wk);
        p.box(shape.x + 0.1f * wk, l.keysTop, shape.width, l.blackHeight + 0.05f * l.keysHeight, shadow, true);
    }
    for (int key = kFirstKey; key <= kLastKey; ++key) {
        if (!isBlack(key))
            continue;
        const auto shape = l.shape(key);
        const auto& lit = lits[(std::size_t) key];
        const auto& tint = tints[(std::size_t) key];
        const double lv = lit.level;
        BoxStyle body;
        body.top = mixColor(kEbonyTop, tint.deep, 0.6 * lv);
        body.bottom = mixColor(kEbonyBottom, tint.deep, 0.5 * lv);
        body.rim = kBlack;
        body.rimAlpha = 0.7f;
        body.rimWidth = 1.0f;
        body.radius = blackRadius;
        p.box(shape.x, l.keysTop, shape.width, l.blackHeight, body, true);
        const float inset = 0.13f * shape.width;
        const float faceHeight = l.blackHeight * (0.86f + 0.1f * (float) lit.depth) - 0.5f * inset;
        BoxStyle face;
        face.top = mixColor(kFaceBack, tint.deep, 0.9 * lv);
        face.bottom = mixColor(kFaceFront, tint.light, 0.9 * lv);
        face.curve = 1.2f;
        face.rim = 0xFF64646E;
        face.rimAlpha = 0.35f;
        face.rimWidth = 1.0f;
        face.light = tint.pale;
        face.lightStrength = (float) (0.3 * lv + 0.8 * lit.flash);
        face.lightFrom = 0.0f;
        face.radius = 0.7f * blackRadius;
        p.box(shape.x + inset, l.keysTop, shape.width - 2.0f * inset, faceHeight, face, true);
        BoxStyle gleam;
        gleam.top = gleam.bottom = kWhite;
        gleam.alpha = 0.14f;
        gleam.radius = 1.0f;
        p.box(shape.x + 1.4f * inset, l.keysTop + faceHeight - 3.0f, shape.width - 2.8f * inset, 1.5f, gleam);
    }

    // Light where each key lit meets the rail; a burst and a flare along the rail at the strike.
    p.add();
    for (int key = kFirstKey; key <= kLastKey; ++key) {
        const auto& lit = lits[(std::size_t) key];
        if (lit.level <= 0.0 && lit.flash <= 0.0)
            continue;
        const auto shape = l.shape(key);
        const auto& tint = tints[(std::size_t) key];
        const float cx = shape.x + 0.5f * shape.width, fl = (float) lit.flash;
        p.glow(cx, l.keysTop, 0.45f * shape.width, 1.0f, 1.0f, 0.35f * wk, tint.light, lights * (float) (0.45 * lit.level + 0.6 * fl));
        if (fl > 0.02f) {
            p.glow(cx, l.keysTop, 0.3f * shape.width, 0.5f, 0.5f, wk * (0.6f + 0.8f * fl), tint.pale, 0.9f * fl * (0.4f + 0.6f * lights));
            p.glow(cx, l.top + 0.5f * l.rail, wk * (1.0f + 3.0f * fl), 0.4f, 0.4f, 1.5f + 2.0f * fl, tint.pale, 0.8f * fl);
        }
    }

    // A ripple of light from each key at its strike, as wide and bright as the strike is strong (by the accent).
    if (accent > 0.0f)
        for (int key = kFirstKey; key <= kLastKey; ++key) {
            const auto& light = k.state.light(key);
            if (!light.struck)
                continue;
            const double u = (frame - (double) light.pressed) / rate / kRippleSeconds;
            const float st = strengthOf(light.lastVelocity, s), amp = accent * std::pow(st, 1.5f);
            if (u < 0.0 || u >= 1.0 || amp < 0.02f)
                continue;
            const auto shape = l.shape(key);
            const float grow = (float) (1.0 - (1.0 - u) * (1.0 - u)), rx = wk * (0.5f + (1.0f + 3.5f * st) * grow);
            p.ring(shape.x + 0.5f * shape.width, l.keysTop, rx, 0.32f * rx, 1.2f + 1.8f * st, tints[(std::size_t) key].pale,
                   amp * 0.9f * (float) ((1.0 - u) * (1.0 - u)));
        }

    // The powerful chords' wave: light running from the chord along the keys and the rail, both ways.
    if (s.chords && s.chordWave)
        for (const auto& c : k.chords) {
            const double u = (frame - (double) c.hit.frame) / rate / kWaveSeconds;
            if (u < 0.0 || u >= 1.0 || c.hit.notes.empty())
                continue;
            float cx = 0.0f;
            for (const auto& n : c.hit.notes) {
                const auto shape = l.shape(n.key);
                cx += shape.x + 0.5f * shape.width;
            }
            cx /= (float) c.hit.notes.size();
            const float d = std::max(cx, l.width - cx) * (float) (1.0 - (1.0 - u) * (1.0 - u)), fade = c.power * (float) std::pow(1.0 - u, 1.5);
            const Tint tint = tintOf(s, c.hit.notes.front().key, c.hit.notes.front().hand);
            for (float side : { -1.0f, 1.0f }) {
                const float x = cx + side * d;
                p.glow(x, l.keysTop + 0.35f * l.keysHeight, 0.9f * wk, 0.3f * l.keysHeight, 0.5f * wk, 0.7f * wk, tint.pale, 0.45f * fade);
                p.glow(x, l.top + 0.5f * l.rail, 2.0f * wk, 0.5f, 0.5f, 2.5f, tint.pale, fade);
            }
        }

    // The pedals: soft, sostenuto, sustain (as on a grand, left to right), rounded, each filled as far as it is down.
    if (s.pedals) {
        const float g = std::max(3.0f, l.width * 0.006f), w = (l.width - 4.0f * g) / 3.0f;
        const float h = std::max(4.0f, 0.5f * l.pedalHeight), y = l.pedalTop + 0.5f * (l.pedalHeight - h);
        const int which[3] = { 2, 1, 0 };
        for (int i = 0; i < 3; ++i) {
            const float x = g + (float) i * (w + g), down = k.state.pedal(which[i]);
            p.over();
            BoxStyle back;
            back.top = kPillTop;
            back.bottom = kPillBottom;
            back.rim = kPillRim;
            back.rimAlpha = 0.9f;
            back.rimWidth = 1.0f;
            back.radius = 0.5f * h;
            p.box(x, y, w, h, back);
            if (down <= 0.0f)
                continue;
            const Tint tint = pedalTint(s, i);
            const float fw = std::max(h, w * down);
            p.add();
            p.glow(x + 0.5f * fw, y + 0.5f * h, 0.5f * fw, 0.5f * h, 0.5f * h, 0.9f * h, tint.light, lights * 0.6f * down);
            p.over();
            BoxStyle fill;
            fill.top = tint.light;
            fill.bottom = tint.main;
            fill.rim = tint.pale;
            fill.rimAlpha = 0.8f;
            fill.rimWidth = 1.0f;
            fill.radius = 0.5f * h;
            p.box(x, y, fw, h, fill);
        }
    }

    // The sparkles, over everything.
    p.add();
    p.sparkles(k.sparkles.sparks());
}

} // namespace

/// The note of the music struck on `key` at `at` (seconds of the music), or none: that a file's note and the event it makes at the engine
/// are not at the very same instant is allowed for.
const MusicNote* KeyboardPicture::Inside::ofTheMusic(int key, double at) const
{
    if (transport.playing == 0)
        return nullptr;
    const double reach = kSameNote * std::max(0.25, transport.speed);
    const MusicNote* nearest = nullptr;
    for (auto n = from(at - reach); n != music.end() && n->start <= at + reach; ++n)
        if (n->key == key && (nearest == nullptr || std::fabs(n->start - at) < std::fabs(nearest->start - at)))
            nearest = &*n;
    return nearest;
}

/// Gives a hand to each note of the music: its staff's or its voice's when it has one, else as for what is played, chord by chord.
void KeyboardPicture::Inside::share(const KeyboardSettings& s)
{
    music.clear();
    music.reserve(score.size());
    longest = 0.0;
    HandEstimator two;
    two.setFixed(!s.adaptive, s.split);
    using Up = std::pair<double, int>; // when a key comes up, which
    std::priority_queue<Up, std::vector<Up>, std::greater<>> down;
    std::vector<int> keys, hands;
    for (std::size_t i = 0; i < score.size();) {
        const double start = score[i].start;
        for (; !down.empty() && down.top().first <= start; down.pop())
            two.release(down.top().second, down.top().first);
        std::size_t last = i;
        keys.clear();
        for (; last < score.size() && score[last].start - start < kChordSeconds; ++last)
            if (score[last].hand == pf::StageNote::unknownHand)
                keys.push_back(score[last].key);
        std::sort(keys.begin(), keys.end());
        keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
        if (!keys.empty())
            two.assign(keys, start, hands);
        for (; i < last; ++i) {
            const auto& n = score[i];
            const int hand = n.hand == pf::StageNote::unknownHand
                                 ? hands[(std::size_t) (std::lower_bound(keys.begin(), keys.end(), (int) n.key) - keys.begin())]
                             : n.hand == pf::StageNote::leftHand || n.hand == pf::StageNote::lowVoice ? kLeftHand : kRightHand;
            music.push_back({ n.start, n.end, n.key, n.velocity, hand });
            longest = std::max(longest, n.end - n.start);
            if (n.hand == pf::StageNote::unknownHand)
                down.push({ n.end, n.key });
        }
    }
    adaptive = s.adaptive;
    split = s.split;
    shared = true;
}

KeyboardPicture::KeyboardPicture() : in(std::make_unique<Inside>()) { in->state.reset(); }
KeyboardPicture::~KeyboardPicture() = default;

void KeyboardPicture::setRate(double rate)
{
    in->rate = rate;
    in->state.setRate(rate);
    in->chordFinder.setRate(rate);
    reset();
}

void KeyboardPicture::reset()
{
    in->state.reset();
    in->sparkles.clear();
    in->strikes.clear();
    in->chordFinder.reset();
    in->chords.clear();
    in->follower.reset(KeyView {});
    in->level = 0.0f;
}

void KeyboardPicture::add(const pf::FeedEvent* events, int count)
{
    for (int i = 0; i < count; ++i)
        in->state.add(events[i]);
}

void KeyboardPicture::setScore(const std::vector<pf::StageNote>& notes)
{
    in->score = notes;
    in->shared = false;
}

void KeyboardPicture::setTransport(const pf::StageTransport& t) { in->transport = t; }
const std::vector<PlayedNote>& KeyboardPicture::strikes() const { return in->strikes; }
bool KeyboardPicture::falling(const KeyboardSettings& s) const { return in->falls(s); }

void KeyboardPicture::advance(const KeyboardSettings& s, double frame, float seconds, const float* heard, int heardFrames)
{
    Inside& k = *in;
    k.frame = frame;
    k.state.setFixedSplit(!s.adaptive, s.split);
    const auto keep = (std::uint64_t) std::max(0.0, (s.trailSeconds + 0.5) * k.rate);
    k.state.advance((std::uint64_t) std::max(0.0, k.frame), keep);
    k.state.takeStrikes(k.strikes);
    const bool falls = k.falls(s);
    if (falls && (!k.shared || k.adaptive != s.adaptive || (!s.adaptive && k.split != s.split)))
        k.share(s);
    if (falls && k.rate > 0.0)
        for (auto& n : k.strikes)
            if (const MusicNote* its = k.ofTheMusic(n.key, k.songAt((double) n.start)); its != nullptr) {
                n.foretold = true;
                n.hand = its->hand;
                k.state.foretold(n.key, n.start, n.hand);
            }

    const float dt = std::clamp(seconds, 0.0f, 0.1f);
    // The keys shown: the range asked, or those played lately (held, ringing, struck in the last 4 s), and those the falling notes go to.
    if (s.range < 0) {
        int low = 128, high = -1;
        const auto take = [&](int key) {
            low = std::min(low, key);
            high = std::max(high, key);
        };
        for (const auto& n : k.state.notes())
            if (n.open() || n.ringing() || k.frame - (double) n.start < 4.0 * k.rate)
                take(n.key);
        if (falls) {
            const double song = k.songAt(k.frame), last = song + (s.trailSeconds + 1.0) * k.transport.speed;
            for (auto n = k.from(song - k.transport.speed); n != k.music.end() && n->start <= last; ++n)
                take(n->key);
        }
        k.view = k.follower.step(low, high, dt, 7.0f * (float) s.followOctaves);
    } else {
        k.view = rangeView(s);
        k.follower.reset(k.view);
    }
    const Layout l = layoutOf(s, k.view);
    const float amount = s.sparkles / 100.0f;
    // How loud the playing is (the ambiance): the heard mix over the last frames shown, quick to rise, slow to fall.
    if (s.ambiance > 0 && heardFrames >= 0) {
        double sum = 0.0;
        for (int i = 0; i < 2 * heardFrames; ++i)
            sum += (double) heard[i] * heard[i];
        const double rms = heardFrames > 0 ? std::sqrt(sum / (2.0 * heardFrames)) : 0.0;
        const float target = std::clamp((float) ((20.0 * std::log10(std::max(rms, 1e-6)) + 48.0) / 34.0), 0.0f, 1.0f);
        const float tau = target > k.level ? 0.06f : 0.9f;
        k.level += (target - k.level) * (1.0f - std::exp(-dt / tau));
    } else {
        k.level = 0.0f;
    }
    const bool fireworks = s.chords && s.chordFireworks;
    if (k.sparksWidth != s.width || (amount <= 0.0f && !fireworks)) {
        k.sparkles.clear();
        k.sparksWidth = s.width;
    }
    // The powerful chords: announced as they qualify (a fireworks for each), shown while their effects last.
    if (k.rate > 0.0) {
        if (s.chords) {
            k.chordFinder.configure(s.chordNotes, s.chordThreshold / 100.0f);
            for (const auto& n : k.strikes)
                if ((k.frame - (double) n.start) / k.rate <= kRecentStrike)
                    k.chordFinder.add(n, strengthOf(n.velocity, s));
            while (k.chordFinder.poll((std::uint64_t) std::max(0.0, k.frame), k.chordFound)) {
                k.chords.push_back({ k.chordFound, chordPower(k.chordFound, s) });
                if (fireworks)
                    launchFireworks(k, s, l, k.chordFound, k.chords.back().power);
            }
        }
        const double shown = std::max({ kWaveSeconds, kWashSeconds, s.trailSeconds + 0.5 });
        while (!k.chords.empty() && (k.frame - (double) k.chords.front().hit.frame) / k.rate > shown)
            k.chords.pop_front();
        if (!s.chords)
            k.chords.clear();
    }
    // The sparkles: a stream at each strike, a few rising from the keys held, as high and in the direction chosen;
    // they move on, the fireworks with them.
    if (amount > 0.0f && l.top > 4.0f && k.rate > 0.0) {
        constexpr float radians = 3.14159265f / 180.0f;
        const float height = s.sparkleHeight / 100.0f * l.top, tilt = s.sparkleTilt * radians, spread = s.sparkleSpread * radians;
        for (const auto& n : k.strikes) {
            if (n.key < kFirstKey || n.key > kLastKey || (k.frame - (double) n.start) / k.rate > kRecentStrike)
                continue;
            const auto shape = l.shape(n.key);
            const Tint tint = tintOf(s, n.key, n.hand);
            const float v = strengthOf(n.velocity, s);
            SparkBurst b;
            b.x = shape.x + 0.5f * shape.width;
            b.y = l.top;
            b.width = shape.width * 0.8f;
            b.height = height * (0.55f + 0.45f * v); // a soft note's lower
            b.tilt = tilt;
            b.spread = spread;
            b.stagger = 0.25f;
            b.size = l.white * (0.4f + 0.35f * v);
            b.life = 1.0f + 0.8f * v;
            const int count = (int) std::lround(amount * (3.0f + 15.0f * v));
            b.count = count / 2; // half in the hue,
            b.color = tint.light;
            k.sparkles.burst(b);
            b.count = count - count / 2; // half paler
            b.color = tint.pale;
            k.sparkles.burst(b);
        }
        for (int key = kFirstKey; key <= kLastKey; ++key) {
            const auto& light = k.state.light(key);
            auto& owed = k.owed[(std::size_t) key];
            if (light.velocity <= 0) {
                owed = 0.0f;
                continue;
            }
            owed += dt * amount * (0.8f + 2.5f * strengthOf(light.velocity, s));
            if (owed < 1.0f)
                continue;
            const auto shape = l.shape(key);
            SparkBurst b;
            b.x = shape.x + 0.5f * shape.width;
            b.y = l.top;
            b.width = shape.width * 0.7f;
            b.count = (int) owed;
            b.height = 0.4f * height;
            b.tilt = tilt;
            b.spread = 0.6f * spread;
            b.stagger = 0.0f;
            b.size = l.white * 0.3f;
            b.life = 1.1f;
            b.color = tintOf(s, key, light.hand).light;
            k.sparkles.burst(b);
            owed -= (float) b.count;
        }
    }
    if (l.top > 4.0f)
        k.sparkles.step(dt, 0.3f * l.white);
}

void KeyboardPicture::draw(const KeyboardSettings& s, Canvas& canvas, double seconds)
{
    Inside& k = *in;
    const Layout l = layoutOf(s, viewNow(k, s));
    Painter painter(canvas, l.width, l.height);
    if (s.chords && s.chordShake && k.rate > 0.0) { // a powerful chord shakes the keyboard, a few pixels, briefly
        float x = 0.0f, y = 0.0f;
        for (const auto& c : k.chords) {
            const double t = (k.frame - (double) c.hit.frame) / k.rate;
            if (t < 0.0 || t >= kShakeSeconds)
                continue;
            const float a = l.white * 0.18f * c.power * (float) std::exp(-t / 0.07);
            x += a * (float) std::sin(t * 6.2831853 * 23.0);
            y += 0.6f * a * (float) std::sin(t * 6.2831853 * 31.0 + 1.3);
        }
        painter.offset(x, y);
    }
    drawKeyboard(k, s, l, painter, seconds);
}

void KeyboardPicture::drawPlain(const KeyboardSettings& s, const std::function<void(float, float, float, float, std::uint32_t)>& rect) const
{
    const Inside& k = *in;
    const Layout l = layoutOf(s, viewNow(k, s));
    const double frame = k.frame, rate = k.rate > 0.0 ? k.rate : 48000.0;
    if (s.trailHeight > 0) {
        const float trailTop = l.top - (float) s.trailHeight;
        std::vector<Bar> bars;
        barsOf(k, s, l, bars);
        if (k.falls(s))
            barsToCome(k, s, l, bars);
        for (const auto& b : bars) {
            const auto shape = l.shape(b.key);
            const float from = std::max(trailTop, b.y0), to = std::min(l.top, std::max(b.y1, b.y0 + 2.0f));
            rect(shape.x, from, shape.width, to - from, b.tint.main);
        }
    }
    rect(0.0f, l.top, l.width, l.bottom - l.top, kBedBottom);
    for (int pass = 0; pass < 2; ++pass)
        for (int key = kFirstKey; key <= kLastKey; ++key) {
            if (isBlack(key) != (pass == 1))
                continue;
            const auto shape = l.shape(key);
            const double lv = lightOf(k.state.light(key), frame, rate, s).level;
            const std::uint32_t base = pass == 1 ? kEbonyBottom : kIvory;
            const std::uint32_t c = mixColor(base, tintOf(s, key, k.state.light(key).hand).main, lv);
            rect(shape.x + (pass == 0 ? 0.5f : 0.0f), l.keysTop, shape.width - (pass == 0 ? 1.0f : 0.0f),
                 pass == 1 ? l.blackHeight : l.bottom - l.keysTop, c);
        }
}

KeyboardSettings settingsOf(const pf::look::Values& look)
{
    const auto whole = [&look](const char* key) { return (int) std::lround(look.get(key)); }; // (within its range: the table sees to it)
    const auto yes = [&look](const char* key) { return look.get(key) >= 0.5; };
    KeyboardSettings s;
    s.width = whole("width");
    s.trailHeight = whole("trail_height");
    s.trailSeconds = look.get("trail_seconds");
    s.pedals = yes("pedals");
    s.offsetMs = look.get("offset_ms");
    s.range = whole("range");
    s.rangeFirst = whole("range_first");
    s.rangeLast = std::max(s.rangeFirst, whole("range_last"));
    s.followOctaves = whole("follow_octaves");
    s.mode = (ColorMode) whole("color_mode");
    s.hueLeft = whole("hue_left");
    s.hueRight = whole("hue_right");
    s.hueWhite = whole("hue_white");
    s.hueBlack = whole("hue_black");
    s.hue = whole("hue");
    s.saturation = whole("saturation");
    s.adaptive = yes("hand_adaptive");
    s.split = whole("hand_split");
    s.fall = yes("fall");
    s.tiles = whole("note_shape") == 1;
    s.lanes = whole("lanes");
    s.pedalTails = yes("pedal_tails");
    s.tailWidth = whole("tail_width");
    s.tailOpacity = whole("tail_opacity");
    s.tailFine = whole("tail_fine");
    s.pedalLine = whole("pedal_line");
    s.pedalGlow = whole("pedal_glow");
    s.decay = yes("note_decay");
    s.melody = yes("melody");
    s.glow = whole("glow");
    s.bloom = whole("bloom");
    s.reflection = whole("reflection");
    s.ambiance = whole("ambiance");
    s.auroraHeight = whole("aurora_height");
    s.auroraSpeed = whole("aurora_speed");
    s.auroraRest = whole("aurora_rest");
    s.flash = yes("flash");
    s.afterglowMs = whole("afterglow_ms");
    s.sparkles = whole("sparkles");
    s.sparkleHeight = whole("sparkle_height");
    s.sparkleSpread = whole("sparkle_spread");
    s.sparkleTilt = whole("sparkle_tilt");
    s.accent = whole("velocity_accent");
    s.velocityTop = whole("velocity_top");
    s.chords = yes("chords");
    s.chordNotes = whole("chord_notes");
    s.chordThreshold = whole("chord_threshold");
    s.chordIntensity = whole("chord_intensity");
    s.chordWave = yes("chord_wave");
    s.chordWash = yes("chord_wash");
    s.chordFireworks = yes("chord_fireworks");
    s.chordBracket = yes("chord_bracket");
    s.chordShake = yes("chord_shake");
    return s;
}

int totalHeight(const KeyboardSettings& s)
{
    return topHeight(s) + (int) railHeight(s) + keyboardHeight(s) - (int) thinRail(s) + pedalHeight(s);
}

KeyboardSettings fittedTo(KeyboardSettings s, int width, int height)
{
    s.width = std::max(1, width);
    s.mostKeys = std::max(24, (int) std::lround(0.45 * height)); // (few keys across a wide window would be all there is)
    s.trailHeight = 0;
    const int under = totalHeight(s) - topHeight(s);
    s.trailHeight = std::max(0, height - under);
    return s;
}

} // namespace pfobs
