// SPDX-License-Identifier: AGPL-3.0-or-later

// The engine's C interface for WebAssembly: one modal engine and its room, driven from the AudioWorklet
// (web/site/worklet.js), on the browser's audio thread. Everything here runs on that thread: no lock, no wait.
//
// The profile arrives as bytes (the page never sends it to a server: the user picks the file, the browser keeps
// it): pf_alloc() a buffer, copy them in, pf_load_profile(), pf_free(). MIDI events queue up with pf_event() and
// take effect at the start of the next pf_render(), which writes pf_left() / pf_right(). A MIDI file (pf_midi_*)
// plays to the sample with them, through the engine's SequencePlayer, the lab's own.
//
// The sound's way is the application's (app/src/AudioHost.h): the engine, the room, beside it the convolution reverb on
// the sound before the room, the output's tone, the limiter. The same module renders a MIDI file faster than it plays
// (web/site/render-worker.js), and writes the instrument's tables for the page (pf_instrument()).
#include <pianoforge/convolver.hpp>
#include <pianoforge/instrument.hpp>
#include <pianoforge/midi_sequence.hpp>
#include <pianoforge/modal_engine.hpp>
#include <pianoforge/modal_profile.hpp>
#include <pianoforge/limiter.hpp>
#include <pianoforge/output_eq.hpp>
#include <pianoforge/piano_gestures.hpp>
#include <pianoforge/room.hpp>
#include <pianoforge/velocity_curve.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr int kMaxFrames = 1024;  // a render quantum is 128 frames today; room for larger ones
constexpr int kMaxEvents = 4608;  // per render: the keyboards', and a release of everything by the file player

pf::ModalEngine* g_engine = nullptr;
pf::Room* g_room = nullptr;
pf::Limiter* g_limiter = nullptr;
pf::SequencePlayer* g_player = nullptr;
pf::VelocityCurve g_curve;        // MIDI keyboards only (the on-screen keyboard plays its velocity as is)
float g_left[kMaxFrames], g_right[kMaxFrames];
pf::Event g_events[kMaxEvents];
int g_eventCount = 0;             // queued for the next render
int g_rendered = 0;               // the last render's, still in g_events
double g_rate = 48000.0;
std::string g_error;
std::string g_text;               // the last text handed to the page

pf::Convolver* g_reverb = nullptr; // on the engine's sound, before the room
float g_reverbLeft[kMaxFrames], g_reverbRight[kMaxFrames];
bool g_reverbOn = false, g_reverbRunning = false;
float g_wetDb = -12.0f, g_dryDb = 0.0f, g_wetNow = 0.0f, g_dryNow = 1.0f;
constexpr float kDryOffDb = -40.0f; // at or under it, the room is not heard beside the reverb (as in the application)

pf::OutputEq* g_eq = nullptr;
float g_bassDb = 0.0f, g_presenceDb = 0.0f, g_airDb = 0.0f;

pf::PianoGestures g_gestures;     // from the MIDI keyboards' notes
double g_gestureStart = 0.0;

/// The room's sound at `dry` and the reverb's at `wet`, each gliding there over the block.
void mixReverb(int frames, float wet, float dry)
{
    const float wetStep = (wet - g_wetNow) / (float) frames, dryStep = (dry - g_dryNow) / (float) frames;
    for (int i = 0; i < frames; ++i) {
        const float w = g_wetNow + wetStep * (float) (i + 1), d = g_dryNow + dryStep * (float) (i + 1);
        g_left[i] = d * g_left[i] + w * g_reverbLeft[i];
        g_right[i] = d * g_right[i] + w * g_reverbRight[i];
    }
    g_wetNow = wet;
    g_dryNow = dry;
}

} // namespace

extern "C" {

/// Creates the engine and the room at the context's rate. Returns 0.
int pf_init(int sampleRate)
{
    delete g_engine;
    delete g_room;
    delete g_player;
    delete g_limiter;
    delete g_reverb;
    delete g_eq;
    g_rate = sampleRate > 0 ? sampleRate : 48000.0;
    g_engine = new pf::ModalEngine();
    g_room = new pf::Room();
    g_player = new pf::SequencePlayer();
    g_engine->prepare(g_rate, kMaxFrames);
    g_room->prepare(g_rate);
    g_limiter = new pf::Limiter();
    g_limiter->prepare(g_rate);
    g_reverb = new pf::Convolver();
    g_eq = new pf::OutputEq();
    g_reverbRunning = false;
    g_wetNow = 0.0f;
    g_dryNow = 1.0f;
    g_eventCount = g_rendered = 0;
    return 0;
}

void* pf_alloc(int bytes)
{
    return bytes > 0 ? std::malloc((std::size_t) bytes) : nullptr;
}

void pf_free(void* p)
{
    std::free(p);
}

/// Parses a modal profile (the bytes of modal-profile.bin) and installs it. Returns 0, or 1 (pf_error() says why).
int pf_load_profile(const char* data, int size)
{
    if (g_engine == nullptr || data == nullptr || size <= 0) {
        g_error = "no engine or no data";
        return 1;
    }
    g_error.clear();
    auto profile = pf::parseModalProfile(std::vector<char>(data, data + size), "modal-profile.bin", g_error);
    if (profile == nullptr)
        return 1;
    g_engine->release(); // this thread is the audio thread: no other one to wait for
    g_engine->install(std::move(profile));
    g_engine->prepare(g_rate, kMaxFrames);
    return 0;
}

const char* pf_error()
{
    return g_error.c_str();
}

int pf_profile_notes()
{
    return g_engine != nullptr && g_engine->profile() != nullptr ? (int) g_engine->profile()->notes.size() : 0;
}

int pf_profile_layers()
{
    std::size_t layers = 0;
    if (g_engine != nullptr && g_engine->profile() != nullptr)
        for (const auto& n : g_engine->profile()->notes)
            layers = std::max(layers, n.layers.size());
    return (int) layers;
}

/// Queues a MIDI message for the next render; `curved`: from a MIDI keyboard, its note-on velocity goes through
/// the velocity curve.
void pf_event(int status, int data1, int data2, int curved)
{
    if (g_eventCount >= kMaxEvents)
        return;
    if (curved != 0 && (status & 0xF0) == 0x90 && data2 > 0)
        data2 = g_curve.map(data2);
    g_events[g_eventCount++] = { 0, (std::uint8_t) status, (std::uint8_t) (data1 & 0x7F), (std::uint8_t) (data2 & 0x7F) };
}

/// Renders `frames` (at most 1024) into pf_left() / pf_right(), the queued events first.
void pf_render(int frames)
{
    frames = std::clamp(frames, 0, kMaxFrames);
    std::fill(g_left, g_left + frames, 0.0f);
    std::fill(g_right, g_right + frames, 0.0f);
    g_rendered = 0;
    if (g_engine == nullptr || frames == 0)
        return;
    float* outputs[2] = { g_left, g_right };
    // The keyboards' events (offset 0) first, then the file's, in order: ascending offsets.
    g_eventCount += g_player->render(g_events + g_eventCount, kMaxEvents - g_eventCount, frames, g_rate);
    g_engine->process(outputs, 2, frames, g_events, g_eventCount);
    g_rendered = g_eventCount;
    g_eventCount = 0;
    // The reverb: the sound before the room. Once turned off, one more block, its level going down to none.
    const bool wanted = g_reverbOn && g_reverb->loaded(), reverb = wanted || (g_reverbRunning && g_reverb->loaded());
    if (reverb) {
        if (!g_reverbRunning)
            g_reverb->reset();
        std::copy(g_left, g_left + frames, g_reverbLeft);
        std::copy(g_right, g_right + frames, g_reverbRight);
        g_reverb->process(g_reverbLeft, g_reverbRight, frames);
    }
    g_room->process(g_left, g_right, frames);
    if (reverb)
        mixReverb(frames, wanted ? std::pow(10.0f, g_wetDb / 20.0f) : 0.0f,
                  !wanted ? 1.0f : g_dryDb <= kDryOffDb ? 0.0f : std::pow(10.0f, g_dryDb / 20.0f));
    g_reverbRunning = wanted;
    g_eq->update(g_rate, g_bassDb, g_presenceDb, g_airDb);
    g_eq->process(g_left, g_right, frames);
    g_limiter->process(g_left, g_right, frames); // nothing over -1 dBFS
}

float* pf_left()
{
    return g_left;
}

float* pf_right()
{
    return g_right;
}

/// The events the last pf_render() played, whatever they came from (8 bytes each: the offset in its frames, a 32-bit
/// integer, the status, two data bytes, and one unused), and how many: what a take is made of.
const pf::Event* pf_events() { return g_events; }
int pf_event_count() { return g_rendered; }

void pf_all_sound_off()
{
    if (g_engine != nullptr)
        g_engine->allSoundOff();
    if (g_reverb != nullptr && g_reverb->loaded())
        g_reverb->reset();
}

/// How long the sound goes on once the last note has ended (s): the strings, then the room or the reverb.
double pf_tail_seconds()
{
    if (g_room == nullptr)
        return 0.0;
    const double room = g_room->settings().enabled ? g_room->tailSeconds() : 0.0;
    const double reverb = g_reverbOn && g_reverb->loaded() ? g_reverb->frames() / g_rate : 0.0;
    return 4.0 + std::max(room, reverb);
}

// ---- Settings ----

void pf_set_volume_db(float db)
{
    if (g_engine != nullptr)
        g_engine->outputGain = std::pow(10.0f, std::clamp(db, -60.0f, 24.0f) / 20.0f);
}

/// 0 soundboard, 1 attack residual, 2 sympathetic resonance, 3 held keys resonate, 4 pedal catches releases,
/// 5 release noise.
void pf_set_option(int option, int on)
{
    if (g_engine == nullptr)
        return;
    const bool v = on != 0;
    switch (option) {
    case 0: g_engine->bodyEnabled = v; break;
    case 1: g_engine->residualEnabled = v; break;
    case 2: g_engine->sympatheticEnabled = v; break;
    case 3: g_engine->heldKeysResonate = v; break;
    case 4: g_engine->pedalCatch = v; break;
    case 5: g_engine->releaseNoiseEnabled = v; break;
    default: break;
    }
}

void pf_set_sympathetic_db(float db)
{
    if (g_engine != nullptr)
        g_engine->sympatheticGain = std::pow(10.0f, std::clamp(db, -40.0f, 12.0f) / 20.0f);
}

/// The strings of each unison detuned by this much against the measured (1; 0: perfect unison; up to 4).
void pf_set_unison(float spread)
{
    if (g_engine != nullptr)
        g_engine->unisonSpread = std::clamp(spread, 0.0f, 4.0f);
}

/// A re-strike: the share of the string's vibration energy the hammer absorbs (0: the strikes add exactly).
void pf_set_restrike_absorption(float share)
{
    if (g_engine != nullptr)
        g_engine->restrikeAbsorption = std::clamp(share, 0.0f, 0.95f);
}

/// The reference A4, and a temperament (its place in pf::kTemperaments; 0: equal) on a root (0 = C to 11 = B).
void pf_set_tuning(float a4, int temperament, int root)
{
    if (g_engine == nullptr)
        return;
    g_engine->referenceA4 = std::clamp(a4, 400.0f, 480.0f);
    const auto offsets = pf::pitchClassOffsets(pf::kTemperaments[(std::size_t) std::clamp(temperament, 0, (int) pf::kTemperaments.size() - 1)],
                                               std::clamp(root, 0, 11));
    for (std::size_t c = 0; c < offsets.size(); ++c)
        g_engine->pitchClassCents[c] = (float) offsets[c];
    g_engine->tuningVersion.fetch_add(1);
}

/// The voicing, the hammers needled or hardened per register (dB in the bass, the middle and the treble; the share that
/// follows the velocity; the partial it starts from): see ModalEngine::voicingBassDb.
void pf_set_voicing(float bassDb, float middleDb, float trebleDb, float velocity, float corner)
{
    if (g_engine == nullptr)
        return;
    g_engine->voicingBassDb = std::clamp(bassDb, -24.0f, 24.0f);
    g_engine->voicingMiddleDb = std::clamp(middleDb, -24.0f, 24.0f);
    g_engine->voicingTrebleDb = std::clamp(trebleDb, -24.0f, 24.0f);
    g_engine->voicingVelocity = std::clamp(velocity, 0.0f, 1.0f);
    g_engine->voicingCorner = std::clamp(corner, 1.0f, 16.0f);
}

/// The touch and the resonance (1, 1, 1, 0 dB, 40 ms, 1: as measured): see ModalEngine::dynamicRange.
void pf_set_touch(float dynamicRange, float sustainLength, float damperRate, float attackDb, float attackMs, float lidOpen)
{
    if (g_engine == nullptr)
        return;
    g_engine->dynamicRange = std::clamp(dynamicRange, 0.0f, 2.0f);
    g_engine->sustainLength = std::clamp(sustainLength, 0.1f, 8.0f);
    g_engine->damperRate = std::clamp(damperRate, 0.1f, 10.0f);
    g_engine->attackSoftDb = std::clamp(attackDb, -24.0f, 12.0f);
    g_engine->attackSoftMs = std::clamp(attackMs, 5.0f, 300.0f);
    g_engine->lidOpen = std::clamp(lidOpen, 0.0f, 1.0f);
}

/// The output's tone (dB; 0: untouched).
void pf_set_tone(float bassDb, float presenceDb, float airDb)
{
    g_bassDb = std::clamp(bassDb, -12.0f, 12.0f);
    g_presenceDb = std::clamp(presenceDb, -12.0f, 12.0f);
    g_airDb = std::clamp(airDb, -12.0f, 12.0f);
}

/// The convolution reverb's impulse response, at the engine's rate (`right` null: mono; no frames: none). Its transforms
/// are made here: the sound pauses for some tens of milliseconds.
void pf_reverb_load(const float* left, const float* right, int frames)
{
    if (g_reverb == nullptr)
        return;
    g_reverb->load(left, right, frames);
    g_reverbRunning = false;
}

/// The reverb on or off, its level, and the level of the room's sound beside it (dB; -40 or less: the reverb alone).
void pf_set_reverb(int on, float wetDb, float dryDb)
{
    g_reverbOn = on != 0;
    g_wetDb = std::clamp(wetDb, -60.0f, 12.0f);
    g_dryDb = std::clamp(dryDb, -60.0f, 12.0f);
}

/// The limiter (on; off for a render whose level is set afterwards).
void pf_set_limiter(int on)
{
    if (g_limiter != nullptr)
        g_limiter->enabled = on != 0;
}

/// The room and the listening position (pf::Room::Settings): levelDb trims the reflections against the physics;
/// headphones: binaural (a spherical head), the room on or off.
void pf_set_room(int on, float levelDb, float size, float decaySeconds, float brightness, float distance, int keepLoudness, float width,
                 int headphones)
{
    if (g_room == nullptr)
        return;
    pf::Room::Settings s;
    s.enabled = on != 0;
    s.levelDb = levelDb;
    s.size = size;
    s.decaySeconds = decaySeconds;
    s.brightness = brightness;
    s.distance = distance;
    s.keepLoudness = keepLoudness != 0;
    s.width = width;
    s.headphones = headphones != 0;
    g_room->applySettings(s);
}

/// The velocity curve of MIDI keyboards: the range they really send, and the output (0..1) at 5 points over it.
void pf_set_velocity_curve(int inputMin, int inputMax, float p0, float p1, float p2, float p3, float p4)
{
    pf::VelocityCurve::Settings s;
    s.inputMin = std::clamp(inputMin, 1, 126);
    s.inputMax = std::clamp(inputMax, s.inputMin + 1, 127);
    s.points = { p0, p1, p2, p3, p4 };
    g_curve.set(s);
}

// ---- The MIDI file player ----

/// Reads a Standard MIDI File from its bytes and makes it the one played (stopped, at its start). Returns 0, or 1
/// (pf_error() says why).
int pf_midi_load(const unsigned char* data, int size)
{
    if (g_player == nullptr || data == nullptr || size <= 0) {
        g_error = "no player or no data";
        return 1;
    }
    g_error.clear();
    auto sequence = pf::readMidiFile(data, (std::size_t) size, g_error);
    if (sequence == nullptr)
        return 1;
    g_player->load(std::move(sequence));
    return 0;
}

void pf_midi_close() { if (g_player != nullptr) g_player->load(nullptr); }
int pf_midi_notes() { return g_player != nullptr && g_player->sequence() ? g_player->sequence()->notes : 0; }
int pf_midi_tracks() { return g_player != nullptr && g_player->sequence() ? g_player->sequence()->tracks : 0; }
int pf_midi_parts() { return g_player != nullptr && g_player->sequence() ? (int) g_player->sequence()->parts.size() : 0; }

namespace {
const pf::MidiSequence::Part* part(int i)
{
    const auto s = g_player != nullptr ? g_player->sequence() : nullptr;
    return s != nullptr && i >= 0 && i < (int) s->parts.size() ? &s->parts[(std::size_t) i] : nullptr;
}
} // namespace

/// A part's name (its track's), or "".
const char* pf_midi_part_name(int i)
{
    g_text = part(i) != nullptr ? part(i)->name : std::string();
    return g_text.c_str();
}
/// Its General MIDI instrument ("Drums" on channel 10), or "".
const char* pf_midi_part_instrument(int i)
{
    g_text = part(i) != nullptr ? part(i)->instrument() : std::string();
    return g_text.c_str();
}
int pf_midi_part_track(int i) { return part(i) != nullptr ? part(i)->track : 0; }
int pf_midi_part_channel(int i) { return part(i) != nullptr ? part(i)->channel : 0; }
int pf_midi_part_notes(int i) { return part(i) != nullptr ? part(i)->notes : 0; }
int pf_midi_part_enabled(int i) { return g_player != nullptr && g_player->partEnabled(i) ? 1 : 0; }
void pf_midi_set_part(int i, int on) { if (g_player != nullptr) g_player->setPartEnabled(i, on != 0); }
/// Semitones added to every note (clamped to +-48).
void pf_midi_transpose(int semitones) { if (g_player != nullptr) g_player->setTranspose(semitones); }
int pf_midi_transposition() { return g_player != nullptr ? g_player->getTranspose() : 0; }
double pf_midi_length() { return g_player != nullptr && g_player->sequence() ? g_player->sequence()->length : 0.0; }
void pf_midi_play() { if (g_player != nullptr) g_player->play(); }
void pf_midi_pause() { if (g_player != nullptr) g_player->pause(); }
void pf_midi_stop() { if (g_player != nullptr) g_player->stop(); }
void pf_midi_seek(double seconds) { if (g_player != nullptr) g_player->seek(seconds); }
void pf_midi_speed(double factor) { if (g_player != nullptr) g_player->setSpeed(factor); }
void pf_midi_loop(int on) { if (g_player != nullptr) g_player->setLoop(on != 0); }
double pf_midi_position() { return g_player != nullptr ? g_player->position() : 0.0; }
int pf_midi_playing() { return g_player != nullptr && g_player->wantsToPlay() ? 1 : 0; }
/// The file's notes sounding on a key (for the keyboard's display).
int pf_midi_sounding(int key) { return g_player != nullptr ? g_player->sounding(key) : 0; }

// ---- Piano gestures: keys struck together that no piece asks for, or one key struck twice, as commands ----

/// Gives an action its gesture (PianoGesture::text(), "chord:21,22,23" or "double:108"; empty: none).
void pf_gesture_set(int action, const char* text, int size)
{
    if (action >= 0 && action < 32)
        g_gestures.set(action, pf::PianoGesture::parse(std::string(text, text + std::max(size, 0))));
}
/// A key of the MIDI keyboard struck or let go at `seconds` (any clock): the action whose gesture it completes, or -1.
int pf_gesture_note(int key, int on, double seconds)
{
    if (on != 0)
        return g_gestures.noteOn(key, seconds, g_gestureStart);
    g_gestures.noteOff(key, seconds);
    return -1;
}
/// When the last gesture recognised began (its first note, on the same clock).
double pf_gesture_start() { return g_gestureStart; }
/// Learning: the next gesture played is taken by pf_gesture_learned() instead of doing something.
void pf_gesture_learn(int on)
{
    if (on != 0)
        g_gestures.learn();
    else
        g_gestures.stopLearning();
}
/// While learning: the gesture played, once the keys are still ("" until then).
const char* pf_gesture_learned(double seconds)
{
    const auto g = g_gestures.takeLearned(seconds);
    g_text = g ? g->text() : std::string();
    return g_text.c_str();
}

// ---- What comes with the instrument ----

/// The rooms, the listening positions, the temperaments, the factory presets and the engine's defaults, as JSON: the
/// build writes it next to the page (instrument.json), which shows its lists before the engine runs.
const char* pf_instrument()
{
    const auto number = [](double v) {
        char text[32];
        std::snprintf(text, sizeof text, "%.6g", v);
        return std::string(text);
    };
    const auto quoted = [](const char* t) {
        std::string out = "\"";
        for (; *t != 0; ++t) {
            if (*t == '"' || *t == '\\')
                out += '\\';
            out += *t;
        }
        return out + "\"";
    };
    std::string& j = g_text;
    j = "{\n \"rooms\": [";
    const char* comma = "\n  ";
    for (const auto& r : pf::kRoomPresets) {
        j += comma + ("{ \"name\": " + quoted(r.name)) + ", \"size\": " + number(r.size) + ", \"decay\": " + number(r.decay)
           + ", \"brightness\": " + number(r.brightness) + ", \"width\": " + number(r.width) + " }";
        comma = ",\n  ";
    }
    j += "\n ],\n \"positions\": [";
    comma = "\n  ";
    for (const auto& p : pf::kListeningPositions) {
        j += comma + ("{ \"name\": " + quoted(p.name)) + ", \"distance\": " + number(p.distance) + " }";
        comma = ",\n  ";
    }
    j += "\n ],\n \"temperaments\": [";
    comma = "\n  ";
    for (const auto& t : pf::kTemperaments) {
        j += comma + quoted(t.name);
        comma = ",\n  ";
    }
    j += "\n ],\n \"presets\": [";
    comma = "\n  ";
    for (const auto& p : pf::instrumentPresets()) {
        j += comma + ("{ \"name\": " + quoted(p.name)) + ",\n    \"description\": " + quoted(p.description) + ",\n    \"values\": {";
        const char* inner = " ";
        for (const auto& [key, value] : p.values) {
            j += inner + quoted(key) + ": " + number(value);
            inner = ", ";
        }
        j += " } }";
        comma = ",\n  ";
    }
    const pf::ModalEngine::Settings d;
    j += "\n ],\n \"defaults\": { \"restrikeAbsorption\": " + number(d.restrikeAbsorption) + ", \"voicingVelocity\": " + number(d.voicingVelocity)
       + ", \"voicingCorner\": " + number(d.voicingCorner) + ", \"attackSoftMs\": " + number(d.attackSoftMs) + ", \"room\": "
       + number(pf::kDefaultRoomPreset) + ", \"position\": " + number(pf::kDefaultPosition) + " }\n}\n";
    return j.c_str();
}

// ---- Information for the page ----

int pf_voices() { return g_engine != nullptr ? g_engine->activeVoices.load() : 0; }
int pf_resonators() { return g_engine != nullptr ? g_engine->activeModes.load() : 0; }
int pf_sustain() { return g_engine != nullptr && g_engine->sustainDown.load() ? 1 : 0; }
int pf_sostenuto() { return g_engine != nullptr && g_engine->sostenutoDown.load() ? 1 : 0; }
int pf_soft() { return g_engine != nullptr && g_engine->softPedalPosition.load() > 0.0f ? 1 : 0; }
int pf_pedal_value() { return g_engine != nullptr ? g_engine->pedalValue.load() : 0; }
int pf_last_note() { return g_engine != nullptr ? g_engine->lastNote.load() : -1; }
int pf_last_velocity() { return g_engine != nullptr ? g_engine->lastVelocity.load() : 0; }
int pf_last_layer() { return g_engine != nullptr ? g_engine->lastLayerVelocity.load() : 0; }

} // extern "C"
