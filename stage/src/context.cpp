// SPDX-License-Identifier: AGPL-3.0-or-later

#include "context.hpp"

#include <algorithm>
#include <cctype>

namespace pf::stage {

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char) std::tolower(c); });
    return s;
}

} // namespace

bool cardNamed(const std::string& name, const std::string& wanted) { return lower(name).find(lower(wanted)) != std::string::npos; }

int cardRank(const std::string& name)
{
    const std::string n = lower(name);
    if (n.find("llvmpipe") != std::string::npos || n.find("softpipe") != std::string::npos || n.find("swrast") != std::string::npos)
        return 0;
    const bool own = n.find("nvidia") != std::string::npos || n.find("geforce") != std::string::npos || n.find("radeon rx") != std::string::npos
        || n.find("radeon pro") != std::string::npos || n.find("arc") != std::string::npos;
    return own ? 2 : 1;
}

} // namespace pf::stage
