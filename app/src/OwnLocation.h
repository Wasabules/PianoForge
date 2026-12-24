// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>

namespace pf::app {

/// The folder of the program that runs: what is installed with it (the 3D piano's program, the MIDI library, the moods'
/// gallery, the autopilot's engines) is found from there.
/// On Linux JUCE has it from dladdr, which gives a program back the name it was started by: typed in a terminal,
/// `pianoforge` became <the current folder>/pianoforge, and nothing was found beside it (0.2.0: the 3D piano black, "not
/// beside PianoForge"). The kernel knows the file itself, whatever it was called by, through a symbolic link too, and says
/// the folder still right once an update has replaced it.
inline juce::File executableFolder()
{
#if JUCE_LINUX
    static const juce::File self = juce::File("/proc/self/exe").getLinkedTarget();
    if (self != juce::File("/proc/self/exe"))
        return self.getParentDirectory();
#endif
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
}

} // namespace pf::app
