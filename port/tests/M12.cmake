# M12 Bitmap resources verification script
# Run from project root: cmake -P port/tests/M12.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/resources.h"
    "${ROOT_DIR}/port/psp/resources.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M12 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Compile and run host resource decoder/cache test from identical port/psp/resources.c
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M12_host")
set(SCRATCH_DIR "${ROOT_DIR}/.port/tmp/M12_host_scratch")
file(REMOVE_RECURSE "${HOST_DIR}" "${SCRATCH_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_RES_HOST_MAIN
        "-I${ROOT_DIR}"
        "${ROOT_DIR}/port/psp/resources.c"
        "${ROOT_DIR}/port/psp/paths.c"
        "${ROOT_DIR}/port/psp/present.c"
        "${ROOT_DIR}/port/psp/ge.c"
        "${ROOT_DIR}/port/pointer.c"
        "${ROOT_DIR}/port/pad.c"
        -lm -o "${HOST_DIR}/host_res_test"
    RESULT_VARIABLE rc_hc
    OUTPUT_VARIABLE out_hc
    ERROR_VARIABLE err_hc
)
if(NOT rc_hc EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M12 host resources compile failed:\n${out_hc}\n${err_hc}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_res_test" "${SCRATCH_DIR}"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}" "${SCRATCH_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M12 host resources test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 3. Boot EBOOT.PBP in confined PPSSPPHeadless and compare bytes, anchors, and cache behavior
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M12_memstick")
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
    message(FATAL_ERROR "M12 PPSSPPHeadless failed (${rc_psp}):\n${psp_out}\n${psp_err}")
endif()

foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m12"
    "RES_TEST: PASS (0)"
    "full=-7 trunc=-4 evict=1"
)
    string(FIND "${psp_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M12 PPSSPP output missing '${marker}':\n${psp_out}")
    endif()
endforeach()

string(REPLACE "\r\n" "\n" host_norm "${host_out}")
string(REPLACE "\r\n" "\n" psp_norm "${psp_out}")
string(STRIP "${host_norm}" host_norm)
string(REPLACE "\n" ";" host_lines "${host_norm}")
foreach(hline ${host_lines})
    string(FIND "${psp_norm}" "${hline}" match_idx)
    if(match_idx EQUAL -1)
        message(FATAL_ERROR "M12 host/PSP resource mismatch on line: ${hline}\nHost:\n${host_norm}\nPSP:\n${psp_norm}")
    endif()
endforeach()

message(STATUS "M12 PASS: Mixed-case RES open, raw/RSD8 decode + anchors, truncated rejection, bounded cache pinning/eviction, and level release match host on PSP")
