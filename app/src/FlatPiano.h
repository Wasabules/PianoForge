// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "StageProgram.h"
#include "StreamLook.h"

#include <juce_data_structures/juce_data_structures.h>

namespace pf::app {

/// The 2D piano: the keyboard that the OBS plugin draws, for PianoForge's own window, without OBS. The drawing is the stage's program
/// again (`--serve --flat`), on a channel of its own; it finds the music where the 3D piano's is said (Stage::poll says it whether or
/// not somebody watches), and its look is the stream look, read where OBS reads it.
class FlatPiano {
public:
    /// `alone`: no other PianoForge was there first (it would have the channels).
    FlatPiano(juce::PropertiesFile& s, StreamLook& l, bool alone) : settings(s), shared(l)
    {
        if (alone)
            link.open(pf::StageChannel::kFlat);
    }
    ~FlatPiano()
    {
        if (link.isOpen())
            link.appLeaves();
    }

    /// Message thread, ten times a second.
    void poll()
    {
        if (!link.isOpen())
            return;
        link.appIsHere();
        program.poll(settings.getValue("stageCard"));
    }

    StreamLook& look() noexcept { return shared; }
    pf::StageChannel& channel() noexcept { return link; }
    juce::String status() const { return program.status(); }

private:
    juce::PropertiesFile& settings;
    StreamLook& shared;
    pf::StageChannel link;
    StageProgram program { link, { "--serve", "--flat" }, "2D piano" };
};

} // namespace pf::app
