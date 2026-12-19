# M21 Audio output and SFX verification script
# Run from project root: cmake -P port/tests/M21.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/audio.h"
    "${ROOT_DIR}/port/psp/audio.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/src/MacSrc/SDLSound.c"
    "${ROOT_DIR}/src/GameSrc/sndcall.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M21 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify shockolate_psp.map remains 100% native GE + native pspaudio (zero GL/SDL/UI_LIB)
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M21 unexpected OpenGL/SDL/UI_LIB dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
string(FIND "${map_txt}" "sceAudioSRCChReserve" src_idx)
if(src_idx EQUAL -1)
    message(FATAL_ERROR "M21 missing native PSP sceAudioSRCChReserve linkage in shockolate_psp.map")
endif()
message(STATUS "M21 PASS: shockolate_psp.map confirms 100% native GE + sceAudio single sink")

# 3. Compile and run host audio test
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M21_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_AUDIO_HOST_MAIN
        "-I${ROOT_DIR}"
        "${ROOT_DIR}/port/psp/audio.c"
        -o "${HOST_DIR}/host_audio_test"
    RESULT_VARIABLE rc_ha
    OUTPUT_VARIABLE out_ha
    ERROR_VARIABLE err_ha
)
if(NOT rc_ha EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M21 host build failed:\n${out_ha}\n${err_ha}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_audio_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M21 host audio test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M21_memstick")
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
    message(FATAL_ERROR "M21 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m21"
    "PLAY_TEST: PASS (0)"
    "MENU_TEST: PASS (0)"
    "MINIGAME_TEST: PASS (0)"
    "TEXT_TEST: PASS (0)"
    "AUDIO_TIMING:"
    "AUDIO_CTRL:"
    "AUDIO_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M21 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 5. Verify exact host-vs-PSP parity on impulse stereo, concurrent timing, underflow, suspend drain & reopen
foreach(tag "AUDIO_TIMING:" "AUDIO_CTRL:")
    string(REGEX MATCH "${tag}[^\n]+" host_line "${host_out}")
    string(REGEX MATCH "${tag}[^\n]+" psp_line "${combined_out}")
    if("${host_line}" STREQUAL "" OR NOT "${host_line}" STREQUAL "${psp_line}")
        message(FATAL_ERROR "M21 parity mismatch for ${tag}\nHOST: ${host_line}\nPSP:  ${psp_line}")
    endif()
endforeach()

string(REGEX MATCH "AUDIO_TIMING:[^\n]+" verified_timing "${host_out}")
string(REGEX MATCH "AUDIO_CTRL:[^\n]+" verified_ctrl "${host_out}")
message(STATUS "M21 PASS: Host and PSP parity verified (${verified_timing}; ${verified_ctrl})")
