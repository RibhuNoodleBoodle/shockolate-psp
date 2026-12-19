# M23 Speech and cutscenes verification script
# Run from project root: cmake -P port/tests/M23.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/stream.h"
    "${ROOT_DIR}/port/psp/stream.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/src/GameSrc/cutsloop.c"
    "${ROOT_DIR}/src/GameSrc/audiolog.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M23 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify shockolate_psp.map remains 100% native GE + native pspaudio
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M23 unexpected OpenGL/SDL/UI_LIB dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M23 PASS: shockolate_psp.map confirms 100% native GE + M21/M23 stream path")

# 3. Compile and run host stream test
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M23_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

set(STREAM_INC_FLAGS
    "-I${ROOT_DIR}"
    "-I${ROOT_DIR}/src/Libraries/H"
    "-I${ROOT_DIR}/src/Libraries/LG/Source"
    "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
    "-I${ROOT_DIR}/src/Libraries/FIX/Source"
    "-I${ROOT_DIR}/src/Libraries/2D/Source"
    "-I${ROOT_DIR}/src/Libraries/2D/Source/GR"
    "-I${ROOT_DIR}/src/Libraries/RND/Source"
    "-I${ROOT_DIR}/src/Libraries/PALETTE/Source"
)

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_STREAM_HOST_MAIN
        ${STREAM_INC_FLAGS}
        "${ROOT_DIR}/port/psp/stream.c"
        "${ROOT_DIR}/port/psp/audio.c"
        "${ROOT_DIR}/port/psp/canvas.c"
        "${ROOT_DIR}/port/psp/present.c"
        "${ROOT_DIR}/port/psp/ge.c"
        "${ROOT_DIR}/port/pointer.c"
        "${ROOT_DIR}/port/pad.c"
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
        -lm -o "${HOST_DIR}/host_stream_test"
    RESULT_VARIABLE rc_hs
    OUTPUT_VARIABLE out_hs
    ERROR_VARIABLE err_hs
)
if(NOT rc_hs EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M23 host build failed:\n${out_hs}\n${err_hs}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_stream_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M23 host stream test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M23_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")
if(EXISTS "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT")
    file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA/ARCHIVE.DAT")
endif()
if(EXISTS "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT")
    file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA/CURRSAVE.DAT")
endif()

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_emu
    OUTPUT_VARIABLE emu_out
    ERROR_VARIABLE emu_err
    TIMEOUT 30
)
file(REMOVE_RECURSE "${MEMSTICK_DIR}")

if(NOT rc_emu EQUAL 0)
    message(FATAL_ERROR "M23 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m23"
    "AUDIO_TEST: PASS (0)"
    "GE_METRICS_TEST: PASS (0)"
    "STREAM_INTRO:"
    "STREAM_LOG:"
    "STREAM_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M23 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 5. Verify exact host-vs-PSP parity across cutscene sample-clock sync, palette restore, skip, truncation & audiolog EOF
foreach(tag "STREAM_INTRO:" "STREAM_LOG:")
    string(REGEX MATCH "${tag}[^\n]+" host_line "${host_out}")
    string(REGEX MATCH "${tag}[^\n]+" psp_line "${combined_out}")
    if("${host_line}" STREQUAL "" OR NOT "${host_line}" STREQUAL "${psp_line}")
        message(FATAL_ERROR "M23 parity mismatch for ${tag}\nHOST: ${host_line}\nPSP:  ${psp_line}")
    endif()
endforeach()

string(REGEX MATCH "STREAM_INTRO:[^\n]+" verified_intro "${host_out}")
string(REGEX MATCH "STREAM_LOG:[^\n]+" verified_log "${host_out}")
message(STATUS "M23 PASS: Host and PSP parity verified (${verified_intro}; ${verified_log})")
