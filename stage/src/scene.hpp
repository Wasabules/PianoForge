// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "key_travel.hpp"

#include <pianoforge/stage_channel.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace pf {
struct MidiSequence;
}

namespace pf::stage {

/// The scene is measured in white keys (23.5 mm): x along the keyboard, from A0's left edge (0) to C8's right one (52);
/// y up, from the top of the white keys; z toward the player, from the back of the keys. The notes live in a plane of
/// their own just behind the keys, in front of the lacquered panel that reflects them.
inline constexpr float kWhiteKeys = 52.0f, kKeyLength = 6.38f, kBlackLength = 4.04f, kNotePlane = -0.35f, kPanel = -1.1f,
                       kStrikeLine = 0.35f; // the height the notes play at

bool isBlack(int key) noexcept;
/// The middle of a key along the keyboard.
float keyX(int key) noexcept;

enum class Hand : std::uint8_t { left = 0, right = 1 };

/// A note as the stage knows it: in seconds on its layer's clock. `end` < `start`: still held, its end not known.
struct Note {
    double start = 0.0, end = 0.0;
    std::uint8_t key = 60, velocity = 64;
    Hand hand = Hand::right;
    bool foretold = false; // it was known before it was heard: its key is moved by the layer that knew it (Motion::keysMove)
};

/// Notes, ascending starts, and the longest of them (how far back one still sounding may have begun).
class NoteList {
public:
    void set(std::vector<Note> notes);
    const std::vector<Note>& notes() const noexcept { return list; }
    double longest() const noexcept { return most; }

private:
    std::vector<Note> list;
    double most = 0.0;
};

/// Notes fall when what comes is known (a file, the autopilot); played live, they can only rise from the keys.
/// keysOnly: the keys, their sparks, no bar. keysMove: the keys go down and up, no more (what they throw up is another layer's).
enum class Motion { falling, rising, keysOnly, keysMove };

/// Notes on a clock of their own: a file's, at the instant it is heard, going `rate` as fast as time; or the player's.
struct Layer {
    const NoteList* notes = nullptr;
    double now = 0.0, rate = 1.0;
    Motion motion = Motion::falling;
    bool live = false; // each note is known once it is struck, no sooner: a key struck again comes up when it can (KeyTravel)
};

/// What the notes are made of, and with it what they throw up, and what is behind them.
/// From `summer` on they are drawn, flat and in tones, as an animated film's pictures: carp streamers under a summer sky,
/// lanterns and fireworks, a comet at nightfall, wisps over the tide, ribbons and a magic circle, an aura, a concert.
/// The last is the plainest: tiles that fall down their lanes, as in a piano lesson.
enum class Mood { glass, water, fire, nature, cosmos, storm, ice, gold, neon, blossom, summer, festival, comet, tide, magic, aura, concert, tiles };
inline constexpr const auto& kMoodNames = pf::kStageMoodNames;
inline constexpr int kMoods = pf::kStageMoods;
static_assert((int) Mood::tiles == pf::kStageTiles);
/// The two sober ones, the glass and the tiles: a panel behind them and no place, sparks at a strike and nothing else in the air, no waves.
inline constexpr bool sober(Mood mood) noexcept { return mood == Mood::glass || mood == Mood::tiles; }
inline constexpr bool drawn(Mood mood) noexcept { return mood >= Mood::summer && !sober(mood); }

/// The look (pianoforge/stage_channel.hpp), and what depends on who watches.
struct Look : pf::StageLook {
    bool transparent = false; // no panel: over a camera's picture
    bool placed = false;      // over a real piano in it: no keyboard either, only its keys' light
    float room = 1.0f;        // and how much of the mood's air fills that picture
    // Whether the mood's own picture or program can be shown behind the piano is known once it was tried (Renderer::dress).
    bool ownPlace = false;
    double airLag = 0.0, placeLag = 0.0; // what drifts, and the place, on their clocks: this much later than their pace alone would have them
    double music = 0.0, clock = 0.0; // for a video behind: where the piece is (it may not have begun: under 0), and the time that passes
};

inline Mood moodOf(const Look& look) noexcept { return !(look.mood >= 0.5f) || look.mood >= (float) kMoods - 0.5f ? Mood::glass : (Mood) (int) (look.mood + 0.5f); }

/// What is behind the piano: nothing (a plain panel: the glass's, or the lanes of the tiles), the place of one of the other moods, by
/// its number, or the picture, the video or the program that this one brings.
inline constexpr int kNoPlace = 0, kOwnPicture = (int) pf::StageMood::kPicture, kOwnShader = (int) pf::StageMood::kShader, kOwnVideo = (int) pf::StageMood::kVideo;
inline int placeOf(const Look& look) noexcept
{
    const float p = look.tuned.to.place;
    const bool own = p == pf::StageMood::kPicture || p == pf::StageMood::kShader || p == pf::StageMood::kVideo;
    return own && look.ownPlace ? (int) p : own || p < -0.5f || p >= (float) kMoods - 0.5f ? (int) moodOf(look) : (int) (p + 0.5f);
}
inline constexpr bool isPlace(int behind) noexcept { return behind < 0 || behind >= kMoods || !sober((Mood) behind); }
/// The clocks of what drifts in the air and of the place: each at its own pace.
inline double airClock(const Look& look, double clock) noexcept { return clock * (look.tuned.to.airPace / 100.0f) + look.airLag; }
inline double placeClock(const Look& look, double clock) noexcept { return clock * (look.tuned.to.placePace / 100.0f) + look.placeLag; }

/// The part of the keyboard shown, in white keys from A0.
struct View { float first = 0.0f, count = kWhiteKeys; };

struct Vec3 { float x = 0, y = 0, z = 0; };

/// A camera that takes the keys of a view across the picture, the front of the keyboard at its bottom.
struct Camera {
    Vec3 eye, right, up, forward;
    float tanX = 1, tanY = 1;
    float top = 10;   // the height of the notes' plane at the top of the picture
    float reach = 12; // up to where the panel, further back, still shows them at the top of the picture, lit and mirrored
    float focus = 10; // the distance of the notes' plane where they play
    float left = -2, right_ = 54; // what of the notes' plane is drawn, along the keyboard
    std::array<float, 16> viewProjection(float jitterX, float jitterY, float lensX, float lensY) const; // column major
    // Over a real piano (placedCamera): the picture's own projection, made from where its keys are seen.
    bool placed = false, mirrored = false; // mirrored: the camera's picture is (a selfie's), and every face turns the other way
    std::array<float, 16> projection {};
    float tilt = 0;           // radians: the notes' plane leans away about the line they play on
    float fadeFrom = 1e6f, fadeTo = 2e6f; // the heights the notes appear between
};
/// `below`: how much more is seen under the keyboard's front, for the hands (in white keys of the picture's height).
Camera makeCamera(const View& view, float pitch, int width, int height, float below = 0.0f);
/// The camera that films a real piano, from where its keys' corners are in the picture: false when they make no keyboard.
bool placedCamera(Camera& out, const pf::PianoPlacement& piano, int width, int height);
/// A camera as the leaning notes' own plane sees it, upright again: the notes are drawn with it, the keys with the other.
Camera leaning(const Camera& c);

/// A rounded box, as the shaders take it.
struct Box {
    float centre[3], kind;   // kind: 0 a white key, 1 a black one, 2 lacquer, 3 felt; a note: how long it is in all as it falls, -1 as it rises (it still grows)
    float half[3], radius;
    float colour[3], lit;    // a key: how much it glows; a note: its light
    float extra[4];          // a key: its fall (at its front); a note: seconds since its strike (-1: to come), its phase, how hard it is
                             // struck, 1 while it stands on its key (then how long ago it left it, below 0)
};
/// A line of light: a note, as what surrounds it sees it.
struct Light { float x, y0, y1, width; float colour[3], pad; };
/// What flies: a spark (drawn out along its way), a strike's flare, a mote, a shaft of light, a drop, a bubble, a petal
/// or a leaf (way: which way it points, how much it faces us), a ring (way: how flat, how thick), smoke, a star, a glow, a stroke of
/// lightning (standing on the keys, as a shaft), a splinter of ice (as a petal), a snowflake, a heart, a seed on its
/// parachute, a magic circle (as a ring), a blow as it is drawn (a jagged star), a piece of coloured paper; and in the places
/// (way: how far its wings, its tail or its bell have gone, which way it goes): a bird, a fish, a paper lantern, a jellyfish,
/// a balloon.
enum class SpriteKind { spark, flare, mote, shaft, drop, bubble, petal, leaf, ring, puff, star, glow, bolt, shard, flake, heart, seed, seal, impact, paper,
                        bird, fish, lantern, jelly, balloon };
struct Sprite { float position[3], size; float way[3], kind; float colour[3], seed; };

/// What a strike sends through the air and over the keys: a front that goes out from the line the notes play on, and its
/// colour. All of them go through the same air, where they bend and carry each other on; but two that run into each other
/// head on stay each on its side of where they met. `beside`: which ones those are, on its left and on its right (below 0:
/// none); `age` and `hard`: its strike's (air.frag.glsl).
struct Wave { float x, y, radius, strength; float colour[3], thick; float beside[2], age, hard; };
inline constexpr int kMaxWaves = 32;
/// Where one came from: its strike's place, seconds since, how hard, its colour.
struct WaveSource { float x, y, age, hard; Vec3 colour; std::uint32_t seed; };

/// What was struck lately, as the place behind hears it: where, how long ago, how hard (its chord with it), and whether it is
/// the one of its chord that speaks for all.
struct Struck { float x, age, hard; Vec3 colour; std::uint32_t seed; double at; bool lowest; };

/// The place behind the piano: a world of its own, with a depth of its own (place.cpp, place_*.frag.glsl), seen as through a
/// window. Its measures are about metres: x to the right, y up, z away. One stands at `eye`, looks along z turned by `turn`,
/// and sees `tall` of it (a tangent) from the foot of the window to its top; what is as high as the eye is at `level` of
/// that height (0 to 1).
struct Scenery {
    Vec3 eye { 0, 2, 0 };
    float tall = 0.8f, turn = 0.0f, level = 0.25f;
    float energy = 0.0f; // how much is being played, 0 to 1: it rises in a quarter of a second, falls in a few
    Vec3 flash;          // what bursts there, as one light on all of it
    float shown = 0.0f;  // how much of that light there is, 0 to 1
    bool abyss = false;  // it has no ground: what is far goes on under the horizon
    std::array<std::array<float, 4>, 16> happening {}; // what goes on in it now, each place's own (its shader says which)
    std::vector<Sprite> distant, nearby; // what flies there, behind all that is solid or in front: in the window's own measure
                                         // (its height is 1, x from its middle), their sizes below 0 (sprite.vert.glsl)
    void clear();
};

/// A hand of glass, as the shaders take it (hands.hpp): points and, with each, the flesh's radius there.
struct HandShape {
    using Point = std::array<float, 4>;
    std::array<std::array<Point, 4>, 5> fingers {}; // the thumb first; its root in the wrist, the others' the knuckle; then to the tip
    std::array<Point, 4> palm {};                   // where the bones of the palm leave the wrist, one a finger but the thumb
    std::array<Point, 4> arm {};                    // the forearm's two bones: at the wrist, at the elbow
    Point colour {};                                // and how much of it is there, 0 to 1
    std::array<Point, 5> light {};                  // a finger's: its colour's strength, seconds since its strike, how pressed
    Point back {};                                  // which way the back of the hand faces
    std::array<Point, 6> bounds {};                 // a sphere about each finger, and about the rest
};

struct Frame {
    std::array<HandShape, 2> hands; // left, right; nothing drawn of one that is not there
    std::vector<Box> boxes, notes;
    std::vector<Light> lights;
    std::vector<Sprite> sprites;
    std::vector<Wave> waves; // at most kMaxWaves
    std::vector<WaveSource> sources; // of all of them (not drawn: what happens where two meet is made from them)
    std::vector<Struck> struck;       // nor these
    Scenery scenery;
    Vec3 pulse;        // what was just struck, as one light on the whole place: its colour...
    float shock = 0;   // ...and its force, about 1 for a loud chord
    void clear();
};

inline constexpr int kMaxLights = 64;

/// What is where at an instant: from the notes alone, whatever was drawn before, so that a picture drawn live and
/// the same one drawn again for a video, slower and finer, show the same thing. `clock`: seconds, for what moves by
/// itself (the motes, the shimmer).
void buildFrame(Frame& out, const std::vector<Layer>& layers, double clock, const Look& look, const Camera& camera);

/// The notes of a MIDI file as they are played: the parts `partOn` lets (none given: all but the percussion),
/// `transpose` semitones up. A hand per part when there are two (a piano's staves), a likely one when there are more, else unknown.
std::vector<pf::StageNote> notesOf(const MidiSequence& sequence, const std::function<bool(int)>& partOn = {}, int transpose = 0);

/// A note's colour, by the look's mode of colouring.
Vec3 colourOf(const Note& n, const Look& look);

Vec3 hsv(float hue, float saturation, float value) noexcept; // to linear light

} // namespace pf::stage
