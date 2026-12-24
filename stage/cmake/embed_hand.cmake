# SPDX-License-Identifier: AGPL-3.0-or-later

# Writes FILE into OUT as an array of 32-bit numbers (little endian, as every machine this runs on), a multiple of four bytes.
file(READ ${FILE} hex HEX)
file(SIZE ${FILE} size)
string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1," words "${hex}")
string(REGEX REPLACE "(0x........,0x........,0x........,0x........,0x........,0x........,0x........,0x........,)" "\\1\n" words "${words}")
file(WRITE ${OUT} "// Generated from stage/assets by stage/cmake/embed_hand.cmake.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pf::stage {
inline constexpr std::size_t kHandScanBytes = ${size};
inline constexpr std::uint32_t kHandScan[] = {
${words}
};
} // namespace pf::stage
")
