// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "AudioExport.h"
#include "SampleBank.h"
#include "Tone.h"

#include <pianoforge/engine.hpp>
#include <pianoforge/modal_engine.hpp>
#include <pianoforge/modal_profile.hpp>
#include <pianoforge/room.hpp>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

namespace pf::app {

/// Renders a MIDI sequence (timestamps in seconds) through `engine` (prepared here) at `sampleRate`, at unity gain,
/// followed by a tail. `progress` (0 to 1) and `cancel` may be null; cancelled, the rest is left silent.
juce::AudioBuffer<float> renderWith(pf::Engine& engine, const juce::MidiMessageSequence& sequence, double sampleRate,
                                    double tailSeconds, std::atomic<float>* progress = nullptr,
                                    const std::atomic<bool>* cancel = nullptr);

/// Renders a MIDI sequence (timestamps in seconds) through a reference player on `bank`, at `sampleRate`, exactly
/// as the listening lab plays it (same engine, same settings), followed by a tail.
juce::AudioBuffer<float> renderSequence(const juce::MidiMessageSequence& sequence, std::shared_ptr<const SampleBank> bank,
                                        double sampleRate, float restrikeFadeSeconds, bool playWholeTake,
                                        double tailSeconds = 4.0, std::atomic<float>* progress = nullptr,
                                        const std::atomic<bool>* cancel = nullptr);

/// The same through the modal engine on `profile`, with `settings` (those of the engine heard live, for a take).
juce::AudioBuffer<float> renderSequenceModal(const juce::MidiMessageSequence& sequence,
                                             std::shared_ptr<const pf::ModalProfile> profile, double sampleRate,
                                             const pf::ModalEngine::Settings& settings, double tailSeconds = 4.0,
                                             std::atomic<float>* progress = nullptr, const std::atomic<bool>* cancel = nullptr);

/// Adds the room to a rendered buffer (when `settings` has it on, or is on headphones), as the audio host does live. The modulation's
/// phases start from zero here, so the result is the same room, not the same samples.
void applyRoom(juce::AudioBuffer<float>& audio, const pf::Room::Settings& settings, double sampleRate);
/// The output limiter, as live (nothing when it is off).
void applyLimiter(juce::AudioBuffer<float>& audio, bool enabled, double sampleRate);

/// Writes a 32-bit float WAV file (creating the folder when needed).
juce::Result writeWav(const juce::AudioBuffer<float>& audio, double sampleRate, const juce::File& file);

/// A sequence rendered to a sound file as it is heard live: the engine and its settings, the room, the reverb, the
/// tone, the limiter. For a take, and for the MIDI file of the player (Export).
struct SoundRender {
    juce::MidiMessageSequence sequence;                // timestamps in seconds
    double sampleRate = 48000.0;
    std::shared_ptr<const pf::ModalProfile> profile;   // the modal engine on this profile...
    pf::ModalEngine::Settings settings;
    std::shared_ptr<const SampleBank> bank;            // ...or, without one, the reference player on this bank
    float restrikeFadeSeconds = 0.0f;
    bool playWholeTake = false;
    pf::Room::Settings room;
    OutputTone tone;
    bool limiter = true;
    float gain = 1.0f;       // before the limiter
    bool fullLevel = false;  // instead of the gain and the limiter: the highest peak at kFullLevelDb, the dynamics whole
    SoundFormat format = SoundFormat::wavFloat;
    juce::File target;

    static constexpr float kFullLevelDb = -1.0f;
};
/// Any thread but the audio one; blocking. `progress` (0 to 1) and `cancel` may be null. A failure or a cancellation
/// leaves no unfinished file.
juce::Result renderToFile(const SoundRender& job, std::atomic<float>* progress = nullptr, const std::atomic<bool>* cancel = nullptr);

/// Renders a standard MIDI file through the reference player, or the modal engine with --engine modal (its profile,
/// modal-profile.bin, is next to the corpus passes):
///   PianoForge --render <file.mid> <out.wav> <folder of one corpus pass> [restrike fade in s] [--engine modal]
/// Output at the corpus sample rate, with a 4 s tail after the last event.
int runOfflineRender(const juce::StringArray& arguments);

} // namespace pf::app
