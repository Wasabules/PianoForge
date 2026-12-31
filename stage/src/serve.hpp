// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/stage_channel.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pf::stage {

/// Draws what PianoForge plays, live, for who asks (pianoforge/stage_channel.hpp): a picture to each demand. Returns
/// when nobody has asked for a few seconds, or PianoForge is gone; the program's exit code.
int serve(const std::string& card);
/// The same for the flat keyboard, the "2D piano" window's (serve_flat.cpp).
int serveFlat(const std::string& card);

/// A piece drawn as that window shows it, to look at it and to time it.
struct FlatJob {
    std::vector<pf::StageNote> notes;
    int style = 0;            // one of the stream look's (pf::look::Style)...
    std::string look;         // ...and what is changed in it ("key=value" lines)
    std::string card;
    int width = 1920, height = 1080;
    double from = 0.0, seconds = 5.0, fps = 60.0;
    bool played = false;      // as if someone were playing it: nobody knows what comes
    bool transparent = false;
};
/// Each picture (BGRA) to `put`, which says whether to go on; the program's exit code.
int drawFlat(const FlatJob& job, const std::function<bool(const std::vector<std::uint8_t>&)>& put);

} // namespace pf::stage
