// SPDX-License-Identifier: AGPL-3.0-or-later

#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace pf::stage {

namespace {

constexpr double kChord = 0.03;    // seconds: notes struck within are one gesture
constexpr double kSameNote = 0.08; // seconds between a file's note and its event at the engine
constexpr double kKept = 14.0;     // seconds a note played is kept once over

/// The hands of the notes from `first` on that start together with it; the index after them.
template <typename KeyAt, typename StartAt, typename Give>
std::size_t assignChord(pfobs::HandEstimator& hands, std::size_t first, std::size_t count, KeyAt keyAt, StartAt startAt, Give give)
{
    std::size_t last = first;
    std::vector<int> keys, which;
    while (last < count && startAt(last) - startAt(first) < kChord)
        keys.push_back(keyAt(last++));
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    hands.assign(keys, startAt(first), which);
    for (std::size_t i = first; i < last; ++i) {
        const auto at = std::lower_bound(keys.begin(), keys.end(), keyAt(i)) - keys.begin();
        give(i, which[(std::size_t) at] == pfobs::kLeftHand ? Hand::left : Hand::right);
    }
    return last;
}

pfobs::KeyView rangeOf(const pf::StageLook& l)
{
    switch ((int) std::lround(l.range)) {
    case 76: return pfobs::viewOf(28, 103);
    case 61: return pfobs::viewOf(36, 96);
    case 49: return pfobs::viewOf(36, 84);
    case 37: return pfobs::viewOf(48, 84);
    case 0: return pfobs::viewOf((int) std::lround(std::min(l.rangeFirst, l.rangeLast)), (int) std::lround(std::max(l.rangeFirst, l.rangeLast)));
    default: return {};
    }
}

/// How firmly a note is its staff's hand's, and its voice's.
constexpr float kStaff = 25.0f, kVoice = 1.5f;

/// A note of the music, to the hand it was given: its staff's or its voice's, or, unknown, the one on that side of the split.
Note asGiven(const pf::StageNote& n, const pf::StageLook& look)
{
    const bool known = n.hand != pf::StageNote::unknownHand;
    const bool left = known ? n.hand == pf::StageNote::leftHand || n.hand == pf::StageNote::lowVoice : n.key < (int) std::lround(look.handSplit);
    return { n.start, n.end, n.key, n.velocity, left ? Hand::left : Hand::right };
}

/// How firmly it is that hand's: with a fixed split, what is not known is shared at that key.
float firmnessOf(const pf::StageNote& n, const pf::StageLook& look, float known)
{
    return n.hand != pf::StageNote::unknownHand ? known : look.handAdaptive < 0.5f ? 1000.0f : 0.0f;
}

bool same(const pf::StageNote& a, const Note& b) noexcept { return a.start == b.start && a.key == b.key && a.end == b.end; }

} // namespace

std::vector<Note> withHands(const std::vector<pf::StageNote>& from, const pf::StageLook& look)
{
    // Two staves are two hands: a hand keeps what is written for it, but for what it could not reach, or would find in the
    // middle of the other's chord. Two parts are not always staves, though: those that no two hands would play say as little
    // as several voices do.
    std::vector<Note> notes;
    notes.reserve(from.size());
    bool staves = !from.empty();
    for (const auto& n : from) {
        notes.push_back(asGiven(n, look));
        staves = staves && (n.hand == pf::StageNote::leftHand || n.hand == pf::StageNote::rightHand);
    }
    const float staff = staves ? kVoice + (kStaff - kVoice) * twoHandsIn(notes) : kVoice;
    std::vector<float> firmly;
    firmly.reserve(from.size());
    for (const auto& n : from)
        firmly.push_back(firmnessOf(n, look, staff));
    shareOut(notes, firmly); // the piece is known whole: what comes counts as much as what was
    return notes;
}

void Session::setLook(const pf::StageLook& l)
{
    const bool otherwise = (l.handAdaptive < 0.5f) != (look.handAdaptive < 0.5f) || (l.handAdaptive < 0.5f && l.handSplit != look.handSplit);
    look = l;
    idle.after = std::max(0.0f, l.handsIdle);
    hands.setFixed(l.handAdaptive < 0.5f, (int) std::lround(l.handSplit));
    if (otherwise && std::any_of(written.begin(), written.end(), [](const pf::StageNote& n) { return n.hand == pf::StageNote::unknownHand; }))
        share();
}

void Session::setScore(const std::vector<pf::StageNote>& notes)
{
    const bool more = goesOn(notes);
    written = notes;
    if (more) {
        if (!std::equal(written.begin(), written.end(), score.notes().begin(), score.notes().end(), same)) {
            idle.open = true; // (it is being written: nobody knows yet how long a rest will last)
            goOn();
        }
        return;
    }
    idle.open = false;
    for (HandPlan& p : plans) // another piece: nothing of the last one's stays
        p.clear();
    ++piece;
    share();
}

/// Whether these notes are the same music, from what is heard on, as far as it went, and perhaps further: the autopilot
/// writes a few seconds ahead of what it plays, and what is long over is forgotten.
bool Session::goesOn(const std::vector<pf::StageNote>& notes) const
{
    const auto& before = score.notes();
    if (before.empty() || notes.empty())
        return false;
    const auto in = [](const auto& list, const auto& n) {
        for (auto it = std::lower_bound(list.begin(), list.end(), n.start, [](const auto& a, double t) { return a.start < t; }); it != list.end() && it->start == n.start; ++it)
            if (it->key == n.key)
                return true;
        return false;
    };
    return std::all_of(before.begin(), before.end(), [&](const Note& n) { return n.end < heard - 1.0 || in(notes, n); })
        && std::all_of(notes.begin(), notes.end(), [&](const pf::StageNote& n) { return n.start > before.back().start - 0.5 || in(before, n); });
}

void Session::share()
{
    score.set(withHands(written, look));
    planned = false;
    plannedTo = -1e18;
}

/// The same music, written further: what is seen already keeps its hand, what was still far is shared again, knowing more.
void Session::goOn()
{
    constexpr double kAround = 3.0; // seconds before now that still tell where the hands are
    const double seen = heard + std::max(2.0f, look.secondsAhead) * transport.speed;
    std::vector<Note> notes;
    notes.reserve(written.size());
    std::vector<float> firmly;
    const auto& before = score.notes();
    std::size_t from = 0;
    for (const auto& n : written) {
        Note note = asGiven(n, look);
        float firm = firmnessOf(n, look, kVoice);
        for (auto it = std::lower_bound(before.begin(), before.end(), n.start, [](const Note& a, double t) { return a.start < t; }); it != before.end() && it->start == n.start; ++it)
            if (it->key == n.key) {
                note.hand = it->hand;
                firm = n.start < seen ? 1000.0f : firm;
            }
        from += n.start < heard - kAround ? 1 : 0;
        notes.push_back(note);
        firmly.push_back(firm);
    }
    std::vector<Note> lately(notes.begin() + (std::ptrdiff_t) from, notes.end());
    shareOut(lately, { firmly.begin() + (std::ptrdiff_t) from, firmly.end() });
    std::copy(lately.begin(), lately.end(), notes.begin() + (std::ptrdiff_t) from);
    score.set(std::move(notes));
    planned = false;
}

void Session::reset()
{
    played.clear();
    changed = true;
    hands.reset();
    follower.reset(rangeOf(look));
    for (LiveHand& p : players)
        p.reset();
    for (Turned& t : turned)
        t = {};
}

double Session::songAt(double feedFrame) const noexcept
{
    return transport.playing != 0 ? std::max(0.0, transport.song + (feedFrame - transport.feedFrame) / rate * transport.speed) : transport.song;
}

bool Session::underWay() const noexcept
{
    if (score.notes().empty())
        return false;
    return transport.playing != 0 || (transport.song > 0.0 && transport.song < score.notes().back().end);
}

bool Session::falling() const noexcept { return look.motion <= 0.5f && underWay(); }

bool Session::inTheMusic(int key, double feedFrame) const noexcept
{
    if (transport.playing == 0 || score.notes().empty())
        return false;
    const double t = songAt(feedFrame), reach = kSameNote * std::max(0.25, transport.speed);
    const auto& list = score.notes();
    for (auto it = std::lower_bound(list.begin(), list.end(), t - reach, [](const Note& n, double s) { return n.start < s; });
         it != list.end() && it->start <= t + reach; ++it)
        if (it->key == key)
            return true;
    return false;
}

void Session::add(const pf::FeedEvent* events, int count)
{
    const std::size_t before = played.size();
    for (int i = 0; i < count; ++i) {
        const auto& e = events[i];
        const int type = e.status & 0xf0;
        if (type != 0x90 && type != 0x80 && !(type == 0xb0 && (e.data1 == 120 || e.data1 == 123)))
            continue;
        const double t = (double) e.frame / rate;
        const bool on = type == 0x90 && e.data2 > 0;
        for (auto it = played.rbegin(); it != played.rend(); ++it) // up, or struck again
            if (it->note.end < it->note.start && (type == 0xb0 || it->note.key == e.data1)) {
                it->note.end = std::max(t, it->note.start + 0.02);
                hands.release(it->note.key, t);
                changed = true;
            }
        if (on) {
            played.push_back({ { t, t - 1.0, e.data1, e.data2, Hand::right }, inTheMusic(e.data1, (double) e.frame) });
            changed = true;
        }
    }
    for (std::size_t i = before; i < played.size();)
        i = assignChord(hands, i, played.size(), [&](std::size_t k) { return (int) played[k].note.key; },
                        [&](std::size_t k) { return played[k].note.start; }, [&](std::size_t k, Hand h) { played[k].note.hand = h; });
}

void Session::at(double feedFrame, double dt, std::vector<Layer>& layers, View& view)
{
    const double now = feedFrame / rate;
    while (!played.empty() && played.front().note.end >= played.front().note.start && played.front().note.end < now - kKept) {
        played.pop_front();
        changed = true;
    }
    const bool falls = falling();
    if (changed || falls != wasFalling || underWay() != wasUnderWay) {
        wasUnderWay = underWay();
        std::vector<Note> list;
        own.clear();
        for (const auto& p : played) {
            if (!falls || !p.ofTheMusic) {
                list.push_back(p.note);
                list.back().foretold = wasUnderWay && p.ofTheMusic;
            }
            if (!wasUnderWay || !p.ofTheMusic)
                own.push_back(p.note);
        }
        live.set(std::move(list));
        changed = false;
        wasFalling = falls;
    }
    layers.clear();
    const double song = heard = songAt(feedFrame);
    // The music's keys move as the hands that know it play them, even where its notes rise once they are heard.
    if (wasUnderWay)
        layers.push_back({ &score, song, transport.speed, falls ? Motion::falling : Motion::keysMove });
    layers.push_back({ &live, now, 1.0, falls ? Motion::keysOnly : Motion::rising, true });

    pfobs::KeyView keys;
    if (look.range < 0.0f) { // following: the keys to come, or those played lately
        int low = 128, high = -1;
        const auto take = [&](const std::vector<Note>& list, double from, double to) {
            for (auto it = std::lower_bound(list.begin(), list.end(), from, [](const Note& n, double s) { return n.start < s; }); it != list.end() && it->start <= to; ++it) {
                low = std::min(low, (int) it->key);
                high = std::max(high, (int) it->key);
            }
        };
        if (falls)
            take(score.notes(), song - 1.0 * transport.speed, song + (look.secondsAhead + 1.0) * transport.speed);
        take(live.notes(), now - 4.0, now);
        keys = follower.step(low, high, (float) std::clamp(dt, 0.0, 0.1), 7.0f * look.followOctaves);
    } else {
        keys = rangeOf(look);
        follower.reset(keys);
    }
    view = { keys.first, keys.count };
    idle.first = keys.first;
    idle.count = keys.count;
}

void Session::settle(double feedFrame)
{
    if (look.hands <= 0.0f)
        return;
    heard = songAt(feedFrame);
    HandPlan::Aim left, right;
    do {
        handsAt(feedFrame, 0.0, left, right);
        if (planning.valid())
            planning.wait();
    } while (!planned || planning.valid());
    for (Turned& t : turned) // (they are there at once)
        t = {};
}

Session::Plans Session::plansOf(const std::vector<Note>& notes)
{
    Plans made { HandPlan(Hand::left), HandPlan(Hand::right) };
    auto other = std::async(kAside, [&] { made[1].set(notes); });
    made[0].set(notes);
    other.get();
    HandPlan::makeWay(made[0], made[1]);
    return made;
}

void Session::handsAt(double feedFrame, double dt, HandPlan::Aim& left, HandPlan::Aim& right)
{
    const bool music = underWay();
    const double song = songAt(feedFrame), now = feedFrame / rate;
    // Their movement is reckoned elsewhere, once hands are wanted; a music that goes on, again as it does, once a second, or as
    // soon as its end is near.
    if (!planned && !planning.valid() && (plannedTo < song + 2.5 || std::fabs(now - plannedAt) > 1.0)) {
        std::vector<Note> notes = score.notes();
        // A long piece takes a second or two, and may be playing already: what is about to come first, in a tenth of that.
        const bool first = plannedPiece != piece && notes.size() > 500;
        if (first) {
            const auto from = [&notes](double t) { return std::lower_bound(notes.begin(), notes.end(), t, [](const Note& n, double s) { return n.start < s; }); };
            notes = std::vector<Note>(from(song - 5.0), from(std::max(song, notes.front().start) + 20.0 * std::max(1.0, transport.speed)));
        }
        planned = !first;
        plannedAt = now;
        plannedTo = first ? -1e18 : notes.empty() ? 1e18 : notes.back().start;
        plannedPiece = piece;
        planning = planner(std::move(notes));
    }
    if (planning.valid() && planning.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto made = planning.get();
        if (plannedPiece == piece) {
            for (std::size_t h = 0; h < 2; ++h)
                plans[h] = std::move(made[h]);
            fresh = true;
        }
    }
    // The music's hands know what comes, whether its notes are seen falling or rising.
    for (LiveHand& p : players)
        p.follow(own);
    meeting = LiveHand::meet(players[0], players[1], now, meeting);
    for (std::size_t h = 0; h < 2; ++h) {
        const HandPlan::Aim theirs = players[h].at(now, dt, meeting, idle); // (the player's own notes)
        HandPlan::Aim aim = music ? plans[h].at(song, transport.speed, idle) : theirs;
        // (the music's hand has nothing to do, and the player's has: that one is seen)
        const bool lent = aim.waits > 0.5f && theirs.presence > 0.0f && theirs.waits + theirs.gone <= 0.0f;
        const bool its = music && aim.presence > 0.0f && !lent;
        if (!its)
            aim = theirs;
        // Sent elsewhere at once (another passage, the player's notes after the music's, new music): what separates it
        // from there is given back in a moment, the way it moves kept.
        Turned& t = turned[h];
        const auto each = [](HandPlan::Aim& to, const HandPlan::Aim& a, const HandPlan::Aim& b, float kb) {
            using posture::Pose;
            using Part = float Pose::*;
            constexpr Part parts[] = { &Pose::x, &Pose::y, &Pose::z, &Pose::yaw, &Pose::pitch, &Pose::roll, &Pose::open };
            for (const Part of : parts)
                to.pose.*of = a.pose.*of + kb * b.pose.*of;
            to.elbow = a.elbow + kb * b.elbow;
            to.over = a.over + kb * b.over;
            for (std::size_t f = 0; f < 5; ++f)
                to.tips[f] = { a.tips[f].x + kb * b.tips[f].x, a.tips[f].y + kb * b.tips[f].y, a.tips[f].z + kb * b.tips[f].z };
        };
        const bool elsewhere = its != t.ofTheMusic || (its && (fresh || std::fabs(song - t.song - dt * transport.speed) > 0.25
                                                                             || std::fabs(aim.waits - t.shown.waits) + std::fabs(aim.gone - t.shown.gone) > 0.4f)); // (told to wait, or to leave)
        if (t.shown.presence > 0.0f && aim.presence <= 0.0f) { // nothing more for it: it leaves from where it is
            aim = t.shown;
            aim.presence = 0.0f;
            t.since = 1.0;
        } else if (elsewhere && t.begun && t.shown.presence > 0.0f) {
            each(t.off, t.shown, aim, -1.0f);
            t.since = 0.0;
        } else
            t.since += dt;
        const float k = 1.0f - std::min(1.0f, (float) (t.since / 0.40));
        if (k > 0.0f)
            each(aim, aim, t.off, k * k * k * (k * (6.0f * k - 15.0f) + 10.0f));
        aim.presence = t.begun ? t.shown.presence + std::clamp(aim.presence - t.shown.presence, -(float) dt / 0.4f, (float) dt / 0.3f) : aim.presence;
        t.ofTheMusic = its;
        t.song = song;
        t.begun = true;
        t.shown = aim;
        (h == 0 ? left : right) = aim;
    }
    fresh = false;
}

} // namespace pf::stage
