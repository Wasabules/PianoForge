// SPDX-License-Identifier: AGPL-3.0-or-later

// The live convolution reverb (pianoforge/convolver.hpp) against the convolution written out, sample by sample; and what
// comes with the instrument (pianoforge/instrument.hpp).
#include <pianoforge/convolver.hpp>
#include <pianoforge/instrument.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& what)
{
    std::printf("[%s]  %s\n", condition ? "PASS" : "FAIL", what.c_str());
    if (!condition)
        ++failures;
}

std::vector<float> noise(int n, unsigned seed, double decay = 0.0)
{
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> value(-1.0f, 1.0f);
    std::vector<float> x((std::size_t) n);
    for (int i = 0; i < n; ++i)
        x[(std::size_t) i] = value(random) * (float) std::exp(-decay * i);
    return x;
}

std::vector<double> direct(const std::vector<float>& x, const std::vector<float>& h)
{
    std::vector<double> y(x.size(), 0.0);
    for (std::size_t i = 0; i < x.size(); ++i)
        if (x[i] != 0.0f)
            for (std::size_t k = 0; k < h.size() && i + k < y.size(); ++k)
                y[i + k] += (double) x[i] * h[k];
    return y;
}

double energy(const std::vector<float>& x)
{
    double e = 0.0;
    for (const float v : x)
        e += (double) v * v;
    return e;
}

/// The worst difference with the direct convolution, against its peak (dB).
double worst(int responseFrames, bool stereo, const std::vector<int>& blocks)
{
    const auto hl = noise(responseFrames, 1, 3.0 / responseFrames), hr = noise(responseFrames, 2, 2.0 / responseFrames);
    pf::Convolver convolver;
    convolver.load(hl.data(), stereo ? hr.data() : nullptr, responseFrames);
    const double gain = 0.125 / std::sqrt(stereo ? std::max(energy(hl), energy(hr)) : energy(hl));
    // A few bursts, so that the direct sum stays quick; long enough to pass through every part of the response.
    const int n = responseFrames + 14000;
    std::vector<float> l((std::size_t) n, 0.0f), r((std::size_t) n, 0.0f);
    const auto a = noise(300, 3), b = noise(300, 4);
    for (const int at : { 0, 5003, 9211 })
        for (int i = 0; i < 300; ++i) {
            l[(std::size_t) (at + i)] = a[(std::size_t) i];
            r[(std::size_t) (at + i)] = b[(std::size_t) i];
        }
    const auto wantL = direct(l, hl), wantR = direct(r, stereo ? hr : hl);
    std::size_t next = 0;
    for (int at = 0; at < n;) {
        const int count = std::min(blocks[next++ % blocks.size()], n - at);
        convolver.process(l.data() + at, r.data() + at, count);
        at += count;
    }
    double peak = 0.0, apart = 0.0;
    for (int i = 0; i < n; ++i) {
        const auto k = (std::size_t) i;
        peak = std::max({ peak, std::abs(gain * wantL[k]), std::abs(gain * wantR[k]) });
        apart = std::max({ apart, std::abs(gain * wantL[k] - l[k]), std::abs(gain * wantR[k] - r[k]) });
    }
    return 20.0 * std::log10(apart / peak + 1e-12);
}

} // namespace

int main()
{
    for (const int frames : { 1, 100, 128, 129, 2047, 2049, 8192, 8193, 30011 }) {
        const double stereo = worst(frames, true, { 128 });
        const double odd = worst(frames, true, { 128, 37, 512, 1, 90, 1024 });
        char text[160];
        std::snprintf(text, sizeof text, "a response of %d samples as the direct sum: %.0f dB apart in blocks of 128, %.0f dB in uneven ones",
                      frames, stereo, odd);
        check(stereo < -100.0 && odd < -100.0, text);
    }
    check(worst(5000, false, { 128 }) < -100.0, "a mono response: both sides through it");

    { // reset: silence, whatever was played
        const auto h = noise(20000, 5);
        pf::Convolver convolver;
        check(!convolver.loaded(), "nothing loaded: no reverb");
        convolver.load(h.data(), nullptr, (int) h.size());
        auto l = noise(9000, 6), r = noise(9000, 7);
        convolver.process(l.data(), r.data(), 9000);
        convolver.reset();
        std::vector<float> zl(30000, 0.0f), zr(30000, 0.0f);
        convolver.process(zl.data(), zr.data(), 30000);
        check(energy(zl) == 0.0 && energy(zr) == 0.0, "reset: what was played before is forgotten");
        convolver.load(nullptr, nullptr, 0);
        check(!convolver.loaded(), "a response taken away");
    }

    { // The cost: a 6 s hall in stereo, in blocks of 128 at 48 kHz; the worst block matters as much as the mean.
        const int frames = 6 * 48000;
        const auto hl = noise(frames, 8, 7.0 / frames), hr = noise(frames, 9, 7.0 / frames);
        pf::Convolver convolver;
        convolver.load(hl.data(), hr.data(), frames);
        auto l = noise(128, 10), r = noise(128, 11);
        double total = 0.0, slowest = 0.0;
        const int blocks = 4 * 48000 / 128;
        std::vector<double> times;
        for (int b = 0; b < blocks; ++b) {
            auto x = l, y = r;
            const auto t0 = std::chrono::steady_clock::now();
            convolver.process(x.data(), y.data(), 128);
            times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            total += times.back();
        }
        std::sort(times.begin(), times.end());
        slowest = times[times.size() * 995 / 1000];
        const double period = 1000.0 * 128 / 48000;
        const bool timing = std::getenv("PIANOFORGE_NO_TIMING") == nullptr;
        char text[200];
        std::snprintf(text, sizeof text, "a 6 s stereo response: %.1f %% of the time of the sound, 99.5 %% of the blocks under %.2f ms of their %.2f",
                      100.0 * total / (blocks * period), slowest, period);
        if (timing)
            check(total / (blocks * period) < 0.25 && slowest < 0.6 * period, text);
        else
            std::printf("[INFO]  %s\n", text);
    }

    { // What comes with the instrument
        bool known = true;
        for (const auto& p : pf::instrumentPresets())
            for (const auto& [key, value] : p.values) {
                if (std::strcmp(key, "roomPreset") == 0)
                    known = known && value >= 1 && value <= (double) pf::kRoomPresets.size();
                if (std::strcmp(key, "roomPosition") == 0) // and the distance the position stands for
                    for (const auto& [other, metres] : p.values)
                        if (std::strcmp(other, "roomDistance") == 0)
                            known = known && metres == (double) pf::kListeningPositions[(std::size_t) value - 1].distance;
            }
        check(known && pf::instrumentPresets().size() == 10, "ten factory presets, their rooms and positions among those listed");
        const auto offsets = pf::pitchClassOffsets(pf::kTemperaments[4], 0);
        check(offsets[9] == 0.0 && std::abs(offsets[4] - offsets[0] - (-13.686)) < 1e-9, "a temperament keeps A4 and its thirds");
    }

    std::printf(failures == 0 ? "All good\n" : "%d failure(s)\n", failures);
    return failures;
}
