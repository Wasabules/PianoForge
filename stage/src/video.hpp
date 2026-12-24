// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace pf::stage {

/// What a video file is, as ffprobe says it.
struct VideoIs {
    int width = 0, height = 0;     // as it is seen: turned as the telephone was held, its points square
    double fps = 0.0, seconds = 0.0; // (0 seconds: it does not say)
    bool sound = false;
    std::string matrix;            // how its colours are written, when it says
};
/// False when it is none, or FFmpeg is not there: `error` says which.
bool videoIs(const std::string& path, VideoIs& out, std::string& error);

/// What FFmpeg is asked, before the name of a file that came from anywhere: to open that file and no other, nor any address. (A
/// playlist is a video too, for it, and may name whatever it likes.)
#define PF_ONLY_THIS_FILE "-protocol_whitelist", "file"

/// The pictures of a video, read by FFmpeg beside this program a few ahead of the one shown.
class Video {
public:
    /// `wide`, `tall`: no larger than that. `patient`: at() waits for the very picture asked for (a film being made).
    Video(std::string path, int wide, int tall, bool patient);
    ~Video();
    Video(const Video&) = delete;
    Video& operator=(const Video&) = delete;

    /// The picture to show `at` seconds after its beginning (`loops`: it begins again at its end; else its last one stays), BGRA,
    /// its top row first: a new one, or nothing when the one shown last is still right, or the next is late. An instant that is
    /// not soon after the last (the music was wound back) has FFmpeg begin again from there, a tenth of a second or two.
    const std::uint8_t* at(double seconds, bool loops);
    int width() const noexcept;
    int height() const noexcept;
    /// Why there is none, or nothing.
    std::string trouble() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace pf::stage
