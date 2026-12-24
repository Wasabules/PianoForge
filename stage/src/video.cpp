// SPDX-License-Identifier: AGPL-3.0-or-later

#include "video.hpp"

#include "child.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <locale>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace pf::stage {

namespace {

/// A ratio as ffprobe writes it: 30000/1001, or 16:9.
double ratio(const std::string& s)
{
    double a = 0.0, b = 1.0;
    char between = 0;
    std::istringstream in(s);
    in.imbue(std::locale::classic());
    in >> a;
    if (in >> between >> b && b > 0.0)
        return a / b;
    return in.eof() || between == 0 ? a : 0.0;
}

std::string number(double v)
{
    std::ostringstream out;
    out.imbue(std::locale::classic()); // (a comma would be another word to FFmpeg)
    out.precision(6);
    out << std::fixed << v;
    return out.str();
}

} // namespace

bool videoIs(const std::string& path, VideoIs& out, std::string& error)
{
    out = {};
    const std::string probe = programCalled("ffprobe");
    if (probe.empty()) {
        error = "FFmpeg is not installed on this computer";
        return false;
    }
    Child asked;
    if (!asked.start({ probe, "-v", "error", PF_ONLY_THIS_FILE, "-show_entries",
                       "format=duration:stream=codec_type,width,height,avg_frame_rate,sample_aspect_ratio,color_space:stream_side_data=rotation:stream_disposition=attached_pic",
                       "-of", "default=noprint_wrappers=0:nokey=0", "file:" + path }, Child::Pipe::fromIt)) {
        error = "FFmpeg does not start";
        return false;
    }
    std::string text(1 << 16, '\0');
    text.resize(asked.read(text.data(), text.size()));
    const int ended = asked.finish();
    // Sections between [STREAM] and [/STREAM], of `key=value` lines. The first stream of pictures that is no cover of an album.
    struct Stream { bool pictures = false, sound = false, cover = false; double width = 0, height = 0, fps = 0, shape = 1, turned = 0; std::string matrix; } one;
    bool found = false;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const auto is = line.find('=');
        const std::string key = line.substr(0, is), value = is == std::string::npos ? std::string {} : line.substr(is + 1);
        if (line == "[STREAM]")
            one = {};
        else if (key == "codec_type") {
            one.pictures = value == "video";
            one.sound = value == "audio";
        } else if (key == "width")
            one.width = ratio(value);
        else if (key == "height")
            one.height = ratio(value);
        else if (key == "avg_frame_rate")
            one.fps = ratio(value);
        else if (key == "sample_aspect_ratio")
            one.shape = ratio(value);
        else if (key == "rotation")
            one.turned = ratio(value);
        else if (key == "color_space")
            one.matrix = value;
        else if (key == "DISPOSITION:attached_pic")
            one.cover = value == "1";
        else if (key == "duration")
            out.seconds = std::max(0.0, ratio(value));
        else if (line == "[/STREAM]") {
            out.sound = out.sound || one.sound;
            if (one.pictures && !one.cover && !found && one.width >= 1 && one.height >= 1) {
                found = true;
                double wide = one.width * (one.shape > 0.05 && one.shape < 20.0 ? one.shape : 1.0), tall = one.height;
                if (std::lround(std::fabs(one.turned) / 90.0) % 2 == 1)
                    std::swap(wide, tall);
                out.width = (int) std::lround(wide);
                out.height = (int) std::lround(tall);
                out.fps = one.fps > 0.5 && one.fps < 1000.0 ? std::min(one.fps, 60.0) : 25.0;
                out.matrix = one.matrix;
            }
        }
    }
    if (!found) {
        error = ended == 0 ? "there is no video in this file" : "this file cannot be read as a video";
        return false;
    }
    return true;
}

struct Video::Impl {
    std::string path;
    int mostWide, mostTall;
    bool patient;

    VideoIs is;
    int w = 0, h = 0;
    std::size_t bytes = 0;

    struct Picture { long long n = 0; std::vector<std::uint8_t> points; };
    mutable std::mutex lock;
    std::condition_variable changed;
    std::deque<Picture> ready;           // decoded, not shown yet
    std::vector<std::vector<std::uint8_t>> spare;
    std::vector<std::uint8_t> shown;
    std::string trouble;
    bool stopping = false, ended = false, loops = false, known = false;
    double from = 0.0;                   // where this reading began, in seconds of the video as it goes on for ever
    long long last = -1;                 // the picture shown, counted from there
    std::thread reading;
    Child* child = nullptr;              // that it reads from now
    std::size_t ahead = 6;
    std::chrono::steady_clock::time_point began {}; // the last reading

    void stop()
    {
        {
            const std::lock_guard<std::mutex> held(lock);
            stopping = true;
            if (child != nullptr)
                child->kill();
        }
        changed.notify_all();
        if (reading.joinable())
            reading.join();
        stopping = ended = false;
        for (auto& p : ready)
            spare.push_back(std::move(p.points));
        ready.clear();
        last = -1;
    }

    void start(double at, bool goesRound)
    {
        stop();
        from = at;
        loops = goesRound;
        reading = std::thread([this] { read(); });
    }

    /// The reading thread: from there to the end, then from the beginning again if it loops. The next FFmpeg starts while the last
    /// pictures wait to be shown: what it takes to start is not seen.
    void read()
    {
        if (!known) { // (asked here: it takes a tenth of a second)
            VideoIs v;
            std::string error;
            const bool good = videoIs(path, v, error);
            const std::lock_guard<std::mutex> held(lock);
            known = true;
            if (!good)
                trouble = error;
            else {
                is = v;
                const double fit = std::min({ 1.0, (double) mostWide / v.width, (double) mostTall / v.height });
                w = std::max(2, (int) std::lround(v.width * fit / 2.0) * 2);
                h = std::max(2, (int) std::lround(v.height * fit / 2.0) * 2);
                bytes = (std::size_t) w * (std::size_t) h * 4;
                ahead = bytes > 12u << 20 ? 3 : 6;
            }
        }
        if (is.width == 0) {
            const std::lock_guard<std::mutex> held(lock);
            ended = true;
            changed.notify_all();
            return;
        }
        const std::string ffmpeg = programCalled("ffmpeg");
        // From the picture that is shown then: the one that began before, not the next. (Past the end, from the last ones.)
        double begin = 0.0;
        {
            const std::lock_guard<std::mutex> held(lock);
            const double at = is.seconds <= 0.05 ? from : loops ? std::fmod(from, is.seconds) : std::min(from, std::max(0.0, is.seconds - 3.0 / is.fps));
            const double picture = std::floor(at * is.fps + 1e-6) / is.fps;
            from = loops ? from - (at - picture) : picture;
            begin = picture;
        }
        long long n = 0;
        for (;;) {
            // High definition that does not say how its colours are written is BT.709, which FFmpeg does not take for granted.
            const bool unsaid = (is.matrix.empty() || is.matrix == "unknown") && is.height >= 720;
            const std::string size = std::to_string(w) + ":" + std::to_string(h);
            Child one;
            {
                const std::lock_guard<std::mutex> held(lock);
                if (stopping)
                    return;
                if (!one.start({ ffmpeg, "-v", "error", "-nostdin", PF_ONLY_THIS_FILE, "-ss", number(std::max(0.0, begin - 0.3 / is.fps)), "-i", "file:" + path, "-an", "-sn", "-dn", "-map", "0:V:0",
                                 "-vf", "fps=" + number(is.fps) + ",scale=" + size + ":flags=bicubic" + (unsaid ? ":in_color_matrix=bt709" : "") + ",setsar=1",
                                 "-pix_fmt", "bgra", "-f", "rawvideo", "pipe:1" }, Child::Pipe::fromIt)) {
                    trouble = "FFmpeg does not start";
                    ended = true;
                    changed.notify_all();
                    return;
                }
                child = &one;
            }
            long long got = 0;
            for (;; ++got, ++n) {
                std::vector<std::uint8_t> points;
                {
                    std::unique_lock<std::mutex> held(lock);
                    changed.wait(held, [this] { return stopping || ready.size() < ahead; });
                    if (stopping)
                        break;
                    if (!spare.empty()) {
                        points = std::move(spare.back());
                        spare.pop_back();
                    }
                }
                points.resize(bytes);
                if (one.read(points.data(), bytes) < bytes)
                    break;
                const std::lock_guard<std::mutex> held(lock);
                ready.push_back({ n, std::move(points) });
                changed.notify_all();
            }
            const std::lock_guard<std::mutex> held(lock);
            child = nullptr;
            if (stopping)
                return;
            if (!loops || (got == 0 && begin <= 0.0)) { // (nothing from its very beginning: it will not be better the next time)
                if (n == 0 && begin <= 0.0)
                    trouble = "no picture of this video can be read";
                ended = true;
                changed.notify_all();
                return;
            }
            begin = 0.0;
        }
    }
};

Video::Video(std::string path, int wide, int tall, bool patient) : impl(std::make_unique<Impl>())
{
    impl->path = std::move(path);
    impl->mostWide = wide;
    impl->mostTall = tall;
    impl->patient = patient;
}

Video::~Video() { impl->stop(); }

const std::uint8_t* Video::at(double seconds, bool loops)
{
    Impl& v = *impl;
    seconds = std::max(0.0, seconds);
    std::unique_lock<std::mutex> held(v.lock);
    if (!v.trouble.empty())
        return nullptr;
    const auto wanted = [&] { return (long long) std::floor((seconds - v.from) * (v.is.fps > 0.0 ? v.is.fps : 25.0) + 1e-6); };
    // Another reading: the first, one that goes back, or far ahead (where decoding up to there would take longer).
    const long long furthest = v.ready.empty() ? v.last : v.ready.back().n;
    // Live, where the music is wavers by a hair, and a moment is let go between two readings: whoever drags it along asks for many.
    const auto now = std::chrono::steady_clock::now();
    const double hair = v.patient ? 0.0 : 0.25;
    const bool elsewhere = loops != v.loops || seconds < v.from - 1e-3 - hair || (v.known && (double) wanted() < (double) v.last - hair * v.is.fps)
        || (v.known && !v.ended && wanted() > std::max(furthest, 0ll) + (long long) (3.0 * v.is.fps));
    if (!v.reading.joinable() || (elsewhere && (v.patient || now - v.began > std::chrono::milliseconds(200)))) {
        v.began = now;
        held.unlock();
        v.start(seconds, loops);
        held.lock();
    }
    if (v.patient)
        v.changed.wait(held, [&] {
            if (v.known && v.is.width > 0 && !v.ready.empty() && v.ready.back().n < wanted()) { // what is not to be shown makes room
                while (v.ready.size() > 1) {
                    v.spare.push_back(std::move(v.ready.front().points));
                    v.ready.pop_front();
                }
                v.changed.notify_all();
            }
            return v.ended || v.last >= wanted() || (v.known && !v.ready.empty() && v.ready.back().n >= wanted());
        });
    bool fresh = false;
    const long long want = wanted();
    while (v.known && !v.ready.empty() && v.ready.front().n <= want) {
        v.last = v.ready.front().n;
        v.shown.swap(v.ready.front().points);
        v.spare.push_back(std::move(v.ready.front().points));
        v.ready.pop_front();
        fresh = true;
    }
    held.unlock();
    v.changed.notify_all();
    return fresh ? v.shown.data() : nullptr;
}

int Video::width() const noexcept { return impl->w; }
int Video::height() const noexcept { return impl->h; }

std::string Video::trouble() const
{
    const std::lock_guard<std::mutex> held(impl->lock);
    return impl->trouble;
}

} // namespace pf::stage
