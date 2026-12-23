// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/stage_film.hpp>

#include <string>

namespace pf::stage {

/// Makes a film of the 3D piano, picture after picture, none missing however long each takes, FFmpeg writing them and the sound.
/// What goes on is said on the standard output, a line each, for who started this program:
///   with h264_nvenc         what writes it
///   picture 120 of 7200     a few times a second
///   done                    the file is there, whole (it is written beside it, `.part`, until then)
///   wrong the disk is full  it is not
/// What the program ends with: 0 when it is done.
int makeFilm(const pf::StageFilm& film);

/// What there is on this computer to make one: `ffmpeg <where>` and `h264 <the encoder>`, or `none`.
int filmTools();

/// Whether a file is a video: `video <width> <height> <pictures a second> <seconds> <sound|silent>`, or `wrong <why>`.
int filmLooksAt(const std::string& path);

} // namespace pf::stage
