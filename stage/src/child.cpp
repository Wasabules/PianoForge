// SPDX-License-Identifier: AGPL-3.0-or-later

#include "child.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <thread>

#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#else
 #include <cerrno>
 #include <csignal>
 #include <fcntl.h>
 #include <spawn.h>
 #include <sys/wait.h>
 #include <unistd.h>
 #if defined(__APPLE__)
  #include <mach-o/dyld.h>
 #endif
extern char** environ;
#endif

namespace pf::stage {

namespace {

namespace fs = std::filesystem;

std::string utf8(const fs::path& p)
{
    const auto s = p.u8string();
    return { s.begin(), s.end() };
}

/// The value of a variable of the environment, as a path.
fs::path variable(const char* name)
{
#if defined(_WIN32)
    wchar_t value[32768];
    const DWORD n = GetEnvironmentVariableW(std::wstring(name, name + std::string(name).size()).c_str(), value, 32768);
    return n > 0 && n < 32768 ? fs::path(std::wstring(value, n)) : fs::path {};
#else
    const char* value = std::getenv(name);
    return value != nullptr ? fs::path(value) : fs::path {};
#endif
}

fs::path thisProgram()
{
#if defined(_WIN32)
    wchar_t name[32768];
    const DWORD n = GetModuleFileNameW(nullptr, name, 32768);
    return fs::path(std::wstring(name, n));
#elif defined(__APPLE__)
    char name[4096];
    std::uint32_t size = sizeof name;
    return _NSGetExecutablePath(name, &size) == 0 ? fs::path(name) : fs::path {};
#else
    std::error_code ignored;
    return fs::read_symlink("/proc/self/exe", ignored);
#endif
}

/// The end of what is said: a page of it.
struct Said {
    mutable std::mutex lock;
    std::string text;
    void add(const char* data, std::size_t size)
    {
        const std::lock_guard<std::mutex> held(lock);
        text.append(data, size);
        if (text.size() > 8192)
            text.erase(0, text.size() - 4096);
    }
    std::string all() const
    {
        const std::lock_guard<std::mutex> held(lock);
        return text;
    }
};

} // namespace

std::string programCalled(const std::string& name)
{
#if defined(_WIN32)
    const std::string file = name + ".exe";
    constexpr wchar_t kBetween = L';';
#else
    const std::string& file = name;
    constexpr char kBetween = ':';
#endif
    std::vector<fs::path> folders;
    if (const auto named = variable("PIANOFORGE_FFMPEG"); !named.empty())
        folders.push_back(named.parent_path());
    folders.push_back(thisProgram().parent_path());
    const auto path = variable("PATH").native();
    for (std::size_t at = 0; at <= path.size();) {
        const std::size_t end = std::min(path.find(kBetween, at), path.size());
        if (end > at)
            folders.emplace_back(path.substr(at, end - at));
        at = end + 1;
    }
#if defined(_WIN32)
    if (const auto local = variable("LOCALAPPDATA"); !local.empty())
        folders.push_back(local / "Microsoft" / "WinGet" / "Links");
#else
    for (const char* folder : { "/opt/homebrew/bin", "/usr/local/bin", "/opt/local/bin", "/usr/bin" })
        folders.emplace_back(folder);
#endif
    for (const auto& folder : folders) {
        std::error_code failed;
        if (folder.is_absolute() && fs::is_regular_file(folder / file, failed)) // (a relative one would be the folder one happens to be in)
            return utf8(folder / file);
    }
    return {};
}

#if defined(_WIN32)

struct Child::Impl {
    HANDLE process = nullptr, job = nullptr, pipe = nullptr, error = nullptr;
    Said said;
    std::thread listening;
    ~Impl()
    {
        for (HANDLE h : { pipe, process, job })
            if (h != nullptr)
                CloseHandle(h);
        if (listening.joinable())
            listening.join();
        if (error != nullptr)
            CloseHandle(error);
    }
};

bool Child::start(const std::vector<std::string>& command, Pipe way)
{
    impl.reset();
    auto p = std::make_unique<Impl>();
    SECURITY_ATTRIBUTES inherited { sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
    HANDLE its = nullptr, itsError = nullptr;
    const bool in = way == Pipe::toIt;
    if (!(in ? CreatePipe(&its, &p->pipe, &inherited, 1 << 20) : CreatePipe(&p->pipe, &its, &inherited, 1 << 20)))
        return false;
    if (!CreatePipe(&p->error, &itsError, &inherited, 1 << 16)) {
        CloseHandle(its);
        return false;
    }
    SetHandleInformation(p->pipe, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(p->error, HANDLE_FLAG_INHERIT, 0);
    HANDLE nothing = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherited, OPEN_EXISTING, 0, nullptr);
    // The words as the C runtime takes them apart again: quotes around each, quotes and the backslashes before them escaped.
    std::wstring line;
    for (const auto& word : command) {
        std::wstring quoted = line.empty() ? L"\"" : L" \"";
        std::size_t slashes = 0;
        const fs::path wide(std::u8string(word.begin(), word.end())); // (named: the loop would otherwise read what is gone already)
        for (const wchar_t c : wide.native()) {
            if (c == L'\\') {
                ++slashes;
                continue;
            }
            quoted.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\').push_back(c);
            slashes = 0;
        }
        line += quoted.append(2 * slashes, L'\\') + L"\"";
    }
    STARTUPINFOW startup {};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = in ? its : nothing;
    startup.hStdOutput = in ? nothing : its;
    startup.hStdError = itsError;
    PROCESS_INFORMATION info {};
    const BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &startup, &info);
    CloseHandle(its);
    CloseHandle(itsError);
    if (nothing != INVALID_HANDLE_VALUE)
        CloseHandle(nothing);
    if (!ok)
        return false;
    p->process = info.hProcess;
    p->job = CreateJobObjectW(nullptr, nullptr); // it ends with this program
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(p->job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    AssignProcessToJobObject(p->job, info.hProcess);
    ResumeThread(info.hThread);
    CloseHandle(info.hThread);
    p->listening = std::thread([i = p.get()] {
        char data[1024];
        for (DWORD got = 0; ReadFile(i->error, data, sizeof data, &got, nullptr) && got > 0;)
            i->said.add(data, got);
    });
    impl = std::move(p);
    return true;
}

bool Child::write(const void* data, std::size_t size)
{
    if (impl == nullptr || impl->pipe == nullptr)
        return false;
    for (std::size_t at = 0; at < size;) {
        DWORD done = 0;
        if (!WriteFile(impl->pipe, static_cast<const char*>(data) + at, (DWORD) std::min<std::size_t>(size - at, 1u << 20), &done, nullptr) || done == 0)
            return false;
        at += done;
    }
    return true;
}

std::size_t Child::read(void* data, std::size_t size)
{
    std::size_t at = 0;
    while (impl != nullptr && impl->pipe != nullptr && at < size) {
        DWORD got = 0;
        if (!ReadFile(impl->pipe, static_cast<char*>(data) + at, (DWORD) std::min<std::size_t>(size - at, 1u << 20), &got, nullptr) || got == 0)
            break;
        at += got;
    }
    return at;
}

int Child::finish()
{
    if (impl == nullptr)
        return -1;
    if (impl->pipe != nullptr)
        CloseHandle(impl->pipe);
    impl->pipe = nullptr;
    WaitForSingleObject(impl->process, INFINITE);
    if (impl->listening.joinable())
        impl->listening.join();
    DWORD code = 1;
    GetExitCodeProcess(impl->process, &code);
    return (int) code;
}

void Child::kill()
{
    if (impl != nullptr && impl->job != nullptr)
        TerminateJobObject(impl->job, 1);
}

#else

struct Child::Impl {
    std::atomic<pid_t> pid { -1 }; // -1 once waited for: its number may then be another program's
    int pipe = -1, error = -1;
    int code = -1;
    std::mutex ending;
    Said said;
    std::thread listening;
    ~Impl()
    {
        if (pipe >= 0)
            ::close(pipe);
        if (listening.joinable())
            listening.join();
        if (error >= 0)
            ::close(error);
    }
};

bool Child::start(const std::vector<std::string>& command, Pipe way)
{
    if (command.empty())
        return false;
    impl.reset();
    std::signal(SIGPIPE, SIG_IGN); // (a program gone is an error of the write, not the end of this one)
    auto p = std::make_unique<Impl>();
    int its[2], errors[2];
    if (::pipe(its) != 0)
        return false;
    if (::pipe(errors) != 0) {
        ::close(its[0]);
        ::close(its[1]);
        return false;
    }
    for (const int fd : { its[0], its[1], errors[0], errors[1] })
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    const bool in = way == Pipe::toIt;
    p->pipe = in ? its[1] : its[0];
    const int theirs = in ? its[0] : its[1];
    p->error = errors[0];
#if defined(F_SETPIPE_SZ)
    ::fcntl(p->pipe, F_SETPIPE_SZ, 1 << 20); // (a picture is some eight megabytes: sixteen times fewer turns)
#endif
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, theirs, in ? 0 : 1);
    posix_spawn_file_actions_addopen(&files, in ? 1 : 0, "/dev/null", in ? O_WRONLY : O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&files, errors[1], 2);
    std::vector<std::string> words = command;
    std::vector<char*> argv;
    for (auto& w : words)
        argv.push_back(w.data());
    argv.push_back(nullptr);
    pid_t pid = -1;
    const int failed = posix_spawn(&pid, argv[0], &files, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&files);
    ::close(theirs);
    ::close(errors[1]);
    if (failed != 0)
        return false;
    p->pid = pid;
    p->listening = std::thread([i = p.get()] {
        char data[1024];
        for (;;) {
            const auto got = ::read(i->error, data, sizeof data);
            if (got > 0)
                i->said.add(data, (std::size_t) got);
            else if (got == 0 || errno != EINTR)
                break;
        }
    });
    impl = std::move(p);
    return true;
}

bool Child::write(const void* data, std::size_t size)
{
    if (impl == nullptr || impl->pipe < 0)
        return false;
    for (std::size_t at = 0; at < size;) {
        const auto done = ::write(impl->pipe, static_cast<const char*>(data) + at, size - at);
        if (done > 0)
            at += (std::size_t) done;
        else if (done == 0 || errno != EINTR)
            return false;
    }
    return true;
}

std::size_t Child::read(void* data, std::size_t size)
{
    std::size_t at = 0;
    while (impl != nullptr && impl->pipe >= 0 && at < size) {
        const auto got = ::read(impl->pipe, static_cast<char*>(data) + at, size - at);
        if (got > 0)
            at += (std::size_t) got;
        else if (got == 0 || errno != EINTR)
            break;
    }
    return at;
}

int Child::finish()
{
    if (impl == nullptr)
        return -1;
    if (impl->pipe >= 0)
        ::close(impl->pipe);
    impl->pipe = -1;
    if (impl->listening.joinable()) // (its error output closes as it ends)
        impl->listening.join();
    const std::lock_guard<std::mutex> held(impl->ending);
    if (const pid_t pid = impl->pid; pid > 0) {
        int status = 0;
        while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        impl->pid = -1;
        impl->code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    }
    return impl->code;
}

void Child::kill()
{
    if (impl == nullptr)
        return;
    const std::lock_guard<std::mutex> held(impl->ending);
    if (const pid_t pid = impl->pid; pid > 0)
        ::kill(pid, SIGKILL);
}

#endif

std::string Child::said() const { return impl != nullptr ? impl->said.all() : std::string {}; }

Child::Child() = default;

Child::~Child()
{
    kill();
    finish();
}

} // namespace pf::stage
