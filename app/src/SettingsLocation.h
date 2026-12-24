// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_data_structures/juce_data_structures.h>

namespace pf::app {

/// Where the application keeps its settings (PianoForge.settings), for the application, its test aids and the plugin
/// (which plays the application's corpus) alike:
/// - Windows: %APPDATA%\PianoForge;
/// - macOS: ~/Library/Application Support/PianoForge;
/// - Linux: $XDG_CONFIG_HOME/PianoForge, ~/.config/PianoForge by default (JUCE's own choice there is ~/PianoForge, a
///   folder in sight in the home folder; an absolute folder name replaces it).
#if JUCE_LINUX || JUCE_BSD
/// JUCE does not look at the environment's XDG_CONFIG_HOME, only at a file of the desktop's (user-dirs.dirs), and up to 0.2.0
/// PianoForge's settings were in ~/.config whatever it said. So settings that are there already, and not where it says, stay
/// where they are: nobody loses theirs by an update, and the plugin in a host that is a Flatpak (whose XDG_CONFIG_HOME is a
/// folder of its own) still finds the application's.
inline juce::File settingsFolder(const juce::File& usual, const juce::String& given)
{
    if (!juce::File::isAbsolutePath(given)) // (the specification: a relative one is to be ignored)
        return usual;
    const auto asked = juce::File(given).getChildFile("PianoForge");
    const auto holds = [](const juce::File& f) { return f.getChildFile("PianoForge.settings").existsAsFile(); };
    return holds(usual) && !holds(asked) ? usual : asked;
}

inline juce::File settingsFolder()
{
    return settingsFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("PianoForge"),
                          juce::SystemStats::getEnvironmentVariable("XDG_CONFIG_HOME", {}));
}
#endif

inline juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "PianoForge";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
#if JUCE_LINUX || JUCE_BSD
    o.folderName = settingsFolder().getFullPathName();
#else
    o.folderName = "PianoForge";
#endif
    return o;
}

} // namespace pf::app
