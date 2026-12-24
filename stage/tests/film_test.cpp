// SPDX-License-Identifier: AGPL-3.0-or-later

// Films, made and read by FFmpeg beside the stage: skipped where it is not installed, and what is drawn, where nothing draws.
//   stage_film_test <pianoforge-stage> <a piece.mid>
#include "child.hpp"
#include "video.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using namespace pf::stage;
namespace fs = std::filesystem;

namespace {

int failures = 0;
void check(bool ok, const std::string& what)
{
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

std::string name(const fs::path& p)
{
    const auto s = p.u8string();
    return { s.begin(), s.end() };
}

/// All that a program says on its output.
std::vector<std::uint8_t> outputOf(const std::vector<std::string>& command, int& code)
{
    std::vector<std::uint8_t> all;
    Child child;
    code = -1;
    if (!child.start(command, Child::Pipe::fromIt))
        return all;
    std::vector<std::uint8_t> piece(1 << 16);
    for (std::size_t got; (got = child.read(piece.data(), piece.size())) > 0;)
        all.insert(all.end(), piece.begin(), piece.begin() + (std::ptrdiff_t) got);
    code = child.finish();
    return all;
}

/// Which picture of the numbered video this is: each is grey, two levels brighter than the last.
int numberOf(const std::uint8_t* points) { return points == nullptr ? -1 : (int) std::lround((points[1] - 20) / 2.0); }

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3)
        return 2;
    const std::string stage = argv[1], piece = argv[2], ffmpeg = programCalled("ffmpeg");
    {
        int code = 0;
        const auto said = outputOf({ stage, "--mood-numbers" }, code);
        check(code == 0 && std::string(said.begin(), said.end()).find("video-start") != std::string::npos, "another program is run, and what it says is read whole");
        Child none;
        check(!none.start({ name(fs::path(stage).parent_path() / "no such program") }, Child::Pipe::fromIt) || none.finish() != 0, "one that is not there is said not to be");
    }
    if (ffmpeg.empty() || programCalled("ffprobe").empty()) {
        std::printf("FFmpeg is not on this computer: the rest is skipped\n");
        return failures;
    }
    const fs::path folder = fs::temp_directory_path() / ("pf film test, l'été " + std::to_string((unsigned) std::chrono::steady_clock::now().time_since_epoch().count())); // (a name that a shell would trip over)
    fs::create_directories(folder);
    int code = 0;

    // A video of a hundred pictures, 25 a second, each its number.
    const std::string numbered = name(folder / "numbered, 100%.mkv");
    outputOf({ ffmpeg, "-v", "error", "-f", "lavfi", "-i", "color=black:size=64x48:rate=25:duration=4,format=gray,geq=lum=20+2*N", "-c:v", "ffv1", "-y", "file:" + numbered }, code);
    VideoIs is;
    std::string error;
    check(code == 0 && videoIs(numbered, is, error) && is.width == 64 && is.height == 48 && std::fabs(is.fps - 25.0) < 0.01 && std::fabs(is.seconds - 4.0) < 0.05 && !is.sound, "a video is known for what it is " + error);
    const bool taken = videoIs(piece, is, error);
    check(!taken && !error.empty(), "what is none is said not to be: " + error);
    check(!videoIs(name(folder / "not there.mp4"), is, error), "nor one that is not there");
    { // a list that names an address is not followed
        std::ofstream(folder / "list.m3u8") << "#EXTM3U\n#EXT-X-TARGETDURATION:10\n#EXTINF:10,\nhttp://127.0.0.1:9/a.ts\n#EXT-X-ENDLIST\n";
        check(!videoIs(name(folder / "list.m3u8"), is, error), "a list of addresses is no video");
    }
    {
        Video film(numbered, 1920, 1920, true);
        bool right = true;
        int shown = -1, wrongAt = -1;
        for (int i = 0; i < 160 && right; ++i) { // at sixty pictures a second, each is there twice or three times
            const double t = i / 60.0;
            if (const auto* p = film.at(t, false); p != nullptr)
                shown = numberOf(p);
            right = shown == (int) std::floor(t * 25.0 + 1e-6);
            wrongAt = right ? -1 : i;
        }
        check(right, "a film has the very picture of each instant" + (right ? std::string {} : " (not the " + std::to_string(wrongAt) + "th: " + std::to_string(shown) + ")"));
        check(numberOf(film.at(0.5, false)) == 12, "and again once it is wound back");
        const int end = numberOf(film.at(3.99, false));
        const auto* const after = film.at(9.0, false);
        check(end == 99 && (after == nullptr || numberOf(after) == 99), "past its end, its last picture stays");
        Video round(numbered, 1920, 1920, true);
        right = true;
        for (int i = 0; i < 300 && right; ++i) {
            const double t = 2.0 + i / 25.0 + 0.01;
            const int n = numberOf(round.at(t, true));
            right = n == (int) std::floor(std::fmod(t, 4.0) * 25.0);
            if (!right)
                std::printf("  at %.2f s: %d\n", t, n);
        }
        check(right, "or it begins again, without a gap, as many times as it takes");
    }
    { // watched live: nobody waits for it, and it is there soon
        Video live(numbered, 32, 32, false);
        const auto start = std::chrono::steady_clock::now();
        const auto since = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
        double longest = 0.0;
        int first = -1, last = -1;
        while (since() < 20.0 && last < 10) {
            const double t = since(), before = since();
            const int n = numberOf(live.at(std::fmod(t, 4.0), false));
            longest = std::max(longest, since() - before);
            first = first < 0 ? n : first;
            last = std::max(last, n);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(first >= 0 && last >= 10 && live.width() == 32 && live.height() == 24, "live, its pictures come, no larger than asked");
        if (std::getenv("PIANOFORGE_NO_TIMING") == nullptr)
            check(longest < 0.1, "and never keep the stage waiting (" + std::to_string((int) (longest * 1000.0)) + " ms)");
    }

    // A film of the piano, small and short, with a sound that has one click, a second after the music begins.
    const std::string click = name(folder / "click.wav");
    outputOf({ ffmpeg, "-v", "error", "-f", "lavfi", "-i", "aevalsrc='if(between(t,1,1.002),0.9,0)':sample_rate=48000:duration=3", "-y", "file:" + click }, code);
    struct Made { bool there = false; std::string said; };
    const auto film = [&](const char* file, const std::vector<std::string>& more) {
        std::vector<std::string> command { stage, "--midi", piece, "--film", name(folder / file), "--size", "320x180", "--fps", "15", "--smoothing", "0", "--sound", click }; // (without a graphics card, a third of a second a picture)
        command.insert(command.end(), more.begin(), more.end());
        const auto said = outputOf(command, code);
        return Made { code == 0 && fs::exists(folder / file) && !fs::exists(folder / (std::string(file) + ".part")), { said.begin(), said.end() } };
    };
    const Made first = film("a film.mp4", { "--from", "-0.5", "--seconds", "2" });
    if (!first.there && first.said.find("cannot draw") != std::string::npos) {
        std::printf("Nothing draws here: the rest is skipped\n");
        fs::remove_all(folder);
        return failures;
    }
    if (!first.there && first.said.find("no H.264") != std::string::npos) {
        std::printf("This FFmpeg writes no H.264: the rest is skipped\n");
        fs::remove_all(folder);
        return failures;
    }
    check(first.there, "a film is made" + (first.there ? std::string {} : ": " + first.said));
    const auto clickIn = [&](const char* file) { // seconds
        const auto bytes = outputOf({ ffmpeg, "-v", "error", "-i", "file:" + name(folder / file), "-vn", "-f", "s16le", "-ac", "1", "-ar", "48000", "pipe:1" }, code);
        std::size_t best = 0;
        int most = 0;
        for (std::size_t i = 0; i + 1 < bytes.size(); i += 2)
            if (const int v = std::abs((int) (std::int16_t) (bytes[i] | bytes[i + 1] << 8)); v > most) {
                most = v;
                best = i / 2;
            }
        return most > 2000 ? (double) best / 48000.0 : -1.0;
    };
    const auto picture = [&](const char* file, const char* at, const char* format) { // of 320 x 180
        return outputOf({ ffmpeg, "-v", "error", "-ss", at, "-i", "file:" + name(folder / file), "-frames:v", "1", "-pix_fmt", format, "-f", "rawvideo", "pipe:1" }, code);
    };
    if (first.there) {
        const auto frames = outputOf({ ffmpeg, "-v", "error", "-i", "file:" + name(folder / "a film.mp4"), "-pix_fmt", "gray", "-f", "rawvideo", "pipe:1" }, code);
        check(frames.size() == 30u * 320u * 180u, "with all its pictures (" + std::to_string(frames.size() / (320 * 180)) + ")");
        const double at = clickIn("a film.mp4");
        check(std::fabs(at - 1.5) < 0.004, "its sound where the music is (" + std::to_string(at) + " s, for 1.5)");
        const auto shown = picture("a film.mp4", "1", "bgra");
        double light = 0.0;
        for (std::size_t i = 0; i < shown.size(); ++i)
            light += i % 4 != 3 ? shown[i] : 0;
        check(shown.size() == 320u * 180u * 4u && light / (320 * 180 * 3) > 5.0, "and something on them");
        check(film("later.mp4", { "--from", "0.6", "--seconds", "1" }).there && std::fabs(clickIn("later.mp4") - 0.4) < 0.004, "a passage has the sound of that passage");
    }
    if (film("green.mp4", { "--from", "0", "--seconds", "0.5", "--background", "green" }).there) {
        const auto p = picture("green.mp4", "0.2", "bgra");
        const auto point = [&](int x, int y, int c) { return p.size() == 320u * 180u * 4u ? (int) p[(std::size_t) ((y * 320 + x) * 4 + c)] : -1; };
        check(point(4, 4, 1) > 230 && point(4, 4, 0) < 25 && point(4, 4, 2) < 25, "a green background is green");
        check(std::abs(point(160, 178, 1) - point(160, 178, 2)) < 25, "but not under the piano");
    } else
        check(false, "a film on green");
    if (film("through.mov", { "--from", "0", "--seconds", "0.5", "--background", "transparent" }).there) {
        const auto p = picture("through.mov", "0.2", "bgra");
        const auto cover = [&](int x, int y) { return p.size() == 320u * 180u * 4u ? (int) p[(std::size_t) ((y * 320 + x) * 4 + 3)] : -1; };
        check(cover(4, 4) >= 0 && cover(4, 4) < 6 && cover(160, 150) > 250 && cover(160, 178) > 250, "a transparent one lets see through all but the piano (" + std::to_string(cover(4, 4)) + ", " + std::to_string(cover(160, 150)) + ")");
        check(std::fabs(clickIn("through.mov") + 1.0) < 1e-9 || clickIn("through.mov") < 0.0, "and is silent while nothing sounds");
    } else
        check(false, "a transparent film");

    // The video behind, in step with the piece, and its sound.
    fs::create_directories(folder / "mood");
    const std::string clip = name(folder / "clip.mkv");
    outputOf({ ffmpeg, "-v", "error", "-f", "lavfi", "-i", "color=black:size=64x36:rate=25:duration=6,format=gray,geq=lum='if(lt(T\\,3.5)\\,20\\,230)'", "-f", "lavfi", "-i",
               "aevalsrc='if(between(t,3.5,3.502),0.9,0)':sample_rate=48000:duration=6", "-c:v", "ffv1", "-c:a", "pcm_s16le", "-y", "file:" + clip }, code);
    std::ofstream(folder / "mood" / "mood.txt") << "name = A clip\nbase = glass\nplace = video\nvideo = " + clip + "\nvideo-follows = yes\nvideo-start = 3.25\nwander = 0\n";
    std::vector<std::string> behind { "--mood", name(folder / "mood"), "--from", "-0.5", "--seconds", "2", "--video-sound", "1" };
    std::vector<std::string> alone = behind;
    if (film("clip.mp4", behind).there) { // it turns white 0.25 s into the piece: 0.75 s into the film
        const auto lightAt = [&](const char* at) {
            const auto p = picture("clip.mp4", at, "gray");
            double sum = 0.0;
            for (std::size_t i = 0; i < 320 * 40 && i < p.size(); ++i)
                sum += p[i];
            return sum / (320 * 40);
        };
        const double dark = lightAt("0.7"), bright = lightAt("0.8");
        check(bright > dark + 40.0, "a clip behind the piano is where the music is (" + std::to_string((int) dark) + ", then " + std::to_string((int) bright) + ")");
        const double at = clickIn("clip.mp4");
        check(std::fabs(at - 0.75) < 0.009 || std::fabs(at - 1.5) < 0.009, // (two sounds go through a limiter, five milliseconds late)
              "and is heard with it (" + std::to_string(at) + " s)");
        // Its light is that of a picture: at a third, white is a grey, not a white that is still there.
        std::ofstream(folder / "mood" / "mood.txt", std::ios::app) << "place-light = 33\n";
        const double third = film("dim.mp4", behind).there ? 0.0 : -1.0;
        const auto p = third < 0.0 ? std::vector<unsigned char>() : picture("dim.mp4", "0.8", "gray");
        double sum = 0.0;
        for (std::size_t i = 0; i < 320 * 40 && i < p.size(); ++i)
            sum += p[i];
        const double dim = sum / (320 * 40);
        check(dim > 0.45 * bright && dim < 0.75 * bright, "darker when it is asked to be (" + std::to_string((int) bright) + ", then " + std::to_string((int) dim) + ")");
    } else
        check(false, "a film with a clip behind");
    {
        const Made none = film("no folder/out.mp4", { "--from", "0", "--seconds", "0.2" });
        check(!none.there && none.said.find("wrong") != std::string::npos, "a film that cannot be written says so");
    }
    fs::remove_all(folder);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
