// SPDX-License-Identifier: AGPL-3.0-or-later

#include "ImproviserPlayer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pf::app {

namespace {
constexpr double kFirstWait = 2.0; // seconds written before a piece starts; doubled each time the engine falls behind
}

int ImproviserPlayer::begin()
{
    const std::scoped_lock lock(mutex);
    pending.clear();
    given.clear();
    ++givenSerial;
    static std::atomic<int> numbers { 0 };
    writing = ++numbers;
    lastEvent = 0.0;
    complete = 0.0;
    finished = false;
    waitCount = 0;
    heard = 0.0;
    waiting = true;
    piece.store(writing, std::memory_order_release); // last: the audio thread then finds the rest reset
    return writing;
}

void ImproviserPlayer::stop()
{
    const std::scoped_lock lock(mutex);
    pending.clear();
    given.clear();
    ++givenSerial;
    writing = 0;
    piece.store(0, std::memory_order_release);
    waiting = false;
}

void ImproviserPlayer::add(const Event& e)
{
    pending.push_back(e);
    std::push_heap(pending.begin(), pending.end(), [](const Event& a, const Event& b) {
        return a.t != b.t ? a.t > b.t : a.order() > b.order();
    });
    lastEvent = std::max(lastEvent, e.t);
}

void ImproviserPlayer::note(int number, double t, double duration, int key, int velocity)
{
    const std::scoped_lock lock(mutex);
    if (number != writing || number == 0 || key < 0 || key > 127 || !std::isfinite(t) || !std::isfinite(duration) || duration <= 0.0)
        return;
    t = std::max(t, 0.0);
    const auto k = (std::uint8_t) key;
    add({ t, number, 0x90, k, (std::uint8_t) std::clamp(velocity, 1, 127) });
    add({ t + std::min(duration, 60.0), number, 0x80, k, 0 });
    given.push_back({ t, t + std::min(duration, 60.0), k, (std::uint8_t) std::clamp(velocity, 1, 127), 0, {} });
    ++givenSerial;
}

bool ImproviserPlayer::notes(int& serial, std::vector<pf::StageNote>& out)
{
    constexpr double kOver = 20.0; // seconds after its end
    const std::scoped_lock lock(mutex);
    if (serial == givenSerial)
        return false;
    serial = givenSerial;
    const double now = heard.load();
    std::erase_if(given, [now](const pf::StageNote& n) { return n.end < now - kOver; });
    out = given;
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    return true;
}

void ImproviserPlayer::pedal(int number, double t, int value)
{
    const std::scoped_lock lock(mutex);
    if (number == writing && number != 0 && std::isfinite(t))
        add({ std::max(t, 0.0), number, 0xB0, 64, (std::uint8_t) std::clamp(value, 0, 127) });
}

void ImproviserPlayer::hand(double upTo)
{
    const auto later = [](const Event& a, const Event& b) { return a.t != b.t ? a.t > b.t : a.order() > b.order(); };
    while (!pending.empty() && pending.front().t < upTo) {
        const auto scope = fifo.write(1);
        if (scope.blockSize1 + scope.blockSize2 == 0) { // full: the rest at the next call
            upTo = pending.front().t;
            break;
        }
        queue[(std::size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)] = pending.front();
        std::pop_heap(pending.begin(), pending.end(), later);
        pending.pop_back();
    }
    complete.store(std::max(complete.load(), upTo), std::memory_order_release);
}

void ImproviserPlayer::written(int number, double t)
{
    const std::scoped_lock lock(mutex);
    if (number == writing && number != 0 && std::isfinite(t))
        hand(t);
}

void ImproviserPlayer::end(int number)
{
    const std::scoped_lock lock(mutex);
    if (number != writing || number == 0)
        return;
    hand(lastEvent + 0.001);
    finished = true;
}

void ImproviserPlayer::release(juce::MidiBuffer& midi, int at) noexcept
{
    for (std::size_t k = 0; k < sounding.size(); ++k)
        if (sounding[k] != 0) {
            midi.addEvent(juce::MidiMessage(0x80, (int) k, 0), at);
            sounding[k] = 0;
        }
    if (pedalDown)
        midi.addEvent(juce::MidiMessage(0xB0, 64, 0), at);
    pedalDown = false;
}

void ImproviserPlayer::render(juce::MidiBuffer& midi, int numSamples, double sampleRate, int stride, int offset) noexcept
{
    if (const int now = piece.load(std::memory_order_acquire); now != current) {
        release(midi, offset);
        current = now;
        clock = 0.0;
        wanted = kFirstWait;
        started = false;
    }
    if (current == 0) {
        if (const int left = fifo.getNumReady(); left > 0) // what a dropped piece had queued
            fifo.finishedRead(left);
        return;
    }
    if (sampleRate <= 0.0 || numSamples <= 0)
        return;
    const bool over = finished.load(std::memory_order_acquire);
    const double limit = complete.load(std::memory_order_acquire);
    const double length = numSamples / sampleRate;
    if (!started) {
        if (!over && limit < clock + wanted) {
            waiting.store(true, std::memory_order_relaxed);
            return;
        }
        started = true;
        waiting.store(false, std::memory_order_relaxed);
    }
    const double until = std::min(clock + length, limit);
    for (;;) {
        const int ready = fifo.getNumReady();
        if (ready == 0)
            break;
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToRead(1, start1, size1, start2, size2);
        const auto e = queue[(std::size_t) (size1 > 0 ? start1 : start2)];
        if (e.piece == current) {
            if (e.t >= until)
                break;
            const int frame = std::clamp((int) std::floor((e.t - clock) * sampleRate), 0, numSamples - 1);
            const int at = offset + frame * stride;
            if (e.status == 0xB0) {
                pedalDown = e.data2 > 0;
                midi.addEvent(juce::MidiMessage(e.status, e.data1, e.data2), at);
            } else if (e.status == 0x90) { // a key already down is struck again: its earlier note's end is then not its own
                if (sounding[e.data1] > 0)
                    midi.addEvent(juce::MidiMessage(0x80, e.data1, 0), at);
                sounding[e.data1] = (std::uint8_t) std::min(255, sounding[e.data1] + 1);
                midi.addEvent(juce::MidiMessage(e.status, e.data1, e.data2), at);
            } else if (sounding[e.data1] > 0 && --sounding[e.data1] == 0) {
                midi.addEvent(juce::MidiMessage(0x80, e.data1, 0), at);
            }
        }
        fifo.finishedRead(1);
    }
    if (clock + length <= limit) {
        clock += length;
    } else {
        clock = std::max(clock, limit);
        if (over) { // the last note has been released
            release(midi, offset + (numSamples - 1) * stride);
            int expected = current;
            piece.compare_exchange_strong(expected, 0);
            current = 0;
        } else {
            started = false;
            wanted = std::min(2.0 * wanted, kMostAhead - 0.5);
            waitCount.fetch_add(1, std::memory_order_relaxed);
            waiting.store(true, std::memory_order_relaxed);
        }
    }
    heard.store(clock, std::memory_order_relaxed);
}

} // namespace pf::app
