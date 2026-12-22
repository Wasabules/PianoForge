// SPDX-License-Identifier: AGPL-3.0-or-later

// What the plugin understands of a camera's picture (piano_eye.hpp), on keyboards drawn as a camera would see them: from
// several places, in a poor light, with noise, with hands over the keys. Their corners are known: how far the ones found
// are from them is measured. And a camera late by a known time, whose lateness is found again from the notes played.
#include "../src/overlay.hpp"
#include "../src/piano_eye.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;
void check(bool cond, const std::string& what)
{
    std::printf("%s %s\n", cond ? "[PASS]" : "[FAIL]", what.c_str());
    if (!cond)
        ++failures;
}

struct View {
    const char* name;
    double turn, down, roll, far, lens; // degrees: round the piano, looking down, the camera's own lean; white keys; widths
    double x, y;                        // where the keyboard's middle is seen, from the picture's
    bool hands, mirrored;
    int first = 21, last = 108;
};

/// The keys' corners for a camera there, and the picture it takes.
pfobs::Grey photograph(const View& v, int width, int height, pf::PianoPlacement& truth)
{
    using V = std::array<double, 3>;
    const auto view = pfobs::viewOf(v.first, v.last);
    const double rad = 3.14159265358979 / 180.0, wide = view.count;
    const double ct = std::cos(v.turn * rad), st = std::sin(v.turn * rad), cd = std::cos(v.down * rad), sd = std::sin(v.down * rad), cr = std::cos(v.roll * rad), sr = std::sin(v.roll * rad);
    // The camera's axes, the piano's being: x along the keys, y up, z toward the player.
    const V ahead { -st * cd, -sd, -ct * cd }, right0 { ct, 0.0, -st };
    const V down0 { ahead[1] * right0[2] - ahead[2] * right0[1], ahead[2] * right0[0] - ahead[0] * right0[2], ahead[0] * right0[1] - ahead[1] * right0[0] };
    const auto seen = [&](double s, double t) {
        const V p { (s - 0.5) * wide, 0.0, (t - 0.5) * 6.38 };
        const auto dot = [&](const V& a) { return a[0] * p[0] + a[1] * p[1] + a[2] * p[2]; };
        const double z = dot(ahead) + v.far, x0 = dot(right0) / z, y0 = dot(down0) / z;
        double x = (cr * x0 - sr * y0) * v.lens + 0.5 + v.x, y = (sr * x0 + cr * y0) * v.lens * width / height + 0.5 + v.y;
        if (v.mirrored)
            x = 1.0 - x;
        return std::array<double, 2> { x, y };
    };
    const double corner[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    truth.firstKey = (float) v.first;
    truth.lastKey = (float) v.last;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto p = seen(corner[i][0], corner[i][1]);
        truth.corners[2 * i] = (float) p[0];
        truth.corners[2 * i + 1] = (float) p[1];
    }
    std::array<double, 9> m {};
    pf::placementMap(truth, m);
    // The way back: from the picture to the keys.
    const std::array<double, 9> b { m[4] * m[8] - m[5] * m[7], m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4], m[5] * m[6] - m[3] * m[8], m[0] * m[8] - m[2] * m[6],
                                    m[2] * m[3] - m[0] * m[5], m[3] * m[7] - m[4] * m[6], m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3] };
    std::vector<pfobs::KeyShape> black;
    for (int k = v.first; k <= v.last; ++k)
        if (pfobs::isBlack(k))
            black.push_back(pfobs::keyShape(k, (float) wide, view));
    const auto shade = [&](double px, double py) -> double {
        const double w = b[6] * px + b[7] * py + b[8], s = (b[0] * px + b[1] * py + b[2]) / w, t = (b[3] * px + b[4] * py + b[5]) / w;
        const double room = 0.34 + 0.16 * std::sin(9.0 * px + 4.0 * py) * std::sin(13.0 * py) + (std::fmod(px * 7.0, 1.0) < 0.06 ? 0.3 : 0.0); // furniture
        if (s < -0.02 || s > 1.02 || t < -0.9 || t > 1.5)
            return room;
        double c = t < 0.0 ? 0.10 + 0.05 * std::sin(40.0 * s) : t > 1.0 ? (t < 1.12 ? 0.42 : 0.12) : 0.86; // the lid, the keys' fronts, the wood
        if (s < 0.0 || s > 1.0)
            c = 0.09;
        else if (t >= 0.0 && t <= 1.0) {
            const double x = s * wide;
            if (std::fabs(x - std::round(x)) < 0.05)
                c = 0.45;
            for (const auto& k : black)
                if (x > k.x && x < k.x + k.width && t < 4.04 / 6.38)
                    c = t > 0.60 ? 0.22 : 0.07 + (std::fabs(x - k.x - 0.5 * k.width) < 0.07 ? 0.10 : 0.0);
        }
        if (v.hands)
            for (const double at : { 0.33, 0.60 }) { // the palm, five fingers, their shadow
                const double x = (s - at) * wide, y = t - 0.95;
                bool on = x * x / 12.0 + y * y / 0.20 < 1.0 && y > 0.0;
                for (int f = 0; f < 5; ++f)
                    on = on || (std::fabs(x - 1.35 * (f - 2)) < 0.42 && t > 0.50 + 0.07 * std::abs(f - 2) && t < 1.2);
                if (on)
                    return 0.58 + 0.08 * std::sin(3.0 * x);
                if (std::fabs(x - 0.8) < 4.0 && t > 0.40 && t < 1.1)
                    c *= 0.62;
            }
        return c;
    };
    pfobs::Grey g { width, height, {} };
    g.v.resize((std::size_t) width * (std::size_t) height);
    std::mt19937 random(5);
    std::normal_distribution<double> noise(0.0, 0.022);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            double sum = 0.0;
            for (int i = 0; i < 9; ++i)
                sum += shade((x + (i % 3 + 0.5) / 3.0) / width, (y + (i / 3 + 0.5) / 3.0) / height) / 9.0;
            const double light = 0.55 + 0.45 * (double) x / width; // from one side
            g.v[(std::size_t) y * (std::size_t) width + (std::size_t) x] = (float) std::clamp(sum * light + noise(random), 0.0, 1.0);
        }
    return g;
}

/// The furthest a corner found is from the true one, in thousandths of the picture's width.
double away(const pf::PianoPlacement& a, const pf::PianoPlacement& b, int width, int height)
{
    double worst = 0.0;
    for (std::size_t i = 0; i < 4; ++i)
        worst = std::max(worst, std::hypot((double) (a.corners[2 * i] - b.corners[2 * i]), (double) (a.corners[2 * i + 1] - b.corners[2 * i + 1]) * height / width));
    return worst * 1000.0;
}

} // namespace

int main()
{
    constexpr int kWidth = 960, kHeight = 540;
    const View views[] = {
        { "from above", 0, 82, 0, 62, 1.0, 0.0, 0.05, false, false },
        { "from above, hands on the keys", 0, 70, 2, 62, 1.0, 0.01, 0.10, true, false },
        { "from the player's shoulder", 24, 40, 3, 60, 0.95, 0.0, 0.05, true, false },
        { "from the bass end, low", -30, 28, -4, 66, 1.0, 0.02, 0.0, false, false },
        { "in front, far, a mirrored webcam", 0, 45, 0, 80, 1.1, 0.0, 0.15, true, true },
        { "a keyboard of 61 keys", 8, 55, -2, 48, 1.0, 0.0, 0.0, true, false, 36, 96 },
    };
    std::vector<std::string> said(std::size(views));
    std::vector<char> good(std::size(views), 0);
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < std::size(views); ++i)
        threads.emplace_back([&, i] {
            pf::PianoPlacement truth, found;
            const auto picture = photograph(views[i], kWidth, kHeight, truth);
            const float like = pfobs::findPiano(picture, views[i].first, views[i].last, found);
            const double off = away(truth, found, kWidth, kHeight);
            char line[200];
            std::snprintf(line, sizeof line, "the keyboard found, %s (likeness %.2f, the true one %.2f; the corners within %.1f thousandths)", views[i].name, like, pfobs::matchPiano(picture, truth), off);
            said[i] = line;
            good[i] = like >= pfobs::kFound && off < 12.0;
        });
    threads.emplace_back([] {});
    for (auto& t : threads)
        t.join();
    for (std::size_t i = 0; i < std::size(views); ++i)
        check(good[i] != 0, said[i]);

    { // no piano in it: stripes, and noise
        pfobs::Grey g { 640, 360, std::vector<float>(640 * 360) };
        std::mt19937 random(9);
        std::uniform_real_distribution<float> any(0.0f, 1.0f);
        for (int y = 0; y < 360; ++y)
            for (int x = 0; x < 640; ++x)
                g.v[(std::size_t) (y * 640 + x)] = y < 180 ? (x / 9 % 2 != 0 ? 0.8f : 0.2f) : any(random);
        pf::PianoPlacement p;
        const auto before = p;
        const float like = pfobs::findPiano(g, 21, 108, p);
        check(like < pfobs::kFound && p == before, "no keyboard in even stripes and noise (likeness " + std::to_string(like) + ")");
    }

    // A camera at 30 pictures a second, late: the keys struck move, and so do others around them (the hands).
    for (const double late : { 0.045, 0.133, 0.310 }) {
        std::mt19937 random(3);
        std::uniform_real_distribution<double> any(0.0, 1.0);
        std::vector<std::pair<double, int>> notes;
        double t = 0.5;
        while (t < 14.0) {
            notes.push_back({ t, 45 + (int) (any(random) * 36.0) });
            t += 0.12 + 0.55 * any(random);
        }
        pfobs::LagMeter meter;
        for (const auto& [at, key] : notes)
            meter.note(at, key);
        for (int i = 0; i < 16 * 30; ++i) {
            const double from = i / 30.0 - 1.0 / 30.0, to = i / 30.0; // what moved since the picture before, as it was `late` ago
            std::array<float, 88> motion {};
            for (float& v : motion)
                v = (float) (0.004 * any(random));
            for (const auto& [at, key] : notes) {
                const double a = std::max(from - late, at - 0.030), b = std::min(to - late, at + 0.012); // a key goes down in some 40 ms
                if (b > a)
                    for (int k = -2; k <= 2; ++k)
                        motion[(std::size_t) (key - 21 + k)] += (float) ((k == 0 ? 0.11 : 0.05 * any(random)) * (b - a) / 0.042);
                const double u = std::max(from - late, at + 0.18), w = std::min(to - late, at + 0.24); // and up again
                if (w > u)
                    motion[(std::size_t) (key - 21)] += (float) (0.06 * (w - u) / 0.06);
            }
            for (int k = 20; k < 60; ++k) // the hands go by
                motion[(std::size_t) k] += (float) (0.03 * any(random));
            meter.picture(to, motion);
        }
        double found = 0.0, clear = 0.0;
        const bool answered = meter.answer(found, clear);
        char line[160];
        std::snprintf(line, sizeof line, "a camera %.0f ms late is found %.0f ms late (it stands out %.1f)", late * 1e3, found * 1e3, clear);
        check(answered && std::fabs(found - late) < 0.015 && clear > 3.0, line);
    }
    { // nothing played, or notes that nothing seen answers to
        pfobs::LagMeter meter;
        double a = 0.0, b = 0.0;
        const bool none = !meter.answer(a, b);
        std::mt19937 random(4);
        std::uniform_real_distribution<float> any(0.0f, 0.05f);
        for (int i = 0; i < 500; ++i) {
            std::array<float, 88> motion {};
            for (float& v : motion)
                v = any(random);
            meter.picture(i / 30.0, motion);
        }
        for (int i = 0; i < 30; ++i)
            meter.note(1.0 + 0.4 * i, 40 + i);
        const bool answered = meter.answer(a, b);
        std::printf("       motions without a cause stand out %.1f\n", b);
        check(none && (!answered || b < 3.0), "and it does not make one up");
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
