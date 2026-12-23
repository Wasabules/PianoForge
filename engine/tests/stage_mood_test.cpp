// SPDX-License-Identifier: AGPL-3.0-or-later

// The moods people make: what a mood.txt says is read and written back the same, whatever it says is held within its limits,
// and those that come with PianoForge (moods/) are understood to the last line.
#include "pianoforge/stage_mood.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace {

int failures = 0;
void check(bool ok, const std::string& what)
{
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

std::string whole(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(in), {} };
}

} // namespace

int main()
{
    using namespace pf;

    { // the table
        std::set<std::string> keys;
        bool within = true;
        const StageMood as;
        for (const StageMoodNumber& n : kStageMoodNumbers) {
            keys.insert(n.key);
            within = within && n.low < n.high && as.*n.of >= n.low && as.*n.of <= n.high;
        }
        check(keys.size() == std::size(kStageMoodNumbers), "each number has a name of its own");
        check(within, "and starts within its limits");
        check(textOf(as).empty(), "a mood as it is made has nothing to say");
    }

    { // there and back, each number at both its ends
        bool same = true, line = true;
        for (const bool high : { false, true })
            for (const StageMoodNumber& n : kStageMoodNumbers) {
                StageMoodFile f, back;
                f.name = "Test";
                f.base = 3;
                f.to.*n.of = high ? n.high : n.low;
                std::string error;
                same = same && moodFrom(textOf(f), back, error) && back.to == f.to && back.base == 3 && back.name == "Test" && back.strange.empty();
                StageMood of;
                line = line && numbersFrom(textOf(f.to), of) && of == f.to;
            }
        check(same, "every number written in a file is read back the same, at both its ends");
        check(line, "and on one line, for the settings");
    }

    { // the lamps, the words
        StageMoodFile f, back;
        f.name = "Été, la nuit";
        f.author = "Somebody";
        f.licence = "CC0-1.0";
        f.about = "Two words";
        f.to.lamp.own = 1;
        f.to.lamp.shadows = 70;
        f.to.lamp.lamps[0].power = 40;
        f.to.lamp.lamps[0].hue = 210;
        std::string error;
        check(moodFrom(textOf(f), back, error) && back.name == f.name && back.author == f.author && back.licence == f.licence && back.about == f.about && back.to == f.to, "so are its words and its lamps");
    }

    { // whatever is sent
        StageMoodFile f;
        std::string error;
        check(!moodFrom("", f, error) && !error.empty(), "an empty file is no mood, and it is said why");
        check(!moodFrom(std::string("\x89PNG\r\n\0\0", 8), f, error), "nor is a picture");
        check(moodFrom("name = A\r\nbase = fire\r\nthrown = 99999\r\nsize = -4\r\nhorizon = nan\r\nreach = 1e999\r\nsparkle = 3\r\n", f, error), "a file from Windows is read");
        check(f.to.thrown == 400.0f && f.to.size == 25.0f, "what goes too far stops at its limit");
        check(std::isfinite(f.to.horizon) && std::isfinite(f.to.reach), "what is no number changes nothing");
        bool told = false;
        for (const std::string& line : f.strange)
            told = told || line.find("sparkle") != std::string::npos;
        check(told, "a line that says nothing known is told, not refused");
        check(f.base == 2, "and the mood it is made from is found by its name");
        const bool unknown = moodFrom("name = A\nbase = nowhere\n", f, error);
        check(!unknown || !f.strange.empty(), "one made from a mood that does not exist is told");
        std::string much = "name = A\nbase = fire\n";
        much.append(4u << 20u, 'x');
        moodFrom(much, f, error); // (it only has to come back)
        check(f.name.size() < 200, "a huge line does no harm");
    }

    { // places
        check(troubleInPlace("vec3 place() { return vec3(q, 0.0); }").empty(), "a place that is one may be tried");
        check(!troubleInPlace("").empty() && !troubleInPlace("void main() {}").empty(), "what gives no place() is not one");
        for (const char* no : { "#version 410\n", "#extension GL_ARB_gpu_shader5 : enable\n", "#pragma optimize(off)\n", "  #  include \"x\"\n", "#line 4\n" })
            check(!troubleInPlace(std::string(no) + "vec3 place() { return vec3(0.0); }").empty(), "nor what tells the compiler how to work: " + std::string(no, 0, std::string(no).find('\n')));
        check(!troubleInPlace(std::string("vec3 place() { return vec3(0.0); }\0", 35)).empty(), "nor what is no text");
        check(!troubleInPlace("vec3 place() { return vec3(0.0); }" + std::string(70000, ' ')).empty(), "nor what is far too long");
    }

    { // those that come with it
        namespace fs = std::filesystem;
        int many = 0;
        std::set<std::string> names;
        for (const auto& entry : fs::directory_iterator(PIANOFORGE_MOODS)) {
            if (!entry.is_directory())
                continue;
            const std::string folder = entry.path().filename().string();
            StageMoodFile f;
            std::string error;
            const bool read = moodFrom(whole(entry.path() / "mood.txt"), f, error);
            check(read && f.strange.empty(), folder + ": all of it is understood" + (error.empty() ? "" : ": " + error) + (f.strange.empty() ? "" : ": " + f.strange.front()));
            check(!f.name.empty() && !f.author.empty() && !f.licence.empty() && !f.about.empty(), folder + ": it says its name, its author, its licence and what it is");
            check(names.insert(f.name).second, folder + ": no other has its name");
            const bool programmed = f.to.place == StageMood::kShader, pictured = f.to.place == StageMood::kPicture;
            check(programmed == fs::exists(entry.path() / "place.glsl"), folder + ": its place is there if it says so");
            check(!pictured || fs::exists(entry.path() / "picture.jpg") || fs::exists(entry.path() / "picture.png"), folder + ": so is its picture");
            if (programmed)
                check(troubleInPlace(whole(entry.path() / "place.glsl")).empty(), folder + ": its place may be tried");
            ++many;
        }
        check(many >= 4, "the gallery's moods are there");
        const std::string guide = whole(fs::path(PIANOFORGE_MOODS) / "README.md");
        std::string without;
        for (const StageMoodNumber& n : kStageMoodNumbers) // (made by `pianoforge-stage --mood-numbers`)
            if (guide.find(std::string("| `") + n.key + "` |") == std::string::npos || guide.find(n.help) == std::string::npos)
                without += std::string(" ") + n.key;
        for (const auto& names_ : { std::vector<std::string>(std::begin(kStageMoodNames), std::end(kStageMoodNames)), std::vector<std::string>(std::begin(kStageMoodShapes), std::end(kStageMoodShapes)) })
            for (const std::string& n : names_)
                if (guide.find("`" + n + "`") == std::string::npos)
                    without += " " + n;
        check(without.empty(), "the guide tells of every number, mood and shape" + without);
    }

    std::printf("%d failure(s)\n", failures);
    return failures;
}
