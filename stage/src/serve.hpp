// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <string>

namespace pf::stage {

/// Draws what PianoForge plays, live, for who asks (pianoforge/stage_channel.hpp): a picture to each demand. Returns
/// when nobody has asked for a few seconds, or PianoForge is gone; the program's exit code.
int serve(const std::string& card);

} // namespace pf::stage
