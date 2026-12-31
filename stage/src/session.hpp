// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "overlay.hpp" // the OBS keyboard's logic: which hand plays, the view that follows the playing
#include "hands.hpp"
#include "scene.hpp"

#include <pianoforge/audio_feed.hpp>

#include <array>
#include <deque>
#include <functional>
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
    /// Reckons the hands of a music, elsewhere than here: on threads of its own, unless it is given another way (a web page has none).
    using Plans = std::array<HandPlan, 2>;
    static Plans plansOf(const std::vector<Note>& notes);
    std::function<std::future<Plans>(std::vector<Note>)> planner = [](std::vector<Note> notes) {
        return std::async(std::launch::async, [notes = std::move(notes)] { return plansOf(notes); });
    };
    /// Waits for the hands' plan of the whole music (a film: it would begin without them), as at that frame.
    void settle(double feedFrame);

private:
    struct Played {
        Note note; // seconds of the feed
        bool ofTheMusic = false;
    };
    bool inTheMusic(int key, double feedFrame) const noexcept;

    bool goesOn(const std::vector<pf::StageNote>& notes) const;
    void share();
    void goOn();

    double rate = 48000.0;
    pf::StageLook look;
    pf::StageTransport transport;
    std::vector<pf::StageNote> written;    // the music to come, as it was given...
    NoteList score, live;                  // ...and with a hand to each note; what was played
    double heard = 0;                      // where the music is
    std::deque<Played> played;
    bool changed = true, wasFalling = false;
    pfobs::HandEstimator hands;
    pfobs::ViewFollower follower;
    HandPlan plans[2] { HandPlan(Hand::left), HandPlan(Hand::right) };
    bool planned = false;                  // the plans are this score's, or will be:
    std::future<Plans> planning; // a whole piece takes half a second to two, elsewhere than here
    std::uint32_t piece = 0, plannedPiece = 0; // which music it is, and the one that is being reckoned
    double plannedAt = 0, plannedTo = -1e18; // when that began, and the last note it knew
    LiveHand players[2] { LiveHand(Hand::left), LiveHand(Hand::right) };
    LiveHand::Meeting meeting;             // the player's hands in each other's way
    std::vector<Note> own;                 // what the player adds to the music, or plays alone
    Idle idle;                             // what a hand does that has nothing to play, by the look and the keys shown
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
