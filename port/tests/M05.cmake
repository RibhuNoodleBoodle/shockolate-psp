# M05 Lifecycle and clock verification script
# Run from project root: cmake -P port/tests/M05.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/platform.h"
    "${ROOT_DIR}/port/psp/lifecycle.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M05 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Compile and run host lifecycle/clock test from identical port/psp/lifecycle.c
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M05_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

execute_process(
    COMMAND gcc -std=c99 -Wall -Wextra -Werror -DSHOCKOLATE_LIFECYCLE_HOST_MAIN
        "-I${ROOT_DIR}"
        "${ROOT_DIR}/port/psp/lifecycle.c"
        -o "${HOST_DIR}/host_lifecycle_test"
    RESULT_VARIABLE rc_hc
    OUTPUT_VARIABLE out_hc
    ERROR_VARIABLE err_hc
)
if(NOT rc_hc EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M05 host lifecycle compile failed:\n${out_hc}\n${err_hc}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_lifecycle_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M05 host lifecycle test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 3. Boot EBOOT.PBP in confined PPSSPPHeadless and compare outputs
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M05_memstick")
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
    message(FATAL_ERROR "M05 PPSSPPHeadless failed (${rc_psp}):\n${psp_out}\n${psp_err}")
endif()

foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m05"
    "ABI_PROBE: PASS (0)"
    "SDL_NONVIDEO_PROBE: PASS (0)"
    "LIFECYCLE_TEST: PASS (0)"
    "LIVE_CLOCK: ms="
)
    string(FIND "${psp_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M05 PPSSPP output missing '${marker}':\n${psp_out}")
    endif()
endforeach()

string(REPLACE "\r\n" "\n" host_norm "${host_out}")
string(REPLACE "\r\n" "\n" psp_norm "${psp_out}")
string(STRIP "${host_norm}" host_norm)
string(REPLACE "\n" ";" host_lines "${host_norm}")
foreach(hline ${host_lines})
    string(FIND "${psp_norm}" "${hline}" match_idx)
    if(match_idx EQUAL -1)
        message(FATAL_ERROR "M05 host/PSP lifecycle mismatch on line: ${hline}\nHost:\n${host_norm}\nPSP:\n${psp_norm}")
    endif()
endforeach()

message(STATUS "M05 PASS: Controlled 100/357 clock (with wrap), failed-start unwind, suspend/resume, stall clamp, and live PSP boot match host")
