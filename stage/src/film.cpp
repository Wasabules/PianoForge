// SPDX-License-Identifier: AGPL-3.0-or-later

#include "film.hpp"

#include "child.hpp"
#include "context.hpp"
#include "hands.hpp"
#include "mood_turn.hpp"
#include "renderer.hpp"
#include "session.hpp"
#include "video.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <locale>
#include <mutex>
#include <sstream>
#include <thread>

namespace pf::stage {

namespace {

namespace fs = std::filesystem;
using Words = std::vector<std::string>;

fs::path pathOf(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::string number(double v)
{
    std::ostringstream out;
    out.imbue(std::locale::classic()); // (a comma would be another word to FFmpeg)
    out.precision(6);
    out << std::fixed << v;
    return out.str();
}

void say(const std::string& line)
{
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
}

int wrong(const std::string& why)
{
    std::string line = why;
    std::replace(line.begin(), line.end(), '\n', ' ');
    say("wrong " + line);
    return 1;
}

/// The bits a second of a picture that needs plenty: 17 millions at 1080p, sixty times a second; more slowly than its points, as
/// larger pictures have more in common from one point to the next. (YouTube asks for 12, and makes its own of what it is given.)
int bitsFor(int width, int height, double fps)
{
    const double points = (double) width * height / (1920.0 * 1080.0);
    return (int) (17e6 * std::pow(points, 0.85) * std::pow(std::max(fps, 1.0) / 60.0, 0.6));
}

/// What writes H.264 here, the card's own encoders first: a second of film took NVIDIA's 0.4 s of one at 1080p where x264, on all
/// the processor, took 1.3. Each is tried on a few pictures of that very size: FFmpeg knows of many that this machine has not.
struct Encoder {
    const char* name;
    Words words;
};
std::vector<Encoder> encodersFor(int width, int height, double fps)
{
    const int bits = bitsFor(width, height, fps);
    const std::string much = std::to_string(bits), most = std::to_string(2 * bits), hold = std::to_string(4 * (long long) bits);
    return {
        { "h264_nvenc", { "-preset", "p5", "-tune", "hq", "-rc", "vbr", "-cq", "21", "-b:v", "0", "-maxrate", most, "-bufsize", hold, "-bf", "2", "-spatial-aq", "1" } },
        { "h264_videotoolbox", { "-b:v", much, "-maxrate", most, "-bufsize", hold } },
        { "libx264", { "-preset", "faster", "-crf", "17", "-bf", "2" } },
        { "h264_qsv", { "-global_quality", "19" } },
        { "h264_amf", { "-quality", "quality", "-rc", "cqp", "-qp_i", "18", "-qp_p", "19" } },
        { "h264_mf", { "-b:v", much, "-rate_control", "u_vbr" } },
        { "libopenh264", { "-b:v", much, "-rc_mode", "quality" } },
    };
}

const Encoder* works(const std::string& ffmpeg, const std::vector<Encoder>& all, int width, int height, double fps)
{
    for (const Encoder& e : all) {
        Words words { ffmpeg, "-v", "quiet", "-nostdin", "-f", "lavfi", "-i", "color=black:size=" + std::to_string(width) + "x" + std::to_string(height) + ":rate=" + number(fps) + ":duration=0.2", "-pix_fmt", "yuv420p", "-c:v", e.name };
        words.insert(words.end(), e.words.begin(), e.words.end());
        words.insert(words.end(), { "-f", "null", "-" });
        Child tried;
        if (tried.start(words, Child::Pipe::fromIt) && tried.finish() == 0)
            return &e;
    }
    return nullptr;
}

/// A sound slowed down or sped up, its pitch kept: FFmpeg's filter does no less than half at once.
std::string tempo(double rate)
{
    std::string filters;
    for (; rate < 0.5; rate *= 2.0)
        filters += "atempo=0.5,";
    return std::fabs(rate - 1.0) < 1e-6 ? filters : filters + "atempo=" + number(rate) + ",";
}

/// The stage's pictures are premultiplied: their colours already are what they add to what is behind.
/// A video editor wants the others, divided by how much they cover. Where that is next to nothing (the last of a glow) a division of
/// what is left in eight bits is noise, which nobody would see and which weighed two thirds of the file: there, the colour is that of
/// the whole block of points around, eight by eight as the file has them.
void divided(std::vector<std::uint8_t>& pixels, std::size_t wide)
{
    constexpr std::size_t kBlock = 8;
    constexpr int kSure = 40; // (what covers more has its own colour)
    const std::size_t tall = pixels.size() / 4 / wide;
    std::array<int, 3> last { 0, 0, 0 };
    for (std::size_t y0 = 0; y0 < tall; y0 += kBlock)
        for (std::size_t x0 = 0; x0 < wide; x0 += kBlock) {
            const std::size_t y1 = std::min(tall, y0 + kBlock), x1 = std::min(wide, x0 + kBlock);
            int cover = 0;
            std::array<int, 3> sum { 0, 0, 0 };
            for (std::size_t y = y0; y < y1; ++y)
                for (std::size_t x = x0; x < x1; ++x) {
                    std::uint8_t* p = &pixels[(y * wide + x) * 4];
                    if (p[3] <= 1) // (the picture's own grain)
                        p[3] = 0;
                    cover += p[3];
                    for (std::size_t c = 0; c < 3; ++c)
                        sum[c] += p[3] > 0 ? p[c] : 0;
                }
            if (cover > 0)
                for (std::size_t c = 0; c < 3; ++c)
                    last[c] = std::min(255, sum[c] * 255 / cover);
            for (std::size_t y = y0; y < y1; ++y)
                for (std::size_t x = x0; x < x1; ++x) {
                    std::uint8_t* p = &pixels[(y * wide + x) * 4];
                    const int a = p[3], own = std::min(kSure, a);
                    for (std::size_t c = 0; c < 3; ++c)
                        p[c] = (std::uint8_t) (a == 0 ? last[c] : (own * std::min(255, (p[c] * 255 + a / 2) / a) + (kSure - own) * last[c]) / kSure);
                }
        }
}

/// Or over one colour.
void over(std::vector<std::uint8_t>& pixels, std::array<int, 3> bgr)
{
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        const int rest = 255 - pixels[i + 3];
        for (std::size_t c = 0; c < 3; ++c)
            pixels[i + c] = (std::uint8_t) std::min(255, pixels[i + c] + (bgr[c] * rest + 127) / 255);
        pixels[i + 3] = 255;
    }
}

/// The file being written: pictures given one by one, sent to FFmpeg by a thread of its own.
class Writer {
public:
    /// `video`: that of the mood, for its sound.
    bool open(const pf::StageFilm& film, const Worn& worn, std::string& error)
    {
        const std::string ffmpeg = programCalled("ffmpeg");
        if (ffmpeg.empty()) {
            error = "FFmpeg is not installed on this computer";
            return false;
        }
        through = film.behind == pf::StageFilm::transparent;
        const std::string size = std::to_string(film.width) + "x" + std::to_string(film.height);
        Words words { ffmpeg, "-y", "-v", "error", "-nostdin", "-f", "rawvideo", "-pixel_format", "bgra", "-video_size", size, "-framerate", std::to_string(film.fps), "-i", "pipe:0" };

        // The sounds: each from where the music is at the first picture, or that much later.
        std::string mixed, filters;
        int inputs = 1, sounds = 0;
        const auto soundOf = [&](const std::string& path, double from, double rate, bool loops, float loud) {
            const std::string at = std::to_string(inputs++), called = "[s" + std::to_string(sounds++) + "]";
            words.insert(words.end(), { PF_ONLY_THIS_FILE });
            if (loops)
                words.insert(words.end(), { "-stream_loop", "-1" });
            else if (from > 0.0)
                words.insert(words.end(), { "-ss", number(from) });
            words.insert(words.end(), { "-vn", "-i", "file:" + path });
            filters += "[" + at + ":a:0]" + (loops && from > 0.0 ? "atrim=start=" + number(from) + ",asetpts=PTS-STARTPTS," : "") + tempo(rate) + "aresample=48000,aformat=sample_fmts=fltp:channel_layouts=stereo,volume=" + number(loud);
            if (from < 0.0)
                filters += ",adelay=" + std::to_string((long long) std::llround(-from / rate * 1000.0)) + ":all=1";
            filters += called + ";";
            mixed += called;
        };
        if (film.sound[0] != 0 && film.soundOfPiano > 0.0f)
            soundOf(film.sound, film.begin / film.speed, 1.0, false, film.soundOfPiano);
        if (film.soundOfVideo > 0.0f && worn.tuned.to.place == pf::StageMood::kVideo) {
            VideoIs is;
            std::string ignored;
            const pf::StageMood& to = worn.tuned.to;
            const double rate = to.videoSpeed / 100.0;
            if (videoIs(worn.tuned.picture, is, ignored) && is.sound) {
                if (to.videoFollows > 0.5f)
                    soundOf(worn.tuned.picture, to.videoStart + film.begin * rate, rate * film.speed, false, film.soundOfVideo);
                else
                    soundOf(worn.tuned.picture, is.seconds > 0.0 ? std::fmod(std::max(0.0f, to.videoStart), is.seconds) : 0.0, rate, true, film.soundOfVideo);
            }
        }

        const std::string out = std::to_string(film.width) + ":" + std::to_string(film.height);
        const double leaves = std::max(0.0, film.seconds - film.fadeOut);
        const auto fades = [&](const char* name) { // from nothing, to nothing
            std::string s;
            if (film.fadeIn > 0.0)
                s += std::string(",") + name + "=t=in:st=0:d=" + number(film.fadeIn);
            if (film.fadeOut > 0.0)
                s += std::string(",") + name + "=t=out:st=" + number(leaves) + ":d=" + number(film.fadeOut);
            return s;
        };
        // The colours: as high definition has them, and said so: a player that is not told guesses, and pales them.
        filters += "[0:v]scale=out_color_matrix=bt709:out_range=tv:flags=bicubic+accurate_rnd+full_chroma_int,format=" + std::string(through ? "yuva444p10le" : "yuv420p") + (film.behind == pf::StageFilm::place ? fades("fade") : "")
            + ",setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709[v]";
        if (sounds > 0)
            filters += ";" + mixed + (sounds > 1 ? "amix=inputs=" + std::to_string(sounds) + ":duration=longest:normalize=0," : "") + "apad" + (sounds > 1 ? ",alimiter=limit=0.95:level=disabled" : "") + fades("afade") + "[a]";
        words.insert(words.end(), { "-filter_complex", filters, "-map", "[v]" });
        if (sounds > 0)
            words.insert(words.end(), { "-map", "[a]" });
        if (through) {
            called = "prores_ks";
            words.insert(words.end(), { "-c:v", "prores_ks", "-profile:v", "4444", "-alpha_bits", "8", "-vendor", "apl0", "-q:v", "14" });
            if (sounds > 0)
                words.insert(words.end(), { "-c:a", "pcm_s24le" });
        } else {
            const auto all = encodersFor((int) film.width, (int) film.height, film.fps);
            const Encoder* e = works(ffmpeg, all, (int) film.width, (int) film.height, film.fps);
            if (e == nullptr) {
                error = "FFmpeg is there, but writes no H.264 of this size on this computer";
                return false;
            }
            called = e->name;
            words.insert(words.end(), { "-c:v", e->name });
            words.insert(words.end(), e->words.begin(), e->words.end());
            words.insert(words.end(), { "-g", std::to_string(2 * film.fps) });
            if (sounds > 0)
                words.insert(words.end(), { "-c:a", "aac", "-b:a", "320k" });
        }
        file = film.file;
        words.insert(words.end(), { "-color_range", "tv", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-t", number(film.seconds),
                                    "-movflags", "+faststart", "-f", through ? "mov" : "mp4", "file:" + part() });
        wide = film.width;
        behind = film.behind;
        bytes = wide * film.height * 4;
        if (!child.start(words, Child::Pipe::toIt)) {
            error = "FFmpeg does not start";
            return false;
        }
        sending = std::thread([this] { send(); });
        return true;
    }

    const std::string& encoder() const noexcept { return called; }

    /// The next picture, taken from `pixels`, which gets another one's memory: false once FFmpeg takes no more.
    bool add(std::vector<std::uint8_t>& pixels)
    {
        std::unique_lock<std::mutex> held(lock);
        changed.wait(held, [this] { return failed || waiting.size() < 3; });
        if (failed)
            return false;
        waiting.push_back(std::move(pixels));
        pixels.clear();
        if (!spare.empty()) {
            pixels = std::move(spare.back());
            spare.pop_back();
        }
        pixels.resize(bytes);
        changed.notify_all();
        return true;
    }

    /// The last ones written, and the file given its name.
    bool close(std::string& error)
    {
        end();
        const int code = child.finish();
        std::error_code trouble;
        if (code != 0 || failed) {
            const std::string said = child.said();
            error = said.find("No space left") != std::string::npos ? "the disk is full" : "FFmpeg could not write it: " + said.substr(0, 300);
            fs::remove(pathOf(part()), trouble);
            return false;
        }
        fs::rename(pathOf(part()), pathOf(file), trouble);
        if (trouble) {
            error = "it cannot be given its name: " + trouble.message();
            return false;
        }
        return true;
    }

    ~Writer()
    {
        if (sending.joinable()) {
            child.kill();
            end();
            child.finish();
            std::error_code ignored;
            fs::remove(pathOf(part()), ignored);
        }
    }

private:
    std::string part() const { return file + ".part"; }
    void end()
    {
        {
            const std::lock_guard<std::mutex> held(lock);
            ended = true;
        }
        changed.notify_all();
        if (sending.joinable())
            sending.join();
    }
    void send()
    {
        for (;;) {
            std::vector<std::uint8_t> one;
            {
                std::unique_lock<std::mutex> held(lock);
                changed.wait(held, [this] { return ended || !waiting.empty(); });
                if (waiting.empty())
                    return;
                one = std::move(waiting.front());
                waiting.pop_front();
            }
            if (behind == pf::StageFilm::transparent)
                divided(one, wide);
            else if (behind != pf::StageFilm::place)
                over(one, behind == pf::StageFilm::green ? std::array { 0, 255, 0 } : behind == pf::StageFilm::blue ? std::array { 255, 0, 0 } : std::array { 0, 0, 0 });
            const bool taken = child.write(one.data(), one.size());
            const std::lock_guard<std::mutex> held(lock);
            failed = failed || !taken;
            spare.push_back(std::move(one));
            changed.notify_all();
            if (failed)
                return;
        }
    }

    Child child;
    std::string file, called;
    std::size_t bytes = 0, wide = 0;
    std::uint32_t behind = pf::StageFilm::place;
    bool through = false, ended = false, failed = false;
    std::mutex lock;
    std::condition_variable changed;
    std::deque<std::vector<std::uint8_t>> waiting;
    std::vector<std::vector<std::uint8_t>> spare;
    std::thread sending;
};

} // namespace

int makeFilm(const pf::StageFilm& film)
{
    using namespace std::chrono_literals;
    if (film.width < 16 || film.height < 16 || film.width > 7680 || film.height > 7680 || film.width % 2 != 0 || film.height % 2 != 0 || film.fps < 1 || film.fps > 240
        || !(film.seconds > 0.0) || film.seconds > 6.0 * 3600.0 || !(film.speed > 0.01) || film.speed > 100.0 || film.behind > pf::StageFilm::black || film.file[0] == 0)
        return wrong("this film makes no sense");

    std::string error;
    const auto context = Context::make(film.card, error);
    Renderer renderer;
    if (context == nullptr || !renderer.start(error) || !renderer.resize((int) film.width, (int) film.height, film.look.smoothing, error))
        return wrong("cannot draw: " + error);
    renderer.patient = true;

    // The music as the live service has it, on a feed of its own that begins some seconds before the film: the view, the hands and
    // the mood are settled when it does. Before the music begins, its notes are already on their way: they are all later by that much.
    constexpr double kRate = 48000.0, kBefore = 10.0;
    const double later = std::max(0.0, -film.begin), song = film.begin + later;
    std::vector<pf::StageNote> notes = film.notes;
    for (pf::StageNote& n : notes) {
        n.start += later;
        n.end += later;
    }
    std::vector<pf::FeedEvent> events; // (a note that rises does so once it is heard)
    for (const pf::StageNote& n : notes) {
        const auto frameAt = [&](double t) { return (kBefore + (t - song) / film.speed) * kRate; };
        if (frameAt(n.start) < 0.0)
            continue;
        events.push_back({ (std::uint64_t) frameAt(n.start), 0x90, n.key, n.velocity });
        events.push_back({ (std::uint64_t) frameAt(std::max(n.end, n.start + 0.01)), 0x80, n.key, 0 });
    }
    std::stable_sort(events.begin(), events.end(), [](const pf::FeedEvent& a, const pf::FeedEvent& b) { return a.frame != b.frame ? a.frame < b.frame : a.status < b.status; });

    Session session;
    session.setRate(kRate);
    session.setLook(film.look);
    session.setScore(notes);
    pf::StageTransport transport;
    transport.feedFrame = kBefore * kRate;
    transport.song = song;
    transport.speed = film.speed;
    transport.playing = 1;
    session.setTransport(transport);
    session.settle(kBefore * kRate);

    std::vector<Layer> layers;
    View view;
    HandPlan::Aim left, right;
    MoodTurn mood;
    std::size_t next = 0;
    const bool hands = film.look.hands > 0.0f;
    const auto advance = [&](double clock, double dt) { // to that instant of the feed
        const std::size_t first = next;
        while (next < events.size() && (double) events[next].frame <= clock * kRate)
            ++next;
        session.add(events.data() + first, (int) (next - first));
        session.at(clock * kRate, dt, layers, view);
        if (hands)
            session.handsAt(clock * kRate, dt, left, right);
        mood.follow(film.look, film.look.moodLoud >= -0.5f ? driveOf(layers) : 0.0f, clock, [&](const Worn& m) {
            while (!renderer.ready(m)) // (it is waited for)
                std::this_thread::sleep_for(5ms);
            return true;
        });
    };
    for (int i = 0; i < 60 * (int) kBefore; ++i)
        advance(i / 60.0, 1.0 / 60.0);

    Writer writer;
    if (!writer.open(film, mood.now(), error))
        return wrong(error);
    say("with " + writer.encoder());

    Renderer::Quality quality;
    quality.samples = (int) std::clamp(film.samples, 1u, 64u);
    quality.shutter = quality.samples > 1 ? 0.5 / film.fps : 0.0;
    const bool alone = film.behind != pf::StageFilm::place;
    const auto frames = (long long) std::llround(film.seconds * film.fps);
    std::vector<std::uint8_t> pixels((std::size_t) film.width * film.height * 4);
    long long drawn = 0, written = 0;
    bool taken = true;
    auto told = std::chrono::steady_clock::now();
    const auto put = [&] {
        taken = writer.add(pixels);
        ++written;
    };
    for (; drawn < frames && taken; ++drawn) {
        const double t = (double) drawn / film.fps, clock = kBefore + t;
        advance(clock, 1.0 / film.fps);
        const Camera camera = makeCamera(view, film.look.pitch, (int) film.width, (int) film.height, hands ? kBelowForHands : 0.0f);
        const auto dressed = [&](const Worn& worn) {
            Look l = wearing(film.look, worn);
            l.transparent = alone;
            l.music = film.begin + t * film.speed;
            l.clock = t;
            renderer.dress(l);
            return l;
        };
        const Look former = dressed(mood.before()), now = dressed(mood.now());
        if (drawn == 0)
            if (const std::string note = renderer.note(now); !note.empty() && !alone)
                say("note " + note);
        renderer.draw([&](Frame& f, double at, const Look& l) { // (at a few instants while the shutter is open)
            std::vector<Layer> then = layers;
            for (Layer& one : then)
                one.now += (at - clock) * one.rate;
            buildFrame(f, then, at, l, camera);
            placeHands(f, left, right, l, at);
        }, clock, now, camera, quality, &former, mood.progress());
        renderer.request();
        while (taken && drawn - written >= 1 && renderer.fetch(pixels.data(), true)) // one picture behind: the card works while this one is copied
            put();
        if (const auto at = std::chrono::steady_clock::now(); at - told > 250ms) {
            told = at;
            say("picture " + std::to_string(written) + " of " + std::to_string(frames));
        }
    }
    while (taken && written < drawn && renderer.fetch(pixels.data(), true))
        put();
    const bool whole = taken && written == frames && glGetError() == 0;
    if (!writer.close(error))
        return wrong(error);
    if (!whole) {
        std::error_code ignored;
        fs::remove(pathOf(film.file), ignored);
        return wrong("the graphics card did not draw them all");
    }
    say("done");
    return 0;
}

int filmTools()
{
    const std::string ffmpeg = programCalled("ffmpeg");
    if (ffmpeg.empty() || programCalled("ffprobe").empty()) {
        say("none");
        return 1;
    }
    say("ffmpeg " + ffmpeg);
    const auto all = encodersFor(1920, 1080, 60);
    const Encoder* e = works(ffmpeg, all, 1920, 1080, 60);
    say(std::string("h264 ") + (e != nullptr ? e->name : "none"));
    return e != nullptr ? 0 : 1;
}

int filmLooksAt(const std::string& path)
{
    VideoIs is;
    std::string error;
    if (!videoIs(path, is, error))
        return wrong(error);
    say("video " + std::to_string(is.width) + " " + std::to_string(is.height) + " " + number(is.fps) + " " + number(is.seconds) + (is.sound ? " sound" : " silent"));
    return 0;
}

} // namespace pf::stage
