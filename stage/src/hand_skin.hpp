// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "scene.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pf::stage {

/// The hand of flesh: a scan (tools/hand/make_hand.py), bent on the very bones the glass is melted on.
///
/// The scan is an open right hand with a skeleton of its own, joint for joint that of HandShape. Each bone takes along the
/// skin about it: from where the bone lies in the scan to where the hand that plays has it, turned about its length as
/// the finger's back is, and as much longer or shorter as the two bones differ (a few hundredths). A left hand is a
/// right one in a mirror.

/// The scan's file, as it is in the program: a view of it.
struct HandScan {
    struct Point { // as the vertex shader takes it
        std::int16_t place[4];    // white keys / 2048, from the middle finger's knuckle
        std::int8_t normal[4];
        std::uint8_t bones[4], weights[4];
        std::int16_t skin[4];     // / 4096: along its finger (0 the knuckle, 1 and 2 the joints, 3 the last point), how much
                                  // it is on the back of it, across the nail, along the nail (-1 to 1 on it)
    };
    std::array<Vec3, 29> skeleton {}; // the fingers' points and the palm's as HandShape's, the wrist, the elbow, the thumb's back
    const Point* points = nullptr;
    const std::uint16_t* indices = nullptr;
    std::uint32_t pointCount = 0, indexCount = 0;
    /// False when these bytes are not one. They must stay, and be placed as 4-byte numbers are.
    bool read(const void* bytes, std::size_t size);
    /// The triangles of a hand a quarter as fine, on the same points: the scan as it was before tools/hand/make_hand.py cut
    /// each of its faces in four, whose corners are the first of these points. Light, for each of them, is reckoned with
    /// what hides it: 24,000 times a hand on an integrated card, a quarter of it so. Empty when the triangles are not cut so.
    std::vector<std::uint16_t> lighter() const;
};

inline constexpr std::size_t kHandBones = 23; // the wrist's, the forearm, the palm's four, each finger's three, the thumb's web's two
/// A bone's move, by rows: x, y, z and the shift.
using HandBones = std::array<std::array<float, 12>, kHandBones>;
HandBones bonesOf(const HandShape& hand, const HandScan& scan);
Vec3 moved(const std::array<float, 12>& bone, Vec3 p) noexcept;

} // namespace pf::stage
