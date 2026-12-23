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

} // namespace

std::vector<Note> withHands(const std::vector<pf::StageNote>& from, const pf::StageLook& look)
{
    std::vector<Note> notes;
    notes.reserve(from.size());
    bool unknown = false;
    for (const auto& n : from) {
        notes.push_back({ n.start, n.end, n.key, n.velocity, n.hand == 1 ? Hand::left : Hand::right });
        unknown = unknown || n.hand == 0;
    }
    if (!unknown || look.handAdaptive >= 0.5f) { // the piece is known whole: what comes counts as much as what was
        std::vector<bool> given;
        for (const auto& n : from)
            given.push_back(n.hand != 0);
        shareOut(notes, given);
        return notes;
    }
    pfobs::HandEstimator hands;
    hands.reset();
    hands.setFixed(look.handAdaptive < 0.5f, (int) std::lround(look.handSplit));
    // The keys each hand holds count in the estimate: released in time as the notes go by.
    std::vector<std::pair<double, int>> ends;
    for (std::size_t i = 0; i < notes.size();) {
        for (auto e = ends.begin(); e != ends.end();)
            if (e->first <= notes[i].start) {
                hands.release(e->second, e->first);
                e = ends.erase(e);
            } else
                ++e;
        const std::size_t last = assignChord(hands, i, notes.size(), [&](std::size_t k) { return (int) notes[k].key; },
                                             [&](std::size_t k) { return notes[k].start; },
                                             [&](std::size_t k, Hand h) { if (from[k].hand == 0) notes[k].hand = h; });
        for (; i < last; ++i)
            ends.emplace_back(notes[i].end, notes[i].key);
    }
    return notes;
}

void Session::setLook(const pf::StageLook& l)
{
    look = l;
    hands.setFixed(l.handAdaptive < 0.5f, (int) std::lround(l.handSplit));
}

void Session::setScore(const std::vector<pf::StageNote>& notes)
{
    score.set(withHands(notes, look));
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
            if (!falls || !p.ofTheMusic)
                list.push_back(p.note);
            if (!wasUnderWay || !p.ofTheMusic)
                own.push_back(p.note);
        }
        live.set(std::move(list));
        changed = false;
        wasFalling = falls;
    }
    layers.clear();
    const double song = songAt(feedFrame);
    if (falls)
        layers.push_back({ &score, song, transport.speed, Motion::falling });
    layers.push_back({ &live, now, 1.0, falls ? Motion::keysOnly : Motion::rising });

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
}

void Session::handsAt(double feedFrame, double dt, HandPlan::Aim& left, HandPlan::Aim& right)
{
    if (!planned && !planning.valid()) { // (only once hands are wanted)
        const auto& notes = score.notes();
        const auto same = [](const Note& a, const Note& b) { return a.start == b.start && a.key == b.key; };
        if (notes.empty() || !same(notes.front(), first)) // another piece: nothing of the last one's is shown meanwhile
            for (HandPlan& p : plans)
                p.clear();
        first = notes.empty() ? Note {} : notes.front();
        planned = true;
        planning = std::async(std::launch::async, [notes] {
            std::array<HandPlan, 2> made { HandPlan(Hand::left), HandPlan(Hand::right) };
            for (HandPlan& p : made)
                p.set(notes);
            return made;
        });
    }
    if (planning.valid() && planning.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto made = planning.get();
        for (std::size_t h = 0; h < 2; ++h)
            plans[h] = std::move(made[h]);
        fresh = true;
    }
    // The music's hands know what comes, whether its notes are seen falling or rising.
    const bool music = underWay();
    const double song = songAt(feedFrame);
    for (std::size_t h = 0; h < 2; ++h) {
        players[h].follow(own);
        const HandPlan::Aim live = players[h].at(feedFrame / rate, dt);
        HandPlan::Aim aim = music ? plans[h].at(song, transport.speed) : live;
        const bool its = music && aim.presence > 0.0f;
        if (!its)
            aim = live;
        // Sent elsewhere at once (another passage, the player's notes after the music's, new music): what separates it
        // from there is given back in a moment, the way it moves kept.
        Turned& t = turned[h];
        const auto each = [](HandPlan::Aim& to, const HandPlan::Aim& a, const HandPlan::Aim& b, float kb) {
            to.x = a.x + kb * b.x;
            to.y = a.y + kb * b.y;
            to.z = a.z + kb * b.z;
            to.open = a.open + kb * b.open;
            for (std::size_t f = 0; f < 5; ++f)
                to.tips[f] = { a.tips[f].x + kb * b.tips[f].x, a.tips[f].y + kb * b.tips[f].y, a.tips[f].z + kb * b.tips[f].z };
        };
        const bool elsewhere = its != t.ofTheMusic || (its && (fresh || std::fabs(song - t.song - dt * transport.speed) > 0.25));
        if (elsewhere && t.begun && t.shown.presence > 0.0f && aim.presence > 0.0f) {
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
