// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <memory>
#include <string>
#include <vector>

namespace pf::stage {

/// An OpenGL 4.1 core context without a window, current on the thread that made it: the stage draws into images of its
/// own and hands them over. On a machine with two graphics cards (a laptop) it is made on the one asked for: the
/// desktop, and OBS with it, often run on the weaker one.
class Context {
public:
    virtual ~Context() = default;

    /// The graphics cards there are, by name, the default first (the strongest guessed: a card of its own before one
    /// in the processor, before a software renderer).
    static std::vector<std::string> cards();
    /// On the first card whose name holds `card` (in any case), or the default one. nullptr and why when there is none.
    static std::unique_ptr<Context> make(const std::string& card, std::string& error);
};

/// How good a guess a card is as the default: 2 a card of its own, 1 one in the processor, 0 software.
int cardRank(const std::string& name);
/// Whether `name` holds `wanted`, in any case (nothing wanted: yes).
bool cardNamed(const std::string& name, const std::string& wanted);

} // namespace pf::stage
