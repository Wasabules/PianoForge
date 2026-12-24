// SPDX-License-Identifier: AGPL-3.0-or-later

#include "piano_eye.hpp"

#include "overlay.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace pfobs {

namespace {

constexpr float kBlackDepth = 4.04f / 6.38f; // a black key's length, of a white one's
constexpr double kLength = 6.38;             // a white key's length, in widths

/// The keyboard as drawn for the comparison: across it, points in steps of a fifth of a white key; down it, rows.
struct Drawn {
    struct Point {
        float s, t;
        bool white;
    };
    std::vector<std::vector<Point>> blocks; // an octave's width each: compared apart, for the light is not the same everywhere
    std::vector<Point> front, back;         // just beyond the keys: darker than they are
    std::vector<Point> frontKeys, backKeys; // and the white keys beside

    /// `edge`: how near the keys' ends the last points are, of their length.
    Drawn(int first, int last, int across, int rows, float edge)
    {
        const KeyView view = viewOf(first, last);
        const int whites = (int) std::lround(view.count), perBlock = 7, n = std::max(1, (whites + perBlock / 2) / perBlock);
        blocks.resize((std::size_t) n);
        std::vector<KeyShape> black;
        for (int k = first; k <= last; ++k)
            if (isBlack(k))
                black.push_back(keyShape(k, (float) whites, view));
        for (int i = 0; i < whites * across; ++i) {
            const float x = ((float) i + 0.5f) / (float) across;
            float in = -1.0f; // how far inside a black key (its edges are left out: seen a little from the side)
            for (const KeyShape& b : black)
                in = std::max(in, 0.5f * b.width - std::fabs(x - b.x - 0.5f * b.width));
            const auto block = (std::size_t) std::min(n - 1, i / across / perBlock);
            const float s = x / (float) whites;
            for (int r = 0; r < rows; ++r) {
                const float t = ((float) r + 0.5f) / (float) rows;
                const bool deep = t < kBlackDepth;
                if (std::fabs(t - kBlackDepth) < 0.5f * edge || (deep && std::fabs(in) < 0.06f))
                    continue;
                blocks[block].push_back({ s, t, !(deep && in > 0.0f) });
            }
            front.push_back({ s, 1.0f + edge, false });
            frontKeys.push_back({ s, 1.0f - edge, true });
            if (in < -0.06f) {
                back.push_back({ s, -edge, false });
                backKeys.push_back({ s, edge, true });
            }
        }
    }
};

using Map = std::array<double, 9>; // of (s, t), to the picture's pixels

float seen(const Grey& g, const Map& m, float s, float t) noexcept
{
    const double w = m[6] * (double) s + m[7] * (double) t + m[8];
    if (w * m[8] <= 1e-9)
        return -1.0f;
    return g.at((float) ((m[0] * (double) s + m[1] * (double) t + m[2]) / w), (float) ((m[3] * (double) s + m[4] * (double) t + m[5]) / w));
}

float mean(const Grey& g, const Map& m, const std::vector<Drawn::Point>& points) noexcept
{
    float sum = 0.0f;
    int n = 0;
    for (const auto& p : points)
        if (const float v = seen(g, m, p.s, p.t); v >= 0.0f) {
            sum += v;
            ++n;
        }
    return n * 2 > (int) points.size() ? sum / (float) n : -1.0f;
}

/// How alike the drawn keyboard and the picture are: octave by octave, the correlation of the two; the worst quarter
/// (where the hands are) counts for less, but counts: a keyboard laid an octave aside matches everywhere but at its end.
/// And a little for the edges, where the keys end and something darker begins.
float likeness(const Grey& g, const Map& m, const Drawn& d)
{
    std::array<float, 16> each {};
    std::size_t n = 0;
    for (const auto& block : d.blocks) {
        double a = 0, b = 0, aa = 0, bb = 0, ab = 0;
        int count = 0, out = 0;
        for (const auto& p : block) {
            const float v = seen(g, m, p.s, p.t);
            if (v < 0.0f) {
                ++out;
                continue;
            }
            const double x = v, y = p.white ? 1.0 : 0.0;
            a += x, b += y, aa += x * x, bb += y * y, ab += x * y;
            ++count;
        }
        const double va = aa - a * a / std::max(1, count), vb = bb - b * b / std::max(1, count);
        const double inside = (double) count / (double) std::max(1, count + out);
        // (Nearly flat, a wall: nothing is alike in it.)
        const double r = va > 0.0004 * count && vb > 0.0 ? (ab - a * b / count) / std::sqrt(va * vb) : 0.0;
        if (n < each.size())
            each[n++] = (float) (r * inside);
    }
    std::sort(each.begin(), each.begin() + (std::ptrdiff_t) n, std::greater<>());
    const std::size_t kept = std::max<std::size_t>(1, n - n / 4);
    const float body = 0.5f * (std::accumulate(each.begin(), each.begin() + (std::ptrdiff_t) kept, 0.0f) / (float) kept
                               + std::accumulate(each.begin(), each.begin() + (std::ptrdiff_t) n, 0.0f) / (float) std::max<std::size_t>(1, n));
    float edges = 0.0f;
    for (const auto& [beyond, keys] : { std::pair { &d.front, &d.frontKeys }, std::pair { &d.back, &d.backKeys } }) {
        const float outside = mean(g, m, *beyond), inside = mean(g, m, *keys);
        if (inside > 0.0f && outside >= 0.0f)
            edges += std::clamp((inside - outside) / inside * 2.5f, 0.0f, 1.0f);
    }
    return 0.90f * body + 0.05f * edges;
}

/// The dark stretches of a line of the picture: their middles.
void darkRuns(const std::vector<float>& line, std::vector<float>& middles)
{
    middles.clear();
    const int n = (int) line.size(), reach = std::max(12, n / 22);
    std::vector<double> sum((std::size_t) n + 1, 0.0), square((std::size_t) n + 1, 0.0);
    for (int i = 0; i < n; ++i) {
        const double v = std::max(0.0f, line[(std::size_t) i]);
        sum[(std::size_t) i + 1] = sum[(std::size_t) i] + v;
        square[(std::size_t) i + 1] = square[(std::size_t) i] + v * v;
    }
    int from = -1;
    float before = 0.0f, begun = 0.0f;
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - reach), b = std::min(n, i + reach + 1);
        const double m = (sum[(std::size_t) b] - sum[(std::size_t) a]) / (b - a), var = (square[(std::size_t) b] - square[(std::size_t) a]) / (b - a) - m * m;
        const float over = var > 0.0009 ? line[(std::size_t) i] - (float) m : 1.0f; // (nothing there: light)
        const bool dark = over < 0.0f;
        const float cross = std::clamp(before / std::max(1e-6f, before - over), 0.0f, 1.0f); // where it went through the middle grey
        if (dark && from < 0) {
            from = i;
            begun = (float) i - 1.0f + cross;
        } else if (!dark && from >= 0) {
            if (i - from >= 2)
                middles.push_back(0.5f * (begun + (float) i - 1.0f + cross));
            from = -1;
        }
        before = over;
    }
}

/// Along a line: where the white key's edge u (in widths, from a C) is seen: (a u + b) / (c u + 1).
struct Along {
    double a = 0, b = 0, c = 0;
    double at(double u) const noexcept { return (a * u + b) / (c * u + 1.0); }
};

constexpr double kBlackAt[5] = { 0.88, 2.12, 3.88, 5.0, 6.12 }; // the black keys' middles in an octave (overlay.hpp's)
double blackAt(int i) noexcept { const int o = i >= 0 ? i / 5 : -((4 - i) / 5); return kBlackAt[i - 5 * o] + 7.0 * o; }

bool fit(const std::vector<std::pair<double, double>>& pairs, Along& out)
{
    // x = a u + b - c u x, least squares, u brought near 0.
    double mid = 0.0, wide = 0.0;
    for (const auto& [u, x] : pairs)
        mid += u / (double) pairs.size(), wide = std::max(wide, std::fabs(x));
    double n[3][4] {};
    for (const auto& [u0, x0] : pairs) {
        const double u = (u0 - mid) / 10.0, x = x0 / wide, row[3] = { u, 1.0, -u * x };
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j)
                n[i][j] += row[i] * row[j];
            n[i][3] += row[i] * x;
        }
        n[2][2] += 1e-7;
    }
    for (int i = 0; i < 3; ++i) {
        int best = i;
        for (int j = i + 1; j < 3; ++j)
            if (std::fabs(n[j][i]) > std::fabs(n[best][i]))
                best = j;
        std::swap(n[i], n[best]);
        if (std::fabs(n[i][i]) < 1e-12)
            return false;
        for (int j = 0; j < 3; ++j)
            if (j != i) {
                const double f = n[j][i] / n[i][i];
                for (int k = i; k < 4; ++k)
                    n[j][k] -= f * n[i][k];
            }
    }
    const double a = n[0][3] / n[0][0] * wide / 10.0, b = n[1][3] / n[1][1] * wide, c = n[2][3] / n[2][2] / 10.0;
    // (a (u - mid) + b) / (c (u - mid) + 1), written on u.
    const double w = 1.0 - c * mid;
    if (w < 0.05)
        return false;
    out = { a / w, (b - a * mid) / w, c / w };
    return true;
}

struct Line {
    float x0, y0, dx, dy;  // its beginning, and a step of one pixel
    Along along;           // from the bass, in white widths from an A... (see `phase`)
    int matched = 0;       // black keys recognized
    float score = 0.0f;
};

/// The black keys in a line's dark stretches: the longest row of them whose gaps go by twos and threes.
bool readLine(const std::vector<float>& middles, float length, Line& out)
{
    const int n = (int) middles.size();
    out.matched = 0;
    out.score = 0.0f;
    if (n < 10)
        return false;
    for (int start = 0; start + 9 <= n; start += 3)
        for (int phase = 0; phase < 5; ++phase) {
            std::vector<std::pair<double, double>> pairs;
            for (int i = 0; i < 9; ++i)
                pairs.push_back({ blackAt(phase + i), middles[(std::size_t) (start + i)] });
            Along f;
            if (!fit(pairs, f))
                continue;
            double worst = 0.0;
            const double width = (f.at(blackAt(phase + 8)) - f.at(blackAt(phase))) / (blackAt(phase + 8) - blackAt(phase));
            if (width < 4.0)
                continue;
            for (const auto& [u, x] : pairs)
                worst = std::max(worst, std::fabs(f.at(u) - x));
            if (worst > 0.24 * width)
                continue;
            // The rest of the line, from there outward: the keys it foretells, found or not.
            int found = 0, missed = 0;
            double off = 0.0;
            for (int round = 0; round < 3; ++round) {
                pairs.clear();
                found = missed = 0;
                off = 0.0;
                for (const int way : { -1, 1 }) {
                    int gone = 0;
                    for (int i = way < 0 ? phase + 4 : phase + 5; gone < 5 && std::abs(i) < 60; i += way) {
                        const double u = blackAt(i), w = f.c * u + 1.0;
                        if (w < 0.05)
                            break;
                        const double x = f.at(u);
                        if (x < 0.0 || x > (double) length)
                            break;
                        const auto it = std::lower_bound(middles.begin(), middles.end(), (float) x);
                        double d = 1e9, there = 0.0;
                        if (it != middles.end() && std::fabs(*it - x) < d)
                            d = std::fabs(*it - x), there = *it;
                        if (it != middles.begin() && std::fabs(*(it - 1) - x) < d)
                            d = std::fabs(*(it - 1) - x), there = *(it - 1);
                        const double here = std::fabs(f.a - f.b * f.c) / (w * w); // a white key's width there
                        if (here < 3.0)
                            break;
                        if (d < 0.28 * here) {
                            pairs.push_back({ u, there });
                            off += d / here;
                            ++found;
                            gone = 0;
                        } else {
                            ++missed;
                            ++gone;
                        }
                    }
                    missed -= gone; // (past the last key)
                }
                if (found < 9 || !fit(pairs, f))
                    break;
            }
            if (found < 10)
                continue;
            const float score = (float) found - 0.7f * (float) missed - 25.0f * (float) std::max(0.0, off / found - 0.03);
            if (score > out.score) {
                out.score = score;
                out.matched = found;
                out.along = f;
            }
        }
    return out.matched >= 10;
}

/// The corners (in pixels) to the map of the keys, and back.
bool mapOf(const pf::PianoPlacement& p, int width, int height, Map& m)
{
    if (!pf::placementMap(p, m))
        return false;
    for (std::size_t i = 0; i < 3; ++i) {
        m[i] *= width;
        m[3 + i] *= height;
    }
    return true;
}

Grey blurred(const Grey& g, int radius)
{
    Grey a = g, b = g;
    const auto pass = [radius](const Grey& from, Grey& to, int count, int length, int step, int stride) {
        for (int j = 0; j < count; ++j) {
            const float* p = from.v.data() + (std::ptrdiff_t) j * stride;
            float* q = to.v.data() + (std::ptrdiff_t) j * stride;
            for (int i = 0; i < length; ++i) {
                float sum = 0.0f;
                for (int k = -radius; k <= radius; ++k)
                    sum += p[(std::ptrdiff_t) std::clamp(i + k, 0, length - 1) * step];
                q[(std::ptrdiff_t) i * step] = sum / (float) (2 * radius + 1);
            }
        }
    };
    pass(g, a, g.height, g.width, 1, g.width);
    pass(a, b, g.width, g.height, g.width, 1);
    return b;
}

/// The corners moved, one coordinate or two at a time, as long as the likeness grows: by large steps, then small ones.
float refine(const Grey& g, const Drawn& d, pf::PianoPlacement& p, double from, double to)
{
    Map m;
    float best = mapOf(p, g.width, g.height, m) ? likeness(g, m, d) : 0.0f;
    const auto attempt = [&](const std::array<double, 8>& move) {
        pf::PianoPlacement q = p;
        for (std::size_t i = 0; i < 8; ++i)
            q.corners[i] += (float) (move[i] / (i % 2 == 0 ? g.width : g.height));
        if (!mapOf(q, g.width, g.height, m))
            return false;
        const float l = likeness(g, m, d);
        if (l <= best + 1e-6f)
            return false;
        best = l;
        p = q;
        return true;
    };
    // The moves: the whole, an end, an edge, each corner; along the keyboard and across it.
    std::vector<std::array<int, 4>> sets { { 1, 1, 1, 1 }, { 1, 0, 0, 1 }, { 0, 1, 1, 0 }, { 1, 1, 0, 0 }, { 0, 0, 1, 1 }, { 1, -1, -1, 1 }, { 1, 1, -1, -1 },
                                           { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
    for (double step = from; step >= to; step *= 0.5)
        for (int round = 0; round < 8; ++round) {
            bool moved = false;
            const auto& c = p.corners;
            double ax = (c[2] - c[0] + c[4] - c[6]) * g.width, ay = (c[3] - c[1] + c[5] - c[7]) * g.height;
            const double l = std::max(1e-9, std::hypot(ax, ay));
            ax /= l;
            ay /= l;
            for (const auto& set : sets)
                for (const auto& [ux, uy] : { std::pair { ax, ay }, std::pair { -ay, ax } })
                    for (const double way : { step, -step }) {
                        std::array<double, 8> move {};
                        for (std::size_t i = 0; i < 4; ++i) {
                            move[2 * i] = set[i] * ux * way;
                            move[2 * i + 1] = set[i] * uy * way;
                        }
                        while (attempt(move))
                            moved = true;
                    }
            if (!moved)
                break;
        }
    return best;
}

} // namespace

float matchPiano(const Grey& g, const pf::PianoPlacement& p)
{
    Map m;
    if (g.width < 32 || g.height < 32 || !mapOf(p, g.width, g.height, m))
        return 0.0f;
    return likeness(g, m, Drawn((int) p.firstKey, (int) p.lastKey, 5, 16, 0.03f));
}

float findPiano(const Grey& g, int first, int last, pf::PianoPlacement& placement)
{
    if (g.width < 160 || g.height < 90 || last - first < 24)
        return 0.0f;
    // The lines that read as black keys, at every height and leaning up to 42 degrees.
    std::vector<Line> lines;
    std::vector<float> values, middles;
    const Grey soft = blurred(g, 1);
    const float reach = std::hypot((float) g.width, (float) g.height);
    const float across = std::max(2.0f, (float) g.height / 150.0f);
    for (int half = -84; half <= 84; ++half) { // by half degrees: seen from low, the black keys are a thin band
        const float a = (float) half * 3.14159265f / 360.0f, dx = std::cos(a), dy = std::sin(a);
        for (float o = -0.5f * reach; o < 0.5f * reach; o += across) {
            const float cx = 0.5f * (float) g.width - o * dy, cy = 0.5f * (float) g.height + o * dx;
            // The part of the line within the picture.
            float from = -reach, to = reach;
            for (const auto& [p, d, size] : { std::array<float, 3> { cx, dx, (float) g.width - 1.0f }, std::array<float, 3> { cy, dy, (float) g.height - 1.0f } }) {
                if (std::fabs(d) < 1e-5f) {
                    if (p < 0.0f || p > size)
                        to = from;
                    continue;
                }
                const float u = (0.0f - p) / d, v = (size - p) / d;
                from = std::max(from, std::min(u, v));
                to = std::min(to, std::max(u, v));
            }
            if (to - from < 0.25f * (float) g.width)
                continue;
            values.clear();
            for (float u = from; u <= to; u += 1.0f)
                values.push_back(std::max(0.0f, soft.at(cx + u * dx, cy + u * dy)));
            darkRuns(values, middles);
            Line l { cx + from * dx, cy + from * dy, dx, dy, {}, 0, 0.0f };
            if (readLine(middles, (float) values.size(), l))
                lines.push_back(l);
        }
    }
    if (lines.empty())
        return 0.0f;
    std::sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.score > b.score; });
    // A few of the best, not all neighbours of the first.
    std::vector<Line> tried;
    for (const Line& l : lines) {
        bool near = false;
        for (const Line& o : tried) {
            const float mx = 0.5f * (float) g.width - o.x0, my = 0.5f * (float) g.height - o.y0, nx = 0.5f * (float) g.width - l.x0, ny = 0.5f * (float) g.height - l.y0;
            near = near || (std::fabs((mx * o.dy - my * o.dx) - (nx * l.dy - ny * l.dx)) < 2.0f * across && std::fabs(o.dx * l.dy - o.dy * l.dx) < 0.012f);
        }
        if (!near)
            tried.push_back(l);
        if (tried.size() >= 16)
            break;
    }

    const KeyView view = viewOf(first, last);
    const Drawn coarse(first, last, 3, 7, 0.08f), fine(first, last, 5, 16, 0.03f);
    struct Guess {
        pf::PianoPlacement p;
        float like;
    };
    std::vector<Guess> guesses;
    for (const Line& l : tried) {
        // (The pattern reads the same from both ends, a D its middle: only what lies around tells the two apart.)
        for (const bool backward : { false, true })
            for (int octave = -9; octave <= 9; ++octave) {
                // A white edge s (0 to 1 over this keyboard) is u = first + s count from the C under the first key's octave;
                // on the line, whose own count begins at some C, u + 7 octave, or its mirror about a D.
                const double u0 = view.first - 2.0 + 7.0 * octave; // (key 21 is an A: whites are counted from it, C is the third)
                const auto on = [&](double s) { const double u = u0 + s * (double) view.count; return backward ? 3.0 - u : u; };
                const auto weight = [&](double s) { return l.along.c * on(s) + 1.0; };
                const double w0 = weight(0.0), w1 = weight(1.0);
                if (w0 < 0.05 || w1 < 0.05)
                    continue;
                const double p0 = l.along.at(on(0.0)), p1 = l.along.at(on(1.0)), length = std::fabs(p1 - p0);
                const double end = reach;
                if (length < 0.22 * g.width || std::min(p0, p1) < -0.04 * end || std::max(p0, p1) > 1.04 * end)
                    continue;
                const double x0 = l.x0 + p0 * l.dx, y0 = l.y0 + p0 * l.dy, x1 = l.x0 + p1 * l.dx, y1 = l.y0 + p1 * l.dy;
                const double margin = 0.03 * g.width;
                if (std::min(x0, x1) < -margin || std::max(x0, x1) > g.width + margin || std::min(y0, y1) < -margin || std::max(y0, y1) > g.height + margin)
                    continue;
                // The map on the line: P(s) = A s + C, in homogeneous pixels; and what goes from the back to the front, B, sought.
                const double A[3] = { x1 * w1 - x0 * w0, y1 * w1 - y0 * w0, w1 - w0 }, C[3] = { x0 * w0, y0 * w0, w0 };
                // Only what a camera can see of a real keyboard: for a lens (its focal length, in widths of the picture), the
                // line's two ends have a place in space, the keys go from it square to it, as deep as a real one's, and all
                // that is left to seek is how the keyboard is turned about the line, and how far down the keys the line runs.
                Guess best { {}, 0.0f };
                for (const double lens : { 0.65, 0.95, 1.5 }) {
                    const double f = lens * g.width, ox = 0.5 * g.width, oy = 0.5 * g.height;
                    const std::array<double, 3> a { (A[0] - ox * A[2]) / f, (A[1] - oy * A[2]) / f, A[2] };
                    const double la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), size = la * kLength / (double) view.count;
                    // Two directions square to it, the first as much down the picture as can be.
                    std::array<double, 3> e1 { -a[0] * a[1] / la / la, 1.0 - a[1] * a[1] / la / la, -a[2] * a[1] / la / la };
                    const double l1 = std::sqrt(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2]);
                    for (double& v : e1)
                        v /= l1;
                    const std::array<double, 3> e2 { (a[1] * e1[2] - a[2] * e1[1]) / la, (a[2] * e1[0] - a[0] * e1[2]) / la, (a[0] * e1[1] - a[1] * e1[0]) / la };
                    for (int turn = 0; turn < 36; ++turn) {
                        const double angle = turn * 3.14159265358979 / 18.0, co = std::cos(angle) * size, si = std::sin(angle) * size;
                        const std::array<double, 3> b { co * e1[0] + si * e2[0], co * e1[1] + si * e2[1], co * e1[2] + si * e2[2] };
                        const double B[3] = { f * b[0] + ox * b[2], f * b[1] + oy * b[2], b[2] };
                        for (const double at : { 0.10, 0.22, 0.34, 0.46, 0.58 }) {
                            const double c[3] = { C[0] - at * B[0], C[1] - at * B[1], C[2] - at * B[2] };
                            if (c[2] < 0.02 || c[2] + A[2] < 0.02 || c[2] + B[2] < 0.02 || c[2] + A[2] + B[2] < 0.02)
                                continue;
                            const Map m { A[0] / c[2], B[0] / c[2], c[0] / c[2], A[1] / c[2], B[1] / c[2], c[1] / c[2], A[2] / c[2], B[2] / c[2], 1.0 };
                            // Whoever looks at the keys sees the bass on the left when they come toward them: a picture where it is
                            // not so was mirrored, which is less likely.
                            const auto spot = [&](double s, double t) { const double w = m[6] * s + m[7] * t + 1.0; return std::array<double, 2> { (m[0] * s + m[1] * t + m[2]) / w, (m[3] * s + m[4] * t + m[5]) / w }; };
                            const auto p00 = spot(0, 0), p10 = spot(1, 0), p11 = spot(1, 1), p01 = spot(0, 1);
                            const double area = (p10[0] - p00[0]) * (p01[1] - p00[1]) - (p10[1] - p00[1]) * (p01[0] - p00[0]);
                            if (std::fabs(area) < 0.015 * length * length) // seen from the edge: nothing to read
                                continue;
                            const float like = likeness(soft, m, coarse) - (area < 0.0 ? 0.03f : 0.0f);
                            if (like <= best.like)
                                continue;
                            best.like = like;
                            std::size_t i = 0;
                            for (const auto& q : { p00, p10, p11, p01 }) {
                                best.p.corners[i++] = (float) (q[0] / g.width);
                                best.p.corners[i++] = (float) (q[1] / g.height);
                            }
                        }
                    }
                }
                if (best.like > 0.2f)
                    guesses.push_back(best);
            }
    }
    std::sort(guesses.begin(), guesses.end(), [](const Guess& a, const Guess& b) { return a.like > b.like; });
    if (guesses.size() > 12)
        guesses.resize(12);
    float found = 0.0f;
    const double pixel = g.width / 960.0;
    for (Guess& q : guesses)
        q.like = refine(soft, coarse, q.p, 8.0 * pixel, 1.0 * pixel);
    std::sort(guesses.begin(), guesses.end(), [](const Guess& a, const Guess& b) { return a.like > b.like; });
    for (std::size_t i = 0; i < std::min<std::size_t>(3, guesses.size()); ++i) {
        const float like = refine(g, fine, guesses[i].p, 6.0 * pixel, 0.12 * pixel);
        if (like > found) {
            found = like;
            if (found >= kFound)
                placement.corners = guesses[i].p.corners;
        }
    }
    return std::clamp(found, 0.0f, 1.0f);
}

std::array<float, 88> motionByKey(const Grey& before, const Grey& now, const pf::PianoPlacement& p)
{
    std::array<float, 88> out {};
    Map m;
    if (before.width != now.width || before.height != now.height || !mapOf(p, now.width, now.height, m))
        return out;
    const int first = (int) p.firstKey, last = (int) p.lastKey;
    const KeyView view = viewOf(first, last);
    for (int key = std::max(21, first); key <= std::min(108, last); ++key) {
        const KeyShape shape = keyShape(key, 1.0f, view);
        float sum = 0.0f;
        int n = 0;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 6; ++j) {
                const float s = shape.x + shape.width * ((float) i + 0.5f) / 4.0f, t = shape.black ? 0.25f + 0.36f * (float) j / 5.0f : 0.68f + 0.30f * (float) j / 5.0f;
                const float a = seen(before, m, s, t), b = seen(now, m, s, t);
                if (a >= 0.0f && b >= 0.0f) {
                    sum += std::fabs(a - b);
                    ++n;
                }
            }
        out[(std::size_t) (key - 21)] = n > 0 ? sum / (float) n : 0.0f;
    }
    return out;
}

void LagMeter::picture(double seconds, const std::array<float, 88>& motion)
{
    // Each key against the others at that instant: a lamp, or the whole picture moving, is no key struck.
    Seen s { seconds, motion };
    auto sorted = motion;
    std::nth_element(sorted.begin(), sorted.begin() + 44, sorted.end());
    for (float& v : s.motion)
        v = std::max(0.0f, v - sorted[44]);
    seen.push_back(s);
    if (seen.size() > 60 * 60)
        seen.erase(seen.begin(), seen.begin() + 600);
}

void LagMeter::note(double seconds, int key)
{
    if (key >= 21 && key <= 108)
        struck.push_back({ seconds, key });
}

bool LagMeter::answer(double& late, double& clear) const
{
    if (seen.size() < 30 || seen.back().t <= seen.front().t)
        return false;
    // The motion of the keys struck, by the time since their notes, in steps of 4 ms, each picture spread over its own time
    // (what moved did so since the one before).
    constexpr double kStep = 0.004, kBefore = 0.30;
    constexpr int kSteps = (int) ((kBefore + kMost + 0.30) / kStep);
    std::array<double, (std::size_t) kSteps> sum {}, weight {};
    int used = 0;
    for (const Struck& n : struck) {
        if (n.t - kBefore < seen.front().t || n.t + kMost + 0.3 > seen.back().t)
            continue;
        const auto k = (std::size_t) (n.key - 21);
        auto from = std::lower_bound(seen.begin(), seen.end(), n.t - kBefore, [](const Seen& s, double t) { return s.t < t; });
        // A key's motions in its own scale: one large gesture of the arm must not count for twenty notes.
        double most = 1e-4;
        for (auto it = from; it != seen.end() && it->t < n.t + kMost + 0.3; ++it)
            most = std::max(most, (double) it->motion[k]);
        for (auto it = std::max(from, seen.begin() + 1); it != seen.end() && (it - 1)->t < n.t + kMost + 0.3; ++it) {
            const int a = std::max(0, (int) (((it - 1)->t - n.t + kBefore) / kStep)), b = std::min(kSteps, (int) ((it->t - n.t + kBefore) / kStep));
            for (int i = a; i < b; ++i) {
                sum[(std::size_t) i] += it->motion[k] / most;
                weight[(std::size_t) i] += 1.0;
            }
        }
        ++used;
    }
    if (used < kNotes)
        return false;
    std::vector<double> curve((std::size_t) kSteps, 0.0);
    for (int i = 0; i < kSteps; ++i) { // smoothed over 28 ms
        double a = 0.0, b = 0.0;
        for (int j = std::max(0, i - 3); j <= std::min(kSteps - 1, i + 3); ++j)
            a += sum[(std::size_t) j], b += weight[(std::size_t) j];
        curve[(std::size_t) i] = b > 0.0 ? a / b : 0.0;
    }
    auto sorted = curve;
    std::sort(sorted.begin(), sorted.end());
    const double usual = sorted[sorted.size() / 2], spread = std::max(0.01, sorted[sorted.size() * 3 / 4] - sorted[sorted.size() / 4]);
    int top = 0;
    for (int i = 0; i < kSteps; ++i)
        if ((double) i * kStep - kBefore <= kMost && curve[(std::size_t) i] > curve[(std::size_t) top])
            top = i;
    // The middle of the peak's upper half.
    const double half = usual + 0.5 * (curve[(std::size_t) top] - usual);
    double a = 0.0, b = 0.0;
    for (int way : { -1, 1 })
        for (int i = way < 0 ? top : top + 1; i >= 0 && i < kSteps && curve[(std::size_t) i] > half; i += way) {
            const double w = curve[(std::size_t) i] - half;
            a += w * ((i + 0.5) * kStep - kBefore);
            b += w;
        }
    constexpr double kTravel = 0.010; // a key is on its way down for some 30 ms before its note
    late = (b > 0.0 ? a / b : top * kStep - kBefore) + kTravel;
    clear = (curve[(std::size_t) top] - usual) / spread;
    return true;
}

} // namespace pfobs
