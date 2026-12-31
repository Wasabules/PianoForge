// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "gl.hpp"
#include "hand_skin.hpp"
#include "mood_turn.hpp"
#include "scene.hpp"
#include "video.hpp"

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pf::stage {

/// Draws a Frame of the scene with OpenGL 4.1, in high range, on the current context. A picture goes through:
/// - the notes flat, in a picture of their own plane, blurred by halves: every polished surface finds the notes'
///   reflection there by meeting that plane, as soft as it is far (no ray traced, no noise);
/// - the notes' light on the keys, with the black keys' shadows, in two small pictures at the keys' height;
/// - the keyboard as the panel mirrors it, at half size;
/// - the panel, the keyboard and the hands of flesh, then the glass notes over a copy of them (what they bend), then the sparks;
/// - the bloom, and the film's curve.
/// A finer picture (a video) is the mean of many drawn at instants, places on the pixel and on the lens a little apart:
/// motion blur, smooth edges, depth of field.
class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /// Asks for the shaders that every picture needs; start() asks if nobody did, waits for them, and makes all the rest. Who would
    /// rather not wait looks at arrived() meanwhile.
    void ask();
    bool arrived() const;
    bool start(std::string& error);
    /// What only some pictures are drawn with. All of it is asked for at once here; in a web page, where it is compiled for each
    /// visitor, when it is first wanted (the living notes alone are a third of the whole: 3.5 s). Whether it is there.
    enum Some : unsigned { someNotes = 1, somePanel = 2, someLiving = 4, someDrawn = 8, someGlassHands = 16, someFlesh = 32, someTiles = 64, someLanes = 128 };
    bool has(unsigned some);
    /// The hands of flesh a quarter as fine (HandScan::lighter), for a card that does not follow.
    bool lighterHands = false;
    /// `smoothing`: as pf::StageLook's. Several points a pixel tell the outlines apart; from 3 on each of them is drawn whole,
    /// so that a line of light thinner than a pixel no longer crawls: as many times the card's work on what is drawn.
    bool resize(int width, int height, float smoothing, std::string& error);

    struct Quality {
        int samples = 1;         // pictures averaged into one
        double shutter = 0.0;    // seconds the shutter stays open
        float aperture = 0.0f;   // the lens's radius, in keys
    };
    /// Whether a mood can come without a wait (its shaders are asked for if they were not); and one that must be able to at any
    /// time, made as soon as it is ready.
    bool ready(Mood mood);
    bool ready(const Worn& worn);
    void keepReady(const Worn& worn);
    /// Whether the picture or the place that the look's mood brings can be shown, said in the look (Look::ownPlace) before a scene is
    /// built of it: its file read again if it was written since (own_place.cpp).
    void dress(Look& look);
    /// What there is to say of it: what is wrong with it, or that it is too heavy.
    std::string note(const Look& look) const;
    bool patient = false; ///< a video waits for its pictures: no place is too heavy

    /// Draws the picture at `now`; `build` fills the scene at an instant in a look (called once a sample). On the way from
    /// another mood (`former`, its look; `progress` under 1), both are drawn, and the new one rises over the old one: twice the work,
    /// for the time it takes.
    void draw(const std::function<void(Frame&, double, const Look&)>& build, double now, const Look& look, const Camera& camera, const Quality& quality,
              const Look* former = nullptr, float progress = 1.0f);

    /// The picture's bytes, BGRA (premultiplied when transparent), its top row first, width x height x 4: asked for now, had at a
    /// later call (the card is not waited for). `finish`: all that was asked for, now.
    void request();
    bool fetch(std::uint8_t* pixels, bool finish);
    /// In a web page: the picture on its canvas (renderer_web.cpp).
    void show();

    /// Milliseconds of the graphics card for the last picture measured (0: none yet).
    double cardMs() const noexcept { return lastMs; }
    /// What was wrong with a place's shaders, if anything ever was (it is then not drawn).
    const std::string& trouble() const noexcept { return wrong; }
    int width() const noexcept { return w; }
    int height() const noexcept { return h; }

private:
    struct Target { GLuint fbo = 0, tex = 0; int w = 0, h = 0; };
    struct Pending { GLuint buffer = 0; GLsync fence = nullptr; };
    bool target(Target& t, int width, int height, GLenum format, bool mips, std::string& error);
    void drop(Target& t);
    void dropSized();
    GLuint program(const char* vertex, const char* fragment);
    void settle(GLuint p, std::string& error);
    void use(GLuint p);
    void image(GLuint p, const char* name, int unit, GLuint texture, GLenum kind = GL_TEXTURE_2D);
    void boxes(const std::vector<Box>& list, bool flat);
    void flesh(const Frame& frame, int mirror);
    void shareAir(const Frame& frame, Mood mood, const Camera& camera);
    /// What draws a mood's place: itself; what is far away in it, seen all around (kept for a while); its ground, once.
    struct PlaceShaders { bool asked = false, made = false; GLuint near_ = 0, far_ = 0, draws = 0; Target ground; };
    bool compilesAside = false;
    std::string wrong;
    void prepare(Mood mood);
    bool compiled(const PlaceShaders& p) const;
    bool compiled(GLuint one) const;
    void want(unsigned some);
    void layGround(PlaceShaders& p);
    void drop(PlaceShaders& p);
    PlaceShaders& placeShaders(Mood mood);
    /// The far away of a place, in a picture that covers more than the window: drawn again strip by strip behind the one that is
    /// seen, since clouds and mountains hardly move in half a second.
    struct FarAway {
        int mood = -1; ///< (or a place that a mood brings: past them)
        Target seen, next;
        double from = -1e9; ///< the instant that `next` is drawn at
        int strips = 0;     ///< how many of them are drawn
        std::array<float, 4> range {};
        std::vector<unsigned char> frame, place; ///< the frame and the place as they were then
        std::uint64_t used = 0;
    };
    FarAway& farAway(int mood, double now, double pace, PlaceShaders& with, const void* frame, std::size_t frameSize, const void* place, std::size_t placeSize, std::array<float, 4> range);
    void drawPlace(const Frame& frame, const Look& look, double now, const Camera& camera, const void* shared, std::size_t size);
    /// A place that a mood brings (own_place.cpp): what is drawn, what was written since and is being compiled, what it costs.
    struct OwnPlace {
        std::string path, trouble;
        std::filesystem::file_time_type written {};
        std::chrono::steady_clock::time_point looked {};
        PlaceShaders shown, coming;
        std::uint64_t mark = 0, used = 0;
        int serial = 0, coarse = 1, measured = 0; ///< coarse: drawn at one over this of its size
        float ms = 0.0f;
        bool noted = false, fresh = false, heavy = false;
    };
    struct OwnPicture { std::string path; GLuint tex = 0; float shape = 0.0f; std::uint64_t used = 0; };
    std::array<OwnPlace, 3> ownPlaces; // the mood shown, the one it leaves, the one that may take over
    std::array<OwnPicture, 3> ownPictures;
    /// One's video: read by FFmpeg beside, its newest picture kept here.
    struct OwnVideo {
        std::string path;
        std::unique_ptr<Video> video;
        GLuint tex = 0;
        float shape = 0.0f;
        double at = 0.0, clock = -1.0; ///< where it is, going by itself, and when that was
        std::chrono::steady_clock::time_point used {};
    };
    std::array<OwnVideo, 2> ownVideos;
    double musicSeen = 0.0, clockSeen = 0.0; ///< as the last look had them
    PlaceShaders pPicturePlace;
    std::uint64_t ownUses = 0;
    int ownSerials = 0;
    GLuint ownTimes[4][2] {};
    unsigned ownTimed = 0;
    int ownTimedFor = 0; // (its serial and how coarse: what was measured of another says nothing)
    OwnPlace& ownPlace(const std::string& path);
    const OwnPicture* ownPicture(const std::string& path);
    OwnVideo* ownVideo(const std::string& path);
    void play(OwnVideo& o, const Look& look);
    void drop(OwnVideo& o);
    PlaceShaders& picturePlace();
    void readOwn(OwnPlace& o);
    void tend(OwnPlace& o);
    void tryOwn(OwnPlace& o);
    void weigh(OwnPlace& o, float ms);
    void forget(OwnPlace& o);
    void scene(const Frame& frame, double now, const Look& look, const Camera& camera, float jx, float jy, float lx, float ly);

    int w = 0, h = 0;
    GLuint pKeys = 0, pPanel = 0, pNote = 0, pLiving = 0, pDrawn = 0, pTile = 0, pLanes = 0, pFlat = 0, pKeyLight = 0, pSprite = 0, pResolve = 0, pDown = 0, pUp = 0, pFinal = 0, pTurn = 0, pHand = 0, pHandShade = 0, pSkin = 0, pAir = 0, pWaves = 0, pWindow = 0, pOutline = 0;
    std::array<PlaceShaders, (std::size_t) kMoods> pPlaces {}; // each mood's, made when it is first seen
    std::array<FarAway, 2> far_ {}; // two: a mood turns into another
    std::uint64_t placesDrawn = 0;
    GLuint meshVao = 0, meshBuffer = 0, meshIndex = 0, instances = 0, spriteVao = 0, spriteBuffer = 0, emptyVao = 0, frameBlock = 0, lightBlock = 0, handBlock = 0, skinVao = 0, skinBuffer = 0, skinIndex = 0, skinBlock = 0, waveBlock = 0, placeBlock = 0;
    HandScan scan;
    int meshCount = 0, lighterCount = 0;
    GLuint msFbo = 0, msColour = 0, msDepth = 0, mirrorDepth = 0;
    Target flat, mirrorKeys, opaque, picture, sum, output, before, turned, place, placeOnce, distant, placeSoft; // place: what is behind the piano; placeOnce: the same before its outlines are smoothed; placeSoft: at half its size, out of focus
    GLuint keyLightFbo = 0, keyLight[2] {}, handShadeFbo = 0, handShade[2] {}, airFbo = 0, air[2] {}, cloud = 0;
    std::array<float, 4> airReach {}; // where there is any wave: from left to right, from low to high
    std::vector<Target> bloom;
    int samples = 0;     // points a pixel
    bool whole = false;  // each of them drawn
    static constexpr int kLightWidth = 768, kLightDepth = 48, kAirWidth = 1024, kAirHeight = 256;
#if defined(__EMSCRIPTEN__) // (half as fine each way for visitors' cards: whole, an integrated one took 25 ms for it alone)
    static constexpr int kShadeWidth = 768, kShadeDepth = 96;
#else
    static constexpr int kShadeWidth = 1536, kShadeDepth = 192;
#endif
    unsigned there = 0; // Some, waited for
    std::vector<Pending> pending; // a ring of three
    std::size_t asked = 0, had = 0;
    GLuint queries[4] {};
    unsigned queryAt = 0;
    double lastMs = 0.0;
    Frame frame;
};

} // namespace pf::stage
