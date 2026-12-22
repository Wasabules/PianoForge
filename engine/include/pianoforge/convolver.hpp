// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace pf {

/// A complex Fourier transform of a power of two, in place, real and imaginary parts apart (the loops then vectorise).
/// inverse() is not scaled: forward then inverse gives the input times size().
class Fft {
public:
    void prepare(int size)
    {
        n = size;
        order.assign((std::size_t) n, 0);
        int bits = 0;
        while ((1 << bits) < n)
            ++bits;
        for (int i = 0; i < n; ++i)
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b))
                    order[(std::size_t) i] |= 1 << (bits - 1 - b);
        // The twiddles of every stage one after the other: for a half-length h, h of them from index h.
        cosines.assign((std::size_t) n, 0.0f);
        sines.assign((std::size_t) n, 0.0f);
        for (int h = 1; h < n; h *= 2)
            for (int k = 0; k < h; ++k) {
                const double angle = -3.14159265358979323846 * k / h;
                cosines[(std::size_t) (h + k)] = (float) std::cos(angle);
                sines[(std::size_t) (h + k)] = (float) std::sin(angle);
            }
    }
    int size() const noexcept { return n; }

    void forward(float* re, float* im) const noexcept
    {
        for (int i = 0; i < n; ++i)
            if (const int j = order[(std::size_t) i]; j > i) {
                std::swap(re[i], re[j]);
                std::swap(im[i], im[j]);
            }
        for (int h = 1; h < n; h *= 2) {
            const float* c = cosines.data() + h;
            const float* s = sines.data() + h;
            for (int start = 0; start < n; start += 2 * h)
                butterflies(re + start, im + start, re + start + h, im + start + h, c, s, h);
        }
    }
    void inverse(float* re, float* im) const noexcept { forward(im, re); } // (the parts exchanged: the conjugate's)

private:
#if defined(_MSC_VER)
#define PF_RESTRICT __restrict
#else
#define PF_RESTRICT __restrict__
#endif
    static void butterflies(float* PF_RESTRICT ar, float* PF_RESTRICT ai, float* PF_RESTRICT br, float* PF_RESTRICT bi,
                            const float* PF_RESTRICT c, const float* PF_RESTRICT s, int h) noexcept
    {
        for (int k = 0; k < h; ++k) {
            const float tr = br[k] * c[k] - bi[k] * s[k];
            const float ti = br[k] * s[k] + bi[k] * c[k];
            br[k] = ar[k] - tr;
            bi[k] = ai[k] - ti;
            ar[k] += tr;
            ai[k] += ti;
        }
    }

    int n = 0;
    std::vector<int> order;
    std::vector<float> cosines, sines;
};

/// A convolution reverb for playing live: a stereo sound through an impulse response of any length, with no latency and
/// an even cost from one audio block to the next (Gardner's partitions).
///
/// The response is cut in four: its first 128 samples run as a plain filter (what makes it latency-free); then three
/// parts in blocks of 128, 1024 and 4096 samples, each block convolved in the frequency domain. A part whose blocks
/// hold B samples starts 2 B samples into the response (128 for the first one, computed at once), so that it has the
/// time of a whole block to compute the next one: that work is spread over the 128-sample steps of that time (the
/// transform in the first, the products shared between the next ones, the transform back in the last but one: never two
/// of a part's transforms in one step).
///
/// The left side goes through the response's left channel, the right one through its right (or both through a mono
/// response), as juce::dsp::Convolution does for the application; the response is normalised alike, so that a level
/// set there means the same here. process() replaces the sound by the reverb alone.
///
/// load() allocates (not while process() runs: one thread, or a pause); process() and reset() do not.
class Convolver {
public:
    static constexpr int kStep = 128;

    /// `right` may be null (a mono response). The response is at the sound's own rate.
    void load(const float* left, const float* right, int frames)
    {
        length = std::max(frames, 0);
        if (left == nullptr || length == 0) {
            length = 0;
            return;
        }
        const float* sides[2] = { left, right != nullptr ? right : left };
        double loudest = 0.0;
        for (const auto* x : sides) {
            double e = 0.0;
            for (int i = 0; i < length; ++i)
                e += (double) x[i] * x[i];
            loudest = std::max(loudest, e);
        }
        const float gain = loudest < 1e-8 ? 1.0f : (float) (0.125 / std::sqrt(loudest));
        for (int c = 0; c < 2; ++c) {
            head[c].assign(kStep, 0.0f); // backwards: the filter's loop then goes forward through the sound
            for (int i = 0; i < std::min(kStep, length); ++i)
                head[c][(std::size_t) (kStep - 1 - i)] = gain * sides[c][i];
            past[c].assign(2 * kStep, 0.0f);
        }
        const int starts[kParts + 1] = { kStep, 2048, 8192, length };
        const int blocks[kParts] = { kStep, 1024, 4096 };
        for (int p = 0; p < kParts; ++p)
            parts[p].prepare(sides, gain, starts[p], std::min(length, p + 1 < kParts ? starts[p + 1] : length), blocks[p]);
        reset();
    }
    bool loaded() const noexcept { return length > 0; }
    int frames() const noexcept { return length; }

    /// Silence: what was played before is forgotten.
    void reset() noexcept
    {
        for (auto& x : past)
            std::fill(x.begin(), x.end(), 0.0f);
        for (auto& p : parts)
            p.reset();
        filled = 0;
    }

    void process(float* left, float* right, int n) noexcept
    {
        if (!loaded())
            return;
        while (n > 0) {
            const int count = std::min(n, kStep - filled);
            float* io[2] = { left, right };
            for (int c = 0; c < 2; ++c) {
                // `past` holds the previous step then this one: the filter reaches back 127 samples.
                float* x = past[c].data() + kStep + filled;
                std::copy(io[c], io[c] + count, x);
                const float* h = head[c].data();
                for (int i = 0; i < count; ++i) {
                    const float* from = x + i - (kStep - 1);
                    float lanes[8] = {};
                    for (int k = 0; k < kStep; k += 8)
                        for (int j = 0; j < 8; ++j)
                            lanes[j] += h[k + j] * from[k + j];
                    float y = 0.0f;
                    for (const float v : lanes)
                        y += v;
                    io[c][i] = y;
                }
                for (auto& p : parts)
                    p.read(c, filled, io[c], count);
            }
            filled += count;
            if (filled == kStep) { // a step complete: to the parts, which prepare their next blocks
                for (auto& p : parts)
                    p.step(past[0].data() + kStep, past[1].data() + kStep);
                for (auto& x : past)
                    std::copy(x.begin() + kStep, x.end(), x.begin());
                filled = 0;
            }
            left += count;
            right += count;
            n -= count;
        }
    }

private:
    static constexpr int kParts = 3;

    /// One part of the response, in blocks of `block` samples: a uniformly partitioned overlap-save convolution. Both
    /// sides share one complex transform (left real, right imaginary), told apart by symmetry for the products.
    struct Part {
        int block = 0, count = 0, steps = 1, at = 0, newest = 0, done = 0;
        Fft fft;
        std::vector<float> responseRe[2], responseIm[2]; // count x (block + 1) bins, per side
        std::vector<float> soundRe[2], soundIm[2];       // the last `count` blocks' spectra, a ring
        std::vector<float> sumRe[2], sumIm[2];           // the products so far
        std::vector<float> input[2];                     // the last two blocks of the sound
        std::vector<float> ready[2], next[2];            // the block being heard, the one after it
        std::vector<float> re, im;                       // the transforms' room

        void prepare(const float* const* sides, float gain, int from, int to, int blockSize)
        {
            block = blockSize;
            steps = block / kStep;
            count = to > from ? (to - from + block - 1) / block : 0;
            if (count == 0)
                return;
            fft.prepare(2 * block);
            re.assign((std::size_t) (2 * block), 0.0f);
            im.assign((std::size_t) (2 * block), 0.0f);
            const auto bins = (std::size_t) (block + 1);
            for (int c = 0; c < 2; ++c) {
                for (auto* v : { &responseRe[c], &responseIm[c], &soundRe[c], &soundIm[c] })
                    v->assign(bins * (std::size_t) count, 0.0f);
                for (auto* v : { &sumRe[c], &sumIm[c] })
                    v->assign(bins, 0.0f);
                input[c].assign((std::size_t) (2 * block), 0.0f);
                ready[c].assign((std::size_t) block, 0.0f);
                next[c].assign((std::size_t) block, 0.0f);
            }
            const float scale = gain / (float) (2 * block); // (the inverse transform is not scaled)
            for (int k = 0; k < count; ++k) {
                std::fill(re.begin(), re.end(), 0.0f);
                std::fill(im.begin(), im.end(), 0.0f);
                const int first = from + k * block, held = std::min(block, to - first);
                for (int i = 0; i < held; ++i) {
                    re[(std::size_t) i] = scale * sides[0][first + i];
                    im[(std::size_t) i] = scale * sides[1][first + i];
                }
                fft.forward(re.data(), im.data());
                split(&responseRe[0][bins * (std::size_t) k], &responseIm[0][bins * (std::size_t) k],
                      &responseRe[1][bins * (std::size_t) k], &responseIm[1][bins * (std::size_t) k]);
            }
        }

        void reset() noexcept
        {
            for (int c = 0; c < 2; ++c)
                for (auto* v : { &soundRe[c], &soundIm[c], &sumRe[c], &sumIm[c], &input[c], &ready[c], &next[c] })
                    std::fill(v->begin(), v->end(), 0.0f);
            at = newest = 0;
            done = count; // nothing to compute before a first block is in
        }

        void read(int side, int filled, float* out, int n) const noexcept
        {
            if (count == 0)
                return;
            const float* y = ready[side].data() + at * kStep + filled;
            for (int i = 0; i < n; ++i)
                out[i] += y[i];
        }

        /// 128 more samples of the sound; then this step's share of the work.
        void step(const float* left, const float* right) noexcept
        {
            if (count == 0)
                return;
            const float* sound[2] = { left, right };
            for (int c = 0; c < 2; ++c)
                std::copy(sound[c], sound[c] + kStep, input[c].begin() + block + at * kStep);
            if (at < steps - 2) // (a part of several steps: what the last begin() asked for, before this block ends)
                multiply((count * (at + 1) + steps - 3) / (steps - 2));
            else if (at == steps - 2)
                finish();
            if (++at < steps)
                return;
            at = 0;
            if (steps == 1) { // blocks of one step: heard from the next one, computed at once
                begin();
                multiply(count);
                finish();
            }
            for (int c = 0; c < 2; ++c)
                std::swap(ready[c], next[c]);
            if (steps > 1)
                begin();
        }

        /// A block of the sound complete: its transform, and the products to do from now on.
        void begin() noexcept
        {
            newest = newest == 0 ? count - 1 : newest - 1;
            std::copy(input[0].begin(), input[0].end(), re.begin());
            std::copy(input[1].begin(), input[1].end(), im.begin());
            for (auto& x : input)
                std::copy(x.begin() + block, x.end(), x.begin());
            fft.forward(re.data(), im.data());
            const auto o = (std::size_t) (block + 1) * (std::size_t) newest;
            split(&soundRe[0][o], &soundIm[0][o], &soundRe[1][o], &soundIm[1][o]);
            for (int c = 0; c < 2; ++c) {
                std::fill(sumRe[c].begin(), sumRe[c].end(), 0.0f);
                std::fill(sumIm[c].begin(), sumIm[c].end(), 0.0f);
            }
            done = 0;
        }

        /// The products of the response's blocks with the sound's, up to the response's block `end`.
        void multiply(int end) noexcept
        {
            for (; done < std::min(end, count); ++done) {
                const auto bins = (std::size_t) (block + 1);
                const auto h = bins * (std::size_t) done, x = bins * (std::size_t) ((newest + done) % count);
                for (int c = 0; c < 2; ++c)
                    accumulate(sumRe[c].data(), sumIm[c].data(), &responseRe[c][h], &responseIm[c][h], &soundRe[c][x], &soundIm[c][x],
                               block + 1);
            }
        }

        /// The products' transform back: the next block to hear.
        void finish() noexcept
        {
            // left + i right, from the two halves of spectra (the other half is their conjugate).
            for (int k = 0; k <= block; ++k) {
                const auto i = (std::size_t) k;
                re[i] = sumRe[0][i] - sumIm[1][i];
                im[i] = sumIm[0][i] + sumRe[1][i];
                if (k > 0 && k < block) {
                    const auto j = (std::size_t) (2 * block - k);
                    re[j] = sumRe[0][i] + sumIm[1][i];
                    im[j] = sumRe[1][i] - sumIm[0][i];
                }
            }
            fft.inverse(re.data(), im.data());
            std::copy(re.begin() + block, re.end(), next[0].begin()); // overlap-save: the second half is whole
            std::copy(im.begin() + block, im.end(), next[1].begin());
        }

        /// The spectra of two real signals from the transform of left + i right.
        void split(float* lr, float* li, float* rr, float* ri) const noexcept
        {
            const int n = 2 * block;
            for (int k = 0; k <= block; ++k) {
                const auto a = (std::size_t) k, b = (std::size_t) ((n - k) % n);
                lr[k] = 0.5f * (re[a] + re[b]);
                li[k] = 0.5f * (im[a] - im[b]);
                rr[k] = 0.5f * (im[a] + im[b]);
                ri[k] = 0.5f * (re[b] - re[a]);
            }
        }

        static void accumulate(float* PF_RESTRICT sr, float* PF_RESTRICT si, const float* PF_RESTRICT hr, const float* PF_RESTRICT hi,
                               const float* PF_RESTRICT xr, const float* PF_RESTRICT xi, int n) noexcept
        {
            for (int k = 0; k < n; ++k) {
                sr[k] += hr[k] * xr[k] - hi[k] * xi[k];
                si[k] += hr[k] * xi[k] + hi[k] * xr[k];
            }
        }
    };

    int length = 0, filled = 0;
    std::vector<float> head[2], past[2];
    Part parts[kParts];
};

#undef PF_RESTRICT

} // namespace pf
