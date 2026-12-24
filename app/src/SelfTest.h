// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>

namespace pf::app {

/// Headless check of the reference player:
///   PianoForge --selftest <folder of one corpus pass> <report file>
/// Returns 0 when every check passes.
int runSelfTest(const juce::StringArray& arguments);

/// `--moods-check`: that part of it which looks at the 3D piano's moods, alone (it needs no corpus and no sound: a ctest).
int runMoodsCheck(const juce::StringArray& arguments);

/// `--parts-check`: what is installed with the application, found from wherever it was started and by whatever name (the 3D
/// piano's program, the MIDI library, the moods' gallery, the autopilot's engines), and where its settings are. A ctest, and
/// how each package is tried.
int runPartsCheck(const juce::StringArray& arguments);

} // namespace pf::app
