// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

// The flat keyboard's picture, wherever it is shown: the OBS plugin's "PianoForge keyboard" source (keyboard_source.cpp, with OBS's own
// drawing) and PianoForge's "2D piano" window (stage/src/flat.cpp, with OpenGL). What is played, what is to come, where each thing is and
// what it is made of are decided here, once; who draws gives only a Canvas, which fills shapes with the shader that both share
// (data/pianoforge-keyboard.effect).

#include "overlay.hpp"

#include <pianoforge/stage_channel.hpp>
#include <pianoforge/stream_look.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace pfobs {

enum class ColorMode : int { single = 0, keys = 1, hands = 2, rainbow = 3 };

/// The look (stream_look.hpp, where each setting is said in full), as the drawing reads it.
struct KeyboardSettings {
    int width = 1280, trailHeight = 240;
    double trailSeconds = 4.0, offsetMs = 0.0;
    bool pedals = true;
    ColorMode mode = ColorMode::hands;
    int hueLeft = 217, hueRight = 25, hueWhite = 200, hueBlack = 275, hue = 200; // degrees
    int saturation = 90;                                                       // %
    bool adaptive = true; // the hands followed; else a fixed split
    int split = 60;
    int glow = 60;     // the lights, %
    int sparkles = 50;      // %
    int sparkleHeight = 70; // % of the room above the keys
    int sparkleSpread = 20; // degrees each side of their direction
    int sparkleTilt = 0;    // degrees from the vertical, positive to the right
    int afterglowMs = 400;
    bool flash = true;
    int accent = 70;        // how much the velocity shows, %
    int velocityTop = 112;  // the velocity shown at full strength (the keyboard's strongest)
    bool chords = true;     // powerful chords as events
    int chordNotes = 3;     // notes at least
    int chordThreshold = 75; // their mean strength at least, %
    int chordIntensity = 80; // %
    bool chordWave = true, chordWash = true, chordFireworks = true, chordBracket = true, chordShake = false;
    int range = 88;                       // the keys shown: 88, 76, 61, 49 or 37; 0: rangeFirst to rangeLast; -1: following
    int rangeFirst = 36, rangeLast = 96;  // (C2 to C7)
    int followOctaves = 3;                // following: at least this wide
    bool pedalTails = true, decay = true, melody = true;
    int tailWidth = 35, tailOpacity = 50, tailFine = 80; // a pedal's tail: its width (% of its note's), opacity, end
    int pedalLine = 30;   // the line of light along the keyboard while the sustain pedal is down, %
    int pedalGlow = 20;   // the soft light rising from it over the notes' feet, %
    int auroraHeight = 80, auroraSpeed = 50, auroraRest = 0; // the ambiance's curtains: how high, how fast, when quiet
    int bloom = 40, reflection = 50, ambiance = 35; // %
    bool fall = false;    // the notes of a music that is known fall to their keys
    bool tiles = false;   // the notes plain blocks, not bars of light
    int lanes = 0;        // the keys' lanes above them, on a dark sheet, %
    int mostKeys = 0;     // the keys no longer than this, pixels (a window's; 0: as long as a piano's)
};

KeyboardSettings settingsOf(const pf::look::Values& look);
/// The same for a picture of this size: the keys all across it, the notes in all the room that is left above them.
KeyboardSettings fittedTo(KeyboardSettings s, int width, int height);
/// How high the picture is, in pixels, for the settings' width.
int totalHeight(const KeyboardSettings& s);

/// The shapes the shader draws (its techniques), and what each is told (its parameters): by these names there.
enum class Shape : int { box, glow, beam, ring, sparkles, line, aurora, count };
enum class Param : int {
    quadOrigin, quadSize, boxCenter, boxHalf, boxRadius, boxBorder, boxSoft, boxTaper, fillTop, fillBottom, fillCurve, borderColor, lightColor,
    lightStrength, lightFrom, lightReach, fadeBand, time, seed, lineCount, auroraLeft, auroraRight, auroraHeight, auroraSpeed, count
};
inline constexpr const char* kShapeNames[(int) Shape::count] = { "Box", "Glow", "Beam", "Ring", "Sparkles", "Line", "Aurora" };
inline constexpr const char* kParamNames[(int) Param::count] = {
    "quad_origin", "quad_size", "box_center", "box_half", "box_radius", "box_border", "box_soft", "box_taper", "fill_top", "fill_bottom", "fill_curve",
    "border_color", "light_color", "light_strength", "light_from", "light_reach", "fade_band", "time", "seed", "line_count", "aurora_left", "aurora_right",
    "aurora_height", "aurora_speed"
};
constexpr int kLinePoints = 64;     // the melody's line: its points at most (the texels of its texture)
constexpr int kSparksPerDraw = 128; // sparkles drawn at once

/// A sparkle's corner, six to a sparkle (two triangles): where, how far across it (-1 to 1), its colour (0xAABBGGRR), brightness and phase.
struct SparkCorner {
    float x, y, u, v;
    std::uint32_t color;
    float brightness, phase;
};

/// What the picture is drawn on. A shape is chosen (use), told what it needs (set), then drawn on a rectangle of the picture's own
/// pixels, y down (quad); it stays chosen while shapes of its kind follow one another.
class Canvas {
public:
    virtual ~Canvas() = default;
    virtual void over() = 0; // what is drawn next is blended over (straight alpha)...
    virtual void add() = 0;  // ...or added (light)
    virtual bool use(Shape shape) = 0;
    virtual void set(Param p, float value) = 0;
    virtual void set(Param p, float x, float y) = 0;
    virtual void color(Param p, std::uint32_t rgba, float alpha) = 0; // 0xAABBGGRR, its alpha times `alpha`
    /// The line's points, kLinePoints of them: x, y, brightness, nothing.
    virtual void points(const float* four) = 0;
    virtual void quad(float x0, float y0, float x1, float y1) = 0;
    virtual void sparks(const SparkCorner* corners, int count) = 0; // at most kSparksPerDraw * 6
    virtual void finish() = 0;
};

/// The picture itself: fed with the events of the feed and, when it is known, with the music to come; brought to an instant; drawn.
class KeyboardPicture {
public:
    struct Inside; // what it knows and what it shows (keyboard_picture.cpp, whose functions draw from it)

    static constexpr int kLevelFrames = 1024; // the loudness is that of so many frames before the one shown

    KeyboardPicture();
    ~KeyboardPicture();
    KeyboardPicture(const KeyboardPicture&) = delete;
    KeyboardPicture& operator=(const KeyboardPicture&) = delete;

    /// A new feed, or another clock: all that was played is forgotten.
    void setRate(double rate);
    void reset();
    void add(const pf::FeedEvent* events, int count);
    /// The music that is known (none: only what is played), and where it is. Used while the settings let its notes fall.
    void setScore(const std::vector<pf::StageNote>& notes);
    void setTransport(const pf::StageTransport& t);

    /// To the frame shown, `seconds` after the last picture. `heard`: the kLevelFrames before it, stereo, for the ambiance, and how many
    /// were had (under 0: not looked at).
    void advance(const KeyboardSettings& s, double frame, float seconds, const float* heard, int heardFrames);
    /// The notes struck since the last picture.
    const std::vector<PlayedNote>& strikes() const;
    /// The music's notes are falling.
    bool falling(const KeyboardSettings& s) const;
    int height(const KeyboardSettings& s) const { return totalHeight(s); }

    /// `seconds`: any clock that goes on, for what sways and twinkles.
    void draw(const KeyboardSettings& s, Canvas& canvas, double seconds);
    /// Without the shader: the keys and the notes in plain rectangles (x, y, width, height, colour).
    void drawPlain(const KeyboardSettings& s, const std::function<void(float, float, float, float, std::uint32_t)>& rect) const;

private:
    std::unique_ptr<Inside> in;
};

} // namespace pfobs
