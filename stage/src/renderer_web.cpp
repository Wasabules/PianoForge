// SPDX-License-Identifier: AGPL-3.0-or-later

// The renderer in a web page: the picture goes to the page's canvas, and nothing comes from files: what a mood may bring with it
// (own_place.cpp, video.cpp: a program watched on the disk, a video that FFmpeg reads) is not there.
#include "renderer.hpp"

#include "stage_shaders.hpp"

namespace pf::stage {

/// The last picture drawn, on the canvas: its rows go down there, and up here.
void Renderer::show()
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, output.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

struct Video::Impl {};
Video::~Video() = default;

Renderer::OwnPlace& Renderer::ownPlace(const std::string&) { return ownPlaces[0]; }
const Renderer::OwnPicture* Renderer::ownPicture(const std::string&) { return nullptr; }
Renderer::OwnVideo* Renderer::ownVideo(const std::string&) { return nullptr; }
void Renderer::drop(OwnVideo& o) { o = {}; }
void Renderer::weigh(OwnPlace&, float) {}
void Renderer::tryOwn(OwnPlace&) {}
void Renderer::forget(OwnPlace& o) { o = {}; }
void Renderer::dress(Look& look) { look.ownPlace = false; }
std::string Renderer::note(const Look&) const { return {}; }

void Renderer::drop(PlaceShaders& p)
{
    for (const GLuint one : { p.near_, p.far_, p.draws })
        if (one != 0)
            glDeleteProgram(one);
    drop(p.ground);
    p = {};
}

Renderer::PlaceShaders& Renderer::picturePlace() { return pPicturePlace; }

bool Renderer::ready(const Worn& worn)
{
    Look l;
    l.mood = (float) (int) worn.mood;
    l.tuned = worn.tuned;
    const int place = placeOf(l);
    const unsigned notes = drawn(worn.mood) ? someDrawn : worn.mood == Mood::tiles ? someTiles : worn.mood != Mood::glass ? someLiving : someNotes, panel = place == (int) Mood::tiles ? someLanes : !isPlace(place) ? somePanel : 0;
    const bool drawable = has(notes | panel); // (both asked for at once)
    return (place >= kMoods || ready((Mood) place)) && drawable;
}

void Renderer::keepReady(const Worn& worn)
{
    if (!ready(worn))
        return;
    Look l;
    l.mood = (float) (int) worn.mood;
    l.tuned = worn.tuned;
    if (const int place = placeOf(l); isPlace(place) && place < kMoods)
        placeShaders((Mood) place);
}

} // namespace pf::stage
