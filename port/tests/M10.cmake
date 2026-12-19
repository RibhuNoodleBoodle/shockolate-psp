# M10 Indexed frame transport verification script
# Run from project root: cmake -P port/tests/M10.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/frame.h"
    "${ROOT_DIR}/port/psp/present.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M10 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify native CLUT/T8 GU symbols in link map
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(sym "sceGuClutMode" "sceGuClutLoad" "sceGuTexMode" "sceGuTexImage" "sceGuTexFlush" "sceGuDrawArray")
    string(FIND "${map_txt}" "${sym}" sym_idx)
    if(sym_idx EQUAL -1)
        message(FATAL_ERROR "M10 expected native GE texture/CLUT symbol in map: ${sym}")
    endif()
endforeach()

# 3. Compile and run host present reference fixture from identical sources
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M10_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

execute_process(
    COMMAND gcc -std=c99 -Wall -Wextra -Werror -DSHOCKOLATE_PRESENT_HOST_MAIN
        "-I${ROOT_DIR}"
        "${ROOT_DIR}/port/psp/present.c"
        "${ROOT_DIR}/port/psp/ge.c"
        "${ROOT_DIR}/port/pointer.c"
        "${ROOT_DIR}/port/pad.c"
        -lm -o "${HOST_DIR}/host_present_test"
    RESULT_VARIABLE rc_hc
    OUTPUT_VARIABLE out_hc
    ERROR_VARIABLE err_hc
)
if(NOT rc_hc EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M10 host present compile failed:\n${out_hc}\n${err_hc}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_present_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M10 host present test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless and compare CRCs/viewport byte-for-byte
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M10_memstick")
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
    message(FATAL_ERROR "M10 PPSSPPHeadless failed (${rc_psp}):\n${psp_out}\n${psp_err}")
endif()

foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m10"
    "PRES_VP: dst=(22,0,435x272) strips=1"
    "PRES_GUARDS: bad_pitch=-2 hi_strips=2"
    "PRESENT_TEST: PASS (0)"
)
    string(FIND "${psp_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M10 PPSSPP output missing '${marker}':\n${psp_out}")
    endif()
endforeach()

string(REPLACE "\r\n" "\n" host_norm "${host_out}")
string(REPLACE "\r\n" "\n" psp_norm "${psp_out}")
string(STRIP "${host_norm}" host_norm)
string(REPLACE "\n" ";" host_lines "${host_norm}")
foreach(hline ${host_lines})
    string(FIND "${psp_norm}" "${hline}" match_idx)
    if(match_idx EQUAL -1)
        message(FATAL_ERROR "M10 host/PSP present mismatch on line: ${hline}\nHost:\n${host_norm}\nPSP:\n${psp_norm}")
    endif()
endforeach()

message(STATUS "M10 PASS: Padded checkerboard, palette-only fade, index 255, invalid pitch, CPU16 fallback, 640x480 strips, and shared viewport match host on PSP")
