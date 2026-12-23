// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Moods.h"

#include <algorithm>
#include <cstring>

namespace pf::app {

namespace {

constexpr int kMostText = 64 * 1024, kMostPicture = 24 * 1024 * 1024, kWidest = 2560;

const char* const kStageNames[] = { "Glass", "Water", "Fire", "Nature", "Cosmos", "Storm", "Ice and snow", "Liquid gold", "Liquid neon", "Cherry blossom",
                                    "Summer sky", "Festival", "Comet", "Tide", "Magic", "Aura", "Concert" };
static_assert(std::size(kStageNames) == (std::size_t) pf::kStageMoods);

juce::String tunedKey(const juce::String& key) { return "stageMoodTuned." + key; }

std::uint32_t idOf(const juce::String& key)
{
    std::uint32_t h = 2166136261u;
    for (const char* c = key.toRawUTF8(); *c != 0; ++c)
        h = (h ^ (unsigned char) *c) * 16777619u;
    return h == 0 ? 1u : h;
}

juce::String text(const std::string& s) { return juce::String::fromUTF8(s.data(), (int) s.size()); }

/// The picture beside a mood.txt, if there is one.
juce::File pictureIn(const juce::File& folder)
{
    for (const char* name : { "picture.jpg", "picture.png" })
        if (const auto f = folder.getChildFile(name); f.existsAsFile())
            return f;
    return {};
}

/// How wide and tall a PNG or a JPEG says it is, and (JPEG) how the camera was held: 1 upright, 2 to 8 as Exif has it.
bool sizeOf(const juce::MemoryBlock& data, int& wide, int& tall, int& held)
{
    const auto* d = static_cast<const std::uint8_t*>(data.getData());
    const std::size_t n = data.getSize();
    const auto big = [d](std::size_t at, int bytes) { std::uint32_t v = 0; for (int i = 0; i < bytes; ++i) v = v << 8 | d[at + (std::size_t) i]; return v; };
    held = 1;
    if (n > 24 && std::memcmp(d, "\x89PNG\r\n\x1a\n", 8) == 0 && std::memcmp(d + 12, "IHDR", 4) == 0) {
        wide = (int) std::min(big(16, 4), 1u << 30);
        tall = (int) std::min(big(20, 4), 1u << 30);
        return true;
    }
    if (n < 4 || d[0] != 0xff || d[1] != 0xd8)
        return false;
    for (std::size_t at = 2; at + 9 < n;) {
        if (d[at] != 0xff)
            return false;
        const std::uint8_t mark = d[at + 1];
        if (mark == 0xff || mark == 0x01 || (mark >= 0xd0 && mark <= 0xd7)) {
            at += mark == 0xff ? 1 : 2;
            continue;
        }
        const std::size_t length = big(at + 2, 2);
        if (mark >= 0xc0 && mark <= 0xcf && mark != 0xc4 && mark != 0xc8 && mark != 0xcc) {
            tall = (int) big(at + 5, 2);
            wide = (int) big(at + 7, 2);
            return true;
        }
        if (mark == 0xe1 && length > 16 && at + 2 + length <= n && std::memcmp(d + at + 4, "Exif\0\0", 6) == 0) { // a small TIFF: the tag 0x112 of its first table
            const std::size_t tiff = at + 10, end = at + 2 + length;
            const bool little = d[tiff] == 'I';
            const auto number = [&](std::size_t p, int bytes) { std::uint32_t v = 0; for (int i = 0; i < bytes && p + (std::size_t) i < end; ++i) v |= (std::uint32_t) d[p + (std::size_t) i] << 8 * (little ? i : bytes - 1 - i); return v; };
            const std::size_t table = tiff + number(tiff + 4, 4);
            for (std::uint32_t i = 0, entries = table + 2 < end ? number(table, 2) : 0; i < entries && table + 14 + 12 * i <= end; ++i)
                if (number(table + 2 + 12 * i, 2) == 0x112)
                    held = juce::jlimit(1, 8, (int) number(table + 10 + 12 * i, 2));
        }
        if (mark == 0xda || length < 2)
            return false;
        at += 2 + length;
    }
    return false;
}

/// Whether a JPEG says more than its picture: any segment of an application but JFIF's own (Exif, XMP: the telephone, the hour,
/// the place), or a comment.
bool saysMore(const juce::MemoryBlock& data)
{
    const auto* d = static_cast<const std::uint8_t*>(data.getData());
    const std::size_t n = data.getSize();
    for (std::size_t i = 2; i + 4 <= n;) {
        if (d[i] != 0xff)
            return true; // (not as it should be: written again)
        const int kind = d[i + 1];
        if (kind == 0xda) // the picture itself
            return false;
        if ((kind >= 0xe1 && kind <= 0xef) || kind == 0xfe)
            return true;
        i += 2 + (std::size_t) d[i + 2] * 256 + d[i + 3];
    }
    return true;
}

juce::Image upright(const juce::Image& as, int held)
{
    if (held <= 1)
        return as;
    const float w = (float) as.getWidth(), h = (float) as.getHeight();
    const bool turned = held >= 5;
    juce::Image out(juce::Image::RGB, turned ? as.getHeight() : as.getWidth(), turned ? as.getWidth() : as.getHeight(), false, juce::SoftwareImageType());
    const juce::AffineTransform to[] = { {},
                                         { -1, 0, w, 0, 1, 0 }, { -1, 0, w, 0, -1, h }, { 1, 0, 0, 0, -1, h },
                                         { 0, 1, 0, 1, 0, 0 }, { 0, -1, h, 1, 0, 0 }, { 0, -1, h, -1, 0, w }, { 0, 1, 0, -1, 0, w } };
    juce::Graphics g(out);
    g.drawImageTransformed(as, to[held - 1]);
    return out;
}

/// What the stage reads: a binary PPM.
bool writePlain(const juce::Image& picture, const juce::File& file)
{
    const auto image = picture.convertedToFormat(juce::Image::RGB);
    const juce::Image::BitmapData data(image, juce::Image::BitmapData::readOnly);
    juce::MemoryOutputStream out;
    out << "P6\n" << data.width << " " << data.height << "\n255\n";
    std::vector<std::uint8_t> row((std::size_t) data.width * 3);
    for (int y = 0; y < data.height; ++y) {
        for (int x = 0; x < data.width; ++x) {
            const auto c = data.getPixelColour(x, y);
            row[(std::size_t) x * 3] = c.getRed();
            row[(std::size_t) x * 3 + 1] = c.getGreen();
            row[(std::size_t) x * 3 + 2] = c.getBlue();
        }
        out.write(row.data(), row.size());
    }
    file.getParentDirectory().createDirectory();
    return file.replaceWithData(out.getData(), out.getDataSize());
}

constexpr const char* kFirstPlace = R"(// The place behind the piano: called for each of its points, many times a second, by the graphics card (GLSL).
// Save this file and the 3D piano shows it at once; what is wrong with it is said under the picture, with its line.
//
//   q            where the point is: x from the middle, y from 0 at the foot to 1 at the top
//   time()       seconds
//   played()     how much is being played, 0 to 1
//   strike(0..7) the last notes, the newest first: .x (as q.x), .age (seconds), .force (0: none), .colour, .lot (0 to 1, drawn by lot)
//   noise(p)     a cloud: four numbers of 0 to 1 at a point of space, soft from one to the next
//   pictureAt(q) the mood's picture, if it brings one
//
// All the rest, and a whole example: moods/README.md of PianoForge.

vec3 place()
{
	// A sky that breathes with the music...
	vec3 c = mix(vec3(0.10, 0.05, 0.20), vec3(0.01, 0.02, 0.06), q.y) * (1.0 + 2.0 * played());
	c += vec3(0.10, 0.20, 0.30) * pow(noise(vec3(q * 0.6, 0.02 * time())).r, 3.0);

	// ...and a light for each of the last notes, which rises and goes out.
	for (int i = 0; i < kStrikes; i++) {
		Strike s = strike(i);
		vec2 at = q - vec2(s.x, 0.15 * s.age);
		c += s.colour * s.force * exp(-1.2 * s.age) * 0.004 / (dot(at, at) + 0.004);
	}
	return c;
}
)";

} // namespace

Moods::Moods(juce::PropertiesFile& s) : settings(s) { rescan(); }

juce::File Moods::ownFolder(const juce::PropertiesFile& s) { return s.getFile().getSiblingFile("Moods"); }

juce::File Moods::galleryFolder()
{
    const auto here = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const auto is = [](const juce::File& f) { return f.getChildFile("rainy-window/mood.txt").existsAsFile(); };
    for (const auto& f : { here.getChildFile("moods"), here.getSiblingFile("share").getChildFile("pianoforge/moods"), here.getSiblingFile("Resources").getChildFile("moods") })
        if (is(f))
            return f;
    auto up = here; // a build folder: the repository's, a few levels up
    for (int i = 0; i < 10 && up.exists(); ++i, up = up.getParentDirectory())
        if (is(up.getChildFile("moods")))
            return up.getChildFile("moods");
    return {};
}

void Moods::readFolder(const juce::File& folder, StageMoodEntry::From from)
{
    const auto file = folder.getChildFile("mood.txt");
    if (!file.existsAsFile() || file.getSize() > kMostText)
        return;
    pf::StageMoodFile read;
    std::string error;
    if (!pf::moodFrom(file.loadFileAsString().toStdString(), read, error))
        return;
    StageMoodEntry e;
    e.from = from;
    e.key = (from == StageMoodEntry::From::own ? "own/" : "gallery/") + folder.getFileName();
    e.name = read.name.empty() ? folder.getFileName() : text(read.name);
    e.author = text(read.author);
    e.licence = text(read.licence);
    e.about = text(read.about);
    e.base = read.base;
    e.made = read.to;
    if (from == StageMoodEntry::From::own)
        e.video = text(read.video);
    else if (e.made.place == pf::StageMood::kVideo)
        e.made.place = -1.0f;
    e.folder = folder;
    e.id = idOf(e.key);
    written[e.key] = file.getLastModificationTime();
    list.push_back(std::move(e));
}

void Moods::rescan()
{
    flush();
    list.clear();
    for (int m = 0; m < pf::kStageMoods; ++m) {
        StageMoodEntry e;
        e.key = pf::kStageMoodNames[m];
        e.name = kStageNames[m];
        e.base = m;
        list.push_back(std::move(e));
    }
    for (const auto from : { StageMoodEntry::From::gallery, StageMoodEntry::From::own }) {
        const auto folder = from == StageMoodEntry::From::own ? ownFolder(settings) : galleryFolder();
        if (!folder.isDirectory())
            continue;
        const auto first = (std::ptrdiff_t) list.size();
        for (const auto& f : folder.findChildFiles(juce::File::findDirectories, false))
            if (!f.getFileName().startsWithChar('.'))
                readFolder(f, from);
        std::sort(list.begin() + first, list.end(), [](const auto& a, const auto& b) { return a.name.compareNatural(b.name) < 0; });
    }
}

const StageMoodEntry* Moods::find(const juce::String& key) const
{
    const auto at = std::find_if(list.begin(), list.end(), [&](const auto& e) { return e.key == key; });
    return at != list.end() ? &*at : nullptr;
}

StageMoodEntry* Moods::own(const juce::String& key)
{
    const auto at = std::find_if(list.begin(), list.end(), [&](const auto& e) { return e.key == key && e.from == StageMoodEntry::From::own; });
    return at != list.end() ? &*at : nullptr;
}

pf::StageMood Moods::numbers(const StageMoodEntry& e) const
{
    if (e.from == StageMoodEntry::From::own || !settings.containsKey(tunedKey(e.key)))
        return e.made;
    pf::StageMood to;
    return pf::numbersFrom(settings.getValue(tunedKey(e.key)).toStdString(), to) ? to : e.made;
}

bool Moods::tuned(const StageMoodEntry& e) const { return !(numbers(e) == (e.from == StageMoodEntry::From::own ? pf::StageMood {} : e.made)); }

void Moods::tune(const juce::String& key, const pf::StageMood& to)
{
    if (auto* mine = own(key)) {
        mine->made = to;
        unwritten.addIfNotAlreadyThere(key);
        tunedAt = juce::Time::getMillisecondCounter();
    } else if (const auto* e = find(key)) {
        if (to == e->made)
            settings.removeValue(tunedKey(key));
        else
            settings.setValue(tunedKey(key), juce::String(pf::textOf(to)));
    }
}

void Moods::reset(const juce::String& key)
{
    if (const auto* e = find(key)) {
        auto as = e->made;
        if (e->from == StageMoodEntry::From::own) {
            const float place = as.place;
            as = {};
            if (place >= pf::StageMood::kPicture)
                as.place = place;
        }
        tune(key, as);
    }
}

pf::StageMoodTuned Moods::forStage(const StageMoodEntry& e) const
{
    pf::StageMoodTuned t;
    t.id = e.id;
    t.to = numbers(e);
    const auto put = [](const juce::File& file, char (&to)[sizeof t.place]) {
        if (const auto path = file.getFullPathName(); file != juce::File() && path.getNumBytesAsUTF8() < sizeof to)
            path.copyToUTF8(to, sizeof to);
    };
    if (e.folder != juce::File() && t.to.place >= pf::StageMood::kPicture) {
        if (const auto place = e.folder.getChildFile("place.glsl"); t.to.place == pf::StageMood::kShader && place.existsAsFile())
            put(place, t.place);
        put(t.to.place == pf::StageMood::kVideo ? (juce::File::isAbsolutePath(e.video) ? juce::File(e.video) : juce::File()) : shownPicture(e), t.picture);
    }
    return t;
}

juce::Image Moods::readPicture(const juce::File& file, juce::String& error)
{
    juce::MemoryBlock data;
    int wide = 0, tall = 0, held = 1;
    if (file.getSize() > kMostPicture || !file.loadFileAsData(data)) {
        error = file.getSize() > kMostPicture ? "This picture's file is too large (24 MB at most)" : "This picture cannot be read";
        return {};
    }
    if (!sizeOf(data, wide, tall, held)) {
        error = "This is neither a JPEG nor a PNG picture";
        return {};
    }
    if (wide < 16 || tall < 16 || wide > 16384 || tall > 16384 || (juce::int64) wide * tall > 80'000'000) {
        error = "This picture is too " + juce::String(wide < 16 || tall < 16 ? "small" : "large") + ": " + juce::String(wide) + " x " + juce::String(tall);
        return {};
    }
    auto image = juce::ImageFileFormat::loadFrom(data.getData(), data.getSize());
    if (!image.isValid()) {
        error = "This picture cannot be read";
        return {};
    }
    if (const int most = std::max(image.getWidth(), image.getHeight()); most > kWidest)
        image = image.rescaled(std::max(1, image.getWidth() * kWidest / most), std::max(1, image.getHeight() * kWidest / most), juce::Graphics::highResamplingQuality);
    if (image.hasAlphaChannel()) { // on black
        juce::Image over(juce::Image::RGB, image.getWidth(), image.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics(over).drawImageAt(image, 0, 0);
        image = over;
    }
    return upright(image, held);
}

/// The stage reads only the plainest of pictures: it is made of the mood's once, and kept with the settings.
juce::File Moods::shownPicture(const StageMoodEntry& e) const
{
    const auto from = pictureIn(e.folder);
    if (from == juce::File())
        return {};
    const auto stamp = e.key + juce::String(from.getSize()) + "/" + juce::String(from.getLastModificationTime().toMilliseconds());
    if (const auto known = pictures.find(stamp); known != pictures.end())
        return known->second;
    const auto kept = ownFolder(settings).getChildFile(".shown"), file = kept.getChildFile(juce::String::toHexString((juce::int64) stamp.hashCode64()) + ".ppm");
    juce::String error;
    bool there = file.existsAsFile();
    if (!there) {
        auto old = kept.findChildFiles(juce::File::findFiles, false, "*.ppm"); // (a few megabytes each: the last ones)
        std::sort(old.begin(), old.end(), [](const auto& a, const auto& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
        for (int i = 11; i < old.size(); ++i)
            old[i].deleteFile();
        const auto image = readPicture(from, error);
        there = image.isValid() && writePlain(image, file);
    }
    return pictures[stamp] = there ? file : juce::File();
}

pf::StageMoodFile Moods::fileOf(const StageMoodEntry& e)
{
    pf::StageMoodFile f;
    f.name = e.name.toStdString();
    f.author = e.author.toStdString();
    f.licence = e.licence.toStdString();
    f.about = e.about.toStdString();
    f.video = e.video.toStdString();
    f.base = e.base;
    f.to = e.made;
    return f;
}

void Moods::flush()
{
    for (const auto& key : std::exchange(unwritten, {}))
        if (const auto* e = own(key)) {
            const auto file = e->folder.getChildFile("mood.txt");
            file.replaceWithText(juce::String::fromUTF8(pf::textOf(fileOf(*e)).c_str()), false, false, "\n");
            written[key] = file.getLastModificationTime();
        }
}

bool Moods::poll(const juce::StringArray& current)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (!unwritten.isEmpty()) {
        if (now - tunedAt > 400)
            flush();
        return false;
    }
    if (now - lookedAt < 500)
        return false;
    lookedAt = now;
    bool changed = false;
    for (const auto& key : current)
        if (auto* e = own(key)) {
            const auto file = e->folder.getChildFile("mood.txt");
            const auto when = file.getLastModificationTime();
            if (!file.existsAsFile() || when == written[key])
                continue;
            written[key] = when;
            pf::StageMoodFile read;
            std::string error;
            if (file.getSize() <= kMostText && pf::moodFrom(file.loadFileAsString().toStdString(), read, error)) {
                e->made = read.to;
                e->base = read.base;
                e->name = read.name.empty() ? e->name : text(read.name);
                e->author = text(read.author);
                e->licence = text(read.licence);
                e->about = text(read.about);
                e->video = text(read.video);
                changed = true;
            }
        }
    return changed;
}

juce::File Moods::newFolder(const juce::String& name) const
{
    auto plain = juce::File::createLegalFileName(name.trim().toLowerCase()).replaceCharacter(' ', '-').trimCharactersAtStart(".-").substring(0, 48);
    if (plain.isEmpty())
        plain = "mood";
    const auto in = ownFolder(settings);
    auto folder = in.getChildFile(plain);
    for (int i = 2; folder.exists(); ++i)
        folder = in.getChildFile(plain + "-" + juce::String(i));
    return folder;
}

juce::String Moods::freeName(const juce::String& name) const
{
    const auto wanted = name.trim().substring(0, 60).trim();
    const auto taken = [this](const juce::String& n) { return std::any_of(list.begin(), list.end(), [&](const auto& e) { return e.name.equalsIgnoreCase(n); }); };
    auto n = wanted.isEmpty() ? juce::String("My mood") : wanted;
    for (int i = 2; taken(n); ++i)
        n = (wanted.isEmpty() ? juce::String("My mood") : wanted) + " " + juce::String(i);
    return n;
}

juce::String Moods::saveAs(const juce::String& key, const juce::String& name, juce::String& newKey)
{
    const auto* from = find(key);
    if (from == nullptr)
        return "This mood is no longer there";
    StageMoodParcel parcel;
    parcel.file = fileOf(*from);
    parcel.file.to = numbers(*from);
    parcel.file.name = name.toStdString();
    if (from->from == StageMoodEntry::From::stage)
        parcel.file.author = parcel.file.licence = parcel.file.about = {};
    if (from->folder != juce::File()) {
        const auto picture = pictureIn(from->folder), place = from->folder.getChildFile("place.glsl");
        if (picture != juce::File() && picture.loadFileAsData(parcel.picture))
            parcel.pictureName = picture.getFileName();
        if (place.existsAsFile() && place.getSize() <= kMostText)
            parcel.place = place.loadFileAsString();
    }
    return add(parcel, true, newKey);
}

juce::String Moods::add(const StageMoodParcel& parcel, bool withPlace, juce::String& newKey)
{
    auto file = parcel.file;
    file.name = freeName(text(file.name)).toStdString();
    if (file.to.place == pf::StageMood::kShader && (!withPlace || parcel.place.isEmpty()))
        file.to.place = -1.0f;
    if ((file.to.place == pf::StageMood::kPicture && parcel.picture.isEmpty()) || (file.to.place == pf::StageMood::kVideo && file.video.empty()))
        file.to.place = -1.0f;
    const auto folder = newFolder(text(file.name));
    if (const auto made = folder.createDirectory(); made.failed())
        return "The mood cannot be written: " + made.getErrorMessage();
    bool whole = folder.getChildFile("mood.txt").replaceWithText(juce::String::fromUTF8(pf::textOf(file).c_str()), false, false, "\n");
    if (parcel.pictureName.isNotEmpty() && !parcel.picture.isEmpty())
        whole = folder.getChildFile(parcel.pictureName).replaceWithData(parcel.picture.getData(), parcel.picture.getSize()) && whole;
    if (withPlace && parcel.place.isNotEmpty())
        whole = folder.getChildFile("place.glsl").replaceWithText(parcel.place, false, false, "\n") && whole;
    if (!whole) {
        folder.deleteRecursively(); // (made just above)
        return "The mood cannot be written in " + folder.getParentDirectory().getFullPathName();
    }
    newKey = "own/" + folder.getFileName();
    rescan();
    return find(newKey) != nullptr ? juce::String() : juce::String("The mood cannot be read again");
}

juce::String Moods::describe(const juce::String& key, const juce::String& name, const juce::String& author, const juce::String& licence, const juce::String& about)
{
    auto* e = own(key);
    if (e == nullptr)
        return "This mood is not one of yours";
    if (!name.trim().equalsIgnoreCase(e->name))
        e->name = freeName(name);
    else if (name.trim().isNotEmpty())
        e->name = name.trim();
    e->author = author.trim().substring(0, 80);
    e->licence = licence.trim().substring(0, 40);
    e->about = about.trim().replaceCharacters("\r\n", "  ").substring(0, 300);
    unwritten.addIfNotAlreadyThere(key);
    rescan(); // (writes it, and puts it where its name goes)
    return {};
}

bool Moods::remove(const juce::String& key)
{
    const auto* e = own(key);
    if (e == nullptr)
        return false;
    const auto folder = e->folder;
    unwritten.removeString(key);
    if (!folder.moveToTrash())
        return false;
    rescan();
    return true;
}

juce::String Moods::setPicture(const juce::String& key, const juce::File& picture)
{
    auto* e = own(key);
    if (e == nullptr)
        return "This mood is not one of yours";
    juce::String error;
    const auto image = readPicture(picture, error);
    if (!image.isValid())
        return error;
    // Written again, smaller if it was large: what a telephone hides in its photographs, where they were taken first of all, does
    // not go with a mood that is sent.
    juce::MemoryOutputStream out;
    juce::JPEGImageFormat jpeg;
    jpeg.setQuality(0.9f);
    if (!jpeg.writeImageToStream(image, out) || !e->folder.getChildFile("picture.jpg").replaceWithData(out.getData(), out.getDataSize()))
        return "The picture cannot be written in " + e->folder.getFullPathName();
    e->folder.getChildFile("picture.png").deleteFile();
    return {};
}

juce::String Moods::setVideo(const juce::String& key, const juce::File& video)
{
    auto* e = own(key);
    if (e == nullptr)
        return "This mood is not one of yours";
    const auto path = video.getFullPathName();
    if (path.getNumBytesAsUTF8() >= sizeof(pf::StageMoodTuned::picture) || path.containsAnyOf("\r\n\t"))
        return "The name of this video, with its folders, is too long, or has something odd in it: put it elsewhere";
    e->video = path;
    unwritten.addIfNotAlreadyThere(key);
    tunedAt = juce::Time::getMillisecondCounter();
    return {};
}

juce::String Moods::startPlace(const juce::String& key)
{
    const auto* e = own(key);
    if (e == nullptr)
        return "This mood is not one of yours";
    const auto file = e->folder.getChildFile("place.glsl");
    return file.existsAsFile() || file.replaceWithText(kFirstPlace, false, false, "\n") ? juce::String() : "The place cannot be written in " + e->folder.getFullPathName();
}

juce::String Moods::exportTo(const juce::String& key, const juce::File& file) const
{
    const auto* e = find(key);
    if (e == nullptr)
        return "This mood is no longer there";
    auto as = fileOf(*e);
    as.to = numbers(*e);
    as.video.clear();
    if (as.to.place == pf::StageMood::kVideo)
        as.to.place = -1.0f;
    juce::ZipFile::Builder zip;
    const auto now = juce::Time::getCurrentTime();
    const auto put = [&](const void* data, std::size_t size, const char* name) { zip.addEntry(new juce::MemoryInputStream(data, size, true), 9, name, now); };
    const auto words = pf::textOf(as);
    put(words.data(), words.size(), "mood.txt");
    if (e->folder != juce::File()) {
        juce::MemoryBlock data;
        if (const auto picture = pictureIn(e->folder); picture != juce::File() && picture.loadFileAsData(data)) {
            // One that was put in the folder by hand may say where it was taken: only its points are sent.
            const bool png = picture.hasFileExtension("png");
            if (png || saysMore(data)) {
                juce::String wrong;
                const auto image = readPicture(picture, wrong);
                juce::MemoryOutputStream again;
                juce::JPEGImageFormat jpeg;
                jpeg.setQuality(0.9f);
                if (!image.isValid() || !(png ? juce::PNGImageFormat().writeImageToStream(image, again) : jpeg.writeImageToStream(image, again)))
                    return "This mood's picture cannot be sent. " + wrong;
                data = again.getMemoryBlock();
            }
            put(data.getData(), data.getSize(), png ? "picture.png" : "picture.jpg");
        }
        data.reset();
        if (const auto place = e->folder.getChildFile("place.glsl"); place.existsAsFile() && place.loadFileAsData(data))
            put(data.getData(), data.getSize(), "place.glsl");
    }
    juce::MemoryOutputStream out;
    return zip.writeToStream(out, nullptr) && file.replaceWithData(out.getData(), out.getDataSize()) ? juce::String() : "The file cannot be written: " + file.getFullPathName();
}

juce::String Moods::open(const juce::File& file, StageMoodParcel& out)
{
    out = {};
    if (!file.existsAsFile() || file.getSize() > kMostPicture + 1024 * 1024)
        return "This file is too large for a mood, or is not there";
    juce::ZipFile zip(file);
    const auto read = [&](const char* name, int most, juce::MemoryBlock& into) { // (by its name alone, whatever the folder it says it is in)
        for (int i = 0; i < std::min(zip.getNumEntries(), 64); ++i) {
            const auto* entry = zip.getEntry(i);
            if (entry == nullptr || entry->isSymbolicLink || entry->filename.replaceCharacter('\\', '/').fromLastOccurrenceOf("/", false, false) != name)
                continue;
            const std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(i));
            into.reset();
            return in != nullptr && in->readIntoMemoryBlock(into, most + 1) > 0 && into.getSize() <= (std::size_t) most; // (what it says of its size is not believed)
        }
        return false;
    };
    juce::MemoryBlock words, place;
    std::string error;
    if (!read("mood.txt", kMostText, words))
        return "This is not a mood of the 3D piano: there is no mood.txt in it";
    if (!pf::moodFrom(std::string(static_cast<const char*>(words.getData()), words.getSize()), out.file, error))
        return "This mood cannot be read: " + juce::String(error);
    out.file.video.clear(); // (nobody says from elsewhere which file of this computer is to be read)
    if (out.file.to.place == pf::StageMood::kVideo)
        out.file.to.place = -1.0f;
    for (const char* name : { "picture.jpg", "picture.png" })
        if (out.pictureName.isEmpty() && read(name, kMostPicture, out.picture)) {
            const juce::TemporaryFile kept(".picture");
            juce::String wrong;
            if (!kept.getFile().replaceWithData(out.picture.getData(), out.picture.getSize()) || !readPicture(kept.getFile(), wrong).isValid())
                return "This mood's picture cannot be used. " + wrong;
            out.pictureName = name;
        }
    if (read("place.glsl", kMostText, place)) {
        const std::string glsl(static_cast<const char*>(place.getData()), place.getSize());
        if (const auto trouble = pf::troubleInPlace(glsl); !trouble.empty())
            return "This mood's place cannot be used: " + juce::String(trouble);
        out.place = text(glsl);
    }
    return {};
}

} // namespace pf::app
