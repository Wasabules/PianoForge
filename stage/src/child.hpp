// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace pf::stage {

/// Where a program is (ffmpeg, ffprobe), or nothing: beside the one PIANOFORGE_FFMPEG names, beside this one, in PATH, then where
/// a Mac's and Windows' package managers put them, which a program started from the desktop is not always told.
std::string programCalled(const std::string& name);

/// Another program, given its input or read from its output, bytes as they are: FFmpeg, that writes a film of the pictures or
/// reads the pictures of one. Started by its words, never through a shell: a file's name may hold anything.
class Child {
public:
    enum class Pipe { toIt, fromIt };
    Child();
    ~Child(); // kills it if it still runs
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;

    bool start(const std::vector<std::string>& command, Pipe pipe);
    bool write(const void* data, std::size_t size); // false: it takes no more
    std::size_t read(void* data, std::size_t size); // less than `size`: its output ended
    int finish();                                   // closes the pipe, waits for its end; what it ended with (0: well)
    void kill();                                    // from any thread; a read under way ends
    std::string said() const;                       // the end of what it said on its error output

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace pf::stage
