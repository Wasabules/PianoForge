// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "stage_lights.hpp"

#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace pf {

/// The moods of the 3D piano, by the names they have in writing (stage/src/scene.hpp, Mood, in its order).
inline constexpr const char* kStageMoodNames[] = { "glass", "water", "fire", "nature", "cosmos", "storm", "ice", "gold", "neon", "blossom",
                                                   "summer", "festival", "comet", "tide", "magic", "aura", "concert", "tiles" };
inline constexpr int kStageMoods = (int) std::size(kStageMoodNames);
inline constexpr int kStageTiles = kStageMoods - 1; // the plainest: nothing flies there, and what is behind is a panel of lanes

/// What may fly instead of what a mood throws up.
inline constexpr const char* kStageMoodShapes[] = { "own", "spark", "drop", "bubble", "petal", "leaf", "star", "glow", "snowflake", "splinter", "heart", "seed", "paper", "lantern", "bird", "fish", "jellyfish" };

/// What is changed of one of the stage's moods: every number a mood can be tuned by. As it is made here, it changes nothing:
/// a mood is one of the stage's (what its notes are made of, its laws, its shaders) and this. Most are shares of what that mood
/// does, in hundredths, so that they mean the same thing in all of them.
struct StageMood {
    // What flies: thrown by a strike, left behind by a note.
    float flies = -1;     // as in which mood it goes (its movements, its shapes); -1: this one's
    float shape = 0;      // of what shape (kStageMoodShapes); 0: that mood's
    float thrown = 100;   // how much of it a strike throws
    float trail = 100;    // how much of it the notes leave
    float size = 100;     // how large
    float reach = 100;    // how far it is thrown
    float life = 100;     // how long it stays in the air, slower as it is longer
    float tint = 0;       // how much of a colour of its own...
    float tintHue = 45;   // ...which one, in degrees...
    float tintPale = 20;  // ...and how pale
    // What drifts in the air by itself.
    float airShape = 0;
    float air = 100;
    float airSize = 100;
    float airPace = 100;
    // The waves of the strikes.
    float waveForce = 100;
    float waveWide = 100;
    float waveSpeed = 100;
    float waveLife = 100;
    float waveMeet = 100; // what leaps up where two of them meet
    // The place behind the piano.
    float place = -1;     // -1 the mood's; 0 none, a plain panel; that of another mood; kPicture, kShader, kVideo: one of its own
    float placeLight = 100;
    float placeColour = 100;
    float placeHue = 0;
    float placePace = 100;
    float placeBlur = 0;
    float eyeHigh = 3;    // (where one stands in one of its own: how high, in metres...
    float horizon = 30;   // ...at what height of the window the horizon is, in hundredths...
    float seen = 80;      // ...how much of it is seen from the window's foot to its top, a tangent in hundredths...
    float wander = 100;   // ...and how much one moves)
    // A video there: a wood fire that goes round and round, or a clip in step with the piece.
    float videoFollows = 0; // 0: it plays by itself, and begins again; 1: it is where the music is, waits with it and goes back with it
    float videoStart = 0;   // the second of it that the piece begins at (or that it begins from, by itself)
    float videoSpeed = 100; // how fast it goes: to the hundredth, since a file and a record are seldom exactly at the same tempo
    // The lights and the colours.
    float light = 100;    // of the notes
    float bloom = 100;
    float mirror = 100;   // the polish of the keys and of the panel
    float colours = 0;    // of the two hands: 0 those of the stream look, 1 these
    float hueLeft = 217;
    float hueRight = 25;
    float saturation = 90;
    StageLight lamp;      // its lamps; `own` at 0: those of the mood; and those chosen for all the moods go before either

    static constexpr float kPicture = 100, kShader = 101, kVideo = 102; // (of `place`)
    bool operator==(const StageMood&) const = default;
};

/// How a number is written and shown.
struct StageMoodNumber {
    enum Kind { share, degrees, metres, mood, shape, place, yes, seconds, exact }; // exact: a share, to its hundredth
    const char* key;            // in the file
    float StageMood::*of;
    float low, high;
    Kind kind;
    const char *part, *label, *help; // on the panel: under which heading, its name, what it does
};
inline constexpr StageMoodNumber kStageMoodNumbers[] = {
    { "flies", &StageMood::flies, -1, kStageMoods - 1, StageMoodNumber::mood, "What flies", "Moves as in", "Whose movements they have: the embers of the fire, which rise and waver, the petals of the blossom, which fall turning, the stars of the comet, which hang there" },
    { "shape", &StageMood::shape, 0, (float) std::size(kStageMoodShapes) - 1, StageMoodNumber::shape, "What flies", "Shape", "What a strike throws up and the notes leave behind: sparks, petals, bubbles, stars..." },
    { "thrown", &StageMood::thrown, 0, 400, StageMoodNumber::share, "What flies", "At the strike", "How much of it each strike throws up" },
    { "trail", &StageMood::trail, 0, 400, StageMoodNumber::share, "What flies", "From the notes", "How much of it the notes leave behind on their way" },
    { "size", &StageMood::size, 25, 400, StageMoodNumber::share, "What flies", "Size", "How large each is" },
    { "reach", &StageMood::reach, 20, 300, StageMoodNumber::share, "What flies", "How far", "How hard it is thrown: close to the key, or all over the picture" },
    { "life", &StageMood::life, 30, 250, StageMoodNumber::share, "What flies", "How long", "How long it stays in the air: more, and it goes slowly" },
    { "tint", &StageMood::tint, 0, 100, StageMoodNumber::share, "What flies", "Own colour", "How much of a colour of its own it has, instead of the mood's and the notes'" },
    { "tint-hue", &StageMood::tintHue, 0, 360, StageMoodNumber::degrees, "What flies", "Which one", "That colour" },
    { "tint-pale", &StageMood::tintPale, 0, 100, StageMoodNumber::share, "What flies", "How pale", "From that colour at its deepest to white" },
    { "air-shape", &StageMood::airShape, 0, (float) std::size(kStageMoodShapes) - 1, StageMoodNumber::shape, "What drifts in the air", "Shape", "What drifts through the picture by itself: snow, petals, bubbles, fireflies..." },
    { "air", &StageMood::air, 0, 400, StageMoodNumber::share, "What drifts in the air", "How much", "How much of it there is. At 0, none" },
    { "air-size", &StageMood::airSize, 25, 400, StageMoodNumber::share, "What drifts in the air", "Size", "How large each is" },
    { "air-pace", &StageMood::airPace, 0, 300, StageMoodNumber::share, "What drifts in the air", "Pace", "How fast it goes" },
    { "wave-force", &StageMood::waveForce, 0, 300, StageMoodNumber::share, "Waves of the strikes", "Force", "How strong they are, and how much they bend what they go through. At 0, none" },
    { "wave-wide", &StageMood::waveWide, 30, 300, StageMoodNumber::share, "Waves of the strikes", "Thickness", "How thick a front is" },
    { "wave-speed", &StageMood::waveSpeed, 25, 250, StageMoodNumber::share, "Waves of the strikes", "Speed", "How fast, and so how far they go" },
    { "wave-life", &StageMood::waveLife, 30, 250, StageMoodNumber::share, "Waves of the strikes", "How long", "How long they last" },
    { "wave-meet", &StageMood::waveMeet, 0, 400, StageMoodNumber::share, "Waves of the strikes", "Where they meet", "How much leaps up where two of them run into each other" },
    { "place", &StageMood::place, -1, StageMood::kVideo, StageMoodNumber::place, "The place behind", "Place", "What is seen behind the piano: the mood's own place, that of another one, a plain panel, a picture or a video of yours, or a place that you programmed" },
    { "place-light", &StageMood::placeLight, 0, 200, StageMoodNumber::share, "The place behind", "Brightness", "How bright it is" },
    { "place-colour", &StageMood::placeColour, 0, 200, StageMoodNumber::share, "The place behind", "Colour", "How much colour it has: at 0 it is black and white" },
    { "place-hue", &StageMood::placeHue, -180, 180, StageMoodNumber::degrees, "The place behind", "Turned", "Turns all its colours: a red sea, a green sky" },
    { "place-pace", &StageMood::placePace, 0, 300, StageMoodNumber::share, "The place behind", "Pace", "How fast all moves in it. At 0 it stands still" },
    { "place-blur", &StageMood::placeBlur, 0, 100, StageMoodNumber::share, "The place behind", "Blur", "Out of focus, as behind somebody in a portrait: the notes stand out" },
    { "eye", &StageMood::eyeHigh, 0, 300, StageMoodNumber::metres, "The place behind", "Eye", "In a place you programmed: how high one stands, in metres" },
    { "horizon", &StageMood::horizon, 0, 100, StageMoodNumber::share, "The place behind", "Horizon", "In a place you programmed: at what height of the picture its horizon is" },
    { "seen", &StageMood::seen, 20, 200, StageMoodNumber::share, "The place behind", "Seen", "In a place you programmed: how much of it is seen, from a long lens to a wide one" },
    { "wander", &StageMood::wander, 0, 300, StageMoodNumber::share, "The place behind", "Wandering", "In a picture, a video or a place of yours: how much the camera wanders by itself" },
    { "video-follows", &StageMood::videoFollows, 0, 1, StageMoodNumber::yes, "The place behind", "With the piece", "Of a video of yours. No: it plays by itself, and begins again at its end. Yes: it follows the piece, waits when it waits, goes back when it goes back" },
    { "video-start", &StageMood::videoStart, -600, 3600, StageMoodNumber::seconds, "The place behind", "Begins at", "Of a video of yours: which second of it the piece begins at. Under 0, the piece begins first" },
    { "video-speed", &StageMood::videoSpeed, 25, 400, StageMoodNumber::exact, "The place behind", "Its speed", "Of a video of yours: how fast it goes, to keep in step with a piece that is a little faster or slower" },
    { "light", &StageMood::light, 0, 250, StageMoodNumber::share, "Lights and colours", "Notes", "How bright the notes are in this mood" },
    { "bloom", &StageMood::bloom, 0, 250, StageMoodNumber::share, "Lights and colours", "Bloom", "How much the lights spill over what is around them" },
    { "mirror", &StageMood::mirror, 0, 200, StageMoodNumber::share, "Lights and colours", "Polish", "How much the keys and the panel reflect" },
    { "colours", &StageMood::colours, 0, 1, StageMoodNumber::yes, "Lights and colours", "Colours of its own", "No: the notes have the colours of the stream look, the same in every mood. Yes: a colour for each hand, in this one" },
    { "left", &StageMood::hueLeft, 0, 360, StageMoodNumber::degrees, "Lights and colours", "Left hand", "The left hand's colour" },
    { "right", &StageMood::hueRight, 0, 360, StageMoodNumber::degrees, "Lights and colours", "Right hand", "The right hand's colour" },
    { "saturation", &StageMood::saturation, 0, 100, StageMoodNumber::share, "Lights and colours", "Saturation", "How deep these two are" },
};

/// A mood of the 3D piano as the channel carries it: which one it is, how it is tuned, what files it brings.
struct StageMoodTuned {
    std::uint32_t id = 0;     // two moods made from the same one are two; 0: the stage's own
    StageMood to;
    char place[480] {};       // the file of the place it programs (place.glsl)...
    char picture[480] {};     // ...and that of its picture (binary PPM), or of its video, or nothing
    bool operator==(const StageMoodTuned&) const = default;
};

/// A mood in writing (mood.txt), as people make them, keep them and send them to each other:
///
///     # what follows a # is for who reads
///     name = Rain on the city
///     base = neon
///     air = 240
///     lamp = 56/36,0,300,4,-36,56,0,70,0
///
/// a line each; what is not there stays as it is in the mood it is made from.
struct StageMoodFile {
    std::string name, author, licence, about;
    std::string video;                 // where one's own video is, on this computer: it stays there, and is never sent with the mood
    int base = 0;                      // of kStageMoodNames
    StageMood to;
    std::vector<std::string> strange;  // the lines that say nothing known here (from a later version, or misspelt)
};
/// False when it is not one, `error` saying why. Whatever it says, each number ends up within its limits.
bool moodFrom(const std::string& text, StageMoodFile& out, std::string& error);
std::string textOf(const StageMoodFile& mood);
/// The same, of the numbers alone, on one line (for settings): thrown=150; tint=40
std::string textOf(const StageMood& to);
bool numbersFrom(const std::string& text, StageMood& out);

/// Whether a place somebody programmed may be tried at all: what is wrong with it, or nothing. (What it may do is what a
/// fragment shader can: colour the points of a picture. This keeps out what is no such text.)
std::string troubleInPlace(const std::string& glsl);

} // namespace pf
