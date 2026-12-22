// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "overlay.hpp" // the OBS keyboard's logic: which hand plays, the view that follows the playing
#include "hands.hpp"
#include "scene.hpp"

#include <pianoforge/audio_feed.hpp>

#include <array>
#include <deque>
#include <future>

namespace pf::stage {

/// What the piano plays, live, as the stage sees it: the music to come and where it is (a file, the autopilot), and the
/// keys as they reached the engine, told apart: a key the music itself plays is the falling note's, any other one the
/// player's. Everything on the feed's frames, so that a picture shows what is heard with it.
class Session {
public:
    Session() { reset(); }
    void setRate(double framesPerSecond) { rate = framesPerSecond; }
    void setLook(const pf::StageLook& l);
    void setScore(const std::vector<pf::StageNote>& notes);
    void setTransport(const pf::StageTransport& t) { transport = t; }
    /// Events of the feed, in order: those read together at once (a chord is one hand's or two's as a whole).
    void add(const pf::FeedEvent* events, int count);
    void reset(); // the feed began again

    /// The music's position at a frame of the feed.
    double songAt(double feedFrame) const noexcept;
    /// The notes fall: there is music to come and it was started (paused, it hangs where it is).
    bool falling() const noexcept;
    /// There is music to come and it was started, whether its notes fall or rise.
    bool underWay() const noexcept;

    /// What to draw at a frame of the feed, `dt` seconds after the last time: the layers, and the keys to show.
    void at(double feedFrame, double dt, std::vector<Layer>& layers, View& view);
    /// The virtual hands at that same frame (asked after at()): the music's while its notes fall, else the player's.
    void handsAt(double feedFrame, double dt, HandPlan::Aim& left, HandPlan::Aim& right);

private:
    struct Played {
        Note note; // seconds of the feed
        bool ofTheMusic = false;
    };
    bool inTheMusic(int key, double feedFrame) const noexcept;

    double rate = 48000.0;
    pf::StageLook look;
    pf::StageTransport transport;
    NoteList score, live;
    std::deque<Played> played;
    bool changed = true, wasFalling = false;
    pfobs::HandEstimator hands;
    pfobs::ViewFollower follower;
    HandPlan plans[2] { HandPlan(Hand::left), HandPlan(Hand::right) };
    bool planned = false;                  // the plans are this score's, or will be:
    std::future<std::array<HandPlan, 2>> planning; // a whole piece takes a tenth of a second or more, elsewhere than here
    Note first;                            // the piece the plans are of, by its first note
    LiveHand players[2] { LiveHand(Hand::left), LiveHand(Hand::right) };
    std::vector<Note> own;                 // what the player adds to the music, or plays alone
    bool wasUnderWay = false, fresh = true; // fresh: the plans were made anew
    struct Turned {                        // a hand sent elsewhere at once goes there in a moment
        HandPlan::Aim shown, off;
        double since = 1e9, song = 0;
        bool ofTheMusic = false, begun = false;
    } turned[2];
};

/// The music's notes for the stage, the hands not known estimated.
std::vector<Note> withHands(const std::vector<pf::StageNote>& notes, const pf::StageLook& look);

} // namespace pf::stage
