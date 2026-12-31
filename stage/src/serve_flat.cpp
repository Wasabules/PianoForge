// SPDX-License-Identifier: AGPL-3.0-or-later

// The "2D piano" window's pictures: the flat keyboard of the OBS plugin, live, without OBS. As serve.cpp for the 3D piano: a picture to
// each demand, on a channel of its own (StageChannel::kFlat). The music to come and where it is are read where PianoForge says
// them already, on the 3D piano's channel; the look is the stream look's, on the look's (look_channel.hpp).
#include "serve.hpp"

#include "context.hpp"
#include "feed_follower.hpp"
#include "flat.hpp"

#include <pianoforge/look_channel.hpp>
#include <pianoforge/stage_channel.hpp>
#include <pianoforge/stream_look.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

#if defined(_WIN32)
extern "C" __declspec(dllimport) unsigned __stdcall timeBeginPeriod(unsigned);
#endif

namespace pf::stage {

int serveFlat(const std::string& card)
{
#if defined(_WIN32)
    timeBeginPeriod(1);
#endif
    constexpr double kIdleSeconds = 6.0; // nobody asked, or PianoForge silent, for so long: the end
    pf::StageChannel channel, music;
    pf::LookChannel looks;
    if (!channel.open(pf::StageChannel::kFlat) || !music.open() || !looks.open(pf::LookChannel::Side::obs)) { // (its side only to read)
        std::fprintf(stderr, "no shared memory\n");
        return 1;
    }
    channel.setStatus("Starting...", 0.0f);
    std::string error;
    const auto context = Context::make(card, error);
    FlatDrawing drawing;
    const auto cannot = [&] {
        std::fprintf(stderr, "%s\n", error.c_str());
        channel.setStatus("Cannot draw: " + error, 0.0f);
        channel.stageLeaves();
        return 1;
    };
    if (context == nullptr || !drawing.start(error))
        return cannot();
    std::string name = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    name = name.substr(0, name.find("/PCIe"));
    std::fprintf(stderr, "drawing on %s\n", name.c_str());

    pfobs::KeyboardPicture picture;
    FeedFollower feed;
    pf::look::Values values;
    pfobs::KeyboardSettings look = pfobs::settingsOf(values);
    std::uint64_t lookSerial = 0, lookChanged = 0;
    std::string lookText;
    std::uint32_t scoreSerial = 0;
    std::vector<pf::StageNote> score;
    std::vector<float> heard((std::size_t) pfobs::KeyboardPicture::kLevelFrames * 2);
    std::uint64_t answered = 0, statusNs = 0;
    double interval = 1.0 / 60.0; // between demands, as they come
    float ms = 0.0f;

    using namespace std::chrono_literals;
    for (;;) {
        const std::uint64_t now = pf::feedClockNs();
        if (now - statusNs > 300'000'000ull) {
            if (!channel.wanted(kIdleSeconds) || !channel.appAlive(kIdleSeconds))
                break;
            channel.setStatus(name, ms);
            statusNs = now;
        }
        pf::StageChannel::Request request;
        pf::StageChannel::Viewer from;
        if (!channel.demand(request, from)) {
            std::this_thread::sleep_for(5ms);
            continue;
        }
        if (request.ns == answered) { // the next one is due an interval after the last
            const double due = interval - (double) (now - request.ns) * 1e-9;
            std::this_thread::sleep_for(due > 0.004 ? std::chrono::microseconds((int) ((due - 0.003) * 1e6)) : std::chrono::microseconds(500));
            continue;
        }
        const double since = answered != 0 && request.ns > answered ? (double) (request.ns - answered) * 1e-9 : interval;
        answered = request.ns;
        if (since < 0.2)
            interval += 0.1 * (std::clamp(since, 0.002, 0.05) - interval);

        if (looks.other(lookSerial, lookText, lookChanged)) {
            values = {};
            values.read(lookText);
            look = pfobs::settingsOf(values);
        }
        if (music.score(scoreSerial, score))
            picture.setScore(score);
        if (pf::StageTransport transport; music.transport(transport))
            picture.setTransport(transport);
        feed.follow(picture);

        if (!drawing.resize((int) request.width, (int) request.height, error))
            return cannot();
        const auto fitted = pfobs::fittedTo(look, drawing.width(), drawing.height());
        const int had = look.ambiance > 0 ? feed.heard(request.feedFrame, heard.data(), pfobs::KeyboardPicture::kLevelFrames) : -1;
        picture.advance(fitted, request.feedFrame, (float) since, heard.data(), had);
        drawing.draw(picture, fitted, (double) (request.ns % 3'600'000'000'000ull) * 1e-9, request.transparent != 0);
        drawing.request();
        if (std::uint8_t* pixels = channel.begin(request.width, request.height); pixels != nullptr && drawing.fetch(pixels, true))
            channel.publish(request.feedFrame);
        const float took = (float) ((double) (pf::feedClockNs() - now) * 1e-6);
        ms += (ms == 0.0f ? 1.0f : 0.05f) * (took - ms);
    }
    channel.stageLeaves();
    return 0;
}

int drawFlat(const FlatJob& job, const std::function<bool(const std::vector<std::uint8_t>&)>& put)
{
    std::string error;
    const auto context = Context::make(job.card, error);
    FlatDrawing drawing;
    if (context == nullptr || !drawing.start(error) || !drawing.resize(job.width, job.height, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    std::fprintf(stderr, "%s, %d x %d, flat\n", (const char*) glGetString(GL_RENDERER), job.width, job.height);
    pf::look::Values values;
    pf::look::applyStyle(values, job.style);
    values.read(job.look);
    const auto look = pfobs::fittedTo(pfobs::settingsOf(values), job.width, job.height);
    constexpr double kRate = 48000.0;
    pfobs::KeyboardPicture picture;
    picture.setRate(kRate);
    if (!job.played)
        picture.setScore(job.notes);
    std::vector<pf::FeedEvent> events; // the music begins a second after the feed does (frames are not counted under nothing)
    const auto frameOf = [](double song) { return (std::uint64_t) std::llround((song + 1.0) * kRate); };
    for (const pf::StageNote& n : job.notes) {
        events.push_back({ frameOf(n.start), 0x90, n.key, n.velocity });
        events.push_back({ frameOf(n.end), 0x80, n.key, 0 });
    }
    std::stable_sort(events.begin(), events.end(), [](const pf::FeedEvent& a, const pf::FeedEvent& b) { return a.frame != b.frame ? a.frame < b.frame : a.status < b.status; });
    std::vector<std::uint8_t> pixels((std::size_t) job.width * (std::size_t) job.height * 4);
    std::vector<double> whole;
    std::size_t next = 0;
    const int settled = (int) std::lround(4.0 * job.fps), frames = (int) std::lround(job.seconds * job.fps); // (four seconds before, for what is still seen of them)
    for (int i = -settled; i < frames; ++i) {
        const double song = job.from + i / job.fps;
        if (song < -1.0)
            continue;
        const auto began = std::chrono::steady_clock::now();
        const double frame = (song + 1.0) * kRate;
        const std::size_t first = next;
        while (next < events.size() && (double) events[next].frame <= frame + 0.03 * kRate) // (a feed says them a little before they are heard)
            ++next;
        picture.add(events.data() + first, (int) (next - first));
        picture.setTransport({ frame, song, 1.0, job.played || song < 0.0 ? 0u : 1u, 0 });
        picture.advance(look, frame, (float) (1.0 / job.fps), nullptr, -1);
        if (i < 0)
            continue;
        drawing.draw(picture, look, i / job.fps, job.transparent);
        drawing.request();
        if (!drawing.fetch(pixels.data(), true) || !put(pixels)) {
            std::fprintf(stderr, "The pictures could not all be written\n");
            return 1;
        }
        whole.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
    }
    std::sort(whole.begin(), whole.end());
    if (!whole.empty())
        std::fprintf(stderr, "%zu pictures; whole, with the copy back: median %.2f ms, 99 %% under %.2f ms\n", whole.size(), whole[whole.size() / 2], whole[whole.size() * 99 / 100]);
    return glGetError() == 0 ? 0 : 1;
}

} // namespace pf::stage
