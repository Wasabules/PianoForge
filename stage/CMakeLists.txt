# SPDX-License-Identifier: AGPL-3.0-or-later

# PianoForge Stage: the 3D piano (glass notes, lacquer, reflections, lights), drawn by a program of its own, on the
# graphics card of its choice, for OBS, the application's window and videos. OpenGL 4.1 core, no framework.
#
# The scene (what is where at an instant, from the notes alone) is a library apart from the drawing: tested without a
# graphics card.
add_library(pianoforge_scene STATIC src/scene.cpp src/key_travel.cpp src/hands.cpp src/hand_share.cpp src/hand_fingers.cpp src/hand_gesture.cpp src/hand_skin.cpp src/moods.cpp src/moods_drawn.cpp src/waves.cpp src/place.cpp src/session.cpp)
target_include_directories(pianoforge_scene PUBLIC src PRIVATE ${PROJECT_SOURCE_DIR}/obs/src) # overlay.hpp
target_include_directories(pianoforge_scene INTERFACE ${PROJECT_SOURCE_DIR}/obs/src)
find_package(Threads REQUIRED) # the hands of a piece are planned aside (session.cpp)
target_link_libraries(pianoforge_scene PUBLIC pianoforge::engine Threads::Threads)

include(GNUInstallDirs)

# The shaders, as strings in the program.
file(GLOB stage_shaders CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.glsl)
set(flat_shader ${PROJECT_SOURCE_DIR}/obs/data/pianoforge-keyboard.effect) # (the flat keyboard's, OBS's own: src/flat.cpp)
set(stage_shaders_header ${CMAKE_CURRENT_BINARY_DIR}/generated/stage_shaders.hpp)
add_custom_command(OUTPUT ${stage_shaders_header}
    COMMAND ${CMAKE_COMMAND} "-DOUT=${stage_shaders_header}" "-DDIR=${CMAKE_CURRENT_SOURCE_DIR}/shaders" "-DMORE=${flat_shader}" -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    DEPENDS ${stage_shaders} ${flat_shader} cmake/embed.cmake VERBATIM)

# And the scan the hands of flesh are made from (tools/hand/make_hand.py), as numbers.
set(stage_hand_header ${CMAKE_CURRENT_BINARY_DIR}/generated/stage_hand.hpp)
add_custom_command(OUTPUT ${stage_hand_header}
    COMMAND ${CMAKE_COMMAND} "-DOUT=${stage_hand_header}" "-DFILE=${CMAKE_CURRENT_SOURCE_DIR}/assets/hand.mesh" -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_hand.cmake
    DEPENDS assets/hand.mesh cmake/embed_hand.cmake VERBATIM)

# In a web page: the same scene and the same drawing, with the browser's OpenGL, as a library for web/stage; no program.
if(EMSCRIPTEN)
    add_library(pianoforge_drawing STATIC src/renderer.cpp src/renderer_web.cpp src/noise.cpp src/gl.cpp src/gl_web.cpp ${stage_shaders_header} ${stage_hand_header})
    target_include_directories(pianoforge_drawing PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
    target_link_libraries(pianoforge_drawing PUBLIC pianoforge_scene)
    target_compile_options(pianoforge_drawing PRIVATE -Wall -Wextra)
    return()
endif()

add_executable(pianoforge_stage src/main.cpp src/serve.cpp src/serve_flat.cpp src/flat.cpp ${PROJECT_SOURCE_DIR}/obs/src/keyboard_picture.cpp src/renderer.cpp src/own_place.cpp src/child.cpp src/video.cpp src/film.cpp src/noise.cpp src/gl.cpp src/context.cpp
    $<IF:$<BOOL:${WIN32}>,src/context_wgl.cpp,$<IF:$<BOOL:${APPLE}>,src/context_cgl.cpp,src/context_egl.cpp>>
    ${stage_shaders_header} ${stage_hand_header})
set_target_properties(pianoforge_stage PROPERTIES OUTPUT_NAME pianoforge-stage)
target_include_directories(pianoforge_stage PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(pianoforge_stage PRIVATE pianoforge_scene ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(pianoforge_stage PRIVATE opengl32 gdi32 user32 winmm)
elseif(APPLE)
    target_link_libraries(pianoforge_stage PRIVATE "-framework OpenGL")
    target_compile_definitions(pianoforge_stage PRIVATE GL_SILENCE_DEPRECATION)
endif()
foreach(t pianoforge_scene pianoforge_stage)
    if(MSVC)
        target_compile_options(${t} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${t} PRIVATE -Wall -Wextra)
    endif()
endforeach()

if(BUILD_TESTING)
    add_executable(stage_scene_test tests/scene_test.cpp)
    target_link_libraries(stage_scene_test PRIVATE pianoforge_scene)
    add_test(NAME stage_scene COMMAND stage_scene_test)
    add_executable(stage_hands_test tests/hands_test.cpp)
    target_link_libraries(stage_hands_test PRIVATE pianoforge_scene)
    target_compile_definitions(stage_hands_test PRIVATE PIANOFORGE_HAND_SCAN="${CMAKE_CURRENT_SOURCE_DIR}/assets/hand.mesh")
    set(pieces ${PROJECT_SOURCE_DIR}/media/midi/piano-midi.de)
    add_test(NAME stage_hands COMMAND stage_hands_test ${pieces}/deb_clai.mid ${pieces}/chpn_op66.mid)
    # The flat keyboard (the OBS plugin's, and the "2D piano" window's): what it draws, without a card.
    add_executable(stage_flat_test tests/flat_test.cpp ${PROJECT_SOURCE_DIR}/obs/src/keyboard_picture.cpp)
    target_link_libraries(stage_flat_test PRIVATE pianoforge_scene)
    add_test(NAME stage_flat COMMAND stage_flat_test)
    # The program itself, through its channel, on whatever draws OpenGL here (skipped where nothing does).
    add_executable(stage_program_test tests/program_test.cpp)
    target_link_libraries(stage_program_test PRIVATE pianoforge_scene)
    add_test(NAME stage_program COMMAND stage_program_test $<TARGET_FILE:pianoforge_stage> ${PROJECT_SOURCE_DIR}/media/midi/piano-midi.de/deb_clai.mid ${PROJECT_SOURCE_DIR}/moods)
    # Films: FFmpeg beside it (skipped without).
    add_executable(stage_film_test tests/film_test.cpp src/child.cpp src/video.cpp)
    target_include_directories(stage_film_test PRIVATE src)
    target_link_libraries(stage_film_test PRIVATE Threads::Threads)
    target_compile_features(stage_film_test PRIVATE cxx_std_20)
    add_test(NAME stage_film COMMAND stage_film_test $<TARGET_FILE:pianoforge_stage> ${PROJECT_SOURCE_DIR}/media/midi/piano-midi.de/deb_clai.mid)
    set_tests_properties(stage_program stage_film PROPERTIES TIMEOUT 900) # (drawn on the processor, on the CI's: two and a half minutes)
endif()

install(TARGETS pianoforge_stage RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT pianoforge)
