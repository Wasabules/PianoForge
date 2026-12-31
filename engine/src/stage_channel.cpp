// SPDX-License-Identifier: AGPL-3.0-or-later

#include "pianoforge/stage_channel.hpp"

#include "pianoforge/audio_feed.hpp"
#include "shared_memory.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <type_traits>

namespace pf {

namespace {

/// A value written whole by one side and read whole by the others.
template <typename T>
struct Guarded {
    std::atomic<std::uint32_t> sequence; // odd while being written; also tells a change
    T value;

    void write(const T& v) noexcept
    {
        sequence.fetch_add(1, std::memory_order_acq_rel);
        std::atomic_thread_fence(std::memory_order_release);
        value = v;
        std::atomic_thread_fence(std::memory_order_release);
        sequence.fetch_add(1, std::memory_order_release);
    }
    /// The sequence it was read at (never 0 for something written), 0 when nothing was, or it is being written.
    std::uint32_t read(T& out) const noexcept
    {
        for (int attempt = 0; attempt < 16; ++attempt) {
            const std::uint32_t before = sequence.load(std::memory_order_acquire);
            if ((before & 1u) != 0)
                continue;
            if (before == 0)
                return 0;
            T copy = value;
            std::atomic_thread_fence(std::memory_order_acquire);
            if (sequence.load(std::memory_order_acquire) == before) {
                out = copy;
                return before;
            }
        }
        return 0;
    }
};

/// The look as the channel has always had it: all of it but the lamp and how the moods are tuned, which came later and have places
/// of their own.
struct LookButLamp {
    unsigned char bytes[offsetof(StageLook, lamp)];
};

struct Status {
    char text[256];
    float ms;
};

struct Slot {
    std::atomic<std::uint32_t> sequence;
    std::uint32_t width, height, reserved;
    double feedFrame;
};

constexpr std::uint64_t kSecond = 1'000'000'000ull;

bool since(std::uint64_t ns, double seconds) noexcept
{
    const std::uint64_t now = feedClockNs();
    return ns != 0 && (now <= ns || now - ns < (std::uint64_t) (seconds * (double) kSecond));
}

} // namespace

struct StageChannelHeader {
    char magic[8]; // "PFSTAGE5" (a zeroed channel is a valid empty one)
    Guarded<LookButLamp> look;
    Guarded<StageTransport> transport;
    Guarded<StageChannel::Request> requests[2]; // obs, window
    Guarded<Status> status;
    std::atomic<std::uint64_t> appNs, stageNs;
    std::atomic<std::uint32_t> scoreSequence;
    std::uint32_t scoreCount;
    std::atomic<std::uint64_t> pictures; // published so far: the newest is in slot (pictures - 1) % kSlots
    Slot slots[StageChannel::kSlots];
    // (after all the rest, where nothing was: an OBS plugin older than these still finds its pictures)
    Guarded<StageLight> lamp;
    Guarded<StageMoodTuned> tuned[2]; // the mood shown, the one that takes over
    Guarded<float> handsIdle;
};

namespace {

constexpr char kMagic[8] = { 'P', 'F', 'S', 'T', 'A', 'G', 'E', '5' };
// (what an OBS plugin already installed reads must stay where it is)
static_assert(std::is_standard_layout_v<StageLook> && sizeof(LookButLamp) == 116 && sizeof(Guarded<LookButLamp>) == 120 && offsetof(StageChannelHeader, transport) == 128 && sizeof(StageChannelHeader) <= 4096);
static_assert(std::is_trivially_copyable_v<StageMoodTuned>);
constexpr std::size_t page(std::size_t n) { return (n + 4095) & ~(std::size_t) 4095; }
constexpr std::size_t kScoreOffset = page(sizeof(StageChannelHeader));
constexpr std::size_t kPixelsOffset = kScoreOffset + page((std::size_t) StageChannel::kMaxNotes * sizeof(StageNote));
constexpr std::size_t kSlotBytes = page((std::size_t) StageChannel::kMaxPixels * 4);
constexpr std::size_t kBytes = kPixelsOffset + StageChannel::kSlots * kSlotBytes; // (untouched pages take no memory)
static_assert(sizeof(StageNote) == 24 && std::atomic<std::uint64_t>::is_always_lock_free);

StageNote* scoreOf(StageChannelHeader* h) { return reinterpret_cast<StageNote*>(reinterpret_cast<char*>(h) + kScoreOffset); }
std::uint8_t* pixelsOf(StageChannelHeader* h, std::uint32_t slot)
{
    return reinterpret_cast<std::uint8_t*>(h) + kPixelsOffset + slot * kSlotBytes;
}

} // namespace

bool StageChannel::open(const char* which)
{
    if (header != nullptr)
        return true;
    header = static_cast<StageChannelHeader*>(shared::map(shared::channelName(which), kBytes, mapping));
    if (header == nullptr)
        return false;
    if (std::memcmp(header->magic, kMagic, sizeof kMagic) != 0) { // new, or left by another version: emptied
        std::memset(static_cast<void*>(header), 0, sizeof *header);
        std::memcpy(header->magic, kMagic, sizeof kMagic);
    }
    return true;
}

void StageChannel::close()
{
    shared::unmap(header, mapping, kBytes);
    header = nullptr;
    mapping = nullptr;
}

void StageChannel::setLook(const StageLook& l) noexcept
{
    if (header == nullptr)
        return;
    header->lamp.write(l.lamp);
    header->tuned[0].write(l.tuned);
    header->tuned[1].write(l.tunedLoud);
    header->handsIdle.write(l.handsIdle);
    LookButLamp rest;
    std::memcpy(rest.bytes, &l, sizeof rest);
    header->look.write(rest);
}

void StageChannel::setScore(const std::vector<StageNote>& notes) noexcept
{
    if (header == nullptr)
        return;
    const std::size_t n = std::min<std::size_t>(notes.size(), kMaxNotes);
    header->scoreSequence.fetch_add(1, std::memory_order_acq_rel);
    std::atomic_thread_fence(std::memory_order_release);
    if (n > 0)
        std::memcpy(scoreOf(header), notes.data(), n * sizeof(StageNote));
    header->scoreCount = (std::uint32_t) n;
    std::atomic_thread_fence(std::memory_order_release);
    header->scoreSequence.fetch_add(1, std::memory_order_release);
}

void StageChannel::setTransport(const StageTransport& t) noexcept
{
    if (header != nullptr)
        header->transport.write(t);
}

void StageChannel::appIsHere() noexcept
{
    if (header != nullptr)
        header->appNs.store(feedClockNs(), std::memory_order_release);
}

void StageChannel::appLeaves() noexcept
{
    if (header != nullptr)
        header->appNs.store(0, std::memory_order_release);
}

bool StageChannel::wanted(double seconds) const noexcept
{
    Request r;
    for (int v = 0; header != nullptr && v < 2; ++v)
        if (header->requests[v].read(r) != 0 && since(r.ns, seconds))
            return true;
    return false;
}

bool StageChannel::stageIsHere() const noexcept
{
    return header != nullptr && since(header->stageNs.load(std::memory_order_acquire), 2.0);
}

std::string StageChannel::status(float& ms) const
{
    Status s {};
    if (header == nullptr || header->status.read(s) == 0)
        return {};
    ms = s.ms;
    s.text[sizeof s.text - 1] = 0;
    return s.text;
}

void StageChannel::ask(Viewer viewer, Request request) noexcept
{
    if (header == nullptr)
        return;
    request.ns = feedClockNs();
    header->requests[viewer].write(request);
}

bool StageChannel::allowed(std::uint32_t width, std::uint32_t height) noexcept
{
    return width >= 64 && height >= 64 && width <= kMaxSide && height <= kMaxSide && (std::uint64_t) width * height <= kMaxPixels;
}

bool StageChannel::newest(std::uint64_t& serial, Picture& out) const noexcept
{
    if (header == nullptr)
        return false;
    const std::uint64_t n = header->pictures.load(std::memory_order_acquire);
    if (n == 0 || n == serial)
        return false;
    const std::uint32_t slot = (std::uint32_t) ((n - 1) % kSlots);
    const Slot& s = header->slots[slot];
    out.sequence = s.sequence.load(std::memory_order_acquire);
    if ((out.sequence & 1u) != 0)
        return false;
    out.width = s.width;
    out.height = s.height;
    out.feedFrame = s.feedFrame;
    out.slot = slot;
    out.serial = n;
    out.pixels = pixelsOf(header, slot);
    if (!allowed(out.width, out.height) || !stillWhole(out))
        return false;
    serial = n;
    return true;
}

bool StageChannel::stillWhole(const Picture& p) const noexcept
{
    std::atomic_thread_fence(std::memory_order_acquire);
    return header != nullptr && header->slots[p.slot % kSlots].sequence.load(std::memory_order_acquire) == p.sequence;
}

bool StageChannel::look(std::uint32_t& serial, StageLook& out) const noexcept
{
    // The counters only go up: their sum tells a change of any.
    if (header == nullptr)
        return false;
    const std::atomic<std::uint32_t>* const counters[] = { &header->look.sequence, &header->lamp.sequence, &header->tuned[0].sequence, &header->tuned[1].sequence,
                                                             &header->handsIdle.sequence };
    std::uint32_t sum = 0;
    for (const auto* c : counters)
        sum += c->load(std::memory_order_acquire);
    if (sum == serial)
        return false;
    LookButLamp rest;
    StageLook whole;
    const auto later = [](const auto& part, auto& to, std::uint32_t& at) { // what an application older than it never wrote stays as it is made
        at = part.read(to);
        return at != 0 || part.sequence.load(std::memory_order_acquire) == 0;
    };
    std::uint32_t at[5] {};
    at[0] = header->look.read(rest);
    if (at[0] == 0 || !later(header->lamp, whole.lamp, at[1]) || !later(header->tuned[0], whole.tuned, at[2]) || !later(header->tuned[1], whole.tunedLoud, at[3])
        || !later(header->handsIdle, whole.handsIdle, at[4])) // nothing yet, or being written: next time
        return false;
    std::memcpy(static_cast<void*>(&whole), rest.bytes, sizeof rest);
    for (StageMoodTuned* t : { &whole.tuned, &whole.tunedLoud })
        t->place[sizeof t->place - 1] = t->picture[sizeof t->picture - 1] = 0;
    out = whole;
    serial = at[0] + at[1] + at[2] + at[3] + at[4];
    return true;
}

bool StageChannel::score(std::uint32_t& serial, std::vector<StageNote>& out) const
{
    if (header == nullptr)
        return false;
    const std::uint32_t before = header->scoreSequence.load(std::memory_order_acquire);
    if (before == serial || (before & 1u) != 0)
        return false;
    const std::uint32_t n = std::min(header->scoreCount, kMaxNotes);
    std::vector<StageNote> copy(scoreOf(header), scoreOf(header) + n);
    std::atomic_thread_fence(std::memory_order_acquire);
    if (header->scoreSequence.load(std::memory_order_acquire) != before)
        return false; // being written: next time
    out = std::move(copy);
    serial = before;
    return true;
}

bool StageChannel::transport(StageTransport& out) const noexcept
{
    return header != nullptr && header->transport.read(out) != 0;
}

bool StageChannel::appAlive(double seconds) const noexcept
{
    return header != nullptr && since(header->appNs.load(std::memory_order_acquire), seconds);
}

bool StageChannel::demand(Request& out, Viewer& from) const noexcept
{
    if (header == nullptr)
        return false;
    for (const Viewer v : { obs, window }) {
        Request r;
        if (header->requests[v].read(r) != 0 && since(r.ns, 0.5) && allowed(r.width, r.height)) {
            out = r;
            from = v;
            return true;
        }
    }
    return false;
}

void StageChannel::setStatus(const std::string& text, float ms) noexcept
{
    if (header == nullptr)
        return;
    Status s {};
    std::memcpy(s.text, text.data(), std::min(text.size(), sizeof s.text - 1));
    s.ms = ms;
    header->status.write(s);
    header->stageNs.store(feedClockNs(), std::memory_order_release);
}

void StageChannel::stageLeaves() noexcept
{
    if (header != nullptr)
        header->stageNs.store(0, std::memory_order_release);
}

std::uint8_t* StageChannel::begin(std::uint32_t width, std::uint32_t height) noexcept
{
    if (header == nullptr || !allowed(width, height))
        return nullptr;
    writing = (std::uint32_t) (header->pictures.load(std::memory_order_relaxed) % kSlots);
    Slot& s = header->slots[writing];
    // Odd from here on (it already is when a stage was killed in the middle of a picture).
    s.sequence.store(s.sequence.load(std::memory_order_relaxed) | 1u, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    s.width = width;
    s.height = height;
    return pixelsOf(header, writing);
}

void StageChannel::publish(double feedFrame) noexcept
{
    if (header == nullptr)
        return;
    Slot& s = header->slots[writing];
    s.feedFrame = feedFrame;
    std::atomic_thread_fence(std::memory_order_release);
    s.sequence.fetch_add(1, std::memory_order_release); // even
    header->pictures.fetch_add(1, std::memory_order_release);
}

} // namespace pf
