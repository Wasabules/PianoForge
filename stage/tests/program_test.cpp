// SPDX-License-Identifier: AGPL-3.0-or-later

// The stage's program as PianoForge and OBS use it: started beside this test, which plays both parts through a feed and
// a channel of its own. Where no OpenGL 4.1 is to be had, it says so and nothing more is checked.
#include "session.hpp"

#include <pianoforge/audio_feed.hpp>
#include <pianoforge/stage_channel.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <sys/mman.h>
#endif

namespace {

int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what);
    failures += ok ? 0 : 1;
}
void info(bool ok, const char* what)
{
    if (std::getenv("PIANOFORGE_NO_TIMING") != nullptr)
        std::printf("[INFO] %s: %s\n", what, ok ? "yes" : "no");
    else
        check(ok, what);
}

/// How much of a picture's part is blue, and orange (its means).
struct Colours { double blue = 0, orange = 0, alpha = 0; };
Colours coloursOf(const std::vector<std::uint8_t>& p, std::uint32_t width, std::uint32_t y0, std::uint32_t y1)
{
    Colours c;
    for (std::size_t i = (std::size_t) y0 * width * 4; i < (std::size_t) y1 * width * 4; i += 4) {
        c.blue += std::max(0, p[i] - p[i + 2]);
        c.orange += std::max(0, p[i + 2] - p[i]);
        c.alpha += p[i + 3];
    }
    const double n = (double) (y1 - y0) * width;
    return { c.blue / n, c.orange / n, c.alpha / n };
}

} // namespace

int main(int argc, char** argv)
{
    using namespace std::chrono_literals;
    if (argc < 2)
        return 2;
    const std::string name = "PianoForgeStageTest";
#if defined(_WIN32)
    _putenv_s("PIANOFORGE_AUDIO_FEED", name.c_str());
    const std::string command = "\"\"" + std::string(argv[1]) + "\" --serve\"";
#else
    setenv("PIANOFORGE_AUDIO_FEED", name.c_str(), 1);
    for (const std::string s : { name, name + "Stage1" })
        shm_unlink(("/" + s).c_str());
    const std::string command = "\"" + std::string(argv[1]) + "\" --serve";
#endif
    pf::AudioFeedWriter feed;
    pf::StageChannel channel;
    check(feed.create() && channel.open(), "a feed and a channel");
    feed.setFormat(48000, 480);
    channel.appIsHere();

    // The music: a note of the left hand, one of the right, a second ahead.
    channel.setLook([] { pf::StageLook l; l.smoothing = 1; return l; }());
    channel.setScore({ { 1.0, 3.0, 45, 90, 1, {} }, { 1.0, 3.0, 76, 90, 2, {} } });
    const std::vector<float> silence(480, 0.0f);
    const float* out[2] = { silence.data(), silence.data() };
    const auto began = std::chrono::steady_clock::now();
    double played = 0.0; // the blocks an audio device would have asked for by now
    const auto play = [&] {
        for (; played < std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(); played += 0.01) {
            feed.write(out, 2, 480);
            channel.setTransport({ (double) feed.written(), (double) feed.written() / 48000.0, 1.0, 1, 0 });
        }
        channel.appIsHere();
    };

    pf::StageChannel::Request ask;
    ask.width = 640;
    ask.height = 360;
    channel.ask(pf::StageChannel::obs, ask);
    int code = -1;
    std::thread program([&] { code = std::system(command.c_str()); });
    float ms = 0;
    std::uint64_t serial = 0;
    pf::StageChannel::Picture picture;
    std::vector<std::uint8_t> pixels;
    // The next picture, copied. Drawn by the processor beside other work, one may take many seconds: it is asked for again
    // meanwhile, as a viewer does, since the program leaves when nobody has for six.
    const auto take = [&](double seconds) {
        const auto began_ = std::chrono::steady_clock::now(), until = began_ + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds));
        auto again = began_ + 500ms;
        while (std::chrono::steady_clock::now() < until) {
            if (std::chrono::steady_clock::now() > again) {
                again += 500ms;
                play();
                channel.ask(pf::StageChannel::obs, ask);
            }
            if (channel.newest(serial, picture)) {
                pixels.assign(picture.pixels, picture.pixels + (std::size_t) picture.width * picture.height * 4);
                return channel.stillWhole(picture);
            }
            std::this_thread::sleep_for(200us);
        }
        return false;
    };
    const auto demand = [&](std::uint32_t w, std::uint32_t h, double feedFrame, bool transparent = false) {
        play();
        ask.width = w;
        ask.height = h;
        ask.feedFrame = feedFrame;
        ask.transparent = transparent ? 1 : 0;
        channel.ask(pf::StageChannel::obs, ask);
    };
    // Until a picture is as it was asked for. When none ever comes, there is still something to read.
    const auto await = [&](const std::function<bool()>& there) {
        const auto asked = std::chrono::steady_clock::now();
        while (!there() && code == -1 && std::chrono::steady_clock::now() - asked < 60s)
            take(8.0);
        pixels.resize(std::max(pixels.size(), (std::size_t) ask.width * ask.height * 4));
    };

    bool here = false;
    for (int i = 0; i < 300 && !here && code == -1; ++i) {
        demand(640, 360, 0.0);
        here = take(0.05);
    }
    const std::string status = channel.status(ms);
    std::printf("the stage says: %s\n", status.c_str());
    if (!here && status.rfind("Cannot draw", 0) == 0) {
        program.join();
        std::printf("no OpenGL here: skipped\n");
        return failures;
    }
    check(here && channel.stageIsHere(), "it draws, and says so");

    demand(640, 360, 0.5 * 48000);
    await([&] { return picture.feedFrame == 0.5 * 48000; });
    const Colours before = coloursOf(pixels, 640, 0, 200);
    demand(640, 360, 1.3 * 48000);
    await([&] { return picture.feedFrame == 1.3 * 48000; });
    const Colours after = coloursOf(pixels, 640, 230, 340);
    check(picture.feedFrame == 1.3 * 48000, "the picture of the instant asked for");
    check(before.blue > 0.5 && before.orange > 0.5, "the notes to come, blue and orange, over the keys");
    check(after.orange > 0.5 && after.blue > 0.5, "and on the keys once they play");
    check(coloursOf(pixels, 640, 0, 360).alpha > 254.9, "opaque with its panel");
    check(coloursOf(pixels, 640, 180, 190).alpha > 0 && pixels.size() == 640u * 360 * 4, "a picture of the size asked for");

    demand(360, 640, 1.3 * 48000, true);
    await([&] { return picture.width == 360; });
    check(picture.width == 360 && picture.height == 640, "another size, upright");
    check(coloursOf(pixels, 360, 0, 200).alpha < 200, "transparent where nothing is, when asked");

    // On a real piano: its corners told, the light falls on the key played there, and nothing is drawn off it.
    ask.placed = 1;
    std::array<double, 9> map {};
    pf::placementMap(ask.piano, map);
    demand(640, 362, 1.3 * 48000, true);
    await([&] { return picture.height == 362; });
    const auto light = [&](int key) { // on a white key, near its front: orange less blue
        const auto at = pf::placed(map, pf::stage::keyX(key) / 52.0, 0.85);
        const std::size_t k = ((std::size_t) (at[1] * 362.0f) * 640 + (std::size_t) (at[0] * 640.0f)) * 4;
        return (int) pixels[k + 2] - (int) pixels[k];
    };
    std::printf("on the real keys: E5 %d, A2 %d, middle C %d\n", light(76), light(45), light(60));
    check(light(76) > 40 && light(45) < -40 && std::abs(light(60)) < 15, "on a real piano, the light on the keys played, in the hands' colours");
    check(coloursOf(pixels, 640, 340, 362).alpha < 8.0, "and under the keyboard, no more than their glow");
    ask.placed = 0;

    // One look, until the stage has wholly come to it: a mood that was never drawn is prepared first (its status says so), then
    // rises over the last one in a second and a half; the hands come within a moment.
    const auto arrive = [&](const pf::StageLook& look, std::uint32_t tall, bool otherMood, bool placed = false) {
        channel.setLook(look);
        const auto asked = std::chrono::steady_clock::now();
        auto prepared = asked;
        const auto after = [](auto from) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count(); };
        for (int i = 0; i < 6 || after(asked) < 0.7 || (otherMood && after(prepared) < 2.2 && after(asked) < 60.0); ++i) {
            demand(640, tall, (1.3 + std::min(0.64, after(asked))) * 48000, placed);
            take(8.0);
            if (float unused = 0; channel.status(unused).find("preparing") != std::string::npos)
                prepared = std::chrono::steady_clock::now();
            std::this_thread::sleep_for(14ms);
        }
        await([&] { return picture.height == tall; });
    };
    // The hands: asked for, they are there over the keys, each in its colour, in glass as in a drawn mood; over a real
    // piano, never.
    float shown = -1.0f; // the mood last asked for
    const auto handsSeen = [&](float mood, float hands, bool placed) {
        pf::StageLook look;
        look.smoothing = 1;
        look.pitch = 42;
        look.mood = mood;
        look.hands = hands;
        ask.placed = placed ? 1 : 0;
        const std::uint32_t tall = 420 + (std::uint32_t) mood * 2 + (hands > 0 ? 40 : 0) + (placed ? 80 : 0);
        arrive(look, tall, mood != shown, placed);
        shown = mood;
        Colours c; // how much of the keys and below is plainly blue, plainly orange, in hundredths
        for (std::size_t i = (std::size_t) (tall * 3 / 4) * 640 * 4; i < pixels.size(); i += 4) {
            c.blue += pixels[i] - pixels[i + 2] > 60 ? 1 : 0;
            c.orange += pixels[i + 2] - pixels[i] > 60 ? 1 : 0;
        }
        const double n = (double) (tall - tall * 3 / 4) * 640 / 100;
        return Colours { c.blue / n, c.orange / n, 0 };
    };
    for (float mood : { 0.0f, 16.0f }) {
        const Colours none = handsSeen(mood, 0, false), both = handsSeen(mood, 60, false);
        std::printf("       with hands: blue %.2f %%, orange %.2f %%; without: %.2f, %.2f\n", both.blue, both.orange, none.blue, none.orange);
        check(both.blue > none.blue + 2.0 && both.orange > none.orange + 2.0, ("the hands, blue and orange, in the mood \"" + std::string(pf::stage::kMoodNames[(int) mood]) + "\"").c_str());
    }
    {
        const Colours none = handsSeen(0, 0, true), asked = handsSeen(0, 60, true);
        check(std::abs(asked.blue - none.blue) < 0.3 && std::abs(asked.orange - none.orange) < 0.3, "and none over a real piano, where the player's are");
        ask.placed = 0;
    }
    // Of skin: the colour of flesh over the keys, in a drawn mood too. And each way of smoothing draws.
    {
        const auto drawnWith = [&](float flesh, float smoothing, std::uint32_t tall, float mood = 0) {
            pf::StageLook look;
            look.mood = mood;
            look.pitch = 42;
            look.hands = flesh < 0 ? 0.0f : 60.0f;
            look.flesh = std::max(0.0f, flesh);
            look.smoothing = smoothing;
            look.lamp = { 1, 50, { { 50, 0, 0, 0, -72, 41, 0, 50, 0 } } }; // (white: under a warm one, the ivory is of that colour too)
            arrive(look, tall, mood != shown);
            shown = mood;
            int of = 0;
            for (std::size_t i = (std::size_t) (tall * 3 / 4) * 640 * 4; i < pixels.size(); i += 4) {
                const int b = pixels[i], g = pixels[i + 1], r = pixels[i + 2];
                of += r > 90 && r - g > 15 && r - g < 90 && g - b > 5 && g - b < 70 ? 1 : 0;
            }
            return 100.0 * of / ((double) (tall - tall * 3 / 4) * 640);
        };
        const double none = drawnWith(-1, 1, 500);
        for (int s = 0; s <= 4; ++s) {
            const double skin = drawnWith(1, (float) s, 502 + 2 * (std::uint32_t) s);
            std::printf("       of the colour of flesh, smoothing %d: %.1f %% (without hands %.1f)\n", s, skin, none);
            check(skin > none + 5.0, ("hands of skin, smoothing " + std::to_string(s)).c_str());
        }
        constexpr int kTide = 13; // (blue all over: the keys of others are the colour of flesh)
        const double bare = drawnWith(-1, 1, 512, kTide), skin = drawnWith(1, 1, 514, kTide);
        std::printf("       in the mood \"%s\": %.1f %% (without hands %.1f)\n", pf::stage::kMoodNames[kTide], skin, bare);
        check(skin > bare + 5.0, "and in a drawn mood");
    }
    { // Back to the glass, wholly, before the lamps: a slow card was still turning from the tide when their light was read.
        pf::StageLook look;
        look.smoothing = 1;
        arrive(look, 516, true);
    }

    // The lamps, through the channel, nothing else of the look changed: the ivory takes their colour, is dark without them, and
    // the hands throw their shade away from them.
    {
        const auto lit = [&](const pf::StageLight& lamp, bool hands, std::uint32_t tall) {
            pf::StageLook look;
            look.smoothing = 1;
            look.pitch = 42;
            look.hands = hands ? 60.0f : 0.0f;
            look.flesh = 1;
            look.lamp = lamp;
            channel.setLook(look);
            demand(640, tall, 1.3 * 48000);
            await([&] { return picture.height == tall; });
            for (int i = 1; i <= (hands ? 40 : 3); ++i) {
                demand(640, tall, (1.3 + i * 0.016) * 48000);
                take(1.0);
                std::this_thread::sleep_for(14ms);
            }
        };
        // The front of the white keys, before the black ones, between two of them (0 to 52): blue, green, red.
        const auto ivory = [&](std::uint32_t tall, float from, float to) {
            const pf::stage::Camera c = pf::stage::makeCamera({ 0, 52 }, 42, 640, (int) tall);
            const auto m = c.viewProjection(0, 0, 0, 0);
            const float up = (m[1] * 26 + m[9] * 5.2f + m[13]) / (m[3] * 26 + m[11] * 5.2f + m[15]);
            const std::size_t row = (std::size_t) ((0.5f - 0.5f * up) * (float) tall);
            std::array<double, 3> sum {};
            for (std::size_t x = (std::size_t) (from / 52 * 640); x < (std::size_t) (to / 52 * 640); ++x)
                for (std::size_t k = 0; k < 3; ++k)
                    sum[k] += pixels[(row * 640 + x) * 4 + k] / ((to - from) / 52 * 640);
            return sum;
        };
        const auto named = [](const char* name) { return std::find_if(std::begin(pf::kStageLights), std::end(pf::kStageLights), [&](const auto& n) { return std::string(n.name) == name; })->light; };
        lit(named("Candles"), false, 520);
        const auto candles = ivory(520, 20, 26);
        lit(named("Moonlight"), false, 522);
        const auto moon = ivory(522, 20, 26);
        lit({ 1, 50, {} }, false, 524);
        const auto dark = ivory(524, 20, 26);
        std::printf("       the ivory: candles %.0f %.0f %.0f, the moon %.0f %.0f %.0f, no lamp %.0f %.0f %.0f (red, green, blue)\n", candles[2], candles[1], candles[0], moon[2], moon[1], moon[0], dark[2], dark[1], dark[0]);
        check(candles[2] > candles[0] + 40 && moon[0] > moon[2] + 20, "the ivory in the colour of the lamps");
        check(dark[1] < 0.35 * moon[1] && dark[1] < 0.25 * candles[1], "and dark once they are out");
        lit(named("Neon signs"), false, 526);
        const auto pink = ivory(526, 1, 6), blue = ivory(526, 46, 51);
        std::printf("       two signs: at the left %.0f %.0f %.0f, at the right %.0f %.0f %.0f\n", pink[2], pink[1], pink[0], blue[2], blue[1], blue[0]);
        check(pink[2] > pink[1] + 25 && blue[1] > blue[2] + 10, "two lamps, each on its side");
        const float hand = pf::stage::keyX(76); // on either side of the right one, lit from the left then from the right
        double darker[2];
        for (int s = 0; s < 2; ++s) {
            pf::StageLight l { 1, 60, { { 50, 0, 0, 0, s == 0 ? -75.0f : 75.0f, 38, 0, 30, 0 } } };
            lit(l, true, 530 + 4 * (std::uint32_t) s);
            darker[s] = ivory(530 + 4 * (std::uint32_t) s, hand + 3.2f, hand + 6.2f)[1] - ivory(530 + 4 * (std::uint32_t) s, hand - 7.2f, hand - 4.2f)[1];
        }
        std::printf("       the hand's right side against its left: %.0f with a lamp at the left, %.0f with one at the right\n", darker[0], darker[1]);
        check(darker[0] < darker[1] - 20, "the hands' shade falls away from the lamp");
        channel.setLook([] { pf::StageLook l; l.smoothing = 1; return l; }());
    }

    // What a mood brings: a picture; a place somebody programmed, shown as it is written again, kept as it was when what is written
    // is wrong, and put away when no card could follow it. (The window's left and right, over the notes: how red, green, blue.)
    {
        namespace fs = std::filesystem;
        const fs::path folder = fs::temp_directory_path() / (name + "Mood");
        fs::remove_all(folder);
        fs::create_directories(folder);
        const auto write = [&](const char* file, const std::string& what) { std::ofstream(folder / file, std::ios::binary) << what; };
        std::string points = "P6\n# made by a test\n64 36\n255\n";
        for (int i = 0; i < 64 * 36; ++i)
            points += i % 64 < 32 ? std::string("\xe0\x10\x10", 3) : std::string("\x10\x10\xe0", 3);
        write("picture.ppm", points);
        const std::string gives = "// a remark\nvec3 place()\n{\n\treturn ";
        write("place.glsl", gives + "vec3(0.0, 0.6, 0.0);\n}\n");
        pf::StageLook look;
        look.smoothing = 1;
        const auto brought = [&](float place, std::uint32_t id) {
            look.tuned = {};
            look.tuned.id = id;
            look.tuned.to.place = place;
            const auto put = [&](const char* file, char (&to)[sizeof look.tuned.place]) { const auto path = (folder / file).u8string(); std::copy(path.begin(), path.end(), to); };
            put("place.glsl", look.tuned.place);
            put("picture.ppm", look.tuned.picture);
            channel.setLook(look);
        };
        const auto side = [&](bool right) {
            std::array<double, 3> sum {}; // red, green, blue
            for (std::size_t y = 40; y < 140; ++y)
                for (std::size_t x = right ? 560 : 20; x < (right ? 620u : 80u); ++x)
                    for (std::size_t k = 0; k < 3; ++k)
                        sum[k] += pixels[(y * 640 + x) * 4 + 2 - k] / 6000.0;
            return sum;
        };
        std::uint32_t tall = 540;
        const auto until = [&](const std::function<bool()>& there) { // (compiled, tried, and the mood wholly come)
            tall += 2;
            const auto asked = std::chrono::steady_clock::now();
            while (std::chrono::steady_clock::now() - asked < 40s) {
                demand(640, tall, (1.3 + 0.0001 * tall) * 48000);
                if (take(8.0) && picture.height == tall && there())
                    return true;
                std::this_thread::sleep_for(14ms);
            }
            return false;
        };
        const auto says = [&](const char* what) { float unused = 0; return channel.status(unused).find(what) != std::string::npos; };
        brought(pf::StageMood::kPicture, 1);
        const bool pictured = until([&] { const auto l = side(false), r = side(true); return l[0] > 90 && l[2] < 60 && r[2] > 90 && r[0] < 60; });
        std::printf("       a picture, red then blue: at the left %.0f %.0f %.0f, at the right %.0f %.0f %.0f\n", side(false)[0], side(false)[1], side(false)[2], side(true)[0], side(true)[1], side(true)[2]);
        check(pictured, "one's own picture behind the piano, the right way round");
        brought(pf::StageMood::kShader, 2);
        check(until([&] { return side(false)[1] > 90 && side(false)[0] < 60; }), "a place somebody programmed");
        std::this_thread::sleep_for(300ms); // (a file's date may be no finer than that)
        write("place.glsl", gives + "vec3(0.6, 0.0, 0.0);\n}\n");
        check(until([&] { return side(false)[0] > 90 && side(false)[1] < 60; }), "written again, it is another");
        std::this_thread::sleep_for(300ms);
        write("place.glsl", gives + "vec3(0.0, nothing, 0.0);\n}\n");
        const bool told = until([&] { return says("line 4"); });
        float unused = 0;
        std::printf("       %s\n", channel.status(unused).c_str());
        check(told && until([&] { return side(false)[0] > 90; }), "what is wrong is told, with its line, and the last one stays");
        std::this_thread::sleep_for(300ms);
        write("place.glsl", "vec3 place()\n{\n\tvec3 c = vec3(q, time());\n\tfor (int i = 0; i < 400000; i++) c = fract(sin(c.yzx * 1.7) * 43.1);\n\treturn c;\n}\n");
        const bool away = until([&] { return says("too much"); });
        std::printf("       %s\n", channel.status(unused).c_str());
        check(away && until([&] { return side(false)[0] < 60; }), "what no card could follow is put away");
        std::this_thread::sleep_for(300ms);
        write("place.glsl", gives + "vec3(0.0, 0.6, 0.0);\n}\n");
        check(until([&] { return side(false)[1] > 90; }), "and tried again once it is changed");
        until([&] { return !fs::exists(folder / "place.glsl.trying"); });
        check(!fs::exists(folder / "place.glsl.trying"), "no note is left beside it, once it is known to be harmless");
        look = {};
        look.smoothing = 1;
        arrive(look, 600, true);
        fs::remove_all(folder);
    }

    // OBS's pace: a demand each 60th of a second, each answered before the next.
    int answered = 0, exact = 0;
    demand(1280, 720, 0.0);
    await([&] { return picture.width == 1280; });
    auto next = std::chrono::steady_clock::now();
    for (int i = 1; i <= 120; ++i) {
        next += 16667us;
        std::this_thread::sleep_until(next);
        if (i > 1 && take(0.0005)) {
            ++answered;
            exact += picture.feedFrame == (double) (i - 1) * 800.0 ? 1 : 0;
        }
        demand(1280, 720, (double) i * 800.0);
    }
    channel.status(ms);
    std::printf("%d of 119 answered in time, %d of the very instant; %.1f ms each\n", answered, exact, ms);
    info(answered >= 117 && exact >= 117, "at 60 pictures a second, none late");

    // PianoForge gone: the program ends by itself.
    const auto left = std::chrono::steady_clock::now();
    program.join();
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - left).count();
    check(code == 0 && took > 3.0 && took < 12.0, "nobody asking any more, it ends by itself");
    check(!channel.stageIsHere(), "and is no longer there");
    // Each mood, drawn by the program alone: whole, its shaders right, another picture than the one before (two to four seconds
    // each where no card does it, so once nobody waits for the service, which ends when nothing is asked of it).
    if (argc > 2) {
#if defined(_WIN32)
        const std::string all = "\"\"" + std::string(argv[1]) + "\" --midi \"" + argv[2] + "\" --size 640x364 --smoothing 1 --from 20 --rising --moods\"";
#else
        const std::string all = "\"" + std::string(argv[1]) + "\" --midi \"" + argv[2] + "\" --size 640x364 --smoothing 1 --from 20 --rising --moods";
#endif
        std::fflush(stdout);
        check(std::system(all.c_str()) == 0, "every mood drawn, whole");
        if (argc > 3) // and those that come with PianoForge
            check(std::system((all.substr(0, all.size() - (all.back() == '"' ? 1 : 0)) + " \"" + argv[3] + "\"" + (all.back() == '"' ? "\"" : "")).c_str()) == 0, "those of the gallery too");
    }
#if !defined(_WIN32)
    // A file drawn as for a video. At that instant a ray stops right in the middle of a note's glass, where it has no
    // side: the pixel was no number, and the bloom blackened the lower half of the picture with it.
    if (argc > 2) {
        const std::string command = std::string("'") + argv[1] + "' --midi '" + argv[2] + "' --size 1080x1920 --from 40 --seconds 0.02 --samples 8 --raw - 2>/dev/null";
        std::vector<std::uint8_t> whole(1080u * 1920u * 4u);
        std::size_t got = 0;
        if (FILE* pipe = popen(command.c_str(), "r")) {
            got = std::fread(whole.data(), 1, whole.size(), pipe);
            pclose(pipe);
        }
        int lit = 0; // of the picture's sixteen bands, those where something is seen
        for (int band = 0; band < 16; ++band) {
            int most = 0;
            for (std::size_t k = (std::size_t) band * whole.size() / 16; k < (std::size_t) (band + 1) * whole.size() / 16; k += 4)
                most = std::max(most, (int) whole[k]);
            lit += most > 100 ? 1 : 0;
        }
        std::printf("%d of 16 bands lit\n", lit);
        check(got == whole.size() && lit == 16, "a file drawn as for a video, the whole picture there");
        // Transparent, over a camera: nothing dark over the keyboard, only lights and notes (motes unlit were black dots).
        const std::string clear = std::string("'") + argv[1] + "' --midi '" + argv[2] + "' --size 1280x720 --from 0 --seconds 0.02 --transparent --raw - 2>/dev/null";
        std::vector<std::uint8_t> over(1280u * 720u * 4u);
        got = 0;
        if (FILE* pipe = popen(clear.c_str(), "r")) {
            got = std::fread(over.data(), 1, over.size(), pipe);
            pclose(pipe);
        }
        int dark = 0;
        for (std::size_t k = 0; k < 1280u * 400u * 4u; k += 4)
            dark += over[k + 3] > 12 && std::max({ over[k], over[k + 1], over[k + 2] }) < over[k + 3] / 3 ? 1 : 0;
        std::printf("%d dark points over the camera\n", dark);
        check(got == over.size() && dark == 0, "transparent, nothing darkens what is behind");
    }
    // The 2D piano, the same way: its tiles come down to their keys, blue and green; and over nothing when asked.
    if (argc > 2) {
        std::vector<std::uint8_t> flat(1280u * 720u * 4u);
        const auto draw = [&](const std::string& options) {
            const std::string its = std::string("'") + argv[1] + "' --midi '" + argv[2] + "' --size 1280x720 --from 40 --seconds 0.02 " + options + " --raw - 2>/dev/null";
            std::size_t had = 0;
            if (FILE* pipe = popen(its.c_str(), "r")) {
                had = std::fread(flat.data(), 1, flat.size(), pipe);
                pclose(pipe);
            }
            return had == flat.size();
        };
        const auto count = [&](auto&& is) {
            int n = 0;
            for (std::size_t k = 0; k < 1280u * 500u * 4u; k += 4)
                n += is(flat[k + 2], flat[k + 1], flat[k], flat[k + 3]) ? 1 : 0;
            return n;
        };
        const auto blue = [](int r, int, int b, int) { return b > 150 && b > r + 60; };
        const auto green = [](int r, int g, int b, int) { return g > 150 && g > r + 40 && g > b + 60; };
        const bool drawn = draw("--flat tiles");
        const int blues = count(blue), greens = count(green);
        std::printf("the 2D piano: %d blue points, %d green\n", blues, greens);
        check(drawn && blues > 4000 && greens > 4000, "the 2D piano, its tiles of both hands");
        check(draw("--flat minimal --transparent") && count([](int, int, int, int a) { return a < 3; }) > 1280 * 500 / 2, "and over nothing when asked");
    }
    // The waves of two strikes are not one drawn over the other: where they run into each other, half-way, there is far more light
    // than both have there alone (a second after, more than twice as much); and beyond, where the left one's blue would have gone,
    // there is none of it.
    {
        const std::string file = (std::filesystem::temp_directory_path() / (name + ".mid")).string();
        struct Seen { double light = 0, blue = 0; };
        const auto look = [&](const std::vector<int>& keys, const char* from, float x0, float x1) { // (keys away from the middle)
            std::string track("\0\xff\x51\x03\x07\xa1\x20", 7); // half a second a crotchet, of 480
            for (const bool on : { true, false })
                for (std::size_t i = 0; i < keys.size(); ++i) // (struck after a second, held for 0.3 s)
                    track += (i > 0 ? std::string(1, '\0') : on ? std::string("\x87\x40") : std::string("\x82\x20")) + (char) (on ? 0x90 : 0x80) + (char) keys[i] + (char) (on ? 110 : 0);
            track += std::string("\0\xff\x2f\0", 4);
            std::ofstream(file, std::ios::binary) << std::string("MThd\0\0\0\6\0\0\0\1\1\xe0MTrk\0\0\0", 21) << (char) track.size() << track;
            const std::string command = std::string("'") + argv[1] + "' --midi '" + file + "' --size 320x180 --from " + from + " --seconds 0.02 --mood cosmos --pitch 42 --smoothing 1 --raw - 2>/dev/null";
            std::vector<std::uint8_t> seen(320u * 180u * 4u);
            std::size_t got = 0;
            if (FILE* pipe = popen(command.c_str(), "r")) {
                got = std::fread(seen.data(), 1, seen.size(), pipe);
                pclose(pipe);
            }
            Seen sum;
            const float middle = 0.5f * (pf::stage::keyX(55) + pf::stage::keyX(72));
            const auto left = (std::size_t) ((middle + x0) / 52.0f * 320.0f), right = (std::size_t) ((middle + x1) / 52.0f * 320.0f);
            const double each = 1.0 / (36.0 * (double) (right - left));
            for (std::size_t y = 90; got == seen.size() && y < 126; ++y)
                for (std::size_t x = left; x < right; ++x) {
                    const std::uint8_t* p = &seen[(y * 320 + x) * 4];
                    sum.light += each * (p[0] + p[1] + p[2]);
                    sum.blue += each * std::max(0, p[0] - p[2]);
                }
            return sum;
        };
        const auto wall = [&](const std::vector<int>& keys) { return look(keys, "2", -0.8f, 0.8f).light; };
        const auto beyond = [&](const std::vector<int>& keys) { return look(keys, "2.3", 1.2f, 2.0f).blue; };
        const double none = wall({ 24 }), left = wall({ 55 }), right = wall({ 72 }), both = wall({ 55, 72 });
        const double bare = beyond({ 24 }), gone = beyond({ 55 }), there = beyond({ 72 }), met = beyond({ 55, 72 });
        std::remove(file.c_str());
        std::printf("half-way between two keys: %.0f, one struck %.0f, the other %.0f, both %.0f; the blue beyond: %.1f, %.1f, %.1f, %.1f\n", none, left, right, both, bare, gone, there, met);
        check(none > 0 && both - none > 1.7 * (left - none + right - none) && both > none + 30, "two waves that meet, more than one over the other");
        check(gone > bare + 4 && met - there < 0.25 * (gone - bare), "and neither goes through the other");
    }
    for (const std::string s : { name, name + "Stage1" })
        shm_unlink(("/" + s).c_str());
#endif
    std::printf("%d failure(s)\n", failures);
    return failures;
}
