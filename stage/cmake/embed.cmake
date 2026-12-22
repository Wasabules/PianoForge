# SPDX-License-Identifier: AGPL-3.0-or-later

# Writes every shader of DIR into OUT, each as a string named after its file (keys.frag.glsl: keys_frag).
file(GLOB files ${DIR}/*.glsl)
set(text "// Generated from stage/shaders by stage/cmake/embed.cmake.\n#pragma once\n\nnamespace pf::stage::shaders {\n")
foreach(f ${files})
    get_filename_component(name ${f} NAME)
    string(REPLACE ".glsl" "" name ${name})
    string(REPLACE "." "_" name ${name})
    file(READ ${f} body)
    string(APPEND text "inline constexpr const char* ${name} = R\"glsl(${body})glsl\";\n")
endforeach()
string(APPEND text "} // namespace pf::stage::shaders\n")
file(WRITE ${OUT} "${text}")
