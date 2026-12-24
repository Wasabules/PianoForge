// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "stage_channel.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace pf {

/// A film of the 3D piano to be made (pianoforge-stage --job file): what PianoForge writes down for its stage, both of the same
/// build. The pictures are those of the window, one by one, each waited for.
struct StageFilm {
    /// What is behind the notes and the piano: the mood's place; nothing, in a file that says so (ProRes 4444, for a video
    /// editor); or one colour that an editor takes away, or adds as light (the black one, "screen").
    enum Behind : std::uint32_t { place, transparent, green, blue, black };
    static constexpr const char* kBehind[] = { "place", "transparent", "green", "blue", "black" };

    std::uint32_t width = 1920, height = 1080, fps = 60, behind = place;
    std::uint32_t samples = 1;  // pictures averaged into each: from 2 on, what moves is a little blurred, as a camera's would be
    std::uint32_t reserved = 0;
    double begin = -2.0;        // where the music is at the first picture, in its seconds (under 0: it has not begun)
    double speed = 1.0;         // how fast it goes, as the player's
    double seconds = 10.0;      // how long the film is
    double fadeIn = 0.0, fadeOut = 0.0; // of the pictures and of the sound, from and to nothing
    float soundOfVideo = 0.0f;  // how loud the sound of the video behind is, if the mood brings one (1: as it is)
    float soundOfPiano = 1.0f;
    char file[1024] {};         // the film (UTF-8, whole path)
    char sound[1024] {};        // the piano's sound, whose first instant is the music's, or nothing
    char card[128] {};          // the graphics card, or nothing: any
    StageLook look;
    std::vector<StageNote> notes;
};

/// To a file and back: false when it cannot be written, or is no such thing, or another version's.
bool writeFilm(const std::string& path, const StageFilm& film);
bool readFilm(const std::string& path, StageFilm& film);

} // namespace pf
