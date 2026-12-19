# M09 GE display verification script
# Run from project root: cmake -P port/tests/M09.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/ge.h"
    "${ROOT_DIR}/port/psp/ge.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M09 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify native GU symbols in link map and zero GL calls from ge.c
file(READ "${ROOT_DIR}/port/psp/ge.c" ge_src)
string(FIND "${ge_src}" "GL/" gl_inc_idx)
if(NOT gl_inc_idx EQUAL -1)
    message(FATAL_ERROR "M09 ge.c must not include GL headers")
endif()

file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(gu_sym "sceGuInit" "sceGuStart" "sceGuFinish" "sceGuSync" "sceGuSwapBuffers")
    string(FIND "${map_txt}" "${gu_sym}" sym_idx)
    if(sym_idx EQUAL -1)
        message(FATAL_ERROR "M09 expected native GU symbol in map: ${gu_sym}")
    endif()
endforeach()
message(STATUS "M09 PASS: Native GU symbols confirmed in map and ge.c has zero GL dependency")

# 3. Compile and run host GE guard/layout check
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M09_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

execute_process(
    COMMAND gcc -std=c99 -Wall -Wextra -Werror -DSHOCKOLATE_GE_HOST_MAIN
        "-I${ROOT_DIR}"
        "${ROOT_DIR}/port/psp/ge.c"
        -o "${HOST_DIR}/host_ge_test"
    RESULT_VARIABLE rc_hc
    OUTPUT_VARIABLE out_hc
    ERROR_VARIABLE err_hc
)
if(NOT rc_hc EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M09 host ge.c compile failed:\n${out_hc}\n${err_hc}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_ge_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M09 host ge test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless and verify 1000+ frames, resume, guards, and SDL coexistence
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M09_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_psp
    OUTPUT_VARIABLE psp_out
    ERROR_VARIABLE psp_err
)
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
if(NOT rc_psp EQUAL 0)
    message(FATAL_ERROR "M09 PPSSPPHeadless failed (${rc_psp}):\n${psp_out}\n${psp_err}")
endif()

foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m09"
    "GE_GUARDS: small=-3 align=-2"
    "GE_RUN: frames=1010 resumes=1 vram=1392640"
    "sdl_coexist=1"
    "GE_TEST: PASS (0)"
)
    string(FIND "${psp_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M09 PPSSPP output missing '${marker}':\n${psp_out}")
    endif()
endforeach()

message(STATUS "M09 PASS: 1010 alternating GE frames + corner markers, suspend/resume, undersized/unaligned guards, and non-video SDL coexistence verified in PPSSPPHeadless")
