// SPDX-License-Identifier: AGPL-3.0-or-later

#include "StageProgram.h"

#include "OwnLocation.h"

namespace pf::app {

juce::File StageProgram::file()
{
    if (const auto named = juce::SystemStats::getEnvironmentVariable("PIANOFORGE_STAGE", {}); named.isNotEmpty())
        return juce::File(named);
#if JUCE_WINDOWS
    const juce::String name = "pianoforge-stage.exe";
#else
    const juce::String name = "pianoforge-stage";
#endif
    const auto here = executableFolder();
    if (const auto beside = here.getChildFile(name); beside.existsAsFile())
        return beside;
    // A build folder: <build>/app/PianoForgeApp_artefacts/<configuration>/ and <build>/stage/ (macOS: inside the .app), or
    // <build>/stage/<configuration>/ (Visual Studio's).
    auto up = here;
    for (int i = 0; i < 7; ++i, up = up.getParentDirectory())
        for (const auto& built : { up.getChildFile("stage/" + name), up.getChildFile("stage/" + here.getFileName() + "/" + name) })
            if (built.existsAsFile())
                return built;
    return {};
}

void StageProgram::poll(const juce::String& card)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (process != nullptr && !process->isRunning()) {
        if (now - startedMs < 3000.0 && link.wanted(1.0)) // it could not draw, or crashed
            ++failures;
        else
            failures = 0;
        process.reset();
    }
    if (process == nullptr && link.wanted(1.0) && !link.stageIsHere() && now - startedMs > (failures == 0 ? 500.0 : failures < 4 ? 3000.0 : 30000.0))
        start(card);
}

void StageProgram::start(const juce::String& card)
{
    startedMs = juce::Time::getMillisecondCounterHiRes();
    const auto program = file();
    if (!program.existsAsFile()) {
        trouble = "The " + name + "'s program (pianoforge-stage) is not beside PianoForge";
        failures = 4;
        return;
    }
    trouble.clear();
    juce::StringArray command { program.getFullPathName() };
    command.addArray(arguments);
    if (card.isNotEmpty())
        command.addArray({ "--card", card });
    process = std::make_unique<juce::ChildProcess>();
    if (!process->start(command, 0)) {
        process.reset();
        trouble = "The " + name + "'s program does not start";
        ++failures;
    }
}

juce::String StageProgram::status() const
{
    if (!link.isOpen())
        return "Another PianoForge is running: the " + name + " shows that one";
    if (trouble.isNotEmpty())
        return trouble;
    float ms = 0.0f;
    const auto text = juce::String::fromUTF8(link.status(ms).c_str());
    if (!link.stageIsHere())
        return text.startsWith("Cannot") ? text : juce::String("Starting...");
    return ms > 0.0f ? text + "  -  " + juce::String(ms, 1) + " ms a picture" : text;
}

} // namespace pf::app
