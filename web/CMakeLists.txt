# SPDX-License-Identifier: AGPL-3.0-or-later

# The browser module: the engine, its room and its reverb as a standalone WebAssembly module (no imports, no Emscripten
# JavaScript), instantiated by the AudioWorklet (site/worklet.js) and by the offline render (site/render-worker.js).
# Built by emcmake (see web/README.md). Twice: pianoforge.wasm with the 128-bit SIMD every current browser has, and
# pianoforge-relaxed.wasm with the relaxed SIMD's fused multiply-adds (about 30 % less work for the resonators), which
# the page takes where the browser accepts it.
set(pianoforge_exports
    _pf_init _pf_alloc _pf_free _pf_load_profile _pf_error _pf_profile_notes _pf_profile_layers _pf_event _pf_render
    _pf_left _pf_right _pf_all_sound_off _pf_set_volume_db _pf_set_option _pf_set_sympathetic_db _pf_set_unison _pf_set_restrike_absorption _pf_soft _pf_pedal_value _pf_set_tuning
    _pf_set_room _pf_set_velocity_curve _pf_voices _pf_resonators _pf_sustain _pf_sostenuto _pf_last_note
    _pf_last_velocity _pf_last_layer _pf_midi_load _pf_midi_close _pf_midi_notes _pf_midi_tracks
    _pf_midi_parts _pf_midi_part_name _pf_midi_part_instrument _pf_midi_part_track _pf_midi_part_channel
    _pf_midi_part_notes _pf_midi_part_enabled _pf_midi_set_part _pf_midi_transpose _pf_midi_transposition _pf_midi_length _pf_midi_play _pf_midi_pause _pf_midi_stop _pf_midi_seek _pf_midi_speed
    _pf_midi_loop _pf_midi_position _pf_midi_playing _pf_midi_sounding
    _pf_set_voicing _pf_set_touch _pf_set_tone _pf_reverb_load _pf_set_reverb _pf_set_limiter _pf_events _pf_event_count
    _pf_tail_seconds _pf_gesture_set _pf_gesture_note _pf_gesture_start _pf_gesture_learn _pf_gesture_learned _pf_instrument)
list(JOIN pianoforge_exports "," pianoforge_exports_list)
get_target_property(engine_sources pianoforge_engine SOURCES)
list(TRANSFORM engine_sources PREPEND ${PROJECT_SOURCE_DIR}/engine/)
add_library(pianoforge_engine_relaxed STATIC ${engine_sources})
target_include_directories(pianoforge_engine_relaxed PUBLIC ${PROJECT_SOURCE_DIR}/engine/include)
target_compile_features(pianoforge_engine_relaxed PUBLIC cxx_std_20)
target_compile_options(pianoforge_engine_relaxed PUBLIC -msimd128 -mrelaxed-simd -O3)

add_executable(pianoforge_web src/exports.cpp)
target_link_libraries(pianoforge_web PRIVATE pianoforge::engine)
add_executable(pianoforge_web_relaxed src/exports.cpp)
target_link_libraries(pianoforge_web_relaxed PRIVATE pianoforge_engine_relaxed)
set_target_properties(pianoforge_web PROPERTIES OUTPUT_NAME pianoforge SUFFIX .wasm)
set_target_properties(pianoforge_web_relaxed PROPERTIES OUTPUT_NAME pianoforge-relaxed SUFFIX .wasm)
foreach(module pianoforge_web pianoforge_web_relaxed)
    target_compile_options(${module} PRIVATE -O3 -fno-exceptions)
    # The profile is parsed in the module (about 200 MB once decoded): the memory grows on demand, up to 2 GB.
    target_link_options(${module} PRIVATE
        --no-entry -O3 -sSTANDALONE_WASM -sFILESYSTEM=0 -sMALLOC=dlmalloc -sALLOW_MEMORY_GROWTH=1
        -sINITIAL_MEMORY=320MB -sMAXIMUM_MEMORY=2GB -sSTACK_SIZE=1MB
        "-sEXPORTED_FUNCTIONS=${pianoforge_exports_list}")
    # Next to the page.
    add_custom_command(TARGET ${module} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:${module}> ${CMAKE_CURRENT_SOURCE_DIR}/site/)
endforeach()
# And the MIDI library (media/midi: library.json and its files), and the instrument's tables, from the module itself.
find_program(NODE_JS NAMES node HINTS ENV EMSDK_NODE REQUIRED)
add_custom_command(TARGET pianoforge_web POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/media/midi ${CMAKE_CURRENT_SOURCE_DIR}/site/midi
    COMMAND ${NODE_JS} ${CMAKE_CURRENT_SOURCE_DIR}/instrument.mjs $<TARGET_FILE:pianoforge_web> ${CMAKE_CURRENT_SOURCE_DIR}/site/instrument.json)

# The piano in 3D: the stage's scene and drawing, for a canvas (WebGL 2) that a worker draws on (site/stage-worker.js). A module
# of its own, which the page asks for when it is wanted: the sound's modules import nothing, this one has Emscripten's OpenGL.
add_executable(pianoforge_web_stage stage/exports.cpp)
target_link_libraries(pianoforge_web_stage PRIVATE pianoforge_drawing)
target_compile_options(pianoforge_web_stage PRIVATE -O3)
set(pianoforge_stage_exports _malloc _free _pfs_ask _pfs_arrived _pfs_start _pfs_error _pfs_asked _pfs_asked_size _pfs_asked_taken _pfs_planned _pfs_plan _pfs_plan_at _pfs_set _pfs_midi _pfs_part _pfs_events _pfs_transport _pfs_rate _pfs_draw)
list(JOIN pianoforge_stage_exports "," pianoforge_stage_exports_list)
target_link_options(pianoforge_web_stage PRIVATE --no-entry -O3 -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker -sFILESYSTEM=0
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sGL_ENABLE_GET_PROC_ADDRESS=1 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB -sSTACK_SIZE=1MB
    -sEXPORTED_RUNTIME_METHODS=GL,HEAPU8,UTF8ToString,stringToNewUTF8
    "-sEXPORTED_FUNCTIONS=${pianoforge_stage_exports_list}")
set_target_properties(pianoforge_web_stage PROPERTIES OUTPUT_NAME stage-module SUFFIX .js)
add_custom_command(TARGET pianoforge_web_stage POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE_DIR:pianoforge_web_stage>/stage-module.js $<TARGET_FILE_DIR:pianoforge_web_stage>/stage-module.wasm ${CMAKE_CURRENT_SOURCE_DIR}/site/)

if(BUILD_TESTING) # the page's own logic, and the module as the page uses it
    add_test(NAME web_page COMMAND ${NODE_JS} --test ${CMAKE_CURRENT_SOURCE_DIR}/tests/page.test.mjs)
endif()
