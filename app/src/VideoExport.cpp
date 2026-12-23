// SPDX-License-Identifier: AGPL-3.0-or-later

#include "VideoExport.h"

#include "Stage.h"

#include <juce_events/juce_events.h>

namespace pf::app {

namespace {

constexpr float kSound = 0.12f; // the sound's share of the whole: a tenth of the time, for a film of 1080p

juce::String lasting(double seconds)
{
    const int s = std::max(1, juce::roundToInt(seconds));
    return s < 90 ? juce::String(s < 10 ? s : (s + 4) / 5 * 5) + " s" : juce::String((s + 30) / 60) + " min";
}

} // namespace

VideoExport::~VideoExport()
{
    *alive = false;
    cancel = true;
    for (auto* t : { &worker, &looker })
        if (t->joinable())
            t->join();
}

void VideoExport::say(const juce::String& text)
{
    const std::lock_guard<std::mutex> held(lock);
    now = text;
}

juce::String VideoExport::words() const
{
    const std::lock_guard<std::mutex> held(lock);
    return now;
}

void VideoExport::start(Job job, std::function<void(const Result&)> done)
{
    if (busy.exchange(true))
        return;
    if (worker.joinable())
        worker.join();
    cancel = false;
    share = 0.0f;
    say("The sound...");
    worker = std::thread([this, job = std::move(job), done = std::move(done), still = alive]() mutable {
        const auto result = make(job);
        busy = false;
        juce::MessageManager::callAsync([result, done = std::move(done), still] {
            if (*still && done)
                done(result);
        });
    });
}

VideoExport::Result VideoExport::make(Job& job)
{
    Result result;
    result.file = job.target;
    const auto stopped = [&] {
        result.stopped = true;
        return result;
    };

    // The sound, beside the film: there is room there, which a folder of temporary files kept in memory may not have.
    const auto sound = job.target.getSiblingFile("." + job.target.getFileNameWithoutExtension() + ".sound.wav");
    const struct Removed {
        juce::File file;
        ~Removed() { file.deleteFile(); }
    } removed { sound };
    job.sound.format = SoundFormat::wavFloat;
    job.sound.target = sound;
    std::atomic<float> rendered { 0.0f };
    {
        std::atomic<bool> over { false };
        std::thread told([&] {
            while (!over.load()) {
                share = kSound * rendered.load();
                say("The sound: " + juce::String(juce::roundToInt(rendered.load() * 100.0f)) + " %");
                juce::Thread::sleep(100);
            }
        });
        const auto written = renderToFile(job.sound, &rendered, &cancel);
        over = true;
        told.join();
        if (cancel.load())
            return stopped();
        if (written.failed()) {
            result.trouble = written.getErrorMessage();
            return result;
        }
    }

    // What is asked of the stage, in a file.
    const auto put = [](const juce::File& file, char* to, std::size_t size) {
        const auto path = file.getFullPathName();
        const bool fits = path.getNumBytesAsUTF8() < size;
        if (fits)
            path.copyToUTF8(to, size);
        return fits;
    };
    if (!put(job.target, job.film.file, sizeof job.film.file) || !put(sound, job.film.sound, sizeof job.film.sound)) {
        result.trouble = "The name of this file, with its folders, is too long";
        return result;
    }
    const juce::TemporaryFile asked(".pfjob");
    if (!pf::writeFilm(asked.getFile().getFullPathName().toStdString(), job.film)) {
        result.trouble = "The film cannot be prepared in " + asked.getFile().getParentDirectory().getFullPathName();
        return result;
    }
    const auto program = Stage::program();
    if (!program.existsAsFile()) {
        result.trouble = "The 3D piano's program (pianoforge-stage) is not beside PianoForge";
        return result;
    }

    std::atomic<bool> ended { false };
    bool done = false; // (these two by the reading thread, read once it has ended)
    juce::String wrong;
    double first = 0.0;
    int firstPicture = 0;
    PipedProcess stage;
    PipedProcess::Options options;
    options.command = { program.getFullPathName(), "--job", asked.getFile().getFullPathName() };
    options.onLine = [&](const juce::String& line) {
        const auto what = line.upToFirstOccurrenceOf(" ", false, false), rest = line.fromFirstOccurrenceOf(" ", false, false);
        if (what == "picture") {
            const int n = rest.getIntValue(), of = std::max(1, rest.fromFirstOccurrenceOf("of ", false, false).getIntValue());
            const double at = juce::Time::getMillisecondCounterHiRes() * 0.001;
            if (n > 0 && first == 0.0) { // (the first ones wait for the shaders)
                first = at;
                firstPicture = n;
            }
            share = kSound + (1.0f - kSound) * (float) n / (float) of;
            juce::String text = "Pictures: " + juce::String(n) + " of " + juce::String(of);
            if (at - first > 3.0 && n > firstPicture)
                text << ", about " << lasting((at - first) * (of - n) / (n - firstPicture)) << " left";
            say(text);
        } else if (what == "done")
            done = true;
        else if (what == "wrong")
            wrong = rest;
    };
    options.onEnd = [&] { ended = true; };
    say("The pictures...");
    if (const auto trouble = stage.start(std::move(options)); trouble.isNotEmpty()) {
        result.trouble = trouble;
        return result;
    }
    while (!ended.load() && !cancel.load())
        juce::Thread::sleep(30);
    if (cancel.load() && !ended.load()) {
        stage.kill(); // with FFmpeg
        for (int i = 0; i < 100 && stage.running(); ++i)
            juce::Thread::sleep(20);
        const juce::File part(job.target.getFullPathName() + ".part");
        for (int i = 0; i < 50 && part.exists() && !part.deleteFile(); ++i) // (Windows: until FFmpeg has let it go)
            juce::Thread::sleep(20);
        return stopped();
    }
    result.ok = done && job.target.existsAsFile();
    if (!result.ok)
        result.trouble = wrong.isNotEmpty() ? wrong : "the 3D piano's program stopped";
    return result;
}

VideoExport::Tools VideoExport::toolsHere()
{
    Tools tools;
    juce::ChildProcess asked;
    if (const auto program = Stage::program(); program.existsAsFile() && asked.start(juce::StringArray { program.getFullPathName(), "--film-tools" }, juce::ChildProcess::wantStdOut))
        for (const auto& line : juce::StringArray::fromLines(asked.readAllProcessOutput()))
            if (line.startsWith("h264 ") && !line.contains("none")) {
                tools.there = true;
                tools.encoder = line.fromFirstOccurrenceOf(" ", false, false).trim();
            }
    return tools;
}

void VideoExport::lookForTools(std::function<void(const Tools&)> then)
{
    if (looker.joinable())
        looker.join();
    looker = std::thread([then = std::move(then), still = alive] {
        juce::MessageManager::callAsync([tools = toolsHere(), then, still] {
            if (*still && then)
                then(tools);
        });
    });
}

juce::String VideoExport::howToInstall()
{
#if JUCE_WINDOWS
    return "Open the Terminal and write:  winget install Gyan.FFmpeg";
#elif JUCE_MAC
    return "With Homebrew (brew.sh), in the Terminal:  brew install ffmpeg";
#else
    return "In a terminal:  sudo apt install ffmpeg   (Fedora: sudo dnf install ffmpeg-free)";
#endif
}

} // namespace pf::app
