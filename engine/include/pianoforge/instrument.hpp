// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <utility>
#include <vector>

// What comes with the instrument, one list for every shell (the application, the plugin, the browser page, which gets it
// as JSON from its module): the rooms and the listening positions, the temperaments, the factory presets.

namespace pf {

/// The built-in rooms and listening positions.
struct RoomPreset {
    const char* name;
    float size, decay, brightness, width; // pf::Room::Settings' units
};

struct ListeningPosition {
    const char* name;
    float distance; // m from the piano
};

// size: 60 m3 at 0, 40 000 m3 at 1, geometric; decay s (T60 at low frequencies); brightness; width.
inline constexpr std::array<RoomPreset, 5> kRoomPresets { {
    { "Studio", 0.14f, 0.6f, 0.60f, 0.8f },       // 150 m3
    { "Chamber", 0.50f, 1.4f, 0.55f, 1.0f },      // 1 600 m3
    { "Concert hall", 0.85f, 2.2f, 0.50f, 1.0f }, // 15 000 m3
    { "Large hall", 0.93f, 3.0f, 0.45f, 1.0f },   // 25 000 m3
    { "Cathedral", 1.0f, 5.5f, 0.35f, 1.0f },     // 40 000 m3
} };

inline constexpr std::array<ListeningPosition, 5> kListeningPositions { {
    { "At the keyboard", 1.0f },
    { "On stage", 3.0f },
    { "Front row", 6.0f },
    { "Middle of the hall", 12.0f },
    { "Back of the hall", 20.0f },
} };

inline constexpr int kDefaultRoomPreset = 2; // Concert hall
inline constexpr int kDefaultPosition = 0;   // at the keyboard

/// Historical temperaments, as offsets in cents against equal temperament from C (C, C#, D, ..., B), built from
/// their fifths: a pure fifth is 1.955 cents wider than an equal one, the Pythagorean comma is 23.46 cents and
/// the syntonic comma 21.51 cents.
struct Temperament {
    const char* name;
    std::array<double, 12> cents;
};

inline constexpr std::array<Temperament, 7> kTemperaments { {
    { "Equal temperament", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    // C-G-D-A and B-F# narrowed by a quarter of the Pythagorean comma, the other fifths pure.
    { "Werckmeister III", { 0, -9.775, -7.82, -5.865, -9.775, -1.955, -11.73, -3.91, -7.82, -11.73, -3.91, -7.82 } },
    // C-G-D-A-E narrowed by a quarter of the syntonic comma, F#-C# by the schisma, the others pure.
    { "Kirnberger III", { 0, -9.776, -6.843, -5.866, -13.686, -1.955, -9.776, -3.422, -7.821, -10.265, -3.911, -11.731 } },
    // F-C-G-D-A-E-B narrowed by a sixth of the Pythagorean comma, the others pure.
    { "Vallotti", { 0, -5.865, -3.91, -1.955, -7.82, 1.955, -7.82, -1.955, -3.91, -5.865, 0, -9.775 } },
    // Every fifth narrowed by a quarter of the syntonic comma (pure major thirds), from Eb to G#.
    { "Quarter-comma meantone", { 0, -23.951, -6.843, 10.265, -13.686, 3.422, -20.529, -3.422, -27.373, -10.265, 6.843, -17.108 } },
    // Pure fifths from Eb to G#.
    { "Pythagorean", { 0, 13.685, 3.91, -5.865, 7.82, -1.955, 11.73, 1.955, 15.64, 5.865, -3.91, 9.775 } },
    // Five-limit just intonation of the major key.
    { "Just intonation", { 0, 11.731, 3.91, 15.641, -13.686, -1.955, -9.776, 1.955, 13.686, -15.641, 17.596, -11.731 } },
} };

/// Offsets per pitch class (index note % 12, 0 = C) of a temperament on `root` (0 = C), with A at 0 cents: the
/// reference A4 keeps its frequency.
inline std::array<double, 12> pitchClassOffsets(const Temperament& t, int root) noexcept
{
    std::array<double, 12> out {};
    const auto at = [&](int pc) { return t.cents[(std::size_t) (((pc - root) % 12 + 12) % 12)]; };
    for (int pc = 0; pc < 12; ++pc)
        out[(std::size_t) pc] = at(pc) - at(9);
    return out;
}

/// A sound preset that comes with PianoForge. It sets the sound only (what the engine models, the voicing, the touch,
/// the tone, the reverb's levels, the room and the listening position): the tuning, the volume, the curves and the
/// engine chosen stay as they are. What it does not name goes back to its default (the sound as measured). The names
/// are the application's settings.
struct InstrumentPreset {
    const char* name;
    const char* description;
    std::vector<std::pair<const char*, double>> values;
};

// In the values, the choices are counted from 1. The rooms: 1 Studio, 2 Chamber, 3 Concert hall, 4 Large hall,
// 5 Cathedral; the listening positions: 1 at the keyboard (1 m), 2 on stage (3 m), 3 front row (6 m), 4 middle of the hall (12 m), 5 back (20 m).
inline const std::vector<InstrumentPreset>& instrumentPresets()
{
    static const std::vector<InstrumentPreset> presets {
        { "As measured", "The instrument as recorded, heard from the keyboard in a concert hall: every setting at its default.",
          { { "roomModel", 2 } } },
        { "Concert hall, front row", "The same piano from the sixth metre: the hall around it, the lid open toward you.",
          { { "roomModel", 2 }, { "roomPreset", 3 }, { "roomPosition", 3 }, { "roomDistance", 6.0 } } },
        { "Soft and round", "Needled hammers, a gentler attack and a little less presence: a warm, rounded tone in a chamber.",
          { { "roomModel", 2 }, { "roomPreset", 2 }, { "voicingBassDb", -4.0 }, { "voicingMiddleDb", -6.0 }, { "voicingTrebleDb", -9.0 },
            { "attackSoftDb", -6.0 }, { "attackSoftMs", 50.0 }, { "tonePresenceDb", -2.0 } } },
        { "Softened (bright banks)", "For a bank recorded bright or close (Salamander): the treble's hammers needled hard, the "
                                     "attack and the presence tamed.",
          { { "roomModel", 2 }, { "voicingBassDb", -6.0 }, { "voicingMiddleDb", -8.0 }, { "voicingTrebleDb", -10.0 },
            { "attackSoftDb", -4.0 }, { "tonePresenceDb", -1.5 } } },
        { "Bright and present", "Harder hammers, more presence and air, the dynamics a little closer: a piano that cuts through "
                                "a mix (pop, rock), in a studio.",
          { { "roomModel", 2 }, { "roomPreset", 1 }, { "voicingBassDb", 2.0 }, { "voicingMiddleDb", 3.0 }, { "voicingTrebleDb", 3.0 },
            { "tonePresenceDb", 2.0 }, { "toneAirDb", 2.0 }, { "dynamicRange", 0.8 }, { "sustainLength", 0.9 } } },
        { "Jazz club", "On the half stick, slightly soft hammers, a shorter sustain and quicker dampers, heard from the stage of "
                       "a small room.",
          { { "roomModel", 2 }, { "roomPreset", 2 }, { "roomPosition", 2 }, { "roomDistance", 3.0 }, { "lidOpen", 0.5 },
            { "voicingBassDb", -2.0 }, { "voicingMiddleDb", -3.0 }, { "voicingTrebleDb", -4.0 }, { "sustainLength", 0.85 },
            { "damperRate", 1.3 }, { "dynamicRange", 0.85 } } },
        { "Night practice", "Lid closed, soft hammers, the pianissimo brought close to the forte: even and quiet, for headphones "
                            "late at night.",
          { { "roomModel", 2 }, { "roomPreset", 1 }, { "lidOpen", 0.0 }, { "voicingBassDb", -3.0 }, { "voicingMiddleDb", -4.0 },
            { "voicingTrebleDb", -6.0 }, { "attackSoftDb", -4.0 }, { "dynamicRange", 0.6 } } },
        { "Stream", "Closer dynamics and a touch of presence and air, for listeners on small speakers (the application's "
                    "stream compressor goes further).",
          { { "roomModel", 2 }, { "roomPreset", 2 }, { "dynamicRange", 0.7 }, { "tonePresenceDb", 1.0 }, { "toneAirDb", 1.0 } } },
        { "Cathedral", "A vast stone space from the middle of the nave: a longer sustain and slower dampers to let it ring.",
          { { "roomModel", 2 }, { "roomPreset", 5 }, { "roomPosition", 4 }, { "roomDistance", 12.0 }, { "sustainLength", 1.15 },
            { "damperRate", 0.8 } } },
        { "Old upright", "Unisons out of tune, harder hammers, a short sustain and a closed lid: an old upright in a small room.",
          { { "roomModel", 2 }, { "roomPreset", 1 }, { "unisonSpread", 2.5 }, { "lidOpen", 0.0 }, { "voicingBassDb", 2.0 },
            { "voicingMiddleDb", 3.0 }, { "voicingTrebleDb", 2.0 }, { "sustainLength", 0.6 }, { "damperRate", 1.4 },
            { "toneBassDb", -2.0 }, { "tonePresenceDb", 2.0 } } },
    };
    return presets;
}

} // namespace pf
