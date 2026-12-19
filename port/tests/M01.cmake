# M01 Desktop baseline verification script
# Run from project root: cmake -P port/tests/M01.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built binary
foreach(req_file
    "${ROOT_DIR}/port/desktop.cmake"
    "${ROOT_DIR}/port/requirements.md"
    "${ROOT_DIR}/.port/deps/SDL_mixer/include/SDL_mixer.h"
    "${ROOT_DIR}/.port/desktop/CMakeCache.txt"
    "${ROOT_DIR}/.port/desktop/systemshock"
    "${ROOT_DIR}/.port/logs/M01.startup.log"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M01 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify CMakeCache settings in .port/desktop
file(READ "${ROOT_DIR}/.port/desktop/CMakeCache.txt" cache_txt)
foreach(pattern
    "ENABLE_OPENGL:BOOL=OFF"
    "ENABLE_SDL2:STRING=ON"
    "ENABLE_SOUND:STRING=BUNDLED"
    "ENABLE_FLUIDSYNTH:STRING=OFF"
    "FETCHCONTENT_FULLY_DISCONNECTED:BOOL=ON"
    "FETCHCONTENT_SOURCE_DIR_SDL2_MIXER:PATH=${ROOT_DIR}/.port/deps/SDL_mixer"
)
    string(FIND "${cache_txt}" "${pattern}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M01 cache mismatch, expected: ${pattern}")
    endif()
endforeach()
message(STATUS "M01 PASS: Desktop CMakeCache matches pinned offline configuration")

# 3. Verify startup capture reached SETUP_LOOP / main menu
file(READ "${ROOT_DIR}/.port/logs/M01.startup.log" startup_log)
string(FIND "${startup_log}" "Showing main menu, starting game loop" menu_idx)
if(menu_idx EQUAL -1)
    message(FATAL_ERROR "M01 startup log did not reach main menu setup loop")
endif()
message(STATUS "M01 PASS: Desktop startup capture reached main menu")

# 4. Verify offline second configure + link of systemshock
set(RELINK_DIR "${ROOT_DIR}/.port/tmp/M01_relink")
file(REMOVE_RECURSE "${RELINK_DIR}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${ROOT_DIR}" -B "${RELINK_DIR}"
        -C "${ROOT_DIR}/port/desktop.cmake"
        -DFETCHCONTENT_FULLY_DISCONNECTED=ON
    RESULT_VARIABLE rc_cfg2
    OUTPUT_VARIABLE out_cfg2
    ERROR_VARIABLE err_cfg2
)
if(NOT rc_cfg2 EQUAL 0)
    message(FATAL_ERROR "M01 second offline configure failed (${rc_cfg2}):\n${out_cfg2}\n${err_cfg2}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${RELINK_DIR}" --target systemshock -j4
    RESULT_VARIABLE rc_bld2
    OUTPUT_VARIABLE out_bld2
    ERROR_VARIABLE err_bld2
)
if(NOT rc_bld2 EQUAL 0 OR NOT EXISTS "${RELINK_DIR}/systemshock")
    message(FATAL_ERROR "M01 second offline build failed (${rc_bld2}):\n${out_bld2}\n${err_bld2}")
endif()
file(REMOVE_RECURSE "${RELINK_DIR}")
message(STATUS "M01 PASS: systemshock linked offline a second time")

# 5. Verify missing dependency yields actionable error
set(MISSING_DEP_DIR "${ROOT_DIR}/.port/tmp/M01_missing_dep")
file(REMOVE_RECURSE "${MISSING_DEP_DIR}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${ROOT_DIR}" -B "${MISSING_DEP_DIR}"
        -DFETCHCONTENT_FULLY_DISCONNECTED=ON
        -DENABLE_SDL2=ON
        -DENABLE_SOUND=BUNDLED
        -DENABLE_FLUIDSYNTH=OFF
        -DENABLE_OPENGL=OFF
    RESULT_VARIABLE rc_missing
    OUTPUT_VARIABLE out_missing
    ERROR_VARIABLE err_missing
)
file(REMOVE_RECURSE "${MISSING_DEP_DIR}")
if(rc_missing EQUAL 0)
    message(FATAL_ERROR "M01 expected configure failure when SDL2_mixer source is missing in disconnected mode")
endif()
string(FIND "${err_missing}${out_missing}" "SDL2_mixer" dep_msg_idx)
if(dep_msg_idx EQUAL -1)
    message(FATAL_ERROR "M01 missing dependency error did not mention SDL2_mixer:\n${err_missing}")
endif()
message(STATUS "M01 PASS: Missing dependency fails with actionable SDL2_mixer error")

# 6. Verify risk: ENABLE_SOUND=OFF still fails on missing SDL_mixer.h
set(SOUND_OFF_DIR "${ROOT_DIR}/.port/tmp/M01_sound_off")
file(REMOVE_RECURSE "${SOUND_OFF_DIR}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${ROOT_DIR}" -B "${SOUND_OFF_DIR}"
        -DFETCHCONTENT_FULLY_DISCONNECTED=ON
        -DENABLE_SDL2=ON
        -DENABLE_SOUND=OFF
        -DENABLE_FLUIDSYNTH=OFF
        -DENABLE_OPENGL=OFF
    RESULT_VARIABLE rc_soff_cfg
    OUTPUT_VARIABLE out_soff_cfg
    ERROR_VARIABLE err_soff_cfg
)
if(NOT rc_soff_cfg EQUAL 0)
    file(REMOVE_RECURSE "${SOUND_OFF_DIR}")
    message(FATAL_ERROR "M01 expected ENABLE_SOUND=OFF configure to succeed, got ${rc_soff_cfg}:\n${err_soff_cfg}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${SOUND_OFF_DIR}" --target GAME_LIB -j4
    RESULT_VARIABLE rc_soff_bld
    OUTPUT_VARIABLE out_soff_bld
    ERROR_VARIABLE err_soff_bld
)
file(REMOVE_RECURSE "${SOUND_OFF_DIR}")
if(rc_soff_bld EQUAL 0)
    message(FATAL_ERROR "M01 expected ENABLE_SOUND=OFF compile to fail without SDL_mixer.h")
endif()
string(FIND "${out_soff_bld}${err_soff_bld}" "SDL_mixer.h" mixer_hdr_idx)
if(mixer_hdr_idx EQUAL -1)
    message(FATAL_ERROR "M01 ENABLE_SOUND=OFF failure did not report missing SDL_mixer.h:\n${out_soff_bld}\n${err_soff_bld}")
endif()
message(STATUS "M01 PASS: Confirmed ENABLE_SOUND=OFF still requires SDL_mixer.h at lgsndx.h:31")
