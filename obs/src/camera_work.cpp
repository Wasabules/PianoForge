// SPDX-License-Identifier: AGPL-3.0-or-later

#include "camera_work.hpp"

#include <algorithm>

namespace pfobs {

void CameraWork::destroy()
{
    for (gs_texrender_t** t : { &camera[0], &camera[1], &learnt[0], &learnt[1], &gain, &rough, &mask[0], &mask[1] }) {
        gs_texrender_destroy(*t);
        *t = nullptr;
    }
    gs_stagesurface_destroy(stage);
    stage = nullptr;
    gs_effect_destroy(effect);
    effect = nullptr;
    w = h = 0;
    taken = masked = copied = lookedAt = false;
}

bool CameraWork::ready(std::uint32_t width, std::uint32_t height)
{
    if (broken || width < 64 || height < 64)
        return false;
    if (effect == nullptr) {
        char* path = obs_module_file("pianoforge-hands.effect");
        char* errors = nullptr;
        effect = path != nullptr ? gs_effect_create_from_file(path, &errors) : nullptr;
        if (effect == nullptr) {
            blog(LOG_ERROR, "[pianoforge] the hands' effect cannot be used: %s", errors != nullptr ? errors : "not found");
            broken = true; // (the notes stay in front of the hands)
        }
        bfree(errors);
        bfree(path);
        if (broken)
            return false;
        for (gs_texrender_t** t : { &camera[0], &camera[1], &rough, &mask[0], &mask[1] })
            *t = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
        for (gs_texrender_t** t : { &learnt[0], &learnt[1], &gain })
            *t = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
    }
    const std::uint32_t sw = std::min(kWide, width), sh = std::max(36u, (std::uint32_t) ((std::uint64_t) height * sw / width));
    if (sw != w || sh != h) {
        w = sw;
        h = sh;
        taken = masked = copied = lookedAt = false;
        gs_stagesurface_destroy(stage);
        stage = gs_stagesurface_create(w, h, GS_RGBA);
    }
    return true;
}

bool CameraWork::pass(gs_texrender_t* to, std::uint32_t pw, std::uint32_t ph, const char* technique, gs_texture_t* picture, float stepX, float stepY, float amount)
{
    gs_texrender_reset(to);
    if (picture == nullptr || !gs_texrender_begin(to, pw, ph))
        return false;
    gs_ortho(0.0f, (float) pw, 0.0f, (float) ph, -100.0f, 100.0f);
    const auto texture = [&](const char* name, gs_texrender_t* t) {
        if (gs_texture_t* tex = gs_texrender_get_texture(t); tex != nullptr)
            gs_effect_set_texture(gs_effect_get_param_by_name(effect, name), tex);
    };
    gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), picture);
    if (to != learnt[known])
        texture("reference", learnt[known]);
    if (to != gain)
        texture("gain", gain);
    if (to != mask[1])
        texture("mask", mask[1]);
    texture("before", camera[1 - now]);
    vec2 texel;
    vec2_set(&texel, stepX, stepY);
    gs_effect_set_vec2(gs_effect_get_param_by_name(effect, "texel"), &texel);
    gs_effect_set_float(gs_effect_get_param_by_name(effect, "amount"), amount);
    while (gs_effect_loop(effect, technique))
        gs_draw_sprite(picture, 0, pw, ph);
    gs_texrender_end(to);
    return true;
}

void CameraWork::look(obs_source_t* source, std::uint32_t width, std::uint32_t height, bool hands)
{
    masked = false;
    if (!ready(width, height))
        return;
    const bool linear = gs_framebuffer_srgb_enabled();
    gs_enable_framebuffer_srgb(false);
    gs_blend_state_push();
    gs_enable_blending(false);
    now = 1 - now;
    gs_texrender_reset(camera[now]);
    if (gs_texrender_begin(camera[now], w, h)) {
        vec4 black;
        vec4_zero(&black);
        gs_clear(GS_CLEAR_COLOR, &black, 0.0f, 0);
        gs_ortho(0.0f, (float) width, 0.0f, (float) height, -100.0f, 100.0f);
        obs_source_video_render(source);
        gs_enable_framebuffer_srgb(false);
        gs_enable_blending(false);
        gs_texrender_end(camera[now]);
        gs_texture_t* picture = gs_texrender_get_texture(camera[now]);
        const float tx = 1.0f / (float) w, ty = 1.0f / (float) h;
        if (hands && picture != nullptr) {
            if (!taken || !lookedAt) // the first picture is the piano's, until something better is learnt
                taken = pass(learnt[1 - known], w, h, "Learn", picture, 0, 0, 1.0f) && (known = 1 - known, true)
                     && pass(mask[1], w, h, "Mask", picture, tx, ty); // (it has to exist for what follows; made again below)
            masked = taken && pass(gain, 1, 1, "Gain", picture) && pass(rough, w, h, "Mask", picture, tx, ty)
                  && pass(mask[0], w, h, "Soften", gs_texrender_get_texture(rough), tx, 0) && pass(mask[1], w, h, "Settle", gs_texrender_get_texture(mask[0]), 0, ty);
            if (masked && pass(learnt[1 - known], w, h, "Learn", picture))
                known = 1 - known;
        }
        lookedAt = true;
    }
    gs_blend_state_pop();
    gs_enable_framebuffer_srgb(linear);
}

bool CameraWork::drawBehindHands(gs_texture_t* picture, std::uint32_t width, std::uint32_t height, float stopped)
{
    gs_texture_t* there = masked ? gs_texrender_get_texture(mask[1]) : nullptr;
    if (there == nullptr || stopped <= 0.0f)
        return false;
    gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), picture);
    gs_effect_set_texture(gs_effect_get_param_by_name(effect, "mask"), there);
    gs_effect_set_float(gs_effect_get_param_by_name(effect, "amount"), stopped);
    while (gs_effect_loop(effect, "Draw"))
        gs_draw_sprite(picture, 0, width, height);
    return true;
}

void CameraWork::askGrey(std::uint64_t ns)
{
    if (!lookedAt || stage == nullptr)
        return;
    if (gs_texture_t* t = gs_texrender_get_texture(camera[now]); t != nullptr) {
        gs_stage_texture(stage, t);
        copied = true;
        copiedNs = ns;
    }
}

bool CameraWork::grey(Grey& out, std::uint64_t& ns)
{
    std::uint8_t* data = nullptr;
    std::uint32_t line = 0;
    if (!copied || !gs_stagesurface_map(stage, &data, &line))
        return false;
    out.width = (int) w;
    out.height = (int) h;
    out.v.resize((std::size_t) w * h);
    for (std::uint32_t y = 0; y < h; ++y) {
        const std::uint8_t* p = data + (std::size_t) y * line;
        float* q = out.v.data() + (std::size_t) y * w;
        for (std::uint32_t x = 0; x < w; ++x, p += 4)
            q[x] = (float) (77 * p[0] + 151 * p[1] + 28 * p[2]) * (1.0f / 65280.0f);
    }
    gs_stagesurface_unmap(stage);
    copied = false;
    ns = copiedNs;
    return true;
}

} // namespace pfobs
