// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Improvisers.h"

#include <algorithm>

namespace pf::app {

juce::File Improvisers::ownFolder()
{
    const auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const auto holds = [](const juce::File& f) { return f.getChildFile("manage.py").existsAsFile(); };
    for (const auto& c : { exeDir.getChildFile("improvisers"),                                    // Windows
                           exeDir.getSiblingFile("share").getChildFile("pianoforge/improvisers"), // Linux
                           exeDir.getSiblingFile("Resources").getChildFile("improvisers") })      // macOS
        if (holds(c))
            return c;
    auto dir = exeDir; // a build folder: the repository's, a few levels up
    for (int i = 0; i < 10 && dir.exists(); ++i, dir = dir.getParentDirectory())
        if (holds(dir.getChildFile("improvisers")))
            return dir.getChildFile("improvisers");
    return {};
}

juce::File Improvisers::dataFolder()
{
    if (const auto given = juce::SystemStats::getEnvironmentVariable("PIANOFORGE_IMPROVISERS_DATA", {}); juce::File::isAbsolutePath(given))
        return juce::File(given);
#if JUCE_WINDOWS
    const auto base = juce::File::getSpecialLocation(juce::File::windowsLocalAppData);
#elif JUCE_MAC
    const auto base = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Library/Application Support");
#else
    const auto xdg = juce::SystemStats::getEnvironmentVariable("XDG_DATA_HOME", {});
    const auto base = juce::File::isAbsolutePath(xdg) ? juce::File(xdg)
                                                      : juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".local/share");
#endif
    return base.getChildFile("PianoForge").getChildFile("improvisers");
}

juce::StringArray Improvisers::python()
{
    static const juce::StringArray found = [] {
#if JUCE_WINDOWS
        const juce::StringArray candidates[] = { { "py", "-3" }, { "python" }, { "python3" } };
#else
        const juce::StringArray candidates[] = { { "python3" }, { "/opt/homebrew/bin/python3" }, { "/usr/local/bin/python3" } };
#endif
        for (const auto& c : candidates) {
            auto test = c;
            test.addArray({ "-c", "import sys; print('recent' if sys.version_info >= (3, 11) else 'old')" });
            juce::ChildProcess p;
            if (p.start(test, juce::ChildProcess::wantStdOut) && p.waitForProcessToFinish(5000) && p.readAllProcessOutput().trim() == "recent")
                return c;
        }
        return juce::StringArray();
    }();
    return found;
}

bool Improvisers::read(const juce::File& folder, bool userAdded, ImproviserInfo& info, juce::String& problem)
{
    juce::var json;
    if (const auto r = juce::JSON::parse(folder.getChildFile("improviser.json").loadFileAsString(), json); r.failed() || !json.isObject()) {
        problem = folder.getFileName() + ": improviser.json cannot be read" + (r.failed() ? " (" + r.getErrorMessage() + ")" : juce::String());
        return false;
    }
    info = {};
    info.id = json["id"].toString();
    if (info.id.isEmpty() || info.id.length() > 64 || !info.id.containsOnly("abcdefghijklmnopqrstuvwxyz0123456789._-")
        || !juce::CharacterFunctions::isLetterOrDigit(info.id[0])) {
        problem = folder.getFileName() + ": improviser.json has no valid id";
        return false;
    }
    if ((int) json["protocol"] != kProtocol) {
        problem = info.id + ": made for another version of PianoForge (protocol " + json["protocol"].toString() + ", here " + juce::String(kProtocol) + ")";
        return false;
    }
    if (const auto* run = json["run"].getArray())
        for (const auto& a : *run)
            info.run.add(a.toString());
    if (info.run.isEmpty()) {
        problem = info.id + ": improviser.json does not say what to run";
        return false;
    }
    info.name = json["name"].toString().isNotEmpty() ? json["name"].toString() : info.id;
    info.description = json["description"].toString();
    info.author = json["author"].toString();
    info.homepage = json["homepage"].toString();
    const auto license = json["license"];
    info.license = license["name"].toString();
    info.licenseUrl = license["url"].toString();
    info.commercial = !license.hasProperty("commercial") || (bool) license["commercial"];
    info.folder = folder;
    info.userAdded = userAdded;
    info.needsStart = json["start"].toString() == "required";
    info.ending = (bool) json["ending"];
    if (const auto* controls = json["controls"].getArray()) {
        info.density = controls->contains("density");
        info.loudness = controls->contains("loudness");
        info.variety = controls->contains("variety");
    }

    // Installed: what manage.py wrote, for the needs the folder has today (a new version of an engine asks again).
    juce::String pythonPath, files;
    const auto needs = json["install"];
    info.installable = needs.isObject();
    if (info.installable) {
        if (const auto* list = needs["files"].getArray())
            for (const auto& f : *list) {
                info.downloadSize += (double) f["size"];
                info.sources.addIfNotAlreadyThere(juce::URL(f["url"].toString()).getDomain());
            }
        const auto state = juce::JSON::parse(dataFolder().getChildFile("installed").getChildFile(info.id + ".json"));
        info.ready = state.isObject() && juce::JSON::toString(state["install"], true) == juce::JSON::toString(needs, true)
                  && juce::File::isAbsolutePath(state["python"].toString()) && juce::File(state["python"].toString()).existsAsFile();
        pythonPath = state["python"].toString();
        files = state["files"].toString();
    } else {
        info.ready = true;
    }
    if (info.ready)
        for (const auto& a : info.run) {
            if (a == "{python}" && pythonPath.isEmpty()) {
                const auto system = python();
                info.ready = info.ready && !system.isEmpty();
                info.command.addArray(system);
            } else {
                info.command.add(a.replace("{python}", pythonPath).replace("{here}", folder.getFullPathName()).replace("{files}", files));
            }
        }
    return true;
}

std::vector<ImproviserInfo> Improvisers::scan(juce::StringArray* problems)
{
    std::vector<ImproviserInfo> out;
    const auto add = [&](const juce::File& root, bool userAdded) {
        if (!root.isDirectory())
            return;
        for (const auto& folder : root.findChildFiles(juce::File::findDirectories, false)) {
            if (!folder.getChildFile("improviser.json").existsAsFile())
                continue;
            ImproviserInfo info;
            juce::String problem;
            if (!read(folder, userAdded, info, problem)) {
                if (problems != nullptr)
                    problems->add(problem);
            } else if (std::none_of(out.begin(), out.end(), [&](const auto& other) { return other.id == info.id; })) {
                out.push_back(std::move(info));
            }
        }
    };
    add(userEngines(), true); // first: one of the user's may stand in for one of ours
    add(ownFolder(), false);
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.name.compareIgnoreCase(b.name) < 0; });
    return out;
}

juce::StringArray Improvisers::manage(const juce::String& action, const juce::String& id)
{
    auto command = python();
    if (command.isEmpty() || ownFolder() == juce::File())
        return {};
    command.addArray({ ownFolder().getChildFile("manage.py").getFullPathName(), "--json", "--data", dataFolder().getFullPathName(), action, id });
    return command;
}

juce::StringPairArray Improvisers::environment()
{
    juce::StringPairArray e;
    e.set("PYTHONPATH", ownFolder().getChildFile("lib").getFullPathName());
    e.set("PYTHONUNBUFFERED", "1");
    e.set("PYTHONUTF8", "1");
    return e;
}

} // namespace pf::app
