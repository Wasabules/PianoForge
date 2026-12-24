// SPDX-License-Identifier: AGPL-3.0-or-later

// The "PianoForge 3D piano" source: the pictures of the stage (stage/), a program PianoForge starts beside itself when
// this source asks for them, on the graphics card of its choice (the strong one of a laptop, whichever OBS runs on),
// through a shared memory (pianoforge/stage_channel.hpp).
//
// At each of its frames OBS takes the picture it asked for at the frame before, and asks for the next one's: which
// instant of PianoForge's sound will be heard with it (the audio source's timeline). Each frame of the stream so shows
// a picture made for it: none repeated, none skipped, in step with the sound.
//
// Over a real piano ("On my own piano"): the source holds the camera that films it, draws its picture, darkened a
// little, and over it the notes and their lights alone, as if they fell on the real keys, behind the hands. Where those
// keys are is told by the four corners of the keyboard, found in the picture (piano_eye.hpp) or dragged with the mouse on
// it (OBS's Interact window). How late the camera is on the sound is measured by playing: the notes and the sound then
// wait for it.
#include "camera_work.hpp"
#include "common.hpp"
#include "overlay.hpp"

#include <pianoforge/audio_feed.hpp>
#include <pianoforge/stage_channel.hpp>

#include <obs-frontend-api.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace pfobs {

namespace {

constexpr double kFallbackLatency = 0.02;           // without an audio source: this far behind the application's newest frame
constexpr std::uint64_t kMarksStay = 5'000'000'000ull; // the marks of the corners, after the last touch
constexpr std::uint64_t kMeasure = 45'000'000'000ull;  // the camera's lateness: played for so long at most
constexpr std::uint64_t kGone = 1'000'000'000ull;   // no picture for so long: nothing is drawn

struct StageSource {
    obs_source_t* source = nullptr;
    std::mutex lock; // the settings
    std::uint32_t width = 0, height = 0; // 0: the canvas's
    bool transparent = false;
    double offsetMs = 0.0;
    // On a real piano.
    bool mine = false;
    std::string cameraId;       // the camera's uuid, as chosen
    double dim = 0.35;          // how much its picture is darkened
    pf::PianoPlacement piano;
    std::uint64_t marksUntil = 0;
    int held = -1;              // the corner the mouse holds, 4: all of them
    float heldX = 0, heldY = 0; // where the mouse was, 0 to 1
    obs_source_t* camera = nullptr; // held, and active as long as this source is
    std::uint64_t cameraTry = 0;
    double hands = 0.85;            // how much of the light the hands stop
    double room = 1.0;              // how much of the mood's air fills the picture
    enum class Wish { none, find, measure } wish = Wish::none; // asked by a button
    std::uint64_t referenceAt = 0;  // the piano without hands: taken then (0: no)
    std::string status;             // what the last button found
    // The graphics thread's own.
    pf::StageChannel channel;
    pf::AudioFeedReader feed;
    std::uint64_t serial = 0, lastTry = 0, shownNs = 0;
    gs_texture_t* texture = nullptr;
    std::uint32_t textureWidth = 0, textureHeight = 0;
    bool seeThrough = false; // the picture shown was asked for transparent
    CameraWork work;
    std::uint64_t workedAt = 0;
    // The keyboard looked for, on a thread of its own.
    struct Search {
        Grey picture;
        pf::PianoPlacement piano;
        float like = 0.0f;
        std::atomic<bool> done { false };
    };
    std::unique_ptr<Search> search;
    std::thread searcher;
    bool searching = false;
    // The camera's lateness being measured.
    bool measuring = false;
    std::uint64_t measureFrom = 0, eventsRead = 0, lastNs = 0;
    LagMeter meter;
    Grey last, latest;
};

std::uint64_t lastAsk = 0; // among all these sources (the graphics thread): one asks at each frame, the others show the same

/// The camera, held for the caller to release; nullptr when there is none.
obs_source_t* cameraOf(StageSource* s)
{
    const std::lock_guard<std::mutex> guard(s->lock);
    return s->mine && s->camera != nullptr ? obs_source_get_ref(s->camera) : nullptr;
}

void sizeOf(StageSource* s, std::uint32_t& w, std::uint32_t& h)
{
    if (obs_source_t* camera = cameraOf(s)) { // the camera's own size: the corners are places on its picture
        w = obs_source_get_width(camera);
        h = obs_source_get_height(camera);
        obs_source_release(camera);
        if (w >= 64 && h >= 64)
            return;
    }
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        w = s->width;
        h = s->height;
    }
    obs_video_info video {};
    if (w == 0 || h == 0) {
        const bool there = obs_get_video_info(&video);
        w = there ? video.base_width : 1920;
        h = there ? video.base_height : 1080;
    }
}

/// The feed's frame heard at an OBS instant: the audio source's timeline, else the application's clock less a little.
bool heardAt(StageSource* s, std::uint64_t obsNs, double& frame)
{
    pf::AudioFeedReader::Format format;
    if (!s->feed.isOpen() || !s->feed.format(format) || format.sampleRate == 0)
        return false;
    const double rate = format.sampleRate;
    Timeline t;
    if (latestTimeline(t) && t.session == format.session) {
        frame = t.feedFrame + ((double) obsNs - (double) t.obsNs) * 1e-9 * t.feedRate;
        return true;
    }
    std::uint64_t frames = 0, ns = 0;
    if (!s->feed.clock(frames, ns))
        return false;
    const double ahead = ((double) obsNs - (double) os_gettime_ns()) * 1e-9;
    frame = (double) frames + (((double) pf::feedClockNs() - (double) ns) * 1e-9 + ahead - kFallbackLatency) * rate;
    return true;
}

/// The camera chosen, found (it may be loaded after this source) and made active with it; let go when another is chosen
/// or when it is removed from OBS.
void followCamera(StageSource* s, std::uint64_t now)
{
    std::string wanted;
    obs_source_t* have;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        wanted = s->mine ? s->cameraId : std::string {};
        have = s->camera;
    }
    if (have != nullptr && (obs_source_removed(have) || wanted != obs_source_get_uuid(have))) {
        {
            const std::lock_guard<std::mutex> guard(s->lock);
            s->camera = nullptr;
        }
        obs_source_remove_active_child(s->source, have);
        obs_source_release(have);
        have = nullptr;
        s->cameraTry = 0;
    }
    if (have != nullptr || wanted.empty() || now - s->cameraTry < kGone)
        return;
    s->cameraTry = now;
    obs_source_t* found = obs_get_source_by_uuid(wanted.c_str());
    if (found == nullptr)
        return;
    if (found == s->source || obs_source_removed(found) || !obs_source_add_active_child(s->source, found)) {
        obs_source_release(found);
        return;
    }
    const std::lock_guard<std::mutex> guard(s->lock);
    s->camera = found;
}

void tick(void* data, float)
{
    auto* s = static_cast<StageSource*>(data);
    const std::uint64_t now = os_gettime_ns();
    followCamera(s, now);
    if ((!s->channel.isOpen() || !s->feed.isOpen()) && now - s->lastTry > kGone) {
        s->lastTry = now;
        s->channel.open();
        s->feed.open();
    }
    if (!s->channel.isOpen() || !obs_source_showing(s->source))
        return;

    pf::StageChannel::Picture picture;
    bool transparent;
    double offset;
    pf::StageChannel::Request ask;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        transparent = s->transparent || s->mine;
        ask.placed = s->mine ? 1 : 0;
        ask.piano = s->piano;
        ask.room = (float) s->room;
        offset = s->offsetMs * 1e-3;
    }
    if (s->channel.newest(s->serial, picture)) {
        obs_enter_graphics();
        if (s->texture == nullptr || s->textureWidth != picture.width || s->textureHeight != picture.height) {
            gs_texture_destroy(s->texture);
            s->texture = gs_texture_create(picture.width, picture.height, GS_BGRA, 1, nullptr, GS_DYNAMIC);
            s->textureWidth = picture.width;
            s->textureHeight = picture.height;
        }
        if (s->texture != nullptr)
            gs_texture_set_image(s->texture, picture.pixels, picture.width * 4, false);
        obs_leave_graphics();
        s->shownNs = now;
        s->seeThrough = transparent;
    }

    const std::uint64_t interval = obs_get_frame_interval_ns();
    if (now - lastAsk < interval / 2)
        return;
    lastAsk = now;
    std::uint32_t w = 0, h = 0;
    sizeOf(s, w, h);
    const double fit = std::min(1.0, std::sqrt((double) pf::StageChannel::kMaxPixels / std::max(1.0, (double) w * h))); // (a canvas in 4K: drawn smaller)
    ask.width = (std::uint32_t) ((double) w * fit);
    ask.height = (std::uint32_t) ((double) h * fit);
    ask.transparent = transparent ? 1 : 0;
    pf::AudioFeedReader::Format format;
    if (heardAt(s, obs_get_video_frame_time() + interval, ask.feedFrame) && s->feed.format(format))
        ask.feedFrame -= offset * format.sampleRate;
    s->channel.ask(pf::StageChannel::obs, ask);
}

/// What a button found, said under the buttons.
void say(StageSource* s, const std::string& what)
{
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        s->status = what;
    }
    obs_source_update_properties(s->source);
}

std::string filled(const char* key, int number)
{
    std::string t = text(key);
    if (const auto at = t.find("{n}"); at != std::string::npos)
        t.replace(at, 3, std::to_string(number));
    return t;
}

void keepCorners(StageSource* s, const pf::PianoPlacement& piano);

/// The two things the camera's pictures are read back for: the keyboard looked for, and the camera's lateness.
void study(StageSource* s, std::uint64_t shown)
{
    StageSource::Wish wish;
    pf::PianoPlacement piano;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        wish = s->wish;
        s->wish = StageSource::Wish::none;
        piano = s->piano;
    }
    if (wish == StageSource::Wish::find && s->search == nullptr)
        s->searching = true;
    if (wish == StageSource::Wish::measure) {
        s->measuring = s->feed.isOpen();
        s->measureFrom = shown;
        s->eventsRead = s->feed.eventsWritten();
        s->meter.reset();
        s->last = {};
        if (!s->measuring)
            say(s, text("Stage.Mine.Measure.NoSound"));
    }

    std::uint64_t ns = 0;
    if ((s->searching || s->measuring) && s->work.grey(s->latest, ns)) {
        if (s->searching) {
            s->searching = false;
            s->search = std::make_unique<StageSource::Search>();
            s->search->picture = s->latest;
            s->search->piano = piano;
            s->searcher = std::thread([one = s->search.get()] {
                one->like = findPiano(one->picture, (int) one->piano.firstKey, (int) one->piano.lastKey, one->piano);
                one->done.store(true, std::memory_order_release);
            });
        }
        if (s->measuring) {
            const auto motion = motionByKey(s->last, s->latest, piano);
            // (A camera slower than OBS gives the same picture twice: nothing to learn from the second. The same for longer
            // than any camera takes: nothing moved.)
            if (s->last.width != s->latest.width)
                std::swap(s->last, s->latest);
            else if (*std::max_element(motion.begin(), motion.end()) > 1e-6f || ns - s->lastNs > 45'000'000ull) {
                s->lastNs = ns;
                s->meter.picture(((double) ns - (double) s->measureFrom) * 1e-9, motion);
                std::swap(s->last, s->latest);
            }
        }
    }
    if (s->searching || s->measuring)
        s->work.askGrey(shown);

    if (s->search != nullptr && s->search->done.load(std::memory_order_acquire)) {
        s->searcher.join();
        const float like = s->search->like;
        if (like >= kFound) {
            keepCorners(s, s->search->piano);
            say(s, filled("Stage.Mine.Find.Found", (int) std::lround(100.0f * like)));
        } else
            say(s, text("Stage.Mine.Find.None"));
        s->search.reset();
    }

    if (!s->measuring)
        return;
    pf::FeedEvent events[256];
    double heard = 0.0;
    pf::AudioFeedReader::Format format;
    if (heardAt(s, shown, heard) && s->feed.format(format)) {
        const std::uint64_t written = s->feed.eventsWritten();
        while (s->eventsRead < written) {
            const int n = s->feed.readEvents(s->eventsRead, events, (int) std::min<std::uint64_t>(256, written - s->eventsRead));
            if (n <= 0) {
                s->eventsRead = written;
                break;
            }
            for (int i = 0; i < n; ++i)
                if ((events[i].status & 0xf0) == 0x90 && events[i].data2 > 0)
                    s->meter.note(((double) shown - (double) s->measureFrom) * 1e-9 + ((double) events[i].frame - heard) / format.sampleRate, events[i].data1);
            s->eventsRead += (std::uint64_t) n;
        }
    }
    const std::uint64_t since = shown - s->measureFrom;
    double late = 0.0, clear = 0.0;
    const bool enough = s->meter.notes() >= 2 * LagMeter::kNotes && since > kMeasure / 4;
    if (!enough && since < kMeasure)
        return;
    const bool answered = s->meter.answer(late, clear);
    if (since < kMeasure && (!answered || clear < 3.0)) // not sure yet: a little longer
        return;
    s->measuring = false;
    if (!answered || clear < 3.0) {
        say(s, text(answered ? "Stage.Mine.Measure.Unclear" : "Stage.Mine.Measure.Few"));
        return;
    }
    // The lights wait for the camera, and so does PianoForge's sound.
    const int ms = std::clamp((int) std::lround(late * 1e3), 0, 800);
    obs_data_t* settings = obs_source_get_settings(s->source);
    obs_data_set_double(settings, "offset_ms", ms);
    obs_data_release(settings);
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        s->offsetMs = ms;
    }
    std::int64_t offset = (std::int64_t) ms * 1'000'000;
    obs_enum_sources(
        [](void* ns_, obs_source_t* source) {
            const char* id = obs_source_get_unversioned_id(source);
            if (id != nullptr && std::string(id) == "pianoforge_audio")
                obs_source_set_sync_offset(source, *static_cast<std::int64_t*>(ns_));
            return true;
        },
        &offset);
    say(s, filled("Stage.Mine.Measure.Done", ms));
}

/// A line from a place of the picture to another (0 to 1), as thick as asked, in the solid effect's pass.
void line(std::array<float, 2> a, std::array<float, 2> b, float thick, float w, float h)
{
    const float ax = a[0] * w, ay = a[1] * h, dx = b[0] * w - ax, dy = b[1] * h - ay, l = std::max(0.001f, std::hypot(dx, dy));
    const float nx = -dy / l * thick * 0.5f, ny = dx / l * thick * 0.5f;
    gs_render_start(true);
    gs_vertex2f(ax + nx, ay + ny);
    gs_vertex2f(ax - nx, ay - ny);
    gs_vertex2f(ax + dx + nx, ay + dy + ny);
    gs_vertex2f(ax + dx - nx, ay + dy - ny);
    gs_render_stop(GS_TRISTRIP);
}

/// While the corners are placed: the keyboard as they make it, its keys drawn where they should be seen, and the corners.
void drawMarks(const pf::PianoPlacement& piano, int held, float w, float h)
{
    gs_effect_t* solid = obs_get_base_effect(OBS_EFFECT_SOLID);
    gs_eparam_t* colour = gs_effect_get_param_by_name(solid, "color");
    std::array<double, 9> map {};
    const bool whole = pf::placementMap(piano, map);
    const float thin = std::max(1.0f, w / 1400.0f);
    const auto corner = [&](int i) { return std::array<float, 2> { piano.corners[(std::size_t) (i * 2)], piano.corners[(std::size_t) (i * 2 + 1)] }; };
    vec4 c;
    if (whole)
        vec4_set(&c, 0.10f, 0.85f, 1.0f, 0.75f);
    else
        vec4_set(&c, 1.0f, 0.15f, 0.10f, 0.9f); // (these corners make no keyboard)
    gs_effect_set_vec4(colour, &c);
    while (gs_effect_loop(solid, "Solid")) {
        for (int i = 0; i < 4; ++i)
            line(corner(i), corner((i + 1) & 3), 2.0f * thin, w, h);
        if (whole) {
            const KeyView view = viewOf((int) std::lround(piano.firstKey), (int) std::lround(piano.lastKey));
            for (int k = 1; k < (int) std::lround(view.count); ++k) {
                const double at = k / (double) view.count;
                line(pf::placed(map, at, 0.0), pf::placed(map, at, 1.0), thin * 0.7f, w, h);
            }
            for (int key = kFirstKey; key <= kLastKey; ++key) {
                const KeyShape shape = keyShape(key, 1.0f, view);
                if (!isBlack(key) || shape.x < 0.0f || shape.x + shape.width > 1.0f)
                    continue;
                constexpr double deep = 4.04 / 6.38; // a black key's length, of a white one's
                const auto a = pf::placed(map, shape.x, 0.0), b = pf::placed(map, shape.x, deep), d = pf::placed(map, shape.x + shape.width, deep), e = pf::placed(map, shape.x + shape.width, 0.0);
                line(a, b, thin, w, h);
                line(b, d, thin, w, h);
                line(d, e, thin, w, h);
            }
        }
    }
    vec4_set(&c, 1.0f, 0.75f, 0.05f, 1.0f);
    gs_effect_set_vec4(colour, &c);
    while (gs_effect_loop(solid, "Solid"))
        for (int i = 0; i < 4; ++i) {
            const auto p = corner(i);
            const float size = w * (held == i || held == 4 ? 0.011f : 0.008f); // a cross in a square
            const float dx = size / w, dy = size / h;
            line({ p[0] - dx, p[1] }, { p[0] + dx, p[1] }, thin, w, h);
            line({ p[0], p[1] - dy }, { p[0], p[1] + dy }, thin, w, h);
            for (int side = 0; side < 4; ++side) {
                const float sx[5] = { -1, 1, 1, -1, -1 }, sy[5] = { -1, -1, 1, 1, -1 };
                line({ p[0] + sx[side] * dx, p[1] + sy[side] * dy }, { p[0] + sx[side + 1] * dx, p[1] + sy[side + 1] * dy }, 2.0f * thin, w, h);
            }
        }
}

void drawPicture(StageSource* s, std::uint32_t w, std::uint32_t h, bool overCamera);

void render(void* data, gs_effect_t*)
{
    auto* s = static_cast<StageSource*>(data);
    std::uint32_t w = 0, h = 0;
    sizeOf(s, w, h);
    obs_source_t* camera = cameraOf(s);
    const std::uint64_t now = os_gettime_ns();
    if (camera != nullptr) {
        const std::uint64_t shown = obs_get_video_frame_time();
        if (shown != s->workedAt) { // once a frame, however many show this source
            s->workedAt = shown;
            bool hands;
            {
                const std::lock_guard<std::mutex> guard(s->lock);
                hands = s->hands > 0.0;
                if (s->referenceAt != 0 && now >= s->referenceAt) {
                    s->referenceAt = 0;
                    s->work.takeReference();
                }
            }
            s->work.look(camera, w, h, hands);
            study(s, shown);
        }
        obs_source_video_render(camera);
        obs_source_release(camera);
    }
    bool mine, marks;
    double dim;
    pf::PianoPlacement piano;
    int held;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        mine = s->mine;
        dim = s->dim;
        piano = s->piano;
        held = s->held;
        marks = mine && now < s->marksUntil;
    }
    const bool linear = gs_framebuffer_srgb_enabled();
    if (camera != nullptr && dim > 0.0) {
        gs_enable_framebuffer_srgb(false);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);
        gs_effect_t* solid = obs_get_base_effect(OBS_EFFECT_SOLID);
        vec4 black;
        vec4_set(&black, 0.0f, 0.0f, 0.0f, (float) dim);
        gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &black);
        while (gs_effect_loop(solid, "Solid"))
            gs_draw_sprite(nullptr, 0, w, h);
        gs_blend_state_pop();
        gs_enable_framebuffer_srgb(linear);
    }
    if (s->texture != nullptr && now - s->shownNs <= kGone)
        drawPicture(s, w, h, camera != nullptr);
    if (marks) {
        gs_enable_framebuffer_srgb(false);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);
        drawMarks(piano, held, (float) w, (float) h);
        gs_blend_state_pop();
        gs_enable_framebuffer_srgb(linear);
    }
}

void drawPicture(StageSource* s, std::uint32_t w, std::uint32_t h, bool overCamera)
{
    // An opaque picture goes through linear light as OBS's own sources do. One with holes was composed as the eye sees
    // it (its lights fade out in its own tones): it is laid over what is there in those tones.
    const bool linear = gs_get_linear_srgb() && !s->seeThrough, previous = gs_framebuffer_srgb_enabled();
    gs_enable_framebuffer_srgb(linear);
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA); // premultiplied
    double hands;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        hands = s->hands;
    }
    if (overCamera && s->seeThrough && s->work.drawBehindHands(s->texture, w, h, (float) hands)) {
        gs_blend_state_pop();
        gs_enable_framebuffer_srgb(previous);
        return;
    }
    gs_effect_t* effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
    gs_eparam_t* image = gs_effect_get_param_by_name(effect, "image");
    if (linear)
        gs_effect_set_texture_srgb(image, s->texture);
    else
        gs_effect_set_texture(image, s->texture);
    while (gs_effect_loop(effect, "Draw"))
        gs_draw_sprite(s->texture, 0, w, h);
    gs_blend_state_pop();
    gs_enable_framebuffer_srgb(previous);
}

uint32_t width(void* data)
{
    std::uint32_t w = 0, h = 0;
    sizeOf(static_cast<StageSource*>(data), w, h);
    return w;
}

uint32_t height(void* data)
{
    std::uint32_t w = 0, h = 0;
    sizeOf(static_cast<StageSource*>(data), w, h);
    return h;
}

const char* name(void*) { return text("Stage.Name"); }

constexpr const char* kCorners[8] = { "back_left_x", "back_left_y", "back_right_x", "back_right_y", "front_right_x", "front_right_y", "front_left_x", "front_left_y" };

void writeCorners(StageSource* s, const pf::PianoPlacement& piano)
{
    obs_data_t* settings = obs_source_get_settings(s->source);
    for (std::size_t i = 0; i < 8; ++i)
        obs_data_set_double(settings, kCorners[i], 100.0 * (double) piano.corners[i]);
    obs_data_release(settings);
    obs_source_update_properties(s->source); // the sliders, if they are open
}

/// The corners found in the picture: used, shown, and kept in the settings.
void keepCorners(StageSource* s, const pf::PianoPlacement& piano)
{
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        s->piano.corners = piano.corners;
        s->marksUntil = os_gettime_ns() + kMarksStay;
    }
    writeCorners(s, piano);
}

void enumActive(void* data, obs_source_enum_proc_t each, void* param)
{
    auto* s = static_cast<StageSource*>(data);
    if (obs_source_t* camera = cameraOf(s)) {
        each(s->source, camera, param);
        obs_source_release(camera);
    }
}

/// The mouse in OBS's Interact window: a corner taken and dragged, or the whole keyboard by its middle.
void mouseMove(void* data, const obs_mouse_event* event, bool)
{
    auto* s = static_cast<StageSource*>(data);
    std::uint32_t w = 0, h = 0;
    sizeOf(s, w, h);
    const float x = (float) event->x / (float) std::max(1u, w), y = (float) event->y / (float) std::max(1u, h);
    const std::lock_guard<std::mutex> guard(s->lock);
    s->marksUntil = os_gettime_ns() + kMarksStay;
    if (s->held < 0)
        return;
    auto& c = s->piano.corners;
    for (int i = 0; i < 4; ++i)
        if (s->held == i || s->held == 4) {
            c[(std::size_t) (2 * i)] = std::clamp(c[(std::size_t) (2 * i)] + x - s->heldX, -1.0f, 2.0f);
            c[(std::size_t) (2 * i + 1)] = std::clamp(c[(std::size_t) (2 * i + 1)] + y - s->heldY, -1.0f, 2.0f);
        }
    s->heldX = x;
    s->heldY = y;
}

void mouseClick(void* data, const obs_mouse_event* event, int32_t button, bool up, uint32_t)
{
    auto* s = static_cast<StageSource*>(data);
    if (button != MOUSE_LEFT)
        return;
    if (!up) {
        std::uint32_t w = 0, h = 0;
        sizeOf(s, w, h);
        const std::lock_guard<std::mutex> guard(s->lock);
        s->marksUntil = os_gettime_ns() + kMarksStay;
        s->heldX = (float) event->x / (float) std::max(1u, w);
        s->heldY = (float) event->y / (float) std::max(1u, h);
        s->held = -1;
        const auto& c = s->piano.corners;
        float nearest = 0.045f, midX = 0.0f, midY = 0.0f; // of the width
        const float shape = (float) h / (float) std::max(1u, w);
        for (int i = 0; i < 4; ++i) {
            const float dx = c[(std::size_t) (2 * i)] - s->heldX, dy = (c[(std::size_t) (2 * i + 1)] - s->heldY) * shape, d = std::hypot(dx, dy);
            midX += 0.25f * c[(std::size_t) (2 * i)];
            midY += 0.25f * c[(std::size_t) (2 * i + 1)];
            if (d < nearest) {
                nearest = d;
                s->held = i;
            }
        }
        if (s->held < 0 && std::hypot(midX - s->heldX, (midY - s->heldY) * shape) < 0.08f)
            s->held = 4;
        return;
    }
    pf::PianoPlacement piano;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        if (s->held < 0)
            return;
        s->held = -1;
        piano = s->piano;
    }
    writeCorners(s, piano);
}

void update(void* data, obs_data_t* settings)
{
    auto* s = static_cast<StageSource*>(data);
    unsigned w = 0, h = 0;
    const char* size = obs_data_get_string(settings, "size");
    if (size == nullptr || std::sscanf(size, "%ux%u", &w, &h) != 2 || !pf::StageChannel::allowed(w, h))
        w = h = 0;
    const std::lock_guard<std::mutex> guard(s->lock);
    s->width = w;
    s->height = h;
    s->transparent = obs_data_get_bool(settings, "transparent");
    s->mine = obs_data_get_bool(settings, "mine");
    s->cameraId = obs_data_get_string(settings, "camera");
    s->dim = std::clamp(obs_data_get_double(settings, "dim"), 0.0, 95.0) / 100.0;
    s->hands = std::clamp(obs_data_get_double(settings, "hands"), 0.0, 100.0) / 100.0;
    s->room = std::clamp(obs_data_get_double(settings, "room"), 0.0, 200.0) / 100.0;
    pf::PianoPlacement piano = s->piano;
    if (s->held < 0) // (not while the mouse holds one)
        for (std::size_t i = 0; i < 8; ++i)
            piano.corners[i] = (float) (std::clamp(obs_data_get_double(settings, kCorners[i]), -100.0, 200.0) / 100.0);
    int first = 21, last = 108;
    const char* keys = obs_data_get_string(settings, "real_keys");
    if (keys == nullptr || std::sscanf(keys, "%d-%d", &first, &last) != 2 || first < 21 || last > 108 || last - first < 12) {
        first = 21;
        last = 108;
    }
    piano.firstKey = (float) first;
    piano.lastKey = (float) last;
    piano.tilt = (float) std::clamp(obs_data_get_double(settings, "tilt"), -30.0, 90.0);
    piano.height = (float) std::clamp(obs_data_get_double(settings, "fall_height"), 0.0, 60.0);
    if (s->mine && !(piano == s->piano)) // what is changed is shown, a moment
        s->marksUntil = os_gettime_ns() + kMarksStay;
    s->piano = piano;
    s->offsetMs = std::clamp(obs_data_get_double(settings, "offset_ms"), -1000.0, 1000.0);
}

void* create(obs_data_t* settings, obs_source_t* source)
{
    auto* s = new StageSource;
    s->source = source;
    update(s, settings);
    s->marksUntil = 0; // (loaded, nothing changed)
    return s;
}

void destroy(void* data)
{
    auto* s = static_cast<StageSource*>(data);
    if (s->camera != nullptr) {
        obs_source_remove_active_child(s->source, s->camera);
        obs_source_release(s->camera);
    }
    if (s->searcher.joinable())
        s->searcher.join();
    obs_enter_graphics();
    s->work.destroy();
    gs_texture_destroy(s->texture);
    obs_leave_graphics();
    delete s;
}

void defaults(obs_data_t* settings)
{
    obs_data_set_default_string(settings, "size", "canvas");
    obs_data_set_default_double(settings, "offset_ms", 0.0);
    obs_data_set_default_double(settings, "dim", 35.0);
    obs_data_set_default_double(settings, "hands", 85.0);
    obs_data_set_default_double(settings, "room", 100.0);
    obs_data_set_default_string(settings, "real_keys", "21-108");
    const pf::PianoPlacement piano;
    for (std::size_t i = 0; i < 8; ++i)
        obs_data_set_default_double(settings, kCorners[i], 100.0 * (double) piano.corners[i]);
}

bool place(obs_properties_t*, obs_property_t*, void* data)
{
    auto* s = static_cast<StageSource*>(data);
    if (s == nullptr)
        return false;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        s->marksUntil = os_gettime_ns() + 6 * kMarksStay;
    }
    obs_frontend_open_source_interaction(s->source);
    return false;
}

/// The buttons that need the camera: what they do begins at the source's next frame.
bool wish(void* data, StageSource::Wish what, const char* meanwhile)
{
    auto* s = static_cast<StageSource*>(data);
    if (s == nullptr)
        return false;
    obs_source_t* camera = cameraOf(s);
    const bool can = camera != nullptr && obs_source_showing(s->source);
    obs_source_release(camera);
    const std::lock_guard<std::mutex> guard(s->lock);
    s->status = text(can ? meanwhile : "Stage.Mine.NoCamera");
    if (can)
        s->wish = what;
    return true;
}

/// The text under the buttons, changed in place (the window may be made again by what a button finds).
void showStatus(obs_properties_t* props, StageSource* s)
{
    if (obs_property_t* p = obs_properties_get(props, "mine_status"); p != nullptr && s != nullptr) {
        const std::lock_guard<std::mutex> guard(s->lock);
        obs_property_set_description(p, s->status.empty() ? " " : s->status.c_str());
    }
}

bool find(obs_properties_t* props, obs_property_t*, void* data)
{
    const bool changed = wish(data, StageSource::Wish::find, "Stage.Mine.Find.Now");
    showStatus(props, static_cast<StageSource*>(data));
    return changed;
}

bool measure(obs_properties_t* props, obs_property_t*, void* data)
{
    const bool changed = wish(data, StageSource::Wish::measure, "Stage.Mine.Measure.Now");
    showStatus(props, static_cast<StageSource*>(data));
    return changed;
}

bool reference(obs_properties_t* props, obs_property_t*, void* data)
{
    auto* s = static_cast<StageSource*>(data);
    if (s == nullptr)
        return false;
    {
        const std::lock_guard<std::mutex> guard(s->lock);
        s->referenceAt = os_gettime_ns() + 3 * kGone;
        s->status = text("Stage.Mine.Reference.Now");
    }
    showStatus(props, s);
    return true;
}

bool listCamera(void* param, obs_source_t* source)
{
    auto* list = static_cast<obs_property_t*>(param);
    const char* id = obs_source_get_unversioned_id(source);
    if ((obs_source_get_output_flags(source) & OBS_SOURCE_VIDEO) != 0 && (id == nullptr || std::string(id).rfind("pianoforge", 0) != 0))
        obs_property_list_add_string(list, obs_source_get_name(source), obs_source_get_uuid(source));
    return true;
}

obs_properties_t* properties(void* data)
{
    obs_properties_t* props = obs_properties_create();
    obs_properties_add_text(props, "about", text("Stage.About"), OBS_TEXT_INFO);
    obs_property_t* size = obs_properties_add_list(props, "size", text("Stage.Size"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(size, text("Stage.Size.Canvas"), "canvas");
    for (const char* one : { "1920x1080", "1080x1920", "2560x1440", "1440x2560", "1280x720", "720x1280" })
        obs_property_list_add_string(size, one, one);
    obs_property_t* transparent = obs_properties_add_bool(props, "transparent", text("Stage.Transparent"));
    obs_property_set_long_description(transparent, text("Stage.Transparent.Description"));
    obs_property_t* offset = obs_properties_add_float_slider(props, "offset_ms", text("Keyboard.Offset"), -1000.0, 1000.0, 1.0);
    obs_property_float_set_suffix(offset, " ms");
    obs_property_set_long_description(offset, text("Keyboard.Offset.Description"));

    obs_properties_t* mine = obs_properties_create();
    obs_properties_add_text(mine, "mine_about", text("Stage.Mine.About"), OBS_TEXT_INFO);
    obs_property_t* camera = obs_properties_add_list(mine, "camera", text("Stage.Mine.Camera"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(camera, text("Stage.Mine.Camera.None"), "");
    obs_enum_sources(listCamera, camera);
    obs_property_set_long_description(camera, text("Stage.Mine.Camera.Description"));
    const auto button = [&](const char* key, const char* label, const char* help, obs_property_clicked_t clicked) {
        obs_property_set_long_description(obs_properties_add_button2(mine, key, text(label), clicked, data), text(help));
    };
    button("find", "Stage.Mine.Find", "Stage.Mine.Find.Description", find);
    button("place", "Stage.Mine.Place", "Stage.Mine.Place.Description", place);
    button("measure", "Stage.Mine.Measure", "Stage.Mine.Measure.Description", measure);
    button("reference", "Stage.Mine.Reference", "Stage.Mine.Reference.Description", reference);
    obs_properties_add_text(mine, "mine_status", " ", OBS_TEXT_INFO);
    showStatus(mine, static_cast<StageSource*>(data));
    obs_property_t* keys = obs_properties_add_list(mine, "real_keys", text("Stage.Mine.Keys"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    for (const auto& [label, range] : { std::pair { "88 (A0 - C8)", "21-108" }, std::pair { "76 (E1 - G7)", "28-103" }, std::pair { "73 (E1 - E7)", "28-100" },
                                        std::pair { "61 (C2 - C7)", "36-96" }, std::pair { "49 (C2 - C6)", "36-84" }, std::pair { "37 (C3 - C6)", "48-84" } })
        obs_property_list_add_string(keys, label, range);
    const auto slider = [&](const char* key, const char* label, const char* help, double low, double high, double step, const char* suffix) {
        obs_property_t* p = obs_properties_add_float_slider(mine, key, text(label), low, high, step);
        obs_property_float_set_suffix(p, suffix);
        if (help != nullptr)
            obs_property_set_long_description(p, text(help));
    };
    slider("dim", "Stage.Mine.Dim", "Stage.Mine.Dim.Description", 0.0, 95.0, 1.0, " %");
    slider("hands", "Stage.Mine.Hands", "Stage.Mine.Hands.Description", 0.0, 100.0, 1.0, " %");
    slider("room", "Stage.Mine.Room", "Stage.Mine.Room.Description", 0.0, 200.0, 5.0, " %");
    slider("tilt", "Stage.Mine.Tilt", "Stage.Mine.Tilt.Description", -30.0, 90.0, 1.0, "\xC2\xB0");
    slider("fall_height", "Stage.Mine.Height", "Stage.Mine.Height.Description", 0.0, 60.0, 1.0, "");
    static constexpr const char* kLabels[8] = { "Stage.Mine.BackLeftX", "Stage.Mine.BackLeftY", "Stage.Mine.BackRightX", "Stage.Mine.BackRightY",
                                                "Stage.Mine.FrontRightX", "Stage.Mine.FrontRightY", "Stage.Mine.FrontLeftX", "Stage.Mine.FrontLeftY" };
    for (std::size_t i = 0; i < 8; ++i)
        slider(kCorners[i], kLabels[i], nullptr, -50.0, 150.0, 0.05, " %");
    obs_properties_add_group(props, "mine", text("Stage.Mine"), OBS_GROUP_CHECKABLE, mine);
    return props;
}

} // namespace

void registerStageSource()
{
    obs_source_info info = {};
    info.id = "pianoforge_stage";
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB | OBS_SOURCE_INTERACTION;
    info.get_name = name;
    info.create = create;
    info.destroy = destroy;
    info.get_defaults = defaults;
    info.get_properties = properties;
    info.update = update;
    info.video_tick = tick;
    info.video_render = render;
    info.get_width = width;
    info.get_height = height;
    info.enum_active_sources = enumActive;
    info.mouse_click = mouseClick;
    info.mouse_move = mouseMove;
    info.icon_type = OBS_ICON_TYPE_GAME_CAPTURE;
    obs_register_source(&info);
}

} // namespace pfobs
