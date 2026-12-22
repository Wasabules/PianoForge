// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace pf::app {

/// The improvising engines there are. An engine is a folder with an improviser.json (improvisers/README.md): a program
/// PianoForge runs beside itself, which writes piano music as it is asked. None is part of the application: the list is
/// read from the folders each time, PianoForge's own (improvisers/ in the repository, beside the executable once
/// installed) and the user's (<data>/engines), so engines come and go without a change here.
struct ImproviserInfo {
    juce::String id, name, description, author, homepage, license, licenseUrl;
    bool commercial = true;     // its licence allows commercial use
    juce::File folder;
    juce::StringArray run;      // the command, before {python}, {here} and {files} are filled in
    bool needsStart = false;    // it only continues something
    bool density = false, loudness = false, variety = false; // the settings it follows
    bool ending = false;        // it can bring a piece to its end
    bool userAdded = false;     // from <data>/engines
    bool installable = false;   // it has something to download first
    double downloadSize = 0.0;  // of its files, in bytes (its Python packages come on top)
    juce::StringArray sources;  // the sites its files come from
    bool ready = false;         // nothing to install, or installed
    juce::StringArray command;  // ready: what to run
};

class Improvisers {
public:
    static constexpr int kProtocol = 1;

    /// PianoForge's own engines (a folder with lib/ and manage.py), or none.
    static juce::File ownFolder();
    /// Models, Python environments and the user's engines: PIANOFORGE_IMPROVISERS_DATA, else the user's data folder
    /// (as manage.py's data_folder).
    static juce::File dataFolder();
    static juce::File userEngines() { return dataFolder().getChildFile("engines"); }

    /// The engines, by name; what is wrong with a folder's improviser.json in `problems`.
    static std::vector<ImproviserInfo> scan(juce::StringArray* problems = nullptr);
    /// Reads one folder's.
    static bool read(const juce::File& folder, bool userAdded, ImproviserInfo& info, juce::String& problem);

    /// The system's Python (3.11 or later), as a command; empty when there is none. Looked up once.
    static juce::StringArray python();
    /// manage.py's command line: install or remove.
    static juce::StringArray manage(const juce::String& action, const juce::String& id);
    static juce::StringPairArray environment(); // for an engine: the path of its library
};

} // namespace pf::app
