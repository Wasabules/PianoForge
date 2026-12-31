// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "piano_placement.hpp"
#include "stage_lights.hpp"
#include "stage_mood.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace pf {

/// A note of the music to come (a MIDI file, the autopilot), in seconds of the music.
struct StageNote {
    /// `hand`: of one of two staves; or of one of several voices, the lower ones and the higher ones, which says less.
    static constexpr std::uint8_t unknownHand = 0, leftHand = 1, rightHand = 2, lowVoice = 3, highVoice = 4;
    double start = 0.0, end = 0.0;
    std::uint8_t key = 0, velocity = 0, hand = unknownHand;
    std::uint8_t reserved[5] {};
};

/// Where the music is, as of a frame of the audio feed (audio_feed.hpp).
struct StageTransport {
    double feedFrame = 0.0, song = 0.0, speed = 1.0; // at that frame, the music at `song` seconds, going `speed` as fast
    std::uint32_t playing = 0, reserved = 0;
};

/// How the 3D piano looks: the stream look's settings that make sense there (stream_look.hpp), and its own.
struct StageLook {
    float colourMode = 2, hueLeft = 217, hueRight = 25, hueWhite = 200, hueBlack = 275, hue = 200, saturation = 90;
    float light = 60, bloom = 40, reflection = 50, sparkles = 50;
    float handAdaptive = 1, handSplit = 60;
    float range = 88, rangeFirst = 36, rangeLast = 96, followOctaves = 3; // as the stream look's: -1 follows, 0 from-to
    float secondsAhead = 3, pitch = 26;
    float motion = 0;      // 0: the notes fall when the music is known, rise when played live; 1: always rise
    float mood = 0;        // what the notes are made of, and the place: a number of the stage's list (stage/src/scene.hpp, Mood)
    float moodLoud = -1;   // the mood that takes over while it is played hard (-1: none)...
    float moodForce = 50;  // ...and how hard that is, 0 to 100
    float hands = 0;       // the virtual hands: 0 none, else how much there is of them, to 100 (a breath of glass, or a body)
    float flesh = 0;       // what they are made of: 0 glass, 1 flesh, skin and nails...
    float skin = 25;       // ...of which colour: 0 the fairest to 100 the darkest (skin_tints.hpp)
    float smoothing = 3;   // the edges: 0 as they come, 1 and 2 their outlines (4 and 8 points a pixel), 3 and 4 all that is drawn (the same)
    float offsetMs = 0;    // the pictures later (positive) than the sound
    float undertone = 0;   // the skin's: leaning to the rose (to -100) or to the gold (to 100)
    StageLight lamp;       // the light of the place (stage_lights.hpp)
    StageMoodTuned tuned, tunedLoud; // how the mood is tuned, and the one that takes over (stage_mood.hpp)
    /// The virtual hand that has nothing to play: for how many seconds it waits in the middle of its side; a longer rest, and it
    /// leaves (0: it always does; 100 and more: it always waits).
    float handsIdle = 6;
    bool operator==(const StageLook&) const = default;
};

/// The channel of the 3D piano ("PianoForgeFeedStage1", or PIANOFORGE_AUDIO_FEED's value followed by "Stage1"), a
/// shared memory between:
/// - PianoForge: the music to come, where it is (from the audio thread), the look;
/// - the stage (stage/, a program of its own, on the graphics card of its choice), which draws and writes its pictures
///   here (BGRA, premultiplied, top row first), three in turn, so that the newest whole one is always there to read;
/// - who watches: the OBS plugin, PianoForge's window. Each says, at each of its own pictures, which size it wants and
///   which frame of the feed its next one will show. The stage answers one picture to each demand (of OBS first): the
///   pictures come at the watcher's pace, showing the very instant of the sound they are seen with, neither repeated
///   nor skipped. Nobody asking for a few seconds, the stage ends, and the graphics card rests.
/// Every part is written whole under a sequence counter (odd while being written).
class StageChannel {
public:
    static constexpr std::uint32_t kMaxPixels = 2560 * 1440, kMaxSide = 3840, kMaxNotes = 100000, kSlots = 3;
    enum Viewer : int { obs = 0, window = 1 };
    /// The 3D piano's; and another for the flat keyboard in PianoForge's own window, of which only who watches and the pictures are
    /// used: the music is said once, on the first.
    static constexpr const char *kPiano = "Stage1", *kFlat = "Flat1";

    StageChannel() = default;
    StageChannel(const StageChannel&) = delete;
    StageChannel& operator=(const StageChannel&) = delete;
    ~StageChannel() { close(); }
    bool open(const char* which = kPiano);
    void close();
    bool isOpen() const noexcept { return header != nullptr; }

    // --- PianoForge -------------------------------------------------------------------------------------------------
    void setLook(const StageLook& look) noexcept;
    /// The music to come, ascending starts (none: played live); past kMaxNotes, left out.
    void setScore(const std::vector<StageNote>& notes) noexcept;
    /// The audio thread, each block: memory copies only.
    void setTransport(const StageTransport& t) noexcept;
    void appIsHere() noexcept;                     // a few times a second
    void appLeaves() noexcept;                     // the stage ends at once
    bool wanted(double withinSeconds) const noexcept; // someone asks for pictures
    bool stageIsHere() const noexcept;
    /// What the stage says of itself (its graphics card, or why it cannot draw), and its milliseconds a picture.
    std::string status(float& ms) const;

    // --- Who watches ------------------------------------------------------------------------------------------------
    struct Request {
        std::uint32_t width = 0, height = 0, transparent = 0;
        std::uint32_t placed = 0; // over a real piano a camera films: only the notes and their lights, where `piano` says
        double feedFrame = 0.0; // the feed's frame heard when the picture will be seen
        PianoPlacement piano;
        float room = 1;         // over a real piano: how much falls, rises or flies through the whole picture
        std::uint32_t reserved = 0;
        std::uint64_t ns = 0;   // when it was asked (set by ask())
    };
    void ask(Viewer viewer, Request request) noexcept;
    struct Picture {
        const std::uint8_t* pixels = nullptr;
        std::uint32_t width = 0, height = 0, slot = 0, sequence = 0;
        double feedFrame = 0.0;
        std::uint64_t serial = 0;
    };
    /// The newest picture, if newer than `serial` (then updated): in place, good for the time of a copy, after which
    /// stillWhole() tells whether the stage has begun to write over it.
    bool newest(std::uint64_t& serial, Picture& out) const noexcept;
    bool stillWhole(const Picture& p) const noexcept;

    // --- The stage --------------------------------------------------------------------------------------------------
    bool look(std::uint32_t& serial, StageLook& out) const noexcept;             // when changed since `serial`
    bool score(std::uint32_t& serial, std::vector<StageNote>& out) const;        // likewise
    bool transport(StageTransport& out) const noexcept;
    bool appAlive(double withinSeconds) const noexcept;
    /// The demand to answer: OBS's when it asked within half a second, else the window's. False when no one did.
    bool demand(Request& out, Viewer& from) const noexcept;
    void setStatus(const std::string& text, float ms) noexcept;                  // a few times a second: also "I am here"
    void stageLeaves() noexcept;
    /// A picture: its pixels to fill (nullptr: a size not allowed), then published.
    std::uint8_t* begin(std::uint32_t width, std::uint32_t height) noexcept;
    void publish(double feedFrame) noexcept;
    static bool allowed(std::uint32_t width, std::uint32_t height) noexcept;

private:
    struct StageChannelHeader* header = nullptr;
    void* mapping = nullptr;
    std::uint32_t writing = 0;
};

} // namespace pf
