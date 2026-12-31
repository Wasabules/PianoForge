# SPDX-License-Identifier: AGPL-3.0-or-later

# Writes every shader of DIR into OUT, and the file MORE, each as a string named after its file (keys.frag.glsl: keys_frag), in pieces that
# the compiler puts end to end: Microsoft's takes no more than 16380 characters in one.
file(GLOB files ${DIR}/*.glsl ${MORE})
set(text "// Generated from stage/shaders by stage/cmake/embed.cmake.\n#pragma once\n\nnamespace pf::stage::shaders {\n")
foreach(f ${files})
    get_filename_component(name ${f} NAME)
    string(REGEX REPLACE "\\.(glsl|effect)$" "" name ${name})
    string(REGEX REPLACE "[.-]" "_" name ${name})
    file(READ ${f} body)
    string(APPEND text "inline constexpr const char* ${name} =")
    string(LENGTH "${body}" length)
    set(at 0)
    while(at LESS length)
        string(SUBSTRING "${body}" ${at} 12000 piece)
        string(APPEND text " R\"glsl(${piece})glsl\"")
        math(EXPR at "${at} + 12000")
    endwhile()
    string(APPEND text ";\n")
endforeach()
string(APPEND text "} // namespace pf::stage::shaders\n")
file(WRITE ${OUT} "${text}")
