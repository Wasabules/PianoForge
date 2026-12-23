// SPDX-License-Identifier: AGPL-3.0-or-later

// The places that moods bring with them: a picture, or a program for the graphics card (place.glsl) that anybody may have
// written. The stage watches the file, and shows what is written a moment after it is saved; what does not compile leaves the
// last one that did. And since a place may be too much for a card, or for its driver:
// - it is first drawn very small, and never whole if that already says it would take a quarter of a second;
// - it is timed as it is drawn: over 12 ms a picture, at half its size, then a third; then put away;
// - before it is tried, a note is left beside it, taken back once it has been drawn for a while. A stage that finds the note of two
//   that never came back (the driver ends a program whose shader does not) does not try that text again.
#include "renderer.hpp"

#include "stage_shaders.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

namespace pf::stage {

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr int kEnough = 30;             // pictures that say what a place takes
constexpr float kMost = 12.0f, kTooMuch = 20.0f; // milliseconds a picture
constexpr double kNever = 250.0;        // and that nobody should wait for

fs::path pathOf(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::string readWhole(const std::string& path, std::size_t most)
{
    std::ifstream in(pathOf(path), std::ios::binary);
    std::string text;
    char piece[4096];
    while (text.size() <= most && in.read(piece, sizeof piece).gcount() > 0)
        text.append(piece, (std::size_t) in.gcount());
    return text;
}

/// Which text it is: its bytes, mixed (FNV-1a).
std::uint64_t markOf(const std::string& text)
{
    std::uint64_t h = 1469598103934665603ull;
    for (const char c : text)
        h = (h ^ (unsigned char) c) * 1099511628211ull;
    return h;
}

// The note beside it: which text is being tried, and how many times it was.
std::string noteBeside(const std::string& path) { return path + ".trying"; }
int triesOf(const std::string& path, std::uint64_t mark)
{
    unsigned long long of = 0;
    int tries = 0;
    return std::sscanf(readWhole(noteBeside(path), 64).c_str(), "%llx %d", &of, &tries) == 2 && of == mark ? std::clamp(tries, 0, 9) : 0;
}
void leaveNote(const std::string& path, std::uint64_t mark, int tries)
{
    char text[48];
    std::snprintf(text, sizeof text, "%llx %d\n", (unsigned long long) mark, tries);
    std::ofstream(pathOf(noteBeside(path)), std::ios::binary | std::ios::trunc) << text; // (a folder that cannot be written to: a mood that came with PianoForge)
}
void takeNote(const std::string& path)
{
    std::error_code ignored;
    fs::remove(pathOf(noteBeside(path)), ignored);
}

/// What a driver says of a shader, in a line: where in the file, and what. NVIDIA's `0(12) : error C0000: ...`, Mesa's
/// `0:12(5): error: ...`, Apple's and AMD's `ERROR: 0:12: ...`. Mesa (Intel's and AMD's cards on Linux) warns first, of the stage's own
/// text too: the first line that says "error" is the one to tell, whatever comes before it.
std::string whatIsWrong(const std::string& log)
{
    std::istringstream lines(log);
    for (std::string line; std::getline(lines, line);) {
        std::string low = line;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return (char) std::tolower(c); });
        if (low.find("error") == std::string::npos)
            continue;
        for (std::size_t i = 0; i < line.size(); ++i) { // the text's number, `(` or `:`, the line's
            if (!std::isdigit((unsigned char) line[i]) || (i > 0 && std::isalnum((unsigned char) line[i - 1])))
                continue;
            std::size_t j = i;
            while (j < line.size() && std::isdigit((unsigned char) line[j]))
                ++j;
            if (j + 1 >= line.size() || (line[j] != '(' && line[j] != ':') || !std::isdigit((unsigned char) line[j + 1]))
                continue;
            std::size_t k = j + 1;
            while (k < line.size() && std::isdigit((unsigned char) line[k]))
                ++k;
            std::string rest = line.substr(k);
            for (const char* sign : { "error:", "error " })
                if (const auto at = rest.find(sign); at != std::string::npos)
                    rest = rest.substr(at + std::strlen(sign));
            rest.erase(0, rest.find_first_not_of(" ):"));
            return "line " + line.substr(j + 1, k - j - 1) + ": " + rest.substr(0, 160);
        }
        return line.substr(0, 200); // (an error of the whole: `main` missing, too many of something)
    }
    return log.substr(0, std::min<std::size_t>(log.find('\n'), 200));
}

} // namespace

Renderer::OwnPlace& Renderer::ownPlace(const std::string& path)
{
    OwnPlace* found = &ownPlaces[0];
    for (OwnPlace& o : ownPlaces) {
        if (o.path == path) {
            o.used = ++ownUses;
            return o;
        }
        if (o.used < found->used)
            found = &o;
    }
    forget(*found);
    found->path = path;
    found->used = ++ownUses;
    return *found;
}

void Renderer::drop(PlaceShaders& p)
{
    for (const GLuint one : { p.near_, p.far_, p.draws })
        if (one != 0)
            glDeleteProgram(one);
    drop(p.ground);
    p = {};
}

void Renderer::forget(OwnPlace& o)
{
    if (o.noted)
        takeNote(o.path);
    drop(o.shown);
    drop(o.coming);
    o = {};
}

/// Reads its file again if it was written since, and asks for its shaders.
void Renderer::readOwn(OwnPlace& o)
{
    const auto now = Clock::now();
    if (o.looked != Clock::time_point {} && now - o.looked < std::chrono::milliseconds(300))
        return;
    o.looked = now;
    std::error_code failed;
    const auto written = fs::last_write_time(pathOf(o.path), failed);
    if (failed) {
        o.trouble = "its file, place.glsl, cannot be read";
        return;
    }
    if (written == o.written)
        return;
    if (o.written != fs::file_time_type {} && fs::file_time_type::clock::now() - written < std::chrono::milliseconds(120)) // perhaps still being written
        return;
    o.written = written;
    const std::string text = readWhole(o.path, 65536);
    o.heavy = false;
    if (o.trouble = pf::troubleInPlace(text); !o.trouble.empty())
        return;
    drop(o.coming);
    o.mark = markOf(text);
    const int tries = triesOf(o.path, o.mark);
    if (tries >= 2 && !patient) {
        o.trouble = "it stopped the graphics card twice: it is not tried again before it is changed";
        return;
    }
    leaveNote(o.path, o.mark, tries + 1);
    o.noted = true;
    const std::string body = std::string(shaders::place_common) + shaders::place_own + "\n#line 1\n" + text;
    const auto gives = [&text](const char* what) { // (however it is spaced)
        for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1))
            if (at >= 5 && text.compare(at - 5, 5, "vec4 ") == 0)
                return true;
        return false;
    };
    o.coming.near_ = program(shaders::panel_vert, body.c_str());
    if (gives("beyond"))
        o.coming.far_ = program(shaders::screen_vert, ("#define FAR\n" + body).c_str());
    if (gives("mapped"))
        o.coming.draws = program(shaders::screen_vert, ("#define GROUND\n" + body).c_str());
    o.coming.asked = true;
}

/// Reads it, and shows what was asked for once it is there.
void Renderer::tend(OwnPlace& o)
{
    readOwn(o);
    if (!o.coming.asked || (!patient && !compiled(o.coming)))
        return;
    std::string error;
    for (const GLuint one : { o.coming.near_, o.coming.far_, o.coming.draws })
        if (one != 0)
            settle(one, error);
    while (glGetError() != 0) {} // (what is wrong with it is told: it is not the stage's)
    if (!error.empty()) {
        o.trouble = whatIsWrong(error);
        drop(o.coming);
        takeNote(o.path);
        o.noted = false;
        return;
    }
    drop(o.shown);
    o.shown = o.coming;
    o.coming = {};
    o.shown.made = true;
    layGround(o.shown);
    o.serial = ++ownSerials;
    o.fresh = true;
    o.coarse = 1;
    o.ms = 0.0f;
    o.measured = 0;
    o.trouble.clear();
}

/// Its cost, as it was just measured: what is too much for the card is drawn smaller, then not at all.
void Renderer::weigh(OwnPlace& o, float ms)
{
    o.ms += (o.measured == 0 ? 1.0f : 0.08f) * (ms - o.ms);
    if (++o.measured < kEnough)
        return;
    if (o.noted) { // it is no danger
        takeNote(o.path);
        o.noted = false;
    }
    if (patient || o.ms <= (o.coarse == 3 ? kTooMuch : kMost))
        return;
    if (o.coarse < 3)
        ++o.coarse;
    else
        o.heavy = true;
    o.measured = 0;
}

/// Before it is ever drawn whole: an eighth of its width and height, waited for.
void Renderer::tryOwn(OwnPlace& o)
{
    o.fresh = false;
    GLuint both[2] {};
    glGenQueries(2, both);
    glViewport(0, 0, std::max(1, w / 8), std::max(1, h / 8));
    glQueryCounter(both[0], GL_TIMESTAMP);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glQueryCounter(both[1], GL_TIMESTAMP);
    GLuint64 at[2] {};
    for (int i = 0; i < 2; ++i)
        glGetQueryObjectui64v(both[i], GL_QUERY_RESULT, &at[i]);
    glDeleteQueries(2, both);
    const double whole_ = (double) (at[1] - at[0]) * 64e-6;
    if (!patient && at[1] > at[0] && whole_ > kNever) {
        o.heavy = true;
        o.ms = (float) whole_;
    }
}

const Renderer::OwnPicture* Renderer::ownPicture(const std::string& path)
{
    OwnPicture* found = &ownPictures[0];
    for (OwnPicture& o : ownPictures) {
        if (o.path == path) {
            found = &o;
            break;
        }
        if (o.used < found->used)
            found = &o;
    }
    found->used = ++ownUses;
    if (found->path == path)
        return found->tex != 0 ? found : nullptr;
    if (found->tex != 0)
        glDeleteTextures(1, &found->tex);
    *found = {};
    found->path = path;
    found->used = ownUses;
    // A binary PPM: P6, its width, its height, 255, each apart, then the points, the top row first.
    const std::string bytes = path.empty() ? std::string {} : readWhole(path, 64u + 3u * 4096u * 4096u);
    std::size_t at = 2;
    const auto number = [&] {
        while (at < bytes.size() && (std::isspace((unsigned char) bytes[at]) || bytes[at] == '#'))
            if (bytes[at++] == '#')
                while (at < bytes.size() && bytes[at] != '\n')
                    ++at;
        int v = 0;
        while (at < bytes.size() && std::isdigit((unsigned char) bytes[at]) && v < 100000)
            v = v * 10 + (bytes[at++] - '0');
        return v;
    };
    const bool is = bytes.rfind("P6", 0) == 0;
    const int wide = is ? number() : 0, tall = is ? number() : 0, most = is ? number() : 0;
    ++at;
    if (wide < 1 || tall < 1 || wide > 4096 || tall > 4096 || most != 255 || bytes.size() < at + (std::size_t) wide * (std::size_t) tall * 3)
        return nullptr;
    glGenTextures(1, &found->tex);
    glBindTexture(GL_TEXTURE_2D, found->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint) GL_SRGB8, wide, tall, 0, GL_RGB, GL_UNSIGNED_BYTE, bytes.data() + at);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint) GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint) GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (GLint) GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (GLint) GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D);
    found->shape = (float) wide / (float) tall;
    return found;
}

Renderer::PlaceShaders& Renderer::picturePlace()
{
    if (!pPicturePlace.asked) {
        pPicturePlace.asked = true;
        pPicturePlace.near_ = program(shaders::panel_vert, (std::string(shaders::place_common) + shaders::place_own + shaders::place_picture_frag).c_str());
    }
    if (!pPicturePlace.made) {
        pPicturePlace.made = true;
        settle(pPicturePlace.near_, wrong);
    }
    return pPicturePlace;
}

void Renderer::dress(Look& look)
{
    look.ownPlace = false;
    if (look.tuned.to.place == pf::StageMood::kPicture)
        look.ownPlace = ownPicture(look.tuned.picture) != nullptr;
    else if (look.tuned.to.place == pf::StageMood::kShader && look.tuned.place[0] != 0) {
        OwnPlace& o = ownPlace(look.tuned.place);
        tend(o);
        look.ownPlace = o.shown.near_ != 0 && !o.heavy;
    }
}

std::string Renderer::note(const Look& look) const
{
    if (look.tuned.to.place == pf::StageMood::kPicture)
        return look.ownPlace ? "" : "The mood's picture cannot be read";
    if (look.tuned.to.place != pf::StageMood::kShader)
        return {};
    for (const OwnPlace& o : ownPlaces)
        if (o.path == look.tuned.place && !o.path.empty()) {
            if (!o.trouble.empty())
                return "The mood's place: " + o.trouble;
            char ms[32];
            std::snprintf(ms, sizeof ms, "%.0f ms", (double) o.ms);
            return o.heavy ? "The mood's place is too much for this graphics card (" + std::string(ms) + " a picture): put away"
                   : o.coarse > 1 ? std::string("The mood's place is heavy: drawn at ") + (o.coarse == 2 ? "half" : "a third of") + " its size" : "";
        }
    return "The mood brings no place";
}

bool Renderer::ready(const Worn& worn)
{
    Look l;
    l.mood = (float) (int) worn.mood;
    l.tuned = worn.tuned;
    dress(l);
    if (l.tuned.to.place == pf::StageMood::kShader && !l.ownPlace && l.tuned.place[0] != 0 && ownPlace(l.tuned.place).coming.asked)
        return false; // (what becomes of it is not known yet)
    const int place = placeOf(l);
    return place >= kMoods || ready((Mood) place);
}

void Renderer::keepReady(const Worn& worn)
{
    if (!ready(worn))
        return;
    Look l;
    l.mood = (float) (int) worn.mood;
    l.tuned = worn.tuned;
    dress(l);
    if (const int place = placeOf(l); place != kNoPlace && place < kMoods)
        placeShaders((Mood) place);
}

} // namespace pf::stage
