// SPDX-License-Identifier: AGPL-3.0-or-later

// The "PianoForge keyboard" video source: the 88 keys as played in PianoForge, the pedals, and the notes rising from
// the keys as they sound, or coming down to them when the music is known. The events come from the feed with their
// frames; the source shows the frame the PianoForge audio source stamps at that instant (the image meets the sound),
// or, without one, the application's newest frame less 20 ms.
//
// What is drawn is said in keyboard_picture.cpp, which PianoForge's own "2D piano" window shares; here is how OBS draws it:
// a shader of the plugin's own (data/pianoforge-keyboard.effect), and the whole can glow (a bloom: the keyboard drawn into
// an image, its bright coloured parts blurred and added over it). Styles set the whole look at once. The look is shared with
// PianoForge's "Stream look" window (look_sync.cpp).
#include "common.hpp"
#include "keyboard_picture.hpp"

#include <graphics/graphics.h>
#include <graphics/matrix4.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>

namespace pfobs {

namespace {

constexpr double kBeatSeconds = 0.25;
constexpr double kFallbackLatency = 0.02; // without an audio source: this far behind the application's newest frame

using Settings = KeyboardSettings;

/// The shader and its parameters, the unit square every shape is drawn on and the sparkles' vertices, made once on
/// the graphics thread.
struct Drawing {
    gs_effect_t* effect = nullptr;
    gs_vertbuffer_t *quad = nullptr, *sparks = nullptr;
    // The melody's points, kLinePoints x 1 (the shader's line_points), in turns: OpenGL waits for the GPU to be done
    // with a texture before writing it again (OBS maps its buffer as it is), and a frame's line is drawn while the last
    // one's may still be on the GPU.
    std::array<gs_texture_t*, 3> lineTextures {};
    std::size_t nextLineTexture = 0;
    std::array<gs_technique_t*, (std::size_t) Shape::count> shapes {};
    std::array<gs_eparam_t*, (std::size_t) Param::count> params {};
    gs_technique_t *image = nullptr, *bright = nullptr, *blur = nullptr, *bloom = nullptr;
    gs_eparam_t *linePoints = nullptr, *texture = nullptr, *texel = nullptr, *bloomGain = nullptr;
    bool failed = false;

    bool ready() const noexcept
    {
        const auto all = [](const auto& list) { return std::all_of(list.begin(), list.end(), [](const auto* one) { return one != nullptr; }); };
        return effect != nullptr && quad != nullptr && sparks != nullptr && all(lineTextures) && all(shapes) && all(params) && image && bright && blur
               && bloom && linePoints && texture && texel && bloomGain;
    }
};

struct Keyboard {
    obs_source_t* source = nullptr;
    std::mutex lock; // the settings (written by the interface, read by the graphics thread)
    Settings settings;
    // The graphics thread's own; what is drawn also under `drawing` (OBS ticks and draws on its graphics thread, a
    // test draws from its own).
    std::mutex drawing;
    pf::AudioFeedReader feed;
    KeyboardPicture picture;
    pf::StageChannel music; // where PianoForge says what its file or its autopilot is about to play
    std::uint32_t musicSerial = 0;
    std::uint64_t musicTry = 0;
    std::vector<pf::StageNote> score;
    std::deque<std::pair<std::uint64_t, int>> recent; // the last minute's strikes: when (ns), their velocity
    std::atomic<int> strongest { 0 };                 // their strongest (read by the properties' button)
    gs_texrender_t *whole = nullptr, *glowA = nullptr, *glowB = nullptr; // the bloom's images
    std::uint64_t session = ~0ull, nextEvent = 0, lastTry = 0, lastBeat = 0;
    double frame = 0.0, rate = 0.0;
    Drawing look;
    std::atomic<bool> following { false }, connected { false }; // (read by the properties)
    bool loading = false; // created: its settings as saved
};

/// The music that PianoForge knows, looked at only while its notes are to fall.
void followMusic(Keyboard& k, std::uint64_t now)
{
    if (!k.music.isOpen()) {
        if (now - k.musicTry < 500'000'000ull)
            return;
        k.musicTry = now;
        if (!k.music.open())
            return;
    }
    if (k.music.score(k.musicSerial, k.score))
        k.picture.setScore(k.score);
    pf::StageTransport transport;
    if (!k.music.appAlive(3.0) || !k.music.transport(transport))
        transport = {};
    k.picture.setTransport(transport);
}

void tick(void* data, float seconds)
{
    auto* k = static_cast<Keyboard*>(data);
    Settings s;
    {
        const std::lock_guard<std::mutex> guard(k->lock);
        s = k->settings;
    }
    const std::uint64_t now = os_gettime_ns();
    if (!k->feed.isOpen()) {
        if (now - k->lastTry < 500'000'000ull)
            return;
        k->lastTry = now;
        if (!k->feed.open(pf::FeedReaderKind::keyboard)) {
            k->connected = false;
            return;
        }
    }
    pf::AudioFeedReader::Format format;
    if (!k->feed.format(format)) {
        k->connected = false;
        return;
    }
    k->connected = true;
    const std::lock_guard<std::mutex> drawing(k->drawing);
    if (format.session != k->session) { // a new format (or a first one): the keys as the last events leave them
        k->session = format.session;
        k->rate = format.sampleRate;
        k->picture.setRate(k->rate);
        const std::uint64_t written = k->feed.eventsWritten();
        k->nextEvent = written - std::min<std::uint64_t>(written, pf::AudioFeedReader::kEventCapacity / 4);
    }
    if (s.fall)
        followMusic(*k, now);
    pf::FeedEvent events[256];
    for (int guard = 0; guard < 64; ++guard) {
        const int n = k->feed.readEvents(k->nextEvent, events, 256);
        if (n < 0) { // fell behind: the newest quarter of the ring again
            const std::uint64_t written = k->feed.eventsWritten();
            k->nextEvent = written - std::min<std::uint64_t>(written, pf::AudioFeedReader::kEventCapacity / 4);
            continue;
        }
        k->picture.add(events, n);
        k->nextEvent += (std::uint64_t) n;
        if (n < 256)
            break;
    }
    // The frame shown: the audio source's, now; else the application's newest less a little.
    Timeline t;
    if (latestTimeline(t) && t.session == format.session) {
        k->frame = t.feedFrame + (double) (now - std::min(now, t.obsNs)) * 1e-9 * t.feedRate;
        k->following = true;
    } else {
        std::uint64_t frames = 0, ns = 0;
        const std::uint64_t feedNow = pf::feedClockNs();
        if (k->feed.clock(frames, ns))
            k->frame = (double) frames + (double) (feedNow - std::min(feedNow, ns)) * 1e-9 * k->rate - kFallbackLatency * k->rate;
        k->following = false;
    }
    const double frame = k->frame - s.offsetMs * 1e-3 * k->rate;
    // How loud the playing is (the ambiance), from the heard mix over the last frames shown.
    constexpr int kFrames = KeyboardPicture::kLevelFrames;
    float heard[2 * kFrames];
    int had = -1;
    if (s.ambiance > 0 && frame > (double) kFrames)
        had = std::max(0, k->feed.read(pf::FeedMix::heard, (std::uint64_t) frame - kFrames, heard, kFrames));
    k->picture.advance(s, frame, seconds, heard, had);
    // The last minute's strongest strike (the velocity button).
    for (const auto& n : k->picture.strikes())
        k->recent.emplace_back(now, n.velocity);
    while (!k->recent.empty() && now - k->recent.front().first > 60'000'000'000ull)
        k->recent.pop_front();
    int strongest = 0;
    for (const auto& r : k->recent)
        strongest = std::max(strongest, r.second);
    k->strongest = strongest;
    if (now - k->lastBeat > (std::uint64_t) (kBeatSeconds * 1e9)) {
        k->feed.heartbeat(pf::FeedMix::heard, 0.0f);
        k->lastBeat = now;
    }
}

/// The unit square (0 to 1, its texture coordinates the same), drawn scaled to each shape's quad.
gs_vertbuffer_t* makeQuad()
{
    gs_vb_data* data = gs_vbdata_create();
    data->num = 4;
    data->points = static_cast<vec3*>(bmalloc(sizeof(vec3) * 4));
    data->num_tex = 1;
    data->tvarray = static_cast<gs_tvertarray*>(bzalloc(sizeof(gs_tvertarray)));
    data->tvarray[0].width = 2;
    data->tvarray[0].array = bmalloc(sizeof(vec2) * 4);
    auto* uv = static_cast<vec2*>(data->tvarray[0].array);
    const float corners[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f } };
    for (int i = 0; i < 4; ++i) {
        vec3_set(&data->points[i], corners[i][0], corners[i][1], 0.0f);
        vec2_set(&uv[i], corners[i][0], corners[i][1]);
    }
    return gs_vertexbuffer_create(data, 0); // (it keeps the data)
}

/// The sparkles' vertices, kSparksPerDraw at a time (two triangles each): positions, colours, texture coordinates
/// (-1 to 1 across a sparkle), and each one's brightness and phase.
gs_vertbuffer_t* makeSparkBuffer()
{
    constexpr std::size_t n = (std::size_t) kSparksPerDraw * 6;
    gs_vb_data* data = gs_vbdata_create();
    data->num = n;
    data->points = static_cast<vec3*>(bzalloc(sizeof(vec3) * n));
    data->colors = static_cast<uint32_t*>(bzalloc(sizeof(uint32_t) * n));
    data->num_tex = 2;
    data->tvarray = static_cast<gs_tvertarray*>(bzalloc(sizeof(gs_tvertarray) * 2));
    data->tvarray[0].width = 2;
    data->tvarray[0].array = bzalloc(sizeof(vec2) * n);
    data->tvarray[1].width = 4;
    data->tvarray[1].array = bzalloc(sizeof(vec4) * n);
    return gs_vertexbuffer_create(data, GS_DYNAMIC);
}

void freeDrawing(Drawing& d)
{
    if (d.effect != nullptr)
        gs_effect_destroy(d.effect);
    if (d.quad != nullptr)
        gs_vertexbuffer_destroy(d.quad);
    if (d.sparks != nullptr)
        gs_vertexbuffer_destroy(d.sparks);
    for (auto*& t : d.lineTextures) {
        if (t != nullptr)
            gs_texture_destroy(t);
        t = nullptr;
    }
    d.effect = nullptr;
    d.quad = nullptr;
    d.sparks = nullptr;
}

void loadDrawing(Drawing& d)
{
    char* path = obs_module_file("pianoforge-keyboard.effect");
    char* errors = nullptr;
    d.effect = path != nullptr ? gs_effect_create_from_file(path, &errors) : nullptr;
    if (d.effect != nullptr) {
        auto param = [&](const char* name) { return gs_effect_get_param_by_name(d.effect, name); };
        d.quad = makeQuad();
        d.sparks = makeSparkBuffer();
        for (auto*& t : d.lineTextures)
            t = gs_texture_create(kLinePoints, 1, GS_RGBA32F, 1, nullptr, GS_DYNAMIC);
        for (std::size_t i = 0; i < d.shapes.size(); ++i)
            d.shapes[i] = gs_effect_get_technique(d.effect, kShapeNames[i]);
        for (std::size_t i = 0; i < d.params.size(); ++i)
            d.params[i] = param(kParamNames[i]);
        d.image = gs_effect_get_technique(d.effect, "Image");
        d.bright = gs_effect_get_technique(d.effect, "Bright");
        d.blur = gs_effect_get_technique(d.effect, "Blur");
        d.bloom = gs_effect_get_technique(d.effect, "Bloom");
        d.linePoints = param("line_points");
        d.texture = param("image");
        d.texel = param("texel");
        d.bloomGain = param("bloom_gain");
    }
    if (!d.ready()) {
        blog(LOG_WARNING, "[pianoforge] keyboard: its drawing (%s) did not load, plain keys instead: %s", path != nullptr ? path : "?",
             errors != nullptr ? errors : "a technique, a parameter or its vertices missing");
        freeDrawing(d);
        d = Drawing {};
        d.failed = true;
    }
    bfree(errors);
    bfree(path);
}

/// The picture's canvas in OBS: boxes blended over, lights added, each on the unit square scaled to its rectangle. A technique stays begun
/// while shapes of its kind follow one another, each shape sending only what it changed. The colours in the space the framebuffer
/// takes.
class ObsCanvas final : public Canvas {
public:
    ObsCanvas(Drawing& d, bool linearColors) : look(d), linear(linearColors) {}
    ~ObsCanvas() override { finish(); }

    void over() override { gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA); }
    void add() override { gs_blend_function_separate(GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA); }

    /// The technique for the shapes that follow: the one begun, or that one begun after the last is ended.
    bool use(Shape shape) override
    {
        gs_technique_t* technique = look.shapes[(std::size_t) shape];
        if (technique == current)
            return true;
        finish();
        if (gs_technique_begin(technique) == 0)
            return false;
        if (!gs_technique_begin_pass(technique, 0)) {
            gs_technique_end(technique);
            return false;
        }
        current = technique;
        return true;
    }

    void set(Param p, float value) override { gs_effect_set_float(of(p), value); }
    void set(Param p, float x, float y) override
    {
        vec2 v;
        vec2_set(&v, x, y);
        gs_effect_set_vec2(of(p), &v);
    }
    void color(Param p, std::uint32_t rgba, float alpha) override
    {
        vec4 c;
        if (linear)
            vec4_from_rgba_srgb(&c, rgba);
        else
            vec4_from_rgba(&c, rgba);
        c.w *= alpha;
        gs_effect_set_vec4(of(p), &c);
    }
    void points(const float* four) override
    {
        gs_texture_t* texture = look.lineTextures[look.nextLineTexture];
        look.nextLineTexture = (look.nextLineTexture + 1) % look.lineTextures.size();
        gs_texture_set_image(texture, reinterpret_cast<const std::uint8_t*>(four), kLinePoints * 4 * sizeof(float), false);
        gs_effect_set_texture(look.linePoints, texture);
    }
    void quad(float x0, float y0, float x1, float y1) override
    {
        gs_effect_update_params(look.effect);
        gs_matrix_push();
        gs_matrix_translate3f(x0, y0, 0.0f);
        gs_matrix_scale3f(x1 - x0, y1 - y0, 1.0f);
        gs_load_vertexbuffer(look.quad);
        gs_load_indexbuffer(nullptr);
        gs_draw(GS_TRISTRIP, 0, 0);
        gs_matrix_pop();
    }
    void sparks(const SparkCorner* corners, int count) override
    {
        gs_vb_data* data = gs_vertexbuffer_get_data(look.sparks);
        if (data == nullptr)
            return;
        auto* uv = static_cast<vec2*>(data->tvarray[0].array);
        auto* spark = static_cast<vec4*>(data->tvarray[1].array);
        for (int i = 0; i < count; ++i) {
            const SparkCorner& c = corners[i];
            vec3_set(&data->points[i], c.x, c.y, 0.0f);
            data->colors[i] = vertexColor(c.color);
            vec2_set(&uv[i], c.u, c.v);
            vec4_set(&spark[i], c.brightness, c.phase, 0.0f, 0.0f);
        }
        gs_vertexbuffer_flush(look.sparks);
        gs_effect_update_params(look.effect);
        gs_load_vertexbuffer(look.sparks);
        gs_load_indexbuffer(nullptr);
        gs_draw(GS_TRIS, 0, (uint32_t) count);
    }
    /// Ends the technique begun.
    void finish() override
    {
        if (current == nullptr)
            return;
        gs_technique_end_pass(current);
        gs_technique_end(current);
        current = nullptr;
    }

private:
    gs_eparam_t* of(Param p) const { return look.params[(std::size_t) p]; }

    /// A vertex's colour (0xAABBGGRR), in the space the framebuffer takes.
    std::uint32_t vertexColor(std::uint32_t rgba) const
    {
        if (!linear)
            return rgba;
        std::uint32_t out = rgba & 0xFF000000u;
        for (int c = 0; c < 24; c += 8) {
            const float u = (float) ((rgba >> c) & 0xFF) / 255.0f;
            const float l = u <= 0.04045f ? u / 12.92f : std::pow((u + 0.055f) / 1.055f, 2.4f);
            out |= (std::uint32_t) std::lround(255.0f * l) << c;
        }
        return out;
    }

    Drawing& look;
    bool linear;
    gs_technique_t* current = nullptr;
};

/// Without the shader (its file missing): the keys and notes in plain rectangles.
void drawPlain(const Keyboard& k, const Settings& s, bool linear)
{
    gs_effect_t* solid = obs_get_base_effect(OBS_EFFECT_SOLID);
    if (solid == nullptr)
        return;
    gs_eparam_t* color = gs_effect_get_param_by_name(solid, "color");
    auto rect = [&](float x, float y, float w, float h, std::uint32_t rgba) {
        if (w <= 0.0f || h <= 0.0f)
            return;
        vec4 c;
        if (linear)
            vec4_from_rgba_srgb(&c, rgba);
        else
            vec4_from_rgba(&c, rgba);
        gs_effect_set_vec4(color, &c);
        gs_matrix_push();
        gs_matrix_translate3f(x, y, 0.0f);
        gs_matrix_scale3f(w, h, 1.0f);
        while (gs_effect_loop(solid, "Solid"))
            gs_draw_sprite(nullptr, 0, 1, 1);
        gs_matrix_pop();
    };
    gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
    k.picture.drawPlain(s, rect);
}

/// One pass of the bloom: `source` through `technique` into `target` (w by h), `texel` its step.
void bloomPass(const Drawing& d, gs_texrender_t* target, std::uint32_t w, std::uint32_t h, gs_technique_t* technique,
               gs_texture_t* source, float tx, float ty)
{
    gs_texrender_reset(target);
    if (source == nullptr || !gs_texrender_begin(target, w, h))
        return;
    gs_ortho(0.0f, (float) w, 0.0f, (float) h, -100.0f, 100.0f);
    gs_effect_set_texture(d.texture, source);
    vec2 step;
    vec2_set(&step, tx, ty);
    gs_effect_set_vec2(d.texel, &step);
    if (gs_technique_begin(technique) > 0) {
        if (gs_technique_begin_pass(technique, 0)) {
            gs_draw_sprite(source, 0, w, h);
            gs_technique_end_pass(technique);
        }
        gs_technique_end(technique);
    }
    gs_texrender_end(target);
}

/// A texture drawn w by h with `technique` (read as sRGB when the output is linear).
void drawTexture(const Drawing& d, gs_technique_t* technique, gs_texture_t* texture, std::uint32_t w, std::uint32_t h, bool linear)
{
    if (texture == nullptr)
        return;
    if (linear)
        gs_effect_set_texture_srgb(d.texture, texture);
    else
        gs_effect_set_texture(d.texture, texture);
    if (gs_technique_begin(technique) > 0) {
        if (gs_technique_begin_pass(technique, 0)) {
            gs_draw_sprite(texture, 0, w, h);
            gs_technique_end_pass(technique);
        }
        gs_technique_end(technique);
    }
}

/// The keyboard drawn into an image, its bright coloured parts taken at a quarter of its size, blurred twice each
/// way, and added over it. false when the images cannot be made (then it is drawn straight).
template <class Paint> bool drawWithBloom(Keyboard& k, const Settings& s, bool linear, Paint paint)
{
    const auto w = (std::uint32_t) s.width, h = (std::uint32_t) totalHeight(s);
    if (w == 0 || h == 0)
        return false;
    for (gs_texrender_t** t : { &k.whole, &k.glowA, &k.glowB })
        if (*t == nullptr)
            *t = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    if (k.whole == nullptr || k.glowA == nullptr || k.glowB == nullptr)
        return false;
    gs_texrender_reset(k.whole);
    if (!gs_texrender_begin(k.whole, w, h))
        return false;
    vec4 clear;
    vec4_zero(&clear);
    gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
    gs_ortho(0.0f, (float) w, 0.0f, (float) h, -100.0f, 100.0f);
    gs_enable_framebuffer_srgb(false);
    paint();
    gs_texrender_end(k.whole);

    const Drawing& d = k.look;
    gs_texture_t* picture = gs_texrender_get_texture(k.whole);
    const std::uint32_t qw = std::max(1u, w / 4), qh = std::max(1u, h / 4);
    gs_enable_blending(false);
    bloomPass(d, k.glowA, qw, qh, d.bright, picture, 1.5f / (float) w, 1.5f / (float) h);
    for (int i = 0; i < 2; ++i) {
        bloomPass(d, k.glowB, qw, qh, d.blur, gs_texrender_get_texture(k.glowA), 1.2f / (float) qw, 0.0f);
        bloomPass(d, k.glowA, qw, qh, d.blur, gs_texrender_get_texture(k.glowB), 0.0f, 1.2f / (float) qh);
    }
    gs_enable_blending(true);
    gs_enable_framebuffer_srgb(linear);
    gs_blend_function_separate(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA); // premultiplied
    drawTexture(d, d.image, picture, w, h, linear);
    gs_blend_function_separate(GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
    gs_effect_set_float(d.bloomGain, 1.6f * (float) s.bloom / 100.0f);
    drawTexture(d, d.bloom, gs_texrender_get_texture(k.glowA), w, h, linear);
    return true;
}

void render(void* data, gs_effect_t*)
{
    auto* k = static_cast<Keyboard*>(data);
    Settings s;
    {
        const std::lock_guard<std::mutex> guard(k->lock);
        s = k->settings;
    }
    if (k->look.effect == nullptr && !k->look.failed)
        loadDrawing(k->look);
    const std::lock_guard<std::mutex> drawing(k->drawing);
    const bool linear = gs_get_linear_srgb(), previous = gs_framebuffer_srgb_enabled();
    gs_blend_state_push();
    if (k->look.ready()) {
        auto paint = [&](bool linearColors) {
            ObsCanvas canvas(k->look, linearColors);
            k->picture.draw(s, canvas, (double) os_gettime_ns() * 1e-9);
        };
        if (s.bloom <= 0 || !drawWithBloom(*k, s, linear, [&] { paint(false); })) {
            gs_enable_framebuffer_srgb(linear);
            paint(linear);
        }
    } else {
        gs_enable_framebuffer_srgb(linear);
        drawPlain(*k, s, linear);
    }
    gs_blend_state_pop();
    gs_enable_framebuffer_srgb(previous);
}

uint32_t width(void* data)
{
    auto* k = static_cast<Keyboard*>(data);
    const std::lock_guard<std::mutex> guard(k->lock);
    return (uint32_t) k->settings.width;
}

uint32_t height(void* data)
{
    auto* k = static_cast<Keyboard*>(data);
    const std::lock_guard<std::mutex> guard(k->lock);
    return (uint32_t) totalHeight(k->settings);
}

const char* name(void*)
{
    return text("Keyboard.Name");
}

void defaults(obs_data_t* settings)
{
    for (const auto& e : pf::look::entries()) // the table shared with PianoForge's window
        switch (e.kind) {
        case pf::look::Kind::toggle:
            obs_data_set_default_bool(settings, e.key, e.def >= 0.5);
            break;
        case pf::look::Kind::real:
            obs_data_set_default_double(settings, e.key, e.def);
            break;
        default:
            obs_data_set_default_int(settings, e.key, std::lround(e.def));
            break;
        }
    obs_data_set_default_int(settings, "style", 0);
    obs_data_set_default_int(settings, "style_applied", 0);
    obs_data_set_default_bool(settings, "sync_app", true);
    obs_data_set_default_int(settings, "sync_changed", 0);
    obs_data_set_default_bool(settings, "sync_preview", false);
}

void update(void* data, obs_data_t* settings)
{
    auto* k = static_cast<Keyboard*>(data);
    {
        const Settings s = settingsOf(lookOf(settings)); // (each made valid by the table shared with PianoForge's window)
        const std::lock_guard<std::mutex> guard(k->lock);
        k->settings = s;
    }
    lookChanged(settings, k->loading); // shared with PianoForge's window
}

void* create(obs_data_t* settings, obs_source_t* source)
{
    auto* k = new Keyboard;
    k->source = source;
    k->loading = true;
    update(k, settings);
    k->loading = false;
    return k;
}

void destroy(void* data)
{
    auto* k = static_cast<Keyboard*>(data);
    obs_enter_graphics();
    freeDrawing(k->look);
    for (gs_texrender_t* t : { k->whole, k->glowA, k->glowB })
        if (t != nullptr)
            gs_texrender_destroy(t);
    obs_leave_graphics();
    delete k;
}

/// The strongest velocity of the last minute becomes the keyboard's strongest.
bool measureVelocity(obs_properties_t*, obs_property_t*, void* data)
{
    auto* k = static_cast<Keyboard*>(data);
    const int strongest = k->strongest.load();
    if (strongest <= 0)
        return false;
    obs_data_t* settings = obs_source_get_settings(k->source);
    obs_data_set_int(settings, "velocity_top", std::max(40, strongest));
    obs_source_update(k->source, settings);
    obs_data_release(settings);
    return true;
}

/// A style (pianoforge/stream_look.hpp's, the same as in PianoForge's window): the look back to its defaults, then
/// the style's own values.
void applyStyle(obs_data_t* settings, int style)
{
    pf::look::Values values = lookOf(settings);
    pf::look::applyStyle(values, style);
    writeLook(settings, values, true);
}

bool modeChanged(obs_properties_t* props, obs_property_t*, obs_data_t* settings);

/// A style chosen: applied once (opening the properties again does not apply it over what was changed since).
bool styleChanged(obs_properties_t* props, obs_property_t*, obs_data_t* settings)
{
    const long long style = obs_data_get_int(settings, "style");
    if (style == obs_data_get_int(settings, "style_applied"))
        return false;
    obs_data_set_int(settings, "style_applied", style);
    if (style != pf::look::kCustom)
        applyStyle(settings, (int) style);
    modeChanged(props, nullptr, settings);
    return true;
}

/// Every setting back to its default, the width kept.
bool resetAll(obs_properties_t* props, obs_property_t*, void* data)
{
    auto* k = static_cast<Keyboard*>(data);
    obs_data_t* settings = obs_source_get_settings(k->source);
    for (obs_data_item_t* item = obs_data_first(settings); item != nullptr; obs_data_item_next(&item)) {
        const char* key = obs_data_item_get_name(item);
        if (std::strcmp(key, "width") != 0)
            obs_data_item_unset_user_value(item);
    }
    obs_source_update(k->source, settings);
    modeChanged(props, nullptr, settings);
    obs_data_release(settings);
    return true;
}

/// The hues shown for the mode chosen; the split, for a fixed one; the range's keys for a range of one's own, the
/// width followed for following the playing.
bool modeChanged(obs_properties_t* props, obs_property_t*, obs_data_t* settings)
{
    const auto mode = (ColorMode) obs_data_get_int(settings, "color_mode");
    const bool adaptive = obs_data_get_bool(settings, "hand_adaptive");
    auto show = [&](const char* name, bool on) {
        if (obs_property_t* p = obs_properties_get(props, name))
            obs_property_set_visible(p, on);
    };
    show("hue", mode == ColorMode::single);
    show("hue_white", mode == ColorMode::keys);
    show("hue_black", mode == ColorMode::keys);
    for (const char* name : { "hue_left", "hue_right", "hand_adaptive" })
        show(name, mode == ColorMode::hands);
    show("hand_split", mode == ColorMode::hands && !adaptive);
    const long long range = obs_data_get_int(settings, "range");
    show("range_first", range == 0);
    show("range_last", range == 0);
    show("follow_octaves", range == -1);
    const bool tails = obs_data_get_bool(settings, "pedal_tails");
    for (const char* name : { "tail_width", "tail_opacity", "tail_fine" })
        show(name, tails);
    return true;
}

obs_properties_t* properties(void* data)
{
    auto* k = static_cast<Keyboard*>(data);
    obs_properties_t* props = obs_properties_create();
    const char* status = !k->connected ? text("Keyboard.Status.Waiting")
                         : k->following ? text("Keyboard.Status.Following") : text("Keyboard.Status.Alone");
    obs_property_t* info = obs_properties_add_text(props, "status", status, OBS_TEXT_INFO);
    obs_property_text_set_info_word_wrap(info, true);
    obs_property_t* synced = obs_properties_add_bool(props, "sync_app", text("Keyboard.Sync"));
    obs_property_set_long_description(synced, text("Keyboard.Sync.Description"));

    obs_property_t* style = obs_properties_add_list(props, "style", text("Keyboard.Style"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(style, text("Keyboard.Style.Custom"), pf::look::kCustom);
    obs_property_list_add_int(style, text("Keyboard.Style.PianoForge"), pf::look::kPianoForge);
    obs_property_list_add_int(style, text("Keyboard.Style.Concert"), pf::look::kConcert);
    obs_property_list_add_int(style, text("Keyboard.Style.Neon"), pf::look::kNeon);
    obs_property_list_add_int(style, text("Keyboard.Style.Galaxy"), pf::look::kGalaxy);
    obs_property_list_add_int(style, text("Keyboard.Style.Rainbow"), pf::look::kRainbow);
    obs_property_list_add_int(style, text("Keyboard.Style.Minimal"), pf::look::kMinimal);
    obs_property_list_add_int(style, text("Keyboard.Style.Tiles"), pf::look::kTiles);
    obs_property_set_long_description(style, text("Keyboard.Style.Description"));
    obs_property_set_modified_callback(style, styleChanged);
    obs_property_t* reset = obs_properties_add_button2(props, "reset", text("Keyboard.Reset"), resetAll, k);
    obs_property_set_long_description(reset, text("Keyboard.Reset.Description"));

    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    auto keyList = [&](obs_properties_t* group, const char* name, const char* label) {
        obs_property_t* list = obs_properties_add_list(group, name, text(label), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
        for (int key = kFirstKey; key <= kLastKey; ++key) {
            char line[48];
            std::snprintf(line, sizeof(line), key == 60 ? "%s%d (%s)" : "%s%d", names[key % 12], key / 12 - 1, text("Keyboard.MiddleC"));
            obs_property_list_add_int(list, line, key);
        }
        return list;
    };

    // The keyboard: its size, the keys shown, the notes above it, the pedals.
    obs_properties_t* board = obs_properties_create();
    obs_property_t* w = obs_properties_add_int(board, "width", text("Keyboard.Width"), 320, 7680, 1);
    obs_property_int_set_suffix(w, " px");
    obs_property_t* range = obs_properties_add_list(board, "range", text("Keyboard.Range"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(range, text("Keyboard.Range.88"), 88);
    obs_property_list_add_int(range, text("Keyboard.Range.76"), 76);
    obs_property_list_add_int(range, text("Keyboard.Range.61"), 61);
    obs_property_list_add_int(range, text("Keyboard.Range.49"), 49);
    obs_property_list_add_int(range, text("Keyboard.Range.37"), 37);
    obs_property_list_add_int(range, text("Keyboard.Range.Custom"), 0);
    obs_property_list_add_int(range, text("Keyboard.Range.Follow"), -1);
    obs_property_set_long_description(range, text("Keyboard.Range.Description"));
    obs_property_set_modified_callback(range, modeChanged);
    keyList(board, "range_first", "Keyboard.RangeFirst");
    keyList(board, "range_last", "Keyboard.RangeLast");
    obs_property_t* octaves = obs_properties_add_int_slider(board, "follow_octaves", text("Keyboard.FollowOctaves"), 1, 7, 1);
    obs_property_set_long_description(octaves, text("Keyboard.FollowOctaves.Description"));
    obs_property_t* trail = obs_properties_add_int(board, "trail_height", text("Keyboard.TrailHeight"), 0, 4320, 1);
    obs_property_int_set_suffix(trail, " px");
    obs_property_set_long_description(trail, text("Keyboard.TrailHeight.Description"));
    obs_property_t* seconds = obs_properties_add_float_slider(board, "trail_seconds", text("Keyboard.TrailSeconds"), 0.5, 30.0, 0.5);
    obs_property_float_set_suffix(seconds, " s");
    obs_properties_add_bool(board, "pedals", text("Keyboard.Pedals"));
    obs_properties_add_group(props, "board_group", text("Keyboard.Board"), OBS_GROUP_NORMAL, board);

    // The colours.
    obs_properties_t* colours = obs_properties_create();
    obs_property_t* mode = obs_properties_add_list(colours, "color_mode", text("Keyboard.ColorMode"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(mode, text("Keyboard.ColorMode.Hands"), (long long) ColorMode::hands);
    obs_property_list_add_int(mode, text("Keyboard.ColorMode.Keys"), (long long) ColorMode::keys);
    obs_property_list_add_int(mode, text("Keyboard.ColorMode.Single"), (long long) ColorMode::single);
    obs_property_list_add_int(mode, text("Keyboard.ColorMode.Rainbow"), (long long) ColorMode::rainbow);
    obs_property_set_long_description(mode, text("Keyboard.ColorMode.Description"));
    obs_property_set_modified_callback(mode, modeChanged);
    auto addHue = [&](const char* name, const char* label) {
        obs_property_t* p = obs_properties_add_int_slider(colours, name, text(label), 0, 360, 1);
        obs_property_int_set_suffix(p, "\xC2\xB0");
        obs_property_set_long_description(p, text("Keyboard.Hue.Description"));
    };
    addHue("hue_left", "Keyboard.HueLeft");
    addHue("hue_right", "Keyboard.HueRight");
    addHue("hue_white", "Keyboard.HueWhite");
    addHue("hue_black", "Keyboard.HueBlack");
    addHue("hue", "Keyboard.HueSingle");
    obs_property_t* saturation = obs_properties_add_int_slider(colours, "saturation", text("Keyboard.Saturation"), 0, 100, 1);
    obs_property_int_set_suffix(saturation, " %");
    obs_property_set_long_description(saturation, text("Keyboard.Saturation.Description"));
    obs_property_t* adaptive = obs_properties_add_bool(colours, "hand_adaptive", text("Keyboard.HandAdaptive"));
    obs_property_set_long_description(adaptive, text("Keyboard.HandAdaptive.Description"));
    obs_property_set_modified_callback(adaptive, modeChanged);
    keyList(colours, "hand_split", "Keyboard.HandSplit");
    obs_properties_add_group(props, "colours_group", text("Keyboard.Colours"), OBS_GROUP_NORMAL, colours);

    // The notes.
    obs_properties_t* notes = obs_properties_create();
    obs_property_t* fall = obs_properties_add_bool(notes, "fall", text("Keyboard.Fall"));
    obs_property_set_long_description(fall, text("Keyboard.Fall.Description"));
    obs_property_t* shape = obs_properties_add_list(notes, "note_shape", text("Keyboard.NoteShape"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(shape, text("Keyboard.NoteShape.Light"), 0);
    obs_property_list_add_int(shape, text("Keyboard.NoteShape.Tiles"), 1);
    obs_property_set_long_description(shape, text("Keyboard.NoteShape.Description"));
    obs_property_t* tails = obs_properties_add_bool(notes, "pedal_tails", text("Keyboard.PedalTails"));
    obs_property_set_long_description(tails, text("Keyboard.PedalTails.Description"));
    obs_property_set_modified_callback(tails, modeChanged);
    auto share = [&](const char* name, const char* label, const char* description, int low) {
        obs_property_t* p = obs_properties_add_int_slider(notes, name, text(label), low, 100, 1);
        obs_property_int_set_suffix(p, " %");
        obs_property_set_long_description(p, text(description));
    };
    share("lanes", "Keyboard.Lanes", "Keyboard.Lanes.Description", 0);
    share("tail_width", "Keyboard.TailWidth", "Keyboard.TailWidth.Description", 10);
    share("tail_opacity", "Keyboard.TailOpacity", "Keyboard.TailOpacity.Description", 10);
    share("tail_fine", "Keyboard.TailFine", "Keyboard.TailFine.Description", 0);
    share("pedal_line", "Keyboard.PedalLine", "Keyboard.PedalLine.Description", 0);
    share("pedal_glow", "Keyboard.PedalGlow", "Keyboard.PedalGlow.Description", 0);
    obs_property_t* decay = obs_properties_add_bool(notes, "note_decay", text("Keyboard.NoteDecay"));
    obs_property_set_long_description(decay, text("Keyboard.NoteDecay.Description"));
    obs_property_t* melody = obs_properties_add_bool(notes, "melody", text("Keyboard.Melody"));
    obs_property_set_long_description(melody, text("Keyboard.Melody.Description"));
    obs_properties_add_group(props, "notes_group", text("Keyboard.Notes"), OBS_GROUP_NORMAL, notes);

    // The lights.
    obs_properties_t* lights = obs_properties_create();
    auto percent = [&](obs_properties_t* group, const char* name, const char* label, const char* description) {
        obs_property_t* p = obs_properties_add_int_slider(group, name, text(label), 0, 100, 1);
        obs_property_int_set_suffix(p, " %");
        obs_property_set_long_description(p, text(description));
        return p;
    };
    percent(lights, "glow", "Keyboard.Glow", "Keyboard.Glow.Description");
    percent(lights, "bloom", "Keyboard.Bloom", "Keyboard.Bloom.Description");
    percent(lights, "reflection", "Keyboard.Reflection", "Keyboard.Reflection.Description");
    percent(lights, "ambiance", "Keyboard.Ambiance", "Keyboard.Ambiance.Description");
    obs_property_t* auroraHeight = obs_properties_add_int_slider(lights, "aurora_height", text("Keyboard.AuroraHeight"), 10, 100, 1);
    obs_property_int_set_suffix(auroraHeight, " %");
    obs_property_set_long_description(auroraHeight, text("Keyboard.AuroraHeight.Description"));
    percent(lights, "aurora_speed", "Keyboard.AuroraSpeed", "Keyboard.AuroraSpeed.Description");
    percent(lights, "aurora_rest", "Keyboard.AuroraRest", "Keyboard.AuroraRest.Description");
    obs_property_t* flash = obs_properties_add_bool(lights, "flash", text("Keyboard.Flash"));
    obs_property_set_long_description(flash, text("Keyboard.Flash.Description"));
    obs_property_t* afterglow = obs_properties_add_int_slider(lights, "afterglow_ms", text("Keyboard.Afterglow"), 0, 3000, 10);
    obs_property_int_set_suffix(afterglow, " ms");
    obs_property_set_long_description(afterglow, text("Keyboard.Afterglow.Description"));
    obs_properties_add_group(props, "lights_group", text("Keyboard.Lights"), OBS_GROUP_NORMAL, lights);

    // The sparkles.
    obs_properties_t* sparkles = obs_properties_create();
    percent(sparkles, "sparkles", "Keyboard.Sparkles", "Keyboard.Sparkles.Description");
    obs_property_t* sparkleHeight = obs_properties_add_int_slider(sparkles, "sparkle_height", text("Keyboard.SparkleHeight"), 10, 100, 1);
    obs_property_int_set_suffix(sparkleHeight, " %");
    obs_property_set_long_description(sparkleHeight, text("Keyboard.SparkleHeight.Description"));
    obs_property_t* sparkleSpread = obs_properties_add_int_slider(sparkles, "sparkle_spread", text("Keyboard.SparkleSpread"), 0, 90, 1);
    obs_property_int_set_suffix(sparkleSpread, "\xC2\xB0");
    obs_property_set_long_description(sparkleSpread, text("Keyboard.SparkleSpread.Description"));
    obs_property_t* sparkleTilt = obs_properties_add_int_slider(sparkles, "sparkle_tilt", text("Keyboard.SparkleTilt"), -45, 45, 1);
    obs_property_int_set_suffix(sparkleTilt, "\xC2\xB0");
    obs_property_set_long_description(sparkleTilt, text("Keyboard.SparkleTilt.Description"));
    obs_properties_add_group(props, "sparkles_group", text("Keyboard.SparklesGroup"), OBS_GROUP_NORMAL, sparkles);

    obs_properties_t* velocity = obs_properties_create();
    obs_property_t* accent = obs_properties_add_int_slider(velocity, "velocity_accent", text("Keyboard.Accent"), 0, 100, 1);
    obs_property_int_set_suffix(accent, " %");
    obs_property_set_long_description(accent, text("Keyboard.Accent.Description"));
    obs_property_t* top = obs_properties_add_int_slider(velocity, "velocity_top", text("Keyboard.VelocityTop"), 40, 127, 1);
    obs_property_set_long_description(top, text("Keyboard.VelocityTop.Description"));
    obs_property_t* measure = obs_properties_add_button2(velocity, "velocity_measure", text("Keyboard.VelocityMeasure"), measureVelocity, k);
    obs_property_set_long_description(measure, text("Keyboard.VelocityMeasure.Description"));
    obs_properties_add_group(props, "velocity_group", text("Keyboard.Velocity"), OBS_GROUP_NORMAL, velocity);

    obs_properties_t* chords = obs_properties_create();
    obs_properties_add_int_slider(chords, "chord_notes", text("Keyboard.ChordNotes"), 2, 8, 1);
    obs_property_t* threshold = obs_properties_add_int_slider(chords, "chord_threshold", text("Keyboard.ChordThreshold"), 0, 100, 1);
    obs_property_int_set_suffix(threshold, " %");
    obs_property_set_long_description(threshold, text("Keyboard.ChordThreshold.Description"));
    obs_property_t* intensity = obs_properties_add_int_slider(chords, "chord_intensity", text("Keyboard.ChordIntensity"), 0, 100, 1);
    obs_property_int_set_suffix(intensity, " %");
    obs_properties_add_bool(chords, "chord_wave", text("Keyboard.ChordWave"));
    obs_properties_add_bool(chords, "chord_wash", text("Keyboard.ChordWash"));
    obs_properties_add_bool(chords, "chord_fireworks", text("Keyboard.ChordFireworks"));
    obs_properties_add_bool(chords, "chord_bracket", text("Keyboard.ChordBracket"));
    obs_properties_add_bool(chords, "chord_shake", text("Keyboard.ChordShake"));
    obs_property_t* group = obs_properties_add_group(props, "chords", text("Keyboard.Chords"), OBS_GROUP_CHECKABLE, chords);
    obs_property_set_long_description(group, text("Keyboard.Chords.Description"));

    obs_property_t* offset = obs_properties_add_float_slider(props, "offset_ms", text("Keyboard.Offset"), -1000.0, 1000.0, 1.0);
    obs_property_float_set_suffix(offset, " ms");
    obs_property_set_long_description(offset, text("Keyboard.Offset.Description"));
    return props;
}

} // namespace

void registerKeyboardSource()
{
    obs_source_info info = {};
    info.id = "pianoforge_keyboard";
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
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
    info.icon_type = OBS_ICON_TYPE_CUSTOM;
    obs_register_source(&info);
}

} // namespace pfobs
