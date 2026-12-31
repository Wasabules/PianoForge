// SPDX-License-Identifier: AGPL-3.0-or-later

// The flat keyboard's picture (obs/src/keyboard_picture.cpp), without a graphics card: where the notes are, those that come down and those
// that rise, whose hand they are; and that every style draws numbers.
#include <keyboard_picture.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

int failures = 0;
void check(bool ok, const std::string& what)
{
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

constexpr double kRate = 48000.0;
constexpr int kWidth = 1280, kHeight = 720;

struct Block { float x, y, w, h; std::uint32_t color; float foot() const { return y + h; } };

/// The notes as they stand at `frame` (the plain rectangles before the keyboard's own), and the line of the keys.
struct Seen { std::vector<Block> notes; float line = 0; };
Seen seen(const pfobs::KeyboardPicture& p, const pfobs::KeyboardSettings& s)
{
    Seen out;
    bool keys = false;
    p.drawPlain(s, [&](float x, float y, float w, float h, std::uint32_t c) {
        if (!keys && x == 0.0f && w == (float) s.width) { // the keys' bed: all that follows is the keyboard
            keys = true;
            out.line = y;
        } else if (!keys)
            out.notes.push_back({ x, y, w, h, c });
    });
    return out;
}

/// What is drawn, counted; anything that is not a number, or a rectangle far out of the picture, is remembered.
class Counted : public pfobs::Canvas {
public:
    int shapes = 0, wrong = 0;
    void over() override {}
    void add() override {}
    bool use(pfobs::Shape) override { return true; }
    void set(pfobs::Param, float v) override { is(v); }
    void set(pfobs::Param, float x, float y) override { is(x), is(y); }
    void color(pfobs::Param, std::uint32_t, float a) override { is(a); }
    void points(const float* four) override
    {
        for (int i = 0; i < 4 * pfobs::kLinePoints; ++i)
            is(four[i]);
    }
    void quad(float x0, float y0, float x1, float y1) override
    {
        ++shapes;
        for (const float v : { x0, y0, x1, y1 })
            is(v), wrong += std::fabs(v) > 1.0e5f ? 1 : 0;
    }
    void sparks(const pfobs::SparkCorner* c, int n) override
    {
        ++shapes;
        wrong += n > pfobs::kSparksPerDraw * 6 ? 1 : 0;
        for (int i = 0; i < n; ++i)
            is(c[i].x), is(c[i].y), is(c[i].brightness);
    }
    void finish() override {}

private:
    void is(float v) { wrong += std::isfinite(v) ? 0 : 1; }
};

/// The light of a colour (0xAABBGGRR), 0 to 1, as the eye weighs it.
double lightOf(std::uint32_t c)
{
    const auto part = [&](int shift) { return std::pow(((c >> shift) & 255) / 255.0, 2.2); };
    return 0.2126 * part(0) + 0.7152 * part(8) + 0.0722 * part(16);
}

/// The blocks that have a colour, neither grey nor white nor black: how much light each has, in the middle of it, from the left to the right.
class Coloured final : public Counted {
public:
    std::vector<std::pair<float, double>> blocks;
    bool use(pfobs::Shape s) override { return shape = s, true; }
    void set(pfobs::Param p, float x, float y) override { (p == pfobs::Param::boxCenter ? middle : p == pfobs::Param::boxHalf ? half : none) = { x, y }; }
    void color(pfobs::Param p, std::uint32_t c, float) override { (p == pfobs::Param::fillTop ? top : p == pfobs::Param::fillBottom ? bottom : other) = c; }
    void quad(float, float, float, float) override
    {
        const auto hue = [](std::uint32_t c) {
            const int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
            return std::max({ r, g, b }) - std::min({ r, g, b }) > 40;
        };
        if (shape == pfobs::Shape::box && hue(top) && hue(bottom) && half.first > 5.0f && half.second > 5.0f)
            blocks.push_back({ middle.first, 0.5 * (lightOf(top) + lightOf(bottom)) });
    }

private:
    pfobs::Shape shape {};
    std::pair<float, float> middle, half, none;
    std::uint32_t top = 0, bottom = 0, other = 0;
};

pfobs::KeyboardSettings settings(int style, const std::string& changed = {})
{
    pf::look::Values v;
    pf::look::applyStyle(v, style);
    v.read(changed);
    return pfobs::fittedTo(pfobs::settingsOf(v), kWidth, kHeight);
}

/// A second of silence, then the music: the frame its instant `song` is heard at.
double at(double song) { return (song + 1.0) * kRate; }
pf::FeedEvent strike(double song, int key, int velocity) { return { (std::uint64_t) std::llround(at(song)), (std::uint8_t) (velocity > 0 ? 0x90 : 0x80), (std::uint8_t) key, (std::uint8_t) velocity }; }
pf::StageNote note(double start, double end, int key, std::uint8_t hand = 0) { return { start, end, (std::uint8_t) key, 90, hand, {} }; }

} // namespace

int main()
{
    using pf::look::kPianoForge, pf::look::kTiles;
    const auto tiles = settings(kTiles);
    const double speed = tiles.trailHeight / tiles.trailSeconds; // pixels a second
    pf::StageTransport plays;

    // The music that is known comes down: each note's foot on the line of the keys as it is struck.
    {
        pfobs::KeyboardPicture p;
        p.setRate(kRate);
        p.setScore({ note(1.0, 1.5, 60), note(2.0, 3.0, 64), note(30.0, 31.0, 67) });
        const auto to = [&](double song) {
            p.setTransport({ at(song), song, 1.0, 1, 0 });
            p.advance(tiles, at(song), 1.0f / 60.0f, nullptr, -1);
            return seen(p, tiles);
        };
        auto s = to(0.0);
        check(s.line == (float) tiles.trailHeight && s.notes.size() == 2, "the notes to come, but those too far");
        check(s.notes.size() == 2 && std::fabs(s.line - s.notes[0].foot() - speed) < 1.0 && std::fabs(s.line - s.notes[1].foot() - 2.0 * speed) < 1.0,
              "each as far above its key as it is far ahead");
        s = to(1.0);
        check(!s.notes.empty() && std::fabs(s.line - s.notes[0].foot()) < 1.0, "on its key as it is struck");
        const float before = s.notes[0].y;
        const auto event = strike(1.0, 60, 90);
        p.add(&event, 1);
        s = to(1.25);
        check(s.notes.size() == 2 && s.notes[0].y > before + 0.2 * speed && std::fabs(s.notes[0].foot() - s.line) < 1.0, "then it goes behind it, and does not rise again as it is played");
        const auto own = strike(1.3, 72, 90); // somebody plays over it
        p.add(&own, 1);
        s = to(1.4);
        for (const auto& n : s.notes)
            std::printf("    %.1f to %.1f, the keys at %.1f (a tenth of a second: %.1f)\n", n.y, n.foot(), s.line, 0.1 * speed);
        int rising = 0; // (its strike a tenth of a second above its key; the known one, which has as long to go, ends a little lower: a gap)
        for (const auto& n : s.notes)
            rising += std::fabs(n.foot() - s.line) < 1.0f && std::fabs(n.h - 0.1 * speed) < 1.0 ? 1 : 0;
        check(s.notes.size() == 3 && rising == 1, "what is played over it rises");
        p.setTransport({ at(1.4), 1.4, 1.0, 0, 0 });
        p.advance(tiles, at(9.0), 1.0f / 60.0f, nullptr, -1);
        const auto held = seen(p, tiles);
        check(p.falling(tiles) && !held.notes.empty() && std::fabs(held.line - held.notes.back().foot() - 0.6 * speed) < 1.0, "on hold, the music stays where it is");
        p.setTransport({ at(0.0), 0.0, 1.0, 0, 0 });
        check(!p.falling(tiles), "stopped, nothing comes");
        p.reset(); // (what was played is forgotten: here, time goes back)
        p.setTransport({ at(0.0), 0.0, 2.0, 1, 0 });
        p.advance(tiles, at(0.0), 1.0f / 60.0f, nullptr, -1);
        s = seen(p, tiles);
        check(!s.notes.empty() && std::fabs(s.line - s.notes[0].foot() - 0.5 * speed) < 1.0, "twice as fast, it is there in half the time");
    }
    // The hands: those of the score, or found.
    {
        pfobs::KeyboardPicture p;
        p.setRate(kRate);
        p.setScore({ note(1.0, 2.0, 60, pf::StageNote::leftHand), note(1.5, 2.0, 60, pf::StageNote::rightHand), note(2.0, 3.0, 36), note(2.0, 3.0, 84) });
        p.setTransport({ at(0.0), 0.0, 1.0, 1, 0 });
        p.advance(tiles, at(0.0), 1.0f / 60.0f, nullptr, -1);
        const auto s = seen(p, tiles);
        check(s.notes.size() == 4 && s.notes[0].color != s.notes[1].color && s.notes[2].color == s.notes[0].color && s.notes[3].color == s.notes[1].color,
              "in the colour of the hand the score says, else of the one that would take it");
    }
    // Light and dark: a black key's tile beside a white key's, in the colour of either hand.
    for (const std::uint8_t hand : { pf::StageNote::leftHand, pf::StageNote::rightHand }) {
        pfobs::KeyboardPicture p;
        p.setRate(kRate);
        p.setScore({ note(1.0, 2.0, 60, hand), note(1.0, 2.0, 61, hand) });
        p.setTransport({ at(0.0), 0.0, 1.0, 1, 0 });
        p.advance(tiles, at(0.0), 1.0f / 60.0f, nullptr, -1);
        Coloured paper;
        p.draw(tiles, paper, 0.0);
        std::sort(paper.blocks.begin(), paper.blocks.end());
        const bool two = paper.blocks.size() == 2;
        const double light = two ? paper.blocks[0].second : 0.0, dark = two ? paper.blocks[1].second : 0.0, sheet = lightOf(0xFF17120F);
        const double apart = (light + 0.05) / (dark + 0.05), seenOn = (dark + 0.05) / (sheet + 0.05);
        std::printf("a tile of a white key and one of a black key: %.1f to 1; the dark one on its lane: %.1f to 1\n", apart, seenOn);
        check(two && apart > 2.5 && seenOn > 1.5, "a black key's tile is much darker than a white key's, and still seen on its lane");
    }
    // As it always was, unless it is asked for: the same picture whether or not the music is known.
    {
        const auto plain = settings(kPianoForge);
        pfobs::KeyboardPicture known, unknown;
        std::vector<Seen> both;
        for (auto* p : { &known, &unknown }) {
            p->setRate(kRate);
            if (p == &known)
                p->setScore({ note(1.0, 1.5, 60), note(2.0, 3.0, 64) });
            p->setTransport({ at(1.4), 1.4, 1.0, 1, 0 });
            const auto event = strike(1.0, 60, 90);
            p->add(&event, 1);
            p->advance(plain, at(1.4), 1.0f / 60.0f, nullptr, -1);
            both.push_back(seen(*p, plain));
        }
        check(!known.falling(plain) && both[0].notes.size() == 1 && both[1].notes.size() == 1 && both[0].notes[0].y == both[1].notes[0].y && both[0].notes[0].h == both[1].notes[0].h,
              "nothing comes down unless it is asked for");
    }
    // A window's: the keyboard and the notes fill it, whatever its shape.
    {
        bool fills = true, room = true;
        for (const auto& [w, h] : { std::pair { 1920, 1080 }, std::pair { 1080, 1920 }, std::pair { 640, 200 }, std::pair { 2560, 500 } })
            for (const int range : { 88, 37 }) {
                pf::look::Values v;
                pf::look::applyStyle(v, kTiles);
                v.set("range", range);
                const auto s = pfobs::fittedTo(pfobs::settingsOf(v), w, h);
                fills = fills && s.width == w && std::abs(pfobs::totalHeight(s) - h) <= 1;
                room = room && s.trailHeight > h / 4;
                if (std::abs(pfobs::totalHeight(s) - h) > 1 || s.trailHeight <= h / 4)
                    std::printf("%d x %d, %d keys: %d high, %d of them for the notes\n", w, h, range, pfobs::totalHeight(s), s.trailHeight);
            }
        check(fills && room, "a window filled, whatever its shape, with room for the notes");
    }
    // Every style, both ways, at a chord as strong as can be: shapes, all of them numbers.
    for (const auto& style : pf::look::styles()) {
        int least = 1 << 30, wrong = 0;
        for (const char* way : { "fall=0", "fall=1", "fall=1\nnote_shape=1\nlanes=100", "range=-1\nfall=1" }) {
            const auto s = settings(style.value, way);
            pfobs::KeyboardPicture p;
            p.setRate(kRate);
            std::vector<pf::StageNote> score;
            for (int i = 0; i < 40; ++i)
                score.push_back(note(0.25 * i, 0.25 * i + (i % 5 == 0 ? 0.0 : 0.4), 21 + (i * 7) % 88));
            p.setScore(score);
            for (const int key : { 36, 48, 60, 64, 67, 72 }) {
                const auto e = strike(1.0, key, 127);
                p.add(&e, 1);
            }
            for (int i = 0; i < 90; ++i) {
                const double song = 0.8 + i / 60.0;
                p.setTransport({ at(song), song, 1.0, 1, 0 });
                p.advance(s, at(song), 1.0f / 60.0f, nullptr, -1);
                Counted paper;
                p.draw(s, paper, i / 60.0);
                least = std::min(least, paper.shapes);
                wrong += paper.wrong;
            }
        }
        check(least > 88 && wrong == 0, "the style \"" + style.label + "\"");
    }
    std::printf(failures ? "%d failure(s)\n" : "All of the flat keyboard's tests passed\n", failures);
    return failures;
}
