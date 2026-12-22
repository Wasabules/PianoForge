// SPDX-License-Identifier: AGPL-3.0-or-later

#include "session.hpp"

#include <algorithm>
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
    hands.assign(keys, which);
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
    if (!unknown)
        return notes;
    pfobs::HandEstimator hands;
    hands.reset();
    hands.setFixed(look.handAdaptive < 0.5f, (int) std::lround(look.handSplit));
    // The keys each hand holds count in the estimate: released in time as the notes go by.
    std::vector<std::pair<double, int>> ends;
    for (std::size_t i = 0; i < notes.size();) {
        for (auto e = ends.begin(); e != ends.end();)
            if (e->first <= notes[i].start) {
                hands.release(e->second);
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
}

double Session::songAt(double feedFrame) const noexcept
{
    return transport.playing != 0 ? std::max(0.0, transport.song + (feedFrame - transport.feedFrame) / rate * transport.speed) : transport.song;
}

bool Session::falling() const noexcept
{
    if (look.motion > 0.5f || score.notes().empty())
        return false;
    return transport.playing != 0 || (transport.song > 0.0 && transport.song < score.notes().back().end);
}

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
                hands.release(it->note.key);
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
    if (changed || falls != wasFalling) {
        std::vector<Note> list;
        for (const auto& p : played)
            if (!falls || !p.ofTheMusic)
                list.push_back(p.note);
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
    if (!planned) { // (only once hands are wanted)
        for (HandPlan& p : plans)
            p.set(score.notes());
        planned = true;
    }
    const bool falls = falling();
    for (std::size_t h = 0; h < 2; ++h) {
        players[h].follow(live.notes());
        const HandPlan::Aim own = players[h].at(feedFrame / rate, dt);
        HandPlan::Aim aim = falls ? plans[h].at(songAt(feedFrame), transport.speed) : own;
        const bool music = falls && aim.presence > 0.0f;
        if (!music)
            aim = own;
        fresh[h] = music == ofTheMusic[h] ? fresh[h] + dt : 0.0;
        ofTheMusic[h] = music;
        aim.presence = std::min(aim.presence, (float) std::min(1.0, fresh[h] / 0.4));
        (h == 0 ? left : right) = aim;
    }
}

} // namespace pf::stage
