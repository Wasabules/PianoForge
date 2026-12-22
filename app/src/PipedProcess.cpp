// SPDX-License-Identifier: AGPL-3.0-or-later

#include "PipedProcess.h"

#include <atomic>
#include <string>
#include <vector>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <cerrno>
 #include <csignal>
 #include <cstring>
 #include <fcntl.h>
 #include <poll.h>
 #include <spawn.h>
 #include <sys/resource.h>
 #include <sys/socket.h>
 #include <sys/wait.h>
 #include <unistd.h>
extern char** environ;
#endif

namespace pf::app {

namespace {

/// What comes in pieces, given out in lines.
struct Lines {
    std::string held;
    void add(const char* data, std::size_t size, const std::function<void(const juce::String&)>& out)
    {
        held.append(data, size);
        std::size_t from = 0;
        for (std::size_t end; (end = held.find('\n', from)) != std::string::npos; from = end + 1) {
            const auto line = juce::String::fromUTF8(held.data() + from, (int) (end - from)).trimEnd();
            if (line.isNotEmpty() && out)
                out(line);
        }
        held.erase(0, from);
        if (held.size() > (std::size_t) 1 << 20) // no line of the protocol is that long: not one of its programs
            held.clear();
    }
};

} // namespace

#if JUCE_WINDOWS

struct PipedProcess::Impl {
    HANDLE process = nullptr, job = nullptr, in = nullptr, out = nullptr;
    ~Impl()
    {
        for (auto h : { process, job, in, out })
            if (h != nullptr)
                CloseHandle(h);
    }
};

juce::String PipedProcess::start(Options options)
{
    jassert(impl == nullptr);
    auto p = std::make_unique<Impl>();
    SECURITY_ATTRIBUTES inherited { sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
    HANDLE childIn = nullptr, childOut = nullptr;
    if (!CreatePipe(&childIn, &p->in, &inherited, 1 << 18))
        return "no pipe to the program";
    if (!CreatePipe(&p->out, &childOut, &inherited, 1 << 18)) {
        CloseHandle(childIn);
        return "no pipe from the program";
    }
    SetHandleInformation(p->in, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(p->out, HANDLE_FLAG_INHERIT, 0);
    HANDLE childError = CreateFileW(options.log == juce::File() ? L"NUL" : options.log.getFullPathName().toWideCharPointer(), GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, &inherited, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    // The command line as the C runtime takes it apart again: quotes around each argument, quotes and the backslashes
    // before them escaped.
    juce::String line;
    for (const auto& argument : options.command) {
        juce::String quoted = "\"";
        int slashes = 0;
        for (auto c = argument.getCharPointer(); !c.isEmpty();) {
            const auto ch = c.getAndAdvance();
            if (ch == '\\') {
                ++slashes;
                continue;
            }
            quoted << juce::String::repeatedString("\\", ch == '"' ? 2 * slashes + 1 : slashes) << juce::String::charToString(ch);
            slashes = 0;
        }
        line << (line.isEmpty() ? "" : " ") << quoted << juce::String::repeatedString("\\", 2 * slashes) << "\"";
    }
    // The environment: ours, with what is added in place of what had its name.
    std::wstring block;
    if (auto* all = GetEnvironmentStringsW()) {
        for (auto* e = all; *e != 0; e += wcslen(e) + 1) {
            const juce::String entry(e);
            if (!options.environment.getAllKeys().contains(entry.upToFirstOccurrenceOf("=", false, false), true))
                block.append(e).push_back(0);
        }
        FreeEnvironmentStringsW(all);
    }
    for (const auto& key : options.environment.getAllKeys())
        block.append((key + "=" + options.environment[key]).toWideCharPointer()).push_back(0);
    block.push_back(0);

    STARTUPINFOW startup {};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = childIn;
    startup.hStdOutput = childOut;
    startup.hStdError = childError;
    PROCESS_INFORMATION info {};
    std::wstring command(line.toWideCharPointer());
    const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | BELOW_NORMAL_PRIORITY_CLASS, block.data(),
                                   nullptr, &startup, &info);
    CloseHandle(childIn);
    CloseHandle(childOut);
    if (childError != INVALID_HANDLE_VALUE)
        CloseHandle(childError);
    if (!ok)
        return options.command[0] + " cannot be started";
    p->process = info.hProcess;
    p->job = CreateJobObjectW(nullptr, nullptr); // it and what it starts end with it
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(p->job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    AssignProcessToJobObject(p->job, info.hProcess);
    ResumeThread(info.hThread);
    CloseHandle(info.hThread);
    impl = std::move(p);
    reader = std::thread([this, onLine = std::move(options.onLine), onEnd = std::move(options.onEnd)] {
        Lines lines;
        char data[8192];
        DWORD got = 0;
        while (ReadFile(impl->out, data, sizeof(data), &got, nullptr) && got > 0)
            lines.add(data, got, onLine);
        if (onEnd)
            onEnd();
    });
    return {};
}

bool PipedProcess::write(const juce::String& line)
{
    if (impl == nullptr)
        return false;
    const auto text = (line + "\n").toStdString();
    DWORD done = 0;
    return WriteFile(impl->in, text.data(), (DWORD) text.size(), &done, nullptr) && done == text.size();
}

bool PipedProcess::running() const noexcept
{
    return impl != nullptr && WaitForSingleObject(impl->process, 0) == WAIT_TIMEOUT;
}

void PipedProcess::kill()
{
    if (impl != nullptr)
        TerminateJobObject(impl->job, 1);
}

#else

struct PipedProcess::Impl {
    pid_t pid = -1;
    int in = -1, out = -1; // `in` is a socket: a write to a program gone is an error, not a signal
    mutable std::atomic<bool> gone { false };
    ~Impl()
    {
        if (in >= 0)
            ::close(in);
        if (out >= 0)
            ::close(out);
    }
};

juce::String PipedProcess::start(Options options)
{
    jassert(impl == nullptr);
    auto p = std::make_unique<Impl>();
    int input[2], output[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, input) != 0)
        return "no pipe to the program";
    p->in = input[0];
    if (::pipe(output) != 0) {
        ::close(input[1]);
        return "no pipe from the program";
    }
    p->out = output[0];
    for (const int fd : { input[0], input[1], output[0], output[1] })
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);
#if JUCE_MAC
    const int on = 1;
    ::setsockopt(p->in, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif

    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, input[1], 0);
    posix_spawn_file_actions_adddup2(&files, output[1], 1);
    const auto log = options.log == juce::File() ? std::string("/dev/null") : options.log.getFullPathName().toStdString();
    posix_spawn_file_actions_addopen(&files, 2, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    short flags = POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK; // a group of its own, to end it whole
    posix_spawnattr_setpgroup(&attributes, 0);
    sigset_t signals;
    sigemptyset(&signals);
    posix_spawnattr_setsigmask(&attributes, &signals);
    sigaddset(&signals, SIGPIPE);
    posix_spawnattr_setsigdefault(&attributes, &signals);
    // Nothing else of ours open in it (it would hold the sound card after PianoForge has let it go).
#if JUCE_MAC
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#elif defined(__GLIBC__) && __GLIBC_PREREQ(2, 34)
    posix_spawn_file_actions_addclosefrom_np(&files, 3);
#endif
    posix_spawnattr_setflags(&attributes, flags);

    std::vector<std::string> words, variables;
    for (const auto& a : options.command)
        words.push_back(a.toStdString());
    for (char** e = environ; *e != nullptr; ++e) {
        const juce::String entry = juce::String::fromUTF8(*e);
        if (!options.environment.getAllKeys().contains(entry.upToFirstOccurrenceOf("=", false, false)))
            variables.emplace_back(*e);
    }
    for (const auto& key : options.environment.getAllKeys())
        variables.push_back((key + "=" + options.environment[key]).toStdString());
    std::vector<char*> argv, envp;
    for (auto& w : words)
        argv.push_back(w.data());
    for (auto& v : variables)
        envp.push_back(v.data());
    argv.push_back(nullptr);
    envp.push_back(nullptr);
    const int failed = words.empty() ? ENOENT : posix_spawnp(&p->pid, argv[0], &files, &attributes, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&attributes);
    ::close(input[1]);
    ::close(output[1]);
    if (failed != 0)
        return options.command[0] + " cannot be started (" + juce::String(std::strerror(failed)) + ")";
    ::setpriority(PRIO_PROCESS, (id_t) p->pid, 5); // the piano's sound first (its threads take it from the first one)
    impl = std::move(p);
    reader = std::thread([this, onLine = std::move(options.onLine), onEnd = std::move(options.onEnd)] {
        Lines lines;
        char data[8192];
        for (;;) {
            const auto got = ::read(impl->out, data, sizeof(data));
            if (got > 0)
                lines.add(data, (std::size_t) got, onLine);
            else if (got == 0 || errno != EINTR)
                break;
        }
        if (onEnd)
            onEnd();
    });
    return {};
}

bool PipedProcess::write(const juce::String& line)
{
    if (impl == nullptr)
        return false;
    const auto text = (line + "\n").toStdString();
#if JUCE_MAC
    constexpr int kFlags = MSG_DONTWAIT;
#else
    constexpr int kFlags = MSG_DONTWAIT | MSG_NOSIGNAL;
#endif
    for (std::size_t at = 0; at < text.size();) {
        const auto sent = ::send(impl->in, text.data() + at, text.size() - at, kFlags);
        if (sent > 0) {
            at += (std::size_t) sent;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) { // it does not read: given half a second
            pollfd p { impl->in, POLLOUT, 0 };
            if (::poll(&p, 1, 500) <= 0)
                return false;
        } else if (errno != EINTR) {
            return false;
        }
    }
    return true;
}

bool PipedProcess::running() const noexcept
{
    if (impl == nullptr || impl->gone.load())
        return false;
    if (::waitpid(impl->pid, nullptr, WNOHANG) == 0)
        return true;
    impl->gone = true;
    return false;
}

void PipedProcess::kill()
{
    if (impl != nullptr && !impl->gone.load()) // (once waited for, its number may be another program's)
        ::kill(-impl->pid, SIGKILL);
}

#endif

PipedProcess::PipedProcess() = default;

PipedProcess::~PipedProcess()
{
    if (impl == nullptr)
        return;
    kill();
#if !JUCE_WINDOWS
    if (!impl->gone.load())
        ::waitpid(impl->pid, nullptr, 0);
#endif
    if (reader.joinable())
        reader.join();
}

} // namespace pf::app
