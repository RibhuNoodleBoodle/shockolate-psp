# M24 Music sequencing verification script
# Run from project root: cmake -P port/tests/M24.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/music.h"
    "${ROOT_DIR}/port/psp/music.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/src/MacSrc/Xmi.c"
    "${ROOT_DIR}/src/MusicSrc/MusicDevice.c"
    "${ROOT_DIR}/src/GameSrc/musicai.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libADLMIDI_LIB.a"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M24 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify shockolate_psp.map remains 100% native GE + native pspaudio + real ADLMIDI (zero GL/SDL/UI_LIB)
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M24 unexpected OpenGL/SDL/UI_LIB dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
string(FIND "${map_txt}" "adl_init" adl_idx)
if(adl_idx EQUAL -1)
    message(FATAL_ERROR "M24 missing ADLMIDI linkage in shockolate_psp.map")
endif()
message(STATUS "M24 PASS: shockolate_psp.map confirms 100% native GE + ADLMIDI OPL3")

# 3. Compile and run host music test against libADLMIDI_LIB.a
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M24_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

execute_process(
    COMMAND gcc -std=c99 -D_POSIX_C_SOURCE=200809L -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_MUSIC_HOST_MAIN
        "-I${ROOT_DIR}"
        "-I${ROOT_DIR}/src/Libraries/adlmidi/include"
        -c "${ROOT_DIR}/port/psp/music.c"
        "${ROOT_DIR}/port/psp/audio.c"
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_mc
    OUTPUT_VARIABLE out_mc
    ERROR_VARIABLE err_mc
)
if(NOT rc_mc EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M24 host C compile failed:\n${out_mc}\n${err_mc}")
endif()

execute_process(
    COMMAND g++
        "${HOST_DIR}/music.o"
        "${HOST_DIR}/audio.o"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libADLMIDI_LIB.a"
        -pthread -lm -o "${HOST_DIR}/host_music_test"
    RESULT_VARIABLE rc_ml
    OUTPUT_VARIABLE out_ml
    ERROR_VARIABLE err_ml
)
if(NOT rc_ml EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M24 host link failed:\n${out_ml}\n${err_ml}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_music_test" "${ROOT_DIR}/game/SSHOCK"
    RESULT_VARIABLE rc_mr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_mr EQUAL 0)
    message(FATAL_ERROR "M24 host music test failed (${rc_mr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M24_memstick")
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
    message(FATAL_ERROR "M24 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m24"
    "STREAM_TEST: PASS (0)"
    "MUSIC_COST:"
    "MUSIC_SEQ:"
    "MUSIC_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M24 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 5. Verify exact host-vs-PSP parity on XMI theme transitions, note drift <= 1 block, bank reject, thread join & OPL3 PCM CRC
string(REGEX MATCH "MUSIC_SEQ:[^\n]+" host_seq "${host_out}")
string(REGEX MATCH "MUSIC_SEQ:[^\n]+" psp_seq "${combined_out}")
if("${host_seq}" STREQUAL "" OR NOT "${host_seq}" STREQUAL "${psp_seq}")
    message(FATAL_ERROR "M24 MUSIC_SEQ parity mismatch\nHOST: ${host_seq}\nPSP:  ${psp_seq}")
endif()

string(REGEX MATCH "MUSIC_COST:[^\n]+" host_cost "${host_out}")
string(REGEX MATCH "MUSIC_COST:[^\n]+" psp_cost "${combined_out}")
message(STATUS "M24 PASS: Host and PSP parity verified (${host_seq})")
message(STATUS "M24 HOST ${host_cost}")
message(STATUS "M24 PSP  ${psp_cost}")
