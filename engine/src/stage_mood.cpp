// SPDX-License-Identifier: AGPL-3.0-or-later

// The moods in writing (stage_mood.hpp). They come from anybody: nothing is taken from them but what is known here, within its
// limits, and nothing depends on the machine's language (a comma for a point would lose the tenths).
#include "pianoforge/stage_mood.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pf {

namespace {

constexpr std::size_t kLongest = 64 * 1024; // a mood's text, or a place's

std::string trimmed(const std::string& s)
{
    const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
    std::size_t a = 0, b = s.size();
    while (a < b && blank(s[a])) ++a;
    while (b > a && blank(s[b - 1])) --b;
    return s.substr(a, b - a);
}

/// Words to show: no control characters, not endless, never cut in the middle of a letter (UTF-8).
std::string words(const std::string& s, std::size_t most)
{
    std::string out;
    for (const char c : trimmed(s))
        if ((unsigned char) c >= 32 && c != 127)
            out += c;
    if (out.size() > most) {
        std::size_t end = most;
        while (end > 0 && ((unsigned char) out[end] & 0xc0) == 0x80)
            --end;
        out.resize(end);
    }
    return out;
}

bool number(const std::string& s, float& out)
{
    std::size_t i = 0;
    const bool below = !s.empty() && s[0] == '-';
    if (below || (!s.empty() && s[0] == '+'))
        ++i;
    double v = 0.0, unit = 1.0;
    int digits = 0;
    bool point = false;
    for (; i < s.size(); ++i) {
        if (s[i] == '.' && !point) {
            point = true;
            continue;
        }
        if (s[i] < '0' || s[i] > '9' || ++digits > 12)
            return false;
        v = v * 10.0 + (s[i] - '0');
        unit *= point ? 10.0 : 1.0;
    }
    out = (float) ((below ? -v : v) / unit);
    return digits > 0;
}
std::string written(float v, bool hundredths = false) // to a tenth
{
    const long unit = hundredths ? 100 : 10, all = std::lround((double) v * (double) unit), whole = std::labs(all);
    std::string s = (all < 0 ? "-" : "") + std::to_string(whole / unit);
    if (const long rest = whole % unit; rest != 0) {
        s += (hundredths && rest < 10 ? ".0" : ".") + std::to_string(rest);
        if (hundredths && rest % 10 == 0)
            s.pop_back();
    }
    return s;
}

template <std::size_t N>
int among(const char* const (&names)[N], const std::string& word)
{
    for (std::size_t i = 0; i < N; ++i)
        if (word == names[i])
            return (int) i;
    return -1;
}

std::string wordFor(const StageMoodNumber& n, float v)
{
    const int i = (int) std::lround(v);
    switch (n.kind) {
        case StageMoodNumber::mood: return i < 0 || i >= kStageMoods ? "own" : kStageMoodNames[i];
        case StageMoodNumber::shape: return i < 0 || i >= (int) std::size(kStageMoodShapes) ? "own" : kStageMoodShapes[i];
        case StageMoodNumber::place: return v == StageMood::kPicture ? "picture" : v == StageMood::kShader ? "shader" : v == StageMood::kVideo ? "video" : i == 0 ? "none" : i < 0 || i >= kStageMoods ? "own" : kStageMoodNames[i];
        case StageMoodNumber::yes: return v > 0.5f ? "yes" : "no";
        case StageMoodNumber::seconds:
        case StageMoodNumber::exact: return written(v, true);
        default: return written(v);
    }
}

bool valueOf(const StageMoodNumber& n, const std::string& word, float& out)
{
    int i = -1;
    switch (n.kind) {
        case StageMoodNumber::mood:
            i = among(kStageMoodNames, word);
            out = (float) i;
            return i > 0 || word == "own"; // (the glass has nothing that flies as the others have)
        case StageMoodNumber::shape:
            i = among(kStageMoodShapes, word);
            out = (float) i;
            return i >= 0;
        case StageMoodNumber::place:
            i = among(kStageMoodNames, word);
            out = word == "picture" ? StageMood::kPicture : word == "shader" ? StageMood::kShader : word == "video" ? StageMood::kVideo : word == "none" ? 0.0f : (float) i;
            return i >= 0 || word == "own" || word == "none" || word == "picture" || word == "shader" || word == "video";
        case StageMoodNumber::yes:
            out = word == "yes" ? 1.0f : 0.0f;
            return word == "yes" || word == "no";
        default:
            if (!number(word, out))
                return false;
            out = std::clamp(out, n.low, n.high);
            return true;
    }
}

/// One `key = value`: whether it is one of the numbers, and right.
bool take(const std::string& key, const std::string& value, StageMood& to)
{
    if (key == "lamp")
        return lightFrom(value.c_str(), to.lamp);
    for (const StageMoodNumber& n : kStageMoodNumbers)
        if (key == n.key) {
            float v = 0;
            if (!valueOf(n, value, v))
                return false;
            to.*n.of = v;
            return true;
        }
    return false;
}

template <typename Each>
void changed(const StageMood& to, Each&& each) // the numbers that are not as they are made
{
    constexpr StageMood asMade {};
    for (const StageMoodNumber& n : kStageMoodNumbers)
        if (const std::string now = wordFor(n, to.*n.of); now != wordFor(n, asMade.*n.of))
            each(n.key, now);
    if (to.lamp.own > 0.5f)
        each("lamp", textOf(to.lamp));
}

} // namespace

bool moodFrom(const std::string& text, StageMoodFile& out, std::string& error)
{
    error.clear();
    if (text.size() > kLongest) {
        error = "it is too long to be a mood";
        return false;
    }
    StageMoodFile m;
    m.base = -1;
    int line = 0;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        std::string one = text.substr(at, end - at);
        at = end + 1;
        if (++line == 1 && one.rfind("\xef\xbb\xbf", 0) == 0) // (what Windows' notepad begins with)
            one.erase(0, 3);
        one = trimmed(one);
        if (one.empty() || one[0] == '#')
            continue;
        const std::size_t is = one.find('=');
        const std::string key = trimmed(one.substr(0, is)), rest = is == std::string::npos ? std::string {} : trimmed(one.substr(is + 1));
        if (key == "name")
            m.name = words(rest, 60);
        else if (key == "author")
            m.author = words(rest, 60);
        else if (key == "licence" || key == "license")
            m.licence = words(rest, 60);
        else if (key == "about")
            m.about = words(rest, 400);
        else if (key == "video")
            m.video = words(rest, sizeof(StageMoodTuned::picture) - 1);
        else {
            const std::string value = trimmed(rest.substr(0, rest.find('#'))); // (a remark may follow a number)
            if (key == "base") {
                m.base = among(kStageMoodNames, value);
                if (m.base < 0) {
                    error = "line " + std::to_string(line) + ": there is no mood called \"" + words(value, 40) + "\" to make it from";
                    return false;
                }
            } else if (is == std::string::npos || !take(key, value, m.to))
                m.strange.push_back("line " + std::to_string(line) + ": " + words(one, 60));
        }
        if (m.strange.size() > 40)
            break;
    }
    if (m.base < 0) {
        error = "it does not say which mood it is made from (base = ...)";
        return false;
    }
    if (m.name.empty()) {
        error = "it has no name (name = ...)";
        return false;
    }
    out = std::move(m);
    return true;
}

std::string textOf(const StageMoodFile& m)
{
    std::string text = "# A mood of PianoForge's 3D piano. What each line does: https://github.com/Wasabules/PianoForge/blob/main/moods/README.md\n";
    text += "name = " + words(m.name, 60) + "\n";
    for (const auto& [key, value] : { std::pair<const char*, const std::string&> { "author", m.author }, { "licence", m.licence }, { "about", m.about } })
        if (const std::string w = words(value, 400); !w.empty())
            text += std::string(key) + " = " + w + "\n";
    if (const std::string at = words(m.video, sizeof(StageMoodTuned::picture) - 1); !at.empty())
        text += "video = " + at + "\n";
    text += std::string("base = ") + kStageMoodNames[std::clamp(m.base, 0, kStageMoods - 1)] + "\n";
    const char* part = "";
    changed(m.to, [&](const char* key, const std::string& value) {
        for (const StageMoodNumber& n : kStageMoodNumbers)
            if (std::strcmp(n.key, key) == 0 && std::strcmp(n.part, part) != 0) {
                part = n.part;
                text += std::string("\n# ") + part + "\n";
            }
        text += std::string(key) + " = " + value + "\n";
    });
    return text;
}

std::string textOf(const StageMood& to)
{
    std::string text;
    changed(to, [&](const char* key, const std::string& value) { text += (text.empty() ? "" : "; ") + std::string(key) + "=" + value; });
    return text;
}

bool numbersFrom(const std::string& text, StageMood& out)
{
    StageMood to;
    bool right = text.size() <= kLongest;
    for (std::size_t at = 0; right && at < text.size();) {
        const std::size_t end = std::min(text.find(';', at), text.size());
        const std::string one = trimmed(text.substr(at, end - at));
        at = end + 1;
        const std::size_t is = one.find('=');
        if (!one.empty())
            right = is != std::string::npos && take(trimmed(one.substr(0, is)), trimmed(one.substr(is + 1)), to);
    }
    if (right)
        out = to;
    return right;
}

std::string troubleInPlace(const std::string& glsl)
{
    if (glsl.size() > kLongest)
        return "it is longer than 64 KB";
    int line = 1;
    bool begins = true; // (a directive is the first thing on its line)
    for (std::size_t i = 0; i < glsl.size(); ++i) {
        const auto c = (unsigned char) glsl[i];
        if (c == 0 || (c < 32 && c != '\n' && c != '\r' && c != '\t' && c != '\f'))
            return "line " + std::to_string(line) + ": it is not a text";
        if (c == '#' && begins) {
            const std::string word = trimmed(glsl.substr(i + 1, 40));
            for (const char* not_ : { "version", "extension", "pragma", "line", "include" })
                if (word.rfind(not_, 0) == 0)
                    return "line " + std::to_string(line) + ": #" + not_ + " has no place there";
        }
        if (c == '\n') {
            ++line;
            begins = true;
        } else if (c != ' ' && c != '\t' && c != '\r')
            begins = false;
    }
    if (glsl.find("place") == std::string::npos)
        return "it gives no `vec3 place()`";
    return {};
}

} // namespace pf
