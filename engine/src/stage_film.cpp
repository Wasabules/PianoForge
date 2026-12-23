// SPDX-License-Identifier: AGPL-3.0-or-later

#include "pianoforge/stage_film.hpp"

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <type_traits>

namespace pf {

namespace {

// Everything before the notes is written as it lies in memory: read by the program of the same build, on the same machine.
constexpr std::size_t kFixed = offsetof(StageFilm, notes);
static_assert(std::is_trivially_copyable_v<StageLook> && std::is_trivially_copyable_v<StageNote>);

struct Head {
    char magic[8] { 'P', 'F', 'F', 'I', 'L', 'M', '0', '1' };
    std::uint32_t fixed = (std::uint32_t) kFixed, note = (std::uint32_t) sizeof(StageNote), look = (std::uint32_t) sizeof(StageLook), notes = 0;
};

std::filesystem::path pathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

} // namespace

bool writeFilm(const std::string& path, const StageFilm& film)
{
    std::ofstream out(pathOf(path), std::ios::binary | std::ios::trunc);
    Head head;
    head.notes = (std::uint32_t) film.notes.size();
    out.write(reinterpret_cast<const char*>(&head), sizeof head);
    out.write(reinterpret_cast<const char*>(&film), (std::streamsize) kFixed);
    if (!film.notes.empty())
        out.write(reinterpret_cast<const char*>(film.notes.data()), (std::streamsize) (film.notes.size() * sizeof(StageNote)));
    out.close();
    return !out.fail();
}

bool readFilm(const std::string& path, StageFilm& film)
{
    std::ifstream in(pathOf(path), std::ios::binary);
    Head head;
    const Head ours;
    if (!in.read(reinterpret_cast<char*>(&head), sizeof head) || std::memcmp(head.magic, ours.magic, sizeof ours.magic) != 0 || head.fixed != ours.fixed
        || head.note != ours.note || head.look != ours.look || head.notes > StageChannel::kMaxNotes)
        return false;
    StageFilm read;
    if (!in.read(reinterpret_cast<char*>(&read), (std::streamsize) kFixed))
        return false;
    read.notes.resize(head.notes);
    if (head.notes > 0 && !in.read(reinterpret_cast<char*>(read.notes.data()), (std::streamsize) (head.notes * sizeof(StageNote))))
        return false;
    read.file[sizeof read.file - 1] = read.sound[sizeof read.sound - 1] = read.card[sizeof read.card - 1] = 0;
    film = std::move(read);
    return true;
}

} // namespace pf
