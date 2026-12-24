// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

// A block of memory shared by name between PianoForge's processes on a machine, for the channels (look_channel.cpp,
// stage_channel.cpp): created by whichever side comes first, zeroed; "Local\<name>" on Windows (it goes with its last
// user), "/<name>" elsewhere (it outlives them: a reader keeps it across the application's restarts).

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace pf::shared {

/// A channel's name: the feed's ("PianoForgeFeed", or PIANOFORGE_AUDIO_FEED's value) followed by `suffix`.
inline std::string channelName(const char* suffix)
{
    std::string name;
#if defined(_WIN32)
    char* custom = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&custom, &length, "PIANOFORGE_AUDIO_FEED") == 0 && custom != nullptr) {
        name = custom;
        std::free(custom);
    }
#else
    if (const char* custom = std::getenv("PIANOFORGE_AUDIO_FEED"); custom != nullptr)
        name = custom;
#endif
    return (name.empty() ? std::string("PianoForgeFeed") : name) + suffix;
}

/// The block, created or opened; nullptr when it cannot be. `handle`: for unmap().
inline void* map(const std::string& ascii, std::size_t bytes, void*& handle)
{
#if defined(_WIN32)
    const std::wstring name = L"Local\\" + std::wstring(ascii.begin(), ascii.end());
    HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, (DWORD) ((std::uint64_t) bytes >> 32),
                                  (DWORD) (bytes & 0xFFFFFFFFu), name.c_str()); // created, or opened as it is
    if (h == nullptr)
        return nullptr;
    void* view = MapViewOfFile(h, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, bytes);
    if (view == nullptr) {
        CloseHandle(h);
        return nullptr;
    }
    handle = h;
    return view;
#else
    const std::string name = "/" + ascii;
    const int fd = shm_open(name.c_str(), O_CREAT | O_RDWR, 0600);
    if (fd < 0)
        return nullptr;
    struct stat st {}; // sized by whichever side comes first (macOS refuses to resize an existing object)
    if (fstat(fd, &st) != 0 || (st.st_size < (off_t) bytes && ftruncate(fd, (off_t) bytes) != 0)) {
        ::close(fd);
        return nullptr;
    }
    void* view = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ::close(fd);
    handle = nullptr;
    return view == MAP_FAILED ? nullptr : view;
#endif
}

inline void unmap(void* view, void* handle, std::size_t bytes)
{
#if defined(_WIN32)
    (void) bytes;
    if (view != nullptr)
        UnmapViewOfFile(view);
    if (handle != nullptr)
        CloseHandle((HANDLE) handle);
#else
    (void) handle;
    if (view != nullptr)
        munmap(view, bytes);
#endif
}

} // namespace pf::shared
